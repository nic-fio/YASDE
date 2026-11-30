/* Prova del cambio di telefono (cambio.c, YASDE 2.4) con schermo (broadway; torna 77 se manca)
 * sopra il telefono finto: servizi finti creati e liberati al posto di quelli veri, la
 * finestra e la shell sono vere. Controlla: l'ordine (il vecchio e' liberato PRIMA che il nuovo
 * nasca), le preferenze correnti che passano al riavvio, il ciclo A -> B -> «altro telefono» ->
 * Cancel -> A ripetuto (sotto AddressSanitizer), la seconda richiesta ignorata (anche la
 * seconda Cancel), la chiusura dell'app con un riavvio in attesa e DURANTE un riavvio, il
 * ripiego in modo normale e la chiusura ordinata se i servizi non si ricreano, il menu vero
 * (voci, segno dell'attivo, «Connect another phone»). Nessun dormi(N): si aspetta con una
 * scadenza. Il numero di serie qui e' finto (R5CT...). */
#include <fcntl.h>
#include <glib/gstdio.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "cambio.h"
#include "config/lingua.h"
#include "ossatura.h"
#include "pezzi_presenti.h"
#include "shell/finto/finto.h"

static int errori;
#define CONTROLLA(c)                                                                               \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "prova_cambio: fallito: %s (riga %d)\n", #c, __LINE__);                \
            errori++;                                                                              \
        }                                                                                          \
    } while (0)

#define ASPETTA(cond, ms)                                                                          \
    do {                                                                                           \
        gint64 _fine = g_get_monotonic_time() + (gint64)(ms)*1000;                                 \
        while (!(cond) && g_get_monotonic_time() < _fine) {                                        \
            while (g_main_context_iteration(NULL, FALSE)) {}                                       \
            g_usleep(1000);                                                                        \
        }                                                                                          \
    } while (0)

/* Un giro di ciclo principale senza aspettare nulla (per le verifiche «non e' successo»: si
 * guarda DOPO che un segnale positivo ha detto che il tempo e' passato). */
static void gira(void)
{
    while (g_main_context_iteration(NULL, FALSE)) {}
}

#define SER_A "R5CT0000001"
#define SER_B "R5CT0000002"
#define SER_C "R5CT0000003"

/* ---- I servizi finti ---------------------------------------------------------------- */
typedef struct {
    PhFinto *f;
    PhServizi *s;
    char seriale[PH_CFG_LUN_SERIALE]; /* telefono attivo ("" = modo «altro», nessuno ancora) */
    bool nuovo;
} Finto;

typedef struct {
    Finto vivi[4];
    GString *log;                 /* "crea:A" "libera:B" ... in ordine */
    const char *fallisci;         /* seriale per cui servizi_crea fallisce (NULL = nessuno) */
    bool fallisci_tutto;          /* ogni servizi_crea fallisce */
    bool chiudi_in_libera;        /* una chiusura dell'app arriva dal ciclo durante il riavvio */
    bool chiusura_inviata;
    PhCambio *cambio;
    bool uscito;                  /* ops.esci chiamata */
    double scala_vista;           /* preferenza vista dall'ultima creazione */
    bool riapri_vista;
    char tema_visto[PH_CFG_LUN_TEMA]; /* tema delle preferenze viste dall'ultima creazione */
    int creati, liberati;
    GtkWidget *pop;               /* popover da tenere d'occhio: era visibile quando i servizi si liberano? */
    bool pop_visibile_in_libera;
    bool registra_su_installa;    /* prova: op_installa mette il registratore degli avvisi sulla shell nuova */
    void (*su_libera)(void);      /* prova: chiamata da op_libera (a meta' di un riavvio) */
    bool sfondo_ora;              /* ops.sfondo_telefono: il profilo del telefono e' gia' caricato */
    int sfondo_n;                 /* chiamate di ops.sfondo_telefono */
    char sfondo_seriale[PH_CFG_LUN_SERIALE]; /* telefono dell'ultima chiamata */
    PhCfgSfondo sfondo_ultimo;
    int tema_servizi_n;           /* chiamate di ops.tema_servizi */
    PhCfgSfondo tema_servizi_ultimo;
} Ctx;

static Ctx C;

static const char *nome_di(const char *ser)
{
    if (ser == NULL || ser[0] == '\0')
        return "nuovo";
    return strcmp(ser, SER_A) == 0 ? "A" : strcmp(ser, SER_B) == 0 ? "B" : "C";
}

static PhServizi *op_crea(void *u, const PhCfgPreferenze *pref, const char *seriale, bool nuovo, PhErrore *e)
{
    (void)u;
    const char *voluto = nuovo ? "" : (seriale != NULL ? seriale : SER_A); /* il normale parte da A */
    g_string_append_printf(C.log, "crea:%s%s;", nome_di(voluto), (seriale == NULL && !nuovo) ? "(normale)" : "");
    C.scala_vista = pref->scala;
    C.riapri_vista = pref->riapri_dove_eri;
    g_strlcpy(C.tema_visto, pref->tema, sizeof C.tema_visto);
    if (C.fallisci_tutto || (C.fallisci != NULL && seriale != NULL && strcmp(seriale, C.fallisci) == 0)) {
        g_string_append(C.log, "fallito;");
        ph_errore(e, "finto: non si crea");
        return NULL;
    }
    for (size_t i = 0; i < G_N_ELEMENTS(C.vivi); i++) {
        if (C.vivi[i].s != NULL)
            continue;
        /* In modo «altro» il finto resta in CERCO (nessun telefono in rete): la scheda non sparisce. */
        PhFintoOpzioni o = {.notifiche_ogni_s = -1, .ritardo_ms = 20,
                            .inizio = nuovo ? PH_FINTO_INIZIO_CERCA_NUOVO : PH_FINTO_INIZIO_COLLEGATO};
        C.vivi[i].f = ph_finto_nuovo(&o);
        C.vivi[i].s = ph_finto_servizi(C.vivi[i].f);
        g_strlcpy(C.vivi[i].seriale, voluto, sizeof C.vivi[i].seriale);
        C.vivi[i].nuovo = nuovo;
        if (nuovo) { /* come i servizi veri: lo stato in modo «altro» porta sempre il segno */
            PhSrvCollegamento cc;
            ph_srv_collegamento(C.vivi[i].s, &cc);
            cc.stato = PH_SRV_NON_ABBINATO;
            cc.telefono_nuovo = true;
            ph_servizi_pubblica_collegamento(C.vivi[i].s, &cc);
        }
        C.creati++;
        return C.vivi[i].s;
    }
    ph_errore(e, "finto: troppi servizi vivi");
    return NULL;
}

static gboolean chiusura_da_ciclo(gpointer p)
{
    (void)p;
    ph_cambio_chiudi(C.cambio); /* e' quel che fa il gestore di close-request */
    return G_SOURCE_REMOVE;
}

static void op_libera(void *u, PhServizi *s)
{
    (void)u;
    for (size_t i = 0; i < G_N_ELEMENTS(C.vivi); i++) {
        if (C.vivi[i].s == s) {
            g_string_append_printf(C.log, "libera:%s;", nome_di(C.vivi[i].seriale));
            C.pop_visibile_in_libera = C.pop != NULL && gtk_widget_get_visible(C.pop);
            ph_finto_libera(C.vivi[i].f);
            memset(&C.vivi[i], 0, sizeof C.vivi[i]);
            C.liberati++;
            if (C.su_libera != NULL)
                C.su_libera();
            if (C.chiudi_in_libera && !C.chiusura_inviata) {
                C.chiusura_inviata = true;
                g_idle_add(chiusura_da_ciclo, NULL); /* lo eseguono le iterazioni del riavvio */
            }
            return;
        }
    }
    CONTROLLA(!"servizi liberati sconosciuti");
}

static bool op_attivo(void *u, PhServizi *s, char *out, size_t cap)
{
    (void)u;
    out[0] = '\0';
    for (size_t i = 0; i < G_N_ELEMENTS(C.vivi); i++) {
        if (C.vivi[i].s == s) {
            g_strlcpy(out, C.vivi[i].seriale, cap);
            return true;
        }
    }
    return false;
}

static void registra_avvisi_shell(PhShell *sh);

static void op_installa(void *u, PhShell *sh)
{
    (void)u;
    ph_ossatura_installa_pezzi(sh);
    ph_appunti_installa(sh);
    if (C.registra_su_installa) /* dopo i pezzi: il registratore prende il posto del toast della shell nuova */
        registra_avvisi_shell(sh);
}

static int op_elenco(void *u, PhCfgTelefoni *t)
{
    (void)u;
    ph_cfg_telefoni_predefiniti(t);
    const char *n[] = {"Pixel", "Pixel", "Tab"};
    const char *s[] = {SER_A, SER_B, SER_C};
    for (int i = 0; i < 3; i++) {
        g_strlcpy(t->voci[i].seriale, s[i], sizeof t->voci[i].seriale);
        g_strlcpy(t->voci[i].nome, n[i], sizeof t->voci[i].nome);
    }
    t->n = 3;
    return 0;
}

static void op_esci(void *u)
{
    (void)u;
    C.uscito = true;
}

static void op_tema_servizi(void *u, PhServizi *s, const PhCfgSfondo *sfondo)
{
    (void)u;
    (void)s;
    C.tema_servizi_n++;
    C.tema_servizi_ultimo = *sfondo;
}

static bool op_sfondo_telefono(void *u, PhServizi *sv, const char *seriale, const PhCfgSfondo *sfondo)
{
    (void)u;
    (void)sv;
    C.sfondo_n++;
    g_strlcpy(C.sfondo_seriale, seriale, sizeof C.sfondo_seriale);
    C.sfondo_ultimo = *sfondo;
    return C.sfondo_ora;
}

/* tema: id nelle preferenze di partenza (NULL = predefinito). */
static PhCambio *nuovo_cambio_tema(const char *tema)
{
    memset(&C.vivi, 0, sizeof C.vivi);
    g_string_truncate(C.log, 0);
    C.fallisci = NULL;
    C.fallisci_tutto = C.chiudi_in_libera = C.chiusura_inviata = C.uscito = false;
    C.creati = C.liberati = 0;
    C.pop = NULL;
    C.pop_visibile_in_libera = false;
    C.sfondo_ora = true;
    C.sfondo_n = 0;
    C.sfondo_seriale[0] = '\0';
    C.tema_servizi_n = 0;
    PhCfgPreferenze pref;
    ph_cfg_preferenze_predefinite(&pref);
    if (tema != NULL)
        g_strlcpy(pref.tema, tema, sizeof pref.tema);
    PhCambioOps ops = {.servizi_crea = op_crea, .servizi_libera = op_libera, .telefono_attivo = op_attivo,
                       .installa = op_installa, .elenco = op_elenco,
                       .tema_servizi = op_tema_servizi, .sfondo_telefono = op_sfondo_telefono, .esci = op_esci, .utente = NULL};
    PhCambio *c = ph_cambio_nuovo(NULL, &pref, &ops);
    C.cambio = c;
    PhErrore e = {{0}};
    CONTROLLA(ph_cambio_avvia(c, &e));
    return c;
}

static PhCambio *nuovo_cambio(void) { return nuovo_cambio_tema(NULL); }

/* Come l'apertura del menu: senza, «altro» non sa quanti telefoni ci sono. */
static void elenca_telefoni(PhCambio *c)
{
    PhMenuTelefoni *t = g_new0(PhMenuTelefoni, 1);
    ph_cambio_menu_elenca(c, t);
    g_free(t);
}

/* Aspetta che i riavvii arrivati in fondo siano n. */
static void riavvii_fino_a(PhCambio *c, unsigned n)
{
    ASPETTA(ph_cambio_riavvii(c) >= n && !ph_cambio_occupato(c), 8000);
    CONTROLLA(ph_cambio_riavvii(c) == n && !ph_cambio_occupato(c));
}

static void elenca(PhCambio *c, PhMenuTelefoni *m)
{
    ph_cambio_menu_elenca(c, m);
}

static bool log_e(const char *atteso)
{
    if (strcmp(C.log->str, atteso) == 0)
        return true;
    fprintf(stderr, "prova_cambio: registro atteso '%s', trovato '%s'\n", atteso, C.log->str);
    return false;
}

/* ---- Prove ------------------------------------------------------------------------------ */
static void prova_ciclo(void)
{
    PhCambio *c = nuovo_cambio();
    PhMenuTelefoni *m = g_new0(PhMenuTelefoni, 1);
    CONTROLLA(log_e("crea:A(normale);"));
    elenca(c, m);
    CONTROLLA(m->n == 3 && strcmp(m->voci[0].etichetta, "Pixel") == 0 && strcmp(m->voci[1].etichetta, "Pixel (2)") == 0 &&
              strcmp(m->voci[2].etichetta, "Tab") == 0);
    CONTROLLA(m->voci[0].attivo && !m->voci[1].attivo && !m->voci[2].attivo && m->altro_attiva);

    /* Il telefono gia' attivo: nulla. */
    ph_cambio_scegli(c, 0);
    CONTROLLA(!ph_cambio_occupato(c));

    /* Le preferenze CORRENTI passano al riavvio (non quelle dell'avvio). */
    ph_srv_preferenze(ph_cambio_servizi(c))->scala = 1.75;
    ph_srv_preferenze(ph_cambio_servizi(c))->riapri_dove_eri = true;

    /* Il riavvio parte da un idle, non dalla richiesta: subito dopo nulla e' cambiato. */
    ph_cambio_scegli(c, 1);
    CONTROLLA(ph_cambio_occupato(c) && ph_cambio_riavvii(c) == 0 && C.liberati == 0);
    /* Doppia richiesta (un'altra voce, poi «altro»): ignorata. */
    ph_cambio_scegli(c, 2);
    ph_cambio_altro(c);
    ph_cambio_annulla(c);
    riavvii_fino_a(c, 1);
    /* Ordine: A liberato PRIMA che B nasca; solo B, nessun'altra richiesta. */
    CONTROLLA(log_e("crea:A(normale);libera:A;crea:B;"));
    CONTROLLA(C.scala_vista == 1.75 && C.riapri_vista);
    elenca(c, m);
    CONTROLLA(!m->voci[0].attivo && m->voci[1].attivo && !m->voci[2].attivo);

    /* Un ciclo ripetuto: B -> «altro» -> Cancel (torna a B) -> A -> «altro» -> Cancel -> A... */
    for (int giro = 0; giro < 4; giro++) {
        g_string_truncate(C.log, 0);
        unsigned base = ph_cambio_riavvii(c);
        elenca(c, m);
        bool era_b = m->voci[1].attivo;
        ph_cambio_altro(c);
        CONTROLLA(ph_cambio_occupato(c));
        ph_cambio_altro(c); /* seconda richiesta */
        riavvii_fino_a(c, base + 1);
        CONTROLLA(log_e(era_b ? "libera:B;crea:nuovo;" : "libera:A;crea:nuovo;"));
        CONTROLLA(ph_cambio_modo_altro(c));
        elenca(c, m);
        CONTROLLA(!m->altro_attiva && !m->voci[0].attivo && !m->voci[1].attivo && !m->voci[2].attivo);
        ph_cambio_altro(c); /* gia' in quel modo: inattiva */
        CONTROLLA(!ph_cambio_occupato(c));
        /* Cancel, e una seconda Cancel subito dopo: la seconda e' ignorata. */
        ph_cambio_annulla(c);
        CONTROLLA(ph_cambio_occupato(c));
        ph_cambio_annulla(c);
        riavvii_fino_a(c, base + 2);
        CONTROLLA(log_e(era_b ? "libera:B;crea:nuovo;libera:nuovo;crea:B;" : "libera:A;crea:nuovo;libera:nuovo;crea:A;"));
        CONTROLLA(!ph_cambio_modo_altro(c));
        /* Una Cancel in ritardo, fuori dal modo: nulla. */
        ph_cambio_annulla(c);
        CONTROLLA(!ph_cambio_occupato(c));
        /* Alterna A e B. */
        ph_cambio_scegli(c, era_b ? 0 : 1);
        riavvii_fino_a(c, base + 3);
    }
    CONTROLLA(C.creati - C.liberati == 1); /* un solo servizio vivo alla volta */

    /* Ancora un «altro» e Cancel: torna al telefono di prima, scelto per numero (non avvio normale). */
    ph_cambio_altro(c);
    riavvii_fino_a(c, ph_cambio_riavvii(c) + 1);
    g_string_truncate(C.log, 0);
    ph_cambio_annulla(c);
    riavvii_fino_a(c, ph_cambio_riavvii(c) + 1);
    CONTROLLA(C.log->len > 0 && !strstr(C.log->str, "(normale)")); /* tornato al telefono di prima, scelto per nome */

    ph_cambio_chiudi(c);
    CONTROLLA(ph_cambio_finestra(c) == NULL && ph_cambio_servizi(c) == NULL && C.creati == C.liberati);
    ph_cambio_libera(c);
    g_free(m);
}

static void prova_senza_precedente(void)
{
    /* Il «telefono di prima» non c'era (servizi senza telefono): Cancel = avvio normale. */
    PhCambio *c = nuovo_cambio();
    PhMenuTelefoni *m = g_new0(PhMenuTelefoni, 1);
    elenca(c, m);
    C.vivi[0].seriale[0] = '\0'; /* ancora nessun telefono collegato ne' scelto */
    ph_cambio_altro(c);
    riavvii_fino_a(c, 1);
    CONTROLLA(ph_cambio_modo_altro(c));
    g_string_truncate(C.log, 0);
    ph_cambio_annulla(c);
    riavvii_fino_a(c, 2);
    CONTROLLA(log_e("libera:nuovo;crea:A(normale);"));
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
    g_free(m);
}

static void prova_chiusura_in_attesa(void)
{
    /* Chiusura dell'app con un riavvio SOLO in attesa: il riavvio non parte, tutto si chiude. */
    PhCambio *c = nuovo_cambio();
    PhMenuTelefoni *m = g_new0(PhMenuTelefoni, 1);
    elenca(c, m);
    ph_cambio_scegli(c, 1);
    CONTROLLA(ph_cambio_occupato(c));
    ph_cambio_chiudi(c);
    gira();
    CONTROLLA(ph_cambio_riavvii(c) == 0 && !ph_cambio_occupato(c));
    CONTROLLA(log_e("crea:A(normale);libera:A;")); /* niente B */
    CONTROLLA(C.creati == C.liberati);
    /* Una richiesta dopo la chiusura: ignorata. */
    ph_cambio_scegli(c, 1);
    CONTROLLA(!ph_cambio_occupato(c));
    ph_cambio_libera(c);
    g_free(m);
}

static void prova_chiusura_durante(void)
{
    /* La chiusura arriva dal ciclo DURANTE il riavvio (nelle iterazioni che seguono la
     * liberazione dei servizi): il riavvio finisce, poi la chiusura vera parte. */
    PhCambio *c = nuovo_cambio();
    PhMenuTelefoni *m = g_new0(PhMenuTelefoni, 1);
    elenca(c, m);
    C.chiudi_in_libera = true;
    ph_cambio_scegli(c, 1);
    ASPETTA(C.chiusura_inviata, 8000);
    ASPETTA(ph_cambio_servizi(c) == NULL && !ph_cambio_occupato(c), 8000);
    CONTROLLA(C.chiusura_inviata);
    CONTROLLA(ph_cambio_finestra(c) == NULL && ph_cambio_servizi(c) == NULL);
    /* A liberato, B creato dal riavvio, B liberato dalla chiusura. Nessun servizio resta. */
    CONTROLLA(log_e("crea:A(normale);libera:A;crea:B;libera:B;"));
    CONTROLLA(C.creati == C.liberati);
    ph_cambio_libera(c);
    g_free(m);
}

static void prova_fallimenti(void)
{
    PhMenuTelefoni *m = g_new0(PhMenuTelefoni, 1);
    /* Ricreare per il telefono scelto fallisce: ripiego in modo normale, nessuna finestra vuota. */
    PhCambio *c = nuovo_cambio();
    elenca(c, m);
    C.fallisci = SER_B;
    ph_cambio_scegli(c, 1);
    riavvii_fino_a(c, 1);
    CONTROLLA(log_e("crea:A(normale);libera:A;crea:B;fallito;crea:A(normale);"));
    CONTROLLA(ph_cambio_servizi(c) != NULL && ph_cambio_shell(c) != NULL && !C.uscito);
    /* Fallisce anche il modo normale: chiusura ordinata dell'app (ops.esci), niente di appeso. */
    C.fallisci_tutto = true;
    ph_cambio_scegli(c, 2);
    ASPETTA(C.uscito, 8000);
    CONTROLLA(C.uscito && ph_cambio_servizi(c) == NULL && ph_cambio_shell(c) == NULL && !ph_cambio_occupato(c));
    ph_cambio_scegli(c, 0); /* l'app e' guasta: ignorata */
    CONTROLLA(!ph_cambio_occupato(c));
    ph_cambio_chiudi(c); /* la chiusura vera regge lo stato a meta' */
    CONTROLLA(ph_cambio_finestra(c) == NULL && C.creati == C.liberati);
    ph_cambio_libera(c);
    g_free(m);
}

/* ---- Il menu vero (pulsante e popover) ------------------------------------------------------ */
static GtkWidget *trova_menu_button(GtkWidget *w)
{
    for (GtkWidget *f = w; f != NULL; f = gtk_widget_get_next_sibling(f)) {
        if (GTK_IS_MENU_BUTTON(f))
            return f;
        GtkWidget *r = trova_menu_button(gtk_widget_get_first_child(f));
        if (r != NULL)
            return r;
    }
    return NULL;
}

static int conta_pulsanti(GtkWidget *box, int *sensibili)
{
    int n = 0;
    for (GtkWidget *c = gtk_widget_get_first_child(box); c != NULL; c = gtk_widget_get_next_sibling(c)) {
        if (GTK_IS_BUTTON(c)) {
            n++;
            if (gtk_widget_get_sensitive(c) && sensibili != NULL)
                (*sensibili)++;
        }
    }
    return n;
}

static void prova_menu_widget(void)
{
    PhCambio *c = nuovo_cambio();
    GtkWindow *w = ph_cambio_finestra(c);
    gtk_window_present(w);
    ASPETTA(gtk_widget_get_realized(GTK_WIDGET(w)) && gtk_widget_get_mapped(GTK_WIDGET(w)), 4000);
    if (!gtk_widget_get_mapped(GTK_WIDGET(w))) {
        fprintf(stderr, "prova_cambio: finestra non mostrata: prova del menu a video saltata\n");
        ph_cambio_chiudi(c);
        ph_cambio_libera(c);
        return;
    }
    GtkWidget *mb = trova_menu_button(gtk_window_get_titlebar(w));
    CONTROLLA(mb != NULL && gtk_widget_get_visible(mb));
    if (mb == NULL) {
        ph_cambio_chiudi(c);
        ph_cambio_libera(c);
        return;
    }
    /* A ogni apertura l'elenco si rilegge: tre telefoni + «altro». */
    gtk_menu_button_popup(GTK_MENU_BUTTON(mb));
    GtkWidget *pop = GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(mb)));
    GtkWidget *box = gtk_popover_get_child(GTK_POPOVER(pop));
    int sens = 0;
    CONTROLLA(conta_pulsanti(box, &sens) == 5 && sens == 5);
    /* Un clic sul telefono B: il riavvio e' in coda (non gia' fatto dentro il clic). */
    GtkWidget *voce = gtk_widget_get_first_child(box);
    voce = gtk_widget_get_next_sibling(voce); /* "Pixel (2)" */
    CONTROLLA(GTK_IS_BUTTON(voce));
    gtk_widget_activate(voce); /* il «clicked» di un GtkButton arriva dopo una breve animazione */
    ASPETTA(ph_cambio_occupato(c) || ph_cambio_riavvii(c) >= 1, 4000);
    CONTROLLA(ph_cambio_occupato(c) || ph_cambio_riavvii(c) == 1);
    riavvii_fino_a(c, 1);
    CONTROLLA(log_e("crea:A(normale);libera:A;crea:B;"));
    /* La finestra e' la stessa e il menu c'e' ancora, e dopo «altro» la voce e' inattiva. */
    CONTROLLA(ph_cambio_finestra(c) == w);
    mb = trova_menu_button(gtk_window_get_titlebar(w));
    CONTROLLA(mb != NULL && gtk_widget_get_visible(mb));
    ph_cambio_altro(c);
    riavvii_fino_a(c, 2);
    gtk_menu_button_popup(GTK_MENU_BUTTON(mb));
    pop = GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(mb)));
    box = gtk_popover_get_child(GTK_POPOVER(pop));
    sens = 0;
    CONTROLLA(conta_pulsanti(box, &sens) == 5 && sens == 4); /* «altro» e' inattiva */
    gtk_menu_button_popdown(GTK_MENU_BUTTON(mb));
    ph_cambio_chiudi(c);
    CONTROLLA(C.creati == C.liberati);
    ph_cambio_libera(c);
}

/* ---- Aiuti per i widget ------------------------------------------------------------------------ */
static GtkWidget *trova_css(GtkWidget *w, const char *classe)
{
    for (GtkWidget *f = w; f != NULL; f = gtk_widget_get_next_sibling(f)) {
        if (gtk_widget_has_css_class(f, classe))
            return f;
        GtkWidget *r = trova_css(gtk_widget_get_first_child(f), classe);
        if (r != NULL)
            return r;
    }
    return NULL;
}

static GtkWidget *trova_tipo(GtkWidget *w, GType tipo)
{
    for (GtkWidget *f = w; f != NULL; f = gtk_widget_get_next_sibling(f)) {
        if (G_TYPE_CHECK_INSTANCE_TYPE(f, tipo))
            return f;
        GtkWidget *r = trova_tipo(gtk_widget_get_first_child(f), tipo);
        if (r != NULL)
            return r;
    }
    return NULL;
}

static GtkEventController *controller_movimento(GtkWidget *w)
{
    GtkEventController *r = NULL;
    GListModel *l = gtk_widget_observe_controllers(w);
    for (guint i = 0; r == NULL && i < g_list_model_get_n_items(l); i++) {
        GtkEventController *c = g_list_model_get_item(l, i);
        if (GTK_IS_EVENT_CONTROLLER_MOTION(c))
            r = c; /* riferimento tenuto: lo toglie g_object_unref(c) di chi chiama? no: lo rilasciamo qui sotto */
        else
            g_object_unref(c);
    }
    g_object_unref(l);
    if (r != NULL)
        g_object_unref(r); /* il widget lo possiede: basta il puntatore */
    return r;
}

/* Mostra la finestra e aspetta che sia a video; false se non si puo' (prova saltata). */
static bool finestra_a_video(GtkWindow *w)
{
    gtk_window_present(w);
    ASPETTA(gtk_widget_get_realized(GTK_WIDGET(w)) && gtk_widget_get_mapped(GTK_WIDGET(w)), 4000);
    return gtk_widget_get_mapped(GTK_WIDGET(w));
}

/* Schermo intero finto (lo schermo virtuale non lo da'): vedi ph_finestra_prova_intero. */
static bool schermo_intero_vero(GtkWindow *w)
{
    ph_finestra_prova_intero(w, true);
    return true;
}

#if PH_SHELL_HA_CONNESSIONE
/* Lo stato «altro telefono» come lo pubblicano i servizi veri: CERCO con il segno. */
static void pubblica_altro(PhServizi *s)
{
    PhSrvCollegamento cc;
    ph_srv_collegamento(s, &cc);
    cc.stato = PH_SRV_CERCO;
    cc.telefono_nuovo = true;
    ph_servizi_pubblica_collegamento(s, &cc);
}

/* Il pulsante «Annulla» della scheda (primo in ordine di albero), NULL se non c'e'. */
static GtkWidget *trova_annulla(PhShell *sh)
{
    GtkWidget *can = NULL;
    GPtrArray *pila = g_ptr_array_new();
    g_ptr_array_add(pila, ph_shell_radice(sh));
    while (pila->len > 0 && can == NULL) {
        GtkWidget *x = g_ptr_array_remove_index(pila, pila->len - 1);
        if (GTK_IS_BUTTON(x) && gtk_button_get_label(GTK_BUTTON(x)) != NULL &&
            strcmp(gtk_button_get_label(GTK_BUTTON(x)), "Annulla") == 0 && gtk_widget_get_visible(x))
            can = x;
        for (GtkWidget *f = gtk_widget_get_first_child(x); f != NULL; f = gtk_widget_get_next_sibling(f))
            g_ptr_array_add(pila, f);
    }
    g_ptr_array_free(pila, TRUE);
    return can;
}
#endif

/* ---- «Cancel» della scheda collegato alla shell nuova ----------------------------------------- */
static void prova_annulla_cablata(void)
{
    PhCambio *c = nuovo_cambio();
    PhMenuTelefoni *m = g_new0(PhMenuTelefoni, 1);
    void (*fn)(void *) = NULL;
    void *ut = NULL;
    /* In modo normale nessuna funzione di annullamento. */
    CONTROLLA(!ph_velo_annulla_data(ph_cambio_shell(c), &fn, &ut));
    elenca(c, m);
    ph_cambio_altro(c);
    riavvii_fino_a(c, 1);
    /* La shell NUOVA ha la funzione (se non la riceve, la scheda non ha mai il pulsante). */
    CONTROLLA(ph_velo_annulla_data(ph_cambio_shell(c), &fn, &ut) && fn != NULL && ut == c);
    if (fn != NULL) {
        g_string_truncate(C.log, 0);
        fn(ut); /* come il clic su Cancel della scheda */
        CONTROLLA(ph_cambio_occupato(c));
        fn(ut); /* la seconda chiamata si ignora */
        riavvii_fino_a(c, 2);
        CONTROLLA(log_e("libera:nuovo;crea:A;"));
    }
    /* Tornati al telefono di prima: la shell nuova non ha piu' la funzione. */
    CONTROLLA(!ph_velo_annulla_data(ph_cambio_shell(c), &fn, &ut));
#if PH_SHELL_HA_CONNESSIONE
    /* Con la scheda vera: nel modo «altro» ha il pulsante «Cancel» (qui in italiano: «Annulla»),
     * visibile e attivo; premuto fa partire il riavvio verso il telefono di prima. */
    {
        CONTROLLA(finestra_a_video(ph_cambio_finestra(c)));
        ph_cambio_altro(c);
        riavvii_fino_a(c, 3);
        /* Il telefono finto non sa del modo «altro»: lo stato che porta il segno lo pubblichiamo noi
         * (come i servizi veri), di nuovo a ogni giro finche' il pulsante non compare, cosi' e'
         * sempre DOPO le pubblicazioni del finto. */
        GtkWidget *can = NULL;
        ASPETTA((pubblica_altro(ph_cambio_servizi(c)), gira(),
                 (can = trova_annulla(ph_cambio_shell(c))) != NULL),
                4000);
        CONTROLLA(can != NULL && gtk_widget_get_mapped(can) && gtk_widget_get_sensitive(can));
        if (can != NULL) {
            g_string_truncate(C.log, 0);
            gtk_widget_activate(can);
            ASPETTA(ph_cambio_riavvii(c) >= 4, 4000);
            CONTROLLA(ph_cambio_riavvii(c) == 4 && !ph_cambio_modo_altro(c));
            CONTROLLA(log_e("libera:nuovo;crea:A;")); /* il telefono di prima, per numero */
        }
    }
#endif
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
    g_free(m);
}

/* ---- Riavvio con la finestra a schermo intero ----------------------------------------------------- */
static void prova_riattacca_schermo_intero(void)
{
    PhCambio *c = nuovo_cambio();
    PhMenuTelefoni *m = g_new0(PhMenuTelefoni, 1);
    GtkWindow *w = ph_cambio_finestra(c);
    if (!finestra_a_video(w) || !schermo_intero_vero(w)) {
        ph_cambio_chiudi(c);
        ph_cambio_libera(c);
        g_free(m);
        return;
    }
    CONTROLLA(ph_shell_schermo_intero(ph_cambio_shell(c)));
    elenca(c, m);
    ph_cambio_scegli(c, 1);
    riavvii_fino_a(c, 1);
    PhShell *sh = ph_cambio_shell(c);
    /* La striscia della shell NUOVA e' visibile e la shell nuova sa dello schermo intero. */
    GtkWidget *strip = trova_css(ph_shell_radice(sh), "ph-ossatura-striscia");
    CONTROLLA(strip != NULL && gtk_widget_get_visible(strip));
    CONTROLLA(ph_shell_schermo_intero(sh) && ph_shell_host_visibile(sh));
    /* La barra del titolo e' nascosta come prima del riavvio. */
    CONTROLLA(!gtk_widget_get_visible(gtk_window_get_titlebar(w)));
    /* Il menu c'e' anche nella striscia nuova. */
    GtkWidget *mb = strip != NULL ? trova_menu_button(strip) : NULL;
    CONTROLLA(mb != NULL && gtk_widget_get_visible(mb));
    ph_finestra_prova_intero(w, false);
    CONTROLLA(!ph_shell_schermo_intero(ph_cambio_shell(c)));
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
    g_free(m);
}

/* ---- La striscia non si richiude con il menu aperto --------------------------------------------- */
static void prova_striscia_con_menu(void)
{
    PhCambio *c = nuovo_cambio();
    GtkWindow *w = ph_cambio_finestra(c);
    if (!finestra_a_video(w) || !schermo_intero_vero(w)) {
        ph_cambio_chiudi(c);
        ph_cambio_libera(c);
        return;
    }
    GtkWidget *strip = trova_css(ph_shell_radice(ph_cambio_shell(c)), "ph-ossatura-striscia");
    GtkWidget *riv = strip != NULL ? trova_tipo(strip, GTK_TYPE_REVEALER) : NULL;
    GtkEventController *mov = strip != NULL ? controller_movimento(strip) : NULL;
    GtkWidget *mb = strip != NULL ? trova_menu_button(strip) : NULL;
    CONTROLLA(riv != NULL && mov != NULL && mb != NULL);
    if (riv != NULL && mov != NULL && mb != NULL) {
        g_signal_emit_by_name(mov, "enter", 5.0, 5.0);
        CONTROLLA(gtk_revealer_get_reveal_child(GTK_REVEALER(riv)));
        gtk_menu_button_popup(GTK_MENU_BUTTON(mb));
        CONTROLLA(gtk_widget_get_visible(GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(mb)))));
        CONTROLLA(gtk_revealer_get_reveal_child(GTK_REVEALER(riv)));
        /* Il puntatore esce dalla striscia (sta sul popover): con il menu aperto non si richiude. */
        g_signal_emit_by_name(mov, "leave"); /* sincrono: si guarda subito, prima di ogni giro del ciclo */
        CONTROLLA(gtk_revealer_get_reveal_child(GTK_REVEALER(riv)));
        /* Alla chiusura del menu, puntatore fuori: si richiude. */
        gtk_menu_button_popdown(GTK_MENU_BUTTON(mb));
        ASPETTA(!gtk_revealer_get_reveal_child(GTK_REVEALER(riv)), 3000);
        CONTROLLA(!gtk_revealer_get_reveal_child(GTK_REVEALER(riv)));
    }
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
}

/* ---- Il menu aperto si chiude PRIMA di fermarsi (liberazione dei servizi) ----------------------- */
static void prova_menu_chiuso_nel_riavvio(void)
{
    PhCambio *c = nuovo_cambio();
    PhMenuTelefoni *m = g_new0(PhMenuTelefoni, 1);
    GtkWindow *w = ph_cambio_finestra(c);
    if (!finestra_a_video(w)) {
        ph_cambio_chiudi(c);
        ph_cambio_libera(c);
        g_free(m);
        return;
    }
    GtkWidget *mb = trova_menu_button(gtk_window_get_titlebar(w));
    CONTROLLA(mb != NULL);
    if (mb != NULL) {
        gtk_menu_button_popup(GTK_MENU_BUTTON(mb));
        C.pop = GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(mb)));
        CONTROLLA(gtk_widget_get_visible(C.pop));
        elenca(c, m);
        ph_cambio_scegli(c, 1); /* non da un clic sul menu: il menu resta aperto fino al riavvio */
        riavvii_fino_a(c, 1);
        CONTROLLA(!C.pop_visibile_in_libera); /* chiuso prima che il thread GTK si fermasse */
        CONTROLLA(!gtk_widget_get_visible(C.pop));
    }
    C.pop = NULL; /* la finestra sta per morire con il suo popover */
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
    g_free(m);
}

/* ---- Chiusura chiesta durante un riavvio che finisce in guasto ----------------------------------- */
static void prova_guasto_con_chiusura(void)
{
    PhCambio *c = nuovo_cambio();
    PhMenuTelefoni *m = g_new0(PhMenuTelefoni, 1);
    elenca(c, m);
    C.fallisci_tutto = true;
    C.chiudi_in_libera = true;
    ph_cambio_scegli(c, 1);
    ASPETTA(C.uscito && ph_cambio_finestra(c) == NULL, 8000);
    CONTROLLA(C.uscito);
    CONTROLLA(ph_cambio_finestra(c) == NULL && ph_cambio_servizi(c) == NULL && ph_cambio_shell(c) == NULL);
    CONTROLLA(log_e("crea:A(normale);libera:A;crea:B;fallito;crea:A(normale);fallito;"));
    CONTROLLA(C.creati == C.liberati);
    ph_cambio_libera(c);
    g_free(m);
}

/* ---- Nessuna perdita nel ciclo: radice vecchia davvero finalizzata -------------------------------- */
static bool finalizzata;
static void su_finalizzata(gpointer p)
{
    *(bool *)p = true;
}

static void prova_perdite(void)
{
    PhCambio *c = nuovo_cambio();
    PhMenuTelefoni *m = g_new0(PhMenuTelefoni, 1);
    /* A video: i riferimenti che GTK tiene finche' non disegna il primo fotogramma (layout in
     * attesa) non c'entrano con un riferimento perso da noi. */
    CONTROLLA(finestra_a_video(ph_cambio_finestra(c)));
    for (int giro = 0; giro < 4; giro++) {
        finalizzata = false;
        /* Un dato col suo distruttore vive fino alla FINALIZZAZIONE (un GWeakRef o un weak_ref
         * scatterebbero gia' al dispose, che ph_shell_libera fa comunque). */
        g_object_set_data_full(G_OBJECT(ph_shell_radice(ph_cambio_shell(c))), "prova-finalizzata", &finalizzata,
                               su_finalizzata);
        unsigned base = ph_cambio_riavvii(c);
        elenca(c, m);
        if (giro % 2 == 0)
            ph_cambio_scegli(c, m->voci[0].attivo ? 1 : 0);
        else
            ph_cambio_altro(c);
        riavvii_fino_a(c, base + 1);
        gira();
        /* L'evento da aspettare: GTK rilascia gli ultimi riferimenti alla radice vecchia (layout in
         * attesa) al PROSSIMO FOTOGRAMMA della finestra, che con tutti i pezzi installati e la macchina
         * sotto carico puo' arrivare dopo oltre un secondo (misurato: 0,6-1,7 s, sempre un solo
         * fotogramma). Con una perdita vera il fotogramma passa e la radice resta viva: la scadenza
         * larga serve solo a non fallire per la lentezza del disegno. */
        ASPETTA(finalizzata, 10000);
        CONTROLLA(finalizzata); /* se resta un riferimento di troppo la radice vecchia e' ancora viva */
        if (giro % 2 == 1) { /* torna a un telefono vero */
            elenca(c, m);
            ph_cambio_scegli(c, 0);
            riavvii_fino_a(c, base + 2);
            base++;
        }
    }
    ph_cambio_chiudi(c);
    CONTROLLA(C.creati == C.liberati);
    ph_cambio_libera(c);
    g_free(m);
}


/* ---- Temi (PIANO §11, fase 2) ------------------------------------------------------------------ */
static char *dir_temi(void) { return g_build_filename(g_getenv("XDG_CONFIG_HOME"), "YASDE", "themes", NULL); }

static void tema_utente(const char *id, const char *testo)
{
    char *d = dir_temi();
    CONTROLLA(g_mkdir_with_parents(d, 0700) == 0);
    char *f = g_strdup_printf("%s/%s.toml", d, id);
    CONTROLLA(g_file_set_contents(f, testo, -1, NULL));
    g_free(f);
    g_free(d);
}

static void togli_tema_utente(const char *id)
{
    char *d = dir_temi();
    char *f = g_strdup_printf("%s/%s.toml", d, id);
    g_unlink(f);
    g_free(f);
    g_free(d);
}

/* Indice (PhVoceTema.indice) del tema con quell'etichetta; (size_t)-1 se non c'e'. */
static size_t voce_tema(const PhMenuTemi *m, const char *etichetta)
{
    for (size_t i = 0; i < m->n; i++) {
        if (strcmp(m->voci[i].etichetta, etichetta) == 0)
            return m->voci[i].indice;
    }
    return (size_t)-1;
}

static bool sfondo_uguale(const PhCfgSfondo *a, const PhCfgSfondo *b)
{
    return a->tipo == b->tipo && memcmp(&a->colore_da, &b->colore_da, sizeof a->colore_da) == 0 &&
           memcmp(&a->colore_a, &b->colore_a, sizeof a->colore_a) == 0 && a->direzione == b->direzione;
}

static int ev_sfondo_n;
static void su_ev_sfondo(PhShell *sh, PhShellEvento ev, void *u)
{
    (void)sh;
    (void)ev;
    (void)u;
    ev_sfondo_n++;
}

/* Il finto non espone i suoi salvataggi: scrive un registro con fprintf(stderr). Si sostituisce il FILE `stderr`
 * con un flusso che scrive SUBITO e in modo sincrono sul vero descrittore 2 (cosi' un rapporto di ASan, di
 * UBSan o un'abort non si perdono mai) e tiene una copia in memoria per contare le righe. Nessun thread, nessuna
 * attesa: quando fprintf torna, la riga e' gia' contata. */
static GMutex tubo_m;
static GString *tubo_testo;
static ssize_t flusso_scrivi(void *cookie, const char *buf, size_t n)
{
    (void)cookie;
    size_t fatti = 0;
    while (fatti < n) {
        ssize_t w = write(2, buf + fatti, n - fatti);
        if (w <= 0)
            break;
        fatti += (size_t)w;
    }
    g_mutex_lock(&tubo_m);
    g_string_append_len(tubo_testo, buf, (gssize)n);
    g_mutex_unlock(&tubo_m);
    return (ssize_t)n;
}
static FILE *stderr_vero;
static void inizia_cattura(void)
{
    tubo_testo = g_string_new("");
    cookie_io_functions_t f = {.read = NULL, .write = flusso_scrivi, .seek = NULL, .close = NULL};
    FILE *nuovo = fopencookie(NULL, "w", f);
    CONTROLLA(nuovo != NULL);
    if (nuovo != NULL) {
        setvbuf(nuovo, NULL, _IONBF, 0);
        stderr_vero = stderr;
        stderr = nuovo;
    }
}
static int righe_catturate(const char *ago)
{
    int n = 0;
    g_mutex_lock(&tubo_m);
    for (const char *p = tubo_testo->str; (p = strstr(p, ago)) != NULL; p += strlen(ago))
        n++;
    g_mutex_unlock(&tubo_m);
    return n;
}
#define PREF_SALVATE() righe_catturate("finto: preferenze salvate")
#define PROFILI_SALVATI() righe_catturate("finto: profilo salvato")
static void fine_cattura(void)
{
    if (stderr_vero != NULL) {
        FILE *nuovo = stderr;
        stderr = stderr_vero;
        fclose(nuovo);
    }
    g_string_free(tubo_testo, TRUE);
}

static void prova_temi_menu(void)
{
    tema_utente("zz-mio", "name = \"Zeta\\u202emio\"\n");
    tema_utente("aa-mio", "name = \"Alfa\"\n");
    PhCambio *c = nuovo_cambio();
    PhMenuTemi *m = g_new0(PhMenuTemi, 1);
    ph_cambio_menu_temi_elenca(c, m);
    /* Prima quelli di fabbrica (default per primo), poi quelli dell'utente in ordine alfabetico di nome. */
    CONTROLLA(m->n == 5);
    CONTROLLA(strcmp(m->voci[0].etichetta, "Default") == 0 && strcmp(m->voci[1].etichetta, "Electric Blue") == 0 &&
              strcmp(m->voci[2].etichetta, "Electric Blue Dark") == 0 && strcmp(m->voci[3].etichetta, "Alfa") == 0);
    /* Il nome viene da un file dell'utente: i caratteri di controllo diventano spazi. */
    CONTROLLA(strcmp(m->voci[4].etichetta, "Zeta mio") == 0);
    /* Il tema in uso ha la spunta, uno solo. */
    CONTROLLA(m->voci[0].attivo && !m->voci[1].attivo && !m->voci[2].attivo && !m->voci[3].attivo && !m->voci[4].attivo);
    /* Un file nuovo compare alla riapertura (l'elenco si rilegge a ogni apertura). */
    tema_utente("mm-nuovo", "name = \"Medio\"\n");
    ph_cambio_menu_temi_elenca(c, m);
    CONTROLLA(m->n == 6 && voce_tema(m, "Medio") != (size_t)-1);
    /* Un file che non e' un tema non compare. */
    tema_utente("rotto", "questo non e' toml ===\n");
    ph_cambio_menu_temi_elenca(c, m);
    CONTROLLA(m->n == 6);
    /* Nessun telefono in uso o no: il menu dei temi e' lo stesso (anche in «altro telefono»). */
    elenca_telefoni(c);
    ph_cambio_altro(c);
    riavvii_fino_a(c, 1);
    CONTROLLA(ph_cambio_modo_altro(c));
    ph_cambio_menu_temi_elenca(c, m);
    CONTROLLA(m->n == 6);
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
    g_free(m);
    togli_tema_utente("zz-mio");
    togli_tema_utente("aa-mio");
    togli_tema_utente("mm-nuovo");
    togli_tema_utente("rotto");
}

static void prova_tema_scelta(void)
{
    PhTema blu;
    CONTROLLA(ph_tema_carica("electric-blue-dark", &blu) == 0);
    PhCambio *c = nuovo_cambio();
    PhMenuTemi *m = g_new0(PhMenuTemi, 1);
    PhServizi *s = ph_cambio_servizi(c);
    ev_sfondo_n = 0;
    ph_shell_ascolta(ph_cambio_shell(c), PH_SHELL_EV_SFONDO, su_ev_sfondo, NULL);
    PhCfgTelefono *base = ph_cfg_telefono_nuovo();
    CONTROLLA(base != NULL && !sfondo_uguale(&base->sfondo, &blu.sfondo));
    CONTROLLA(strcmp(ph_cambio_tema_corrente(c), "default") == 0);
    /* All'avvio lo sfondo del profilo e' quello suo, il tema non lo tocca. */
    CONTROLLA(sfondo_uguale(&ph_srv_profilo(s)->sfondo, &base->sfondo) && ev_sfondo_n == 0 && C.tema_servizi_n == 0);
    /* Uno sfondo scelto dall'utente (una foto): il tema lo sostituisce. */
    ph_srv_profilo(s)->sfondo.tipo = PH_CFG_SFONDO_IMMAGINE;
    g_strlcpy(ph_srv_profilo(s)->sfondo.immagine, "sfondo-1.png", sizeof ph_srv_profilo(s)->sfondo.immagine);

    ph_cambio_menu_temi_elenca(c, m);
    size_t i = voce_tema(m, "Electric Blue Dark");
    CONTROLLA(i != (size_t)-1);
    int pb = PREF_SALVATE(), qb = PROFILI_SALVATI();
    ph_cambio_tema(c, i);
    /* Il clic non fa lavoro: nulla e' ancora cambiato, e' tutto in coda. */
    CONTROLLA(ph_cambio_tema_in_attesa(c) && strcmp(ph_cambio_tema_corrente(c), "default") == 0 && PREF_SALVATE() == pb &&
              ev_sfondo_n == 0 && C.sfondo_n == 0);
    ASPETTA(!ph_cambio_tema_in_attesa(c) && ev_sfondo_n > 0, 4000);
    CONTROLLA(strcmp(ph_cambio_tema_corrente(c), "electric-blue-dark") == 0);
    CONTROLLA(strcmp(ph_srv_preferenze(s)->tema, "electric-blue-dark") == 0);
    CONTROLLA(C.sfondo_n == 1 && strcmp(C.sfondo_seriale, SER_A) == 0);
    /* Lo sfondo del telefono in uso e' la sfumatura del tema (la foto non c'e' piu' nel profilo), il
     * desktop e' stato avvisato e i servizi sanno lo sfondo del tema per i telefoni nuovi. */
    CONTROLLA(sfondo_uguale(&ph_srv_profilo(s)->sfondo, &blu.sfondo) && ph_srv_profilo(s)->sfondo.tipo == PH_CFG_SFONDO_SFUMATO);
    CONTROLLA(ev_sfondo_n == 1 && C.tema_servizi_n == 1 && sfondo_uguale(&C.tema_servizi_ultimo, &blu.sfondo));
    /* E si salva nel profilo, con il percorso di sempre (salvataggio differito dei servizi). */
    ASPETTA(PROFILI_SALVATI() >= qb + 1 && PREF_SALVATE() >= pb + 1, 5000);
    CONTROLLA(PROFILI_SALVATI() == qb + 1);
    /* Le preferenze: UN solo scrittore, la coda dei servizi (ph_srv_preferenze_salva), una volta. */
    CONTROLLA(PREF_SALVATE() == pb + 1);

    /* Dopo un riavvio il tema resta (e resta nelle preferenze correnti dei servizi nuovi). */
    elenca_telefoni(c);
    ph_cambio_altro(c);
    riavvii_fino_a(c, 1);
    CONTROLLA(strcmp(ph_cambio_tema_corrente(c), "electric-blue-dark") == 0);
    CONTROLLA(strcmp(C.tema_visto, "electric-blue-dark") == 0); /* i servizi nuovi nascono dal tema scelto */
    /* ...e il riavvio non ha toccato lo sfondo del telefono nuovo: e' quello suo, non quello del tema. */
    CONTROLLA(sfondo_uguale(&ph_srv_profilo(ph_cambio_servizi(c))->sfondo, &base->sfondo) && ev_sfondo_n == 1);
    ph_cambio_menu_temi_elenca(c, m);
    CONTROLLA(m->voci[voce_tema(m, "Electric Blue Dark")].attivo && !m->voci[0].attivo);

    ph_cambio_chiudi(c);
    CONTROLLA(C.creati == C.liberati);
    ph_cambio_libera(c);
    g_free(m);
    g_free(base);
}

static void prova_tema_ultima_scelta(void)
{
    /* Due clic di fila: vince l'ultimo, e si salva una volta sola. */
    PhCambio *c = nuovo_cambio();
    PhMenuTemi *m = g_new0(PhMenuTemi, 1);
    int pb = PREF_SALVATE();
    ph_cambio_menu_temi_elenca(c, m);
    ph_cambio_tema(c, voce_tema(m, "Electric Blue"));
    ph_cambio_tema(c, voce_tema(m, "Electric Blue Dark"));
    ASPETTA(!ph_cambio_tema_in_attesa(c), 4000);
    CONTROLLA(strcmp(ph_srv_preferenze(ph_cambio_servizi(c))->tema, "electric-blue-dark") == 0);
    ASPETTA(PREF_SALVATE() >= pb + 1, 5000);
    CONTROLLA(PREF_SALVATE() == pb + 1);
    /* Un indice fuori dall'elenco mostrato: ignorato. */
    ph_cambio_tema(c, 99);
    CONTROLLA(!ph_cambio_tema_in_attesa(c));
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
    g_free(m);
}

/* Il salvataggio delle preferenze e' dei servizi (un solo scrittore): se fallisce li' (file illeggibile in
 * modo grave: prova_servizi_veri) il tema resta applicato; qui si prova che il cambio non scrive da se'. */
static void prova_tema_salvataggio_unico(void)
{
    PhTema blu;
    CONTROLLA(ph_tema_carica("electric-blue", &blu) == 0);
    PhCambio *c = nuovo_cambio();
    PhMenuTemi *m = g_new0(PhMenuTemi, 1);
    PhServizi *s = ph_cambio_servizi(c);
    int pb = PREF_SALVATE();
    ph_cambio_menu_temi_elenca(c, m);
    ph_cambio_tema(c, voce_tema(m, "Electric Blue"));
    ASPETTA(!ph_cambio_tema_in_attesa(c), 4000);
    CONTROLLA(strcmp(ph_cambio_tema_corrente(c), "electric-blue") == 0 && strcmp(ph_srv_preferenze(s)->tema, "electric-blue") == 0);
    CONTROLLA(sfondo_uguale(&ph_srv_profilo(s)->sfondo, &blu.sfondo));
    ASPETTA(PREF_SALVATE() >= pb + 1, 5000);
    CONTROLLA(PREF_SALVATE() == pb + 1 && ph_cambio_servizi(c) == s && ph_cambio_finestra(c) != NULL);
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
    g_free(m);
}

/* Il clic e subito la chiusura, prima che giri il giro idle: nessun salvataggio, nessuna scrittura sul profilo,
 * nessun accesso a oggetti liberati (ASan). */
static void prova_tema_chiusura_prima_dell_idle(void)
{
    PhCambio *c = nuovo_cambio();
    PhMenuTemi *m = g_new0(PhMenuTemi, 1);
    ph_cambio_menu_temi_elenca(c, m);
    int pb = PREF_SALVATE(), qb = PROFILI_SALVATI();
    C.tema_servizi_n = 0;
    ph_cambio_tema(c, voce_tema(m, "Electric Blue Dark"));
    CONTROLLA(ph_cambio_tema_in_attesa(c));
    ph_cambio_chiudi(c);
    CONTROLLA(!ph_cambio_tema_in_attesa(c));
    ph_cambio_libera(c);
    ASPETTA(PREF_SALVATE() > pb || PROFILI_SALVATI() > qb || C.tema_servizi_n > 0 || C.sfondo_n > 0, 1500);
    CONTROLLA(PREF_SALVATE() == pb && PROFILI_SALVATI() == qb && C.tema_servizi_n == 0 && C.sfondo_n == 0);
    CONTROLLA(C.creati == C.liberati);
    g_free(m);
}

/* Profilo non ancora arrivato (ops.sfondo_telefono torna false): il cambio non scrive nel profilo
 * provvisorio e non avvisa il desktop; l'attesa sta nei servizi (prova_servizi_veri). */
static void prova_tema_profilo_in_attesa(void)
{
    PhCfgTelefono *base = ph_cfg_telefono_nuovo();
    PhTema blu, scuro;
    CONTROLLA(ph_tema_carica("electric-blue", &blu) == 0 && ph_tema_carica("electric-blue-dark", &scuro) == 0);
    PhCambio *c = nuovo_cambio();
    PhMenuTemi *m = g_new0(PhMenuTemi, 1);
    PhServizi *s = ph_cambio_servizi(c);
    ev_sfondo_n = 0;
    ph_shell_ascolta(ph_cambio_shell(c), PH_SHELL_EV_SFONDO, su_ev_sfondo, NULL);
    C.sfondo_ora = false;
    int pb = PREF_SALVATE(), qb = PROFILI_SALVATI();
    ph_cambio_menu_temi_elenca(c, m);
    ph_cambio_tema(c, voce_tema(m, "Electric Blue"));
    ph_cambio_tema(c, voce_tema(m, "Electric Blue Dark")); /* due scelte di fila: vale l'ultima */
    ASPETTA(!ph_cambio_tema_in_attesa(c), 4000);
    /* Una sola richiesta ai servizi, per il telefono in uso, con lo sfondo dell'ultima scelta. */
    CONTROLLA(C.sfondo_n == 1 && strcmp(C.sfondo_seriale, SER_A) == 0 && sfondo_uguale(&C.sfondo_ultimo, &scuro.sfondo));
    CONTROLLA(sfondo_uguale(&ph_srv_profilo(s)->sfondo, &base->sfondo) && ev_sfondo_n == 0);
    /* Le preferenze si salvano comunque; il profilo no (lo fara' chi riceve il profilo vero). */
    ASPETTA(PREF_SALVATE() >= pb + 1, 5000);
    CONTROLLA(PREF_SALVATE() == pb + 1 && PROFILI_SALVATI() == qb);
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
    g_free(m);
    g_free(base);
}

static void prova_tema_senza_telefono(void)
{
    PhCfgTelefono *base = ph_cfg_telefono_nuovo();
    PhCambio *c = nuovo_cambio();
    PhMenuTemi *m = g_new0(PhMenuTemi, 1);
    PhServizi *s = ph_cambio_servizi(c);
    ev_sfondo_n = 0;
    ph_shell_ascolta(ph_cambio_shell(c), PH_SHELL_EV_SFONDO, su_ev_sfondo, NULL);
    C.vivi[0].seriale[0] = '\0'; /* nessun telefono collegato ne' scelto */
    ph_cambio_menu_temi_elenca(c, m);
    ph_cambio_tema(c, voce_tema(m, "Electric Blue Dark"));
    ASPETTA(!ph_cambio_tema_in_attesa(c), 4000);
    /* a) e b) si', c) no: lo sfondo del profilo e' com'era, nessun avviso. */
    CONTROLLA(strcmp(ph_cambio_tema_corrente(c), "electric-blue-dark") == 0 && strcmp(ph_srv_preferenze(s)->tema, "electric-blue-dark") == 0);
    /* Nessun telefono in uso: l'unica chiamata e' quella col seriale VUOTO, che toglie un'attesa
     * rimasta da una scelta precedente (nessuno sfondo viene chiesto per un telefono). */
    CONTROLLA(C.sfondo_n == 1 && C.sfondo_seriale[0] == '\0');
    CONTROLLA(sfondo_uguale(&ph_srv_profilo(s)->sfondo, &base->sfondo) && ev_sfondo_n == 0);
    /* I telefoni nuovi, pero', partiranno col tema. */
    CONTROLLA(C.tema_servizi_n == 1);
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
    g_free(m);
    g_free(base);
}

static void prova_tema_sparito_e_avvio(void)
{
    PhCfgTelefono *base = ph_cfg_telefono_nuovo();
    /* Il tema delle preferenze non c'e' piu': si parte col predefinito, senza errori e senza toccare lo sfondo. */
    PhCambio *c = nuovo_cambio_tema("non-ce-piu");
    CONTROLLA(strcmp(ph_cambio_tema_corrente(c), "default") == 0);
    CONTROLLA(ph_cambio_servizi(c) != NULL && !C.uscito);
    CONTROLLA(sfondo_uguale(&ph_srv_profilo(ph_cambio_servizi(c))->sfondo, &base->sfondo));
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
    /* Un tema dell'utente in uso all'avvio: si usa, e lo sfondo del telefono resta quello del profilo. */
    tema_utente("mio-blu", "name = \"Mio\"\n[wallpaper]\nfrom = \"#102030\"\nto = \"#405060\"\n");
    c = nuovo_cambio_tema("mio-blu");
    CONTROLLA(strcmp(ph_cambio_tema_corrente(c), "mio-blu") == 0);
    CONTROLLA(sfondo_uguale(&ph_srv_profilo(ph_cambio_servizi(c))->sfondo, &base->sfondo));
    /* Sparisce mentre l'app e' aperta: al riavvio interno si torna al predefinito, senza errori. */
    togli_tema_utente("mio-blu");
    elenca_telefoni(c);
    ph_cambio_altro(c);
    riavvii_fino_a(c, 1);
    CONTROLLA(strcmp(ph_cambio_tema_corrente(c), "default") == 0 && ph_cambio_servizi(c) != NULL);
    CONTROLLA(strcmp(C.tema_visto, "default") == 0);
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
    g_free(base);
}

static void prova_tema_durante_riavvio(void)
{
    /* Una scelta di tema arrivata con un riavvio in attesa o in corso non si perde: parte a riavvio finito. */
    PhCambio *c = nuovo_cambio();
    PhMenuTemi *m = g_new0(PhMenuTemi, 1);
    PhMenuTelefoni *t = g_new0(PhMenuTelefoni, 1);
    elenca(c, t);
    ph_cambio_menu_temi_elenca(c, m);
    ph_cambio_scegli(c, 1);
    ph_cambio_tema(c, voce_tema(m, "Electric Blue"));
    riavvii_fino_a(c, 1);
    ASPETTA(!ph_cambio_tema_in_attesa(c), 4000);
    CONTROLLA(strcmp(ph_cambio_tema_corrente(c), "electric-blue") == 0);
    CONTROLLA(strcmp(ph_srv_preferenze(ph_cambio_servizi(c))->tema, "electric-blue") == 0); /* nei servizi nuovi, non nei vecchi */
    ph_cambio_chiudi(c);
    CONTROLLA(C.creati == C.liberati);
    ph_cambio_libera(c);
    g_free(m);
    g_free(t);
}

/* Il menu vero: sezione «Tema», clic sul tema (aspetto che cambia), zona che scorre con molti temi. */
static GtkWidget *trova_scorrevole(GtkWidget *w)
{
    for (GtkWidget *f = w; f != NULL; f = gtk_widget_get_next_sibling(f)) {
        if (GTK_IS_SCROLLED_WINDOW(f))
            return f;
        GtkWidget *r = trova_scorrevole(gtk_widget_get_first_child(f));
        if (r != NULL)
            return r;
    }
    return NULL;
}

static GtkWidget *trova_dato(GtkWidget *w, const char *chiave, gpointer val)
{
    for (GtkWidget *f = w; f != NULL; f = gtk_widget_get_next_sibling(f)) {
        if (g_object_get_data(G_OBJECT(f), chiave) == val)
            return f;
        GtkWidget *r = trova_dato(gtk_widget_get_first_child(f), chiave, val);
        if (r != NULL)
            return r;
    }
    return NULL;
}

static int conta_dato(GtkWidget *w, const char *chiave)
{
    int n = 0;
    for (GtkWidget *f = w; f != NULL; f = gtk_widget_get_next_sibling(f)) {
        if (g_object_get_data(G_OBJECT(f), chiave) != NULL)
            n++;
        n += conta_dato(gtk_widget_get_first_child(f), chiave);
    }
    return n;
}

static GtkWidget *trova_testo(GtkWidget *w, const char *testo)
{
    for (GtkWidget *f = w; f != NULL; f = gtk_widget_get_next_sibling(f)) {
        if (GTK_IS_LABEL(f) && strcmp(gtk_label_get_text(GTK_LABEL(f)), testo) == 0)
            return f;
        GtkWidget *r = trova_testo(gtk_widget_get_first_child(f), testo);
        if (r != NULL)
            return r;
    }
    return NULL;
}

static void prova_tema_menu_widget(void)
{
    char nome[64], testo[96];
    for (int i = 0; i < 25; i++) { /* tanti temi: il menu non deve uscire dallo schermo */
        snprintf(nome, sizeof nome, "molti-%02d", i);
        snprintf(testo, sizeof testo, "name = \"Molti %02d\"\n", i);
        tema_utente(nome, testo);
    }
    PhCambio *c = nuovo_cambio();
    GtkWindow *w = ph_cambio_finestra(c);
    gtk_window_present(w);
    ASPETTA(gtk_widget_get_realized(GTK_WIDGET(w)) && gtk_widget_get_mapped(GTK_WIDGET(w)), 4000);
    GtkWidget *mb = gtk_widget_get_mapped(GTK_WIDGET(w)) ? trova_menu_button(gtk_window_get_titlebar(w)) : NULL;
    if (mb == NULL) {
        fprintf(stderr, "prova_cambio: finestra non mostrata: prova del menu dei temi a video saltata\n");
    } else {
        gtk_menu_button_popup(GTK_MENU_BUTTON(mb));
        GtkWidget *pop = GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(mb)));
        GtkWidget *box = gtk_popover_get_child(GTK_POPOVER(pop));
        ASPETTA(gtk_widget_get_mapped(pop), 4000);
        /* I telefoni restano 3 + «altro»; i temi sono 28 (3 + 25), in una zona che scorre. */
        int sens = 0;
        CONTROLLA(conta_pulsanti(box, &sens) == 5); /* 3 telefoni, «altro», «Import theme…» */
        CONTROLLA(conta_dato(box, "ph-ossatura-tema") == 28);
        CONTROLLA(conta_dato(box, "ph-ossatura-importa") == 1); /* «Import theme…» sotto l'elenco */
        CONTROLLA(trova_testo(box, "Importa tema…") != NULL);
        GtkWidget *sc = trova_scorrevole(box);
        CONTROLLA(sc != NULL);
        if (sc != NULL) {
            CONTROLLA(gtk_scrolled_window_get_max_content_height(GTK_SCROLLED_WINDOW(sc)) == PH_FINESTRA_MENU_TEMI_ALTEZZA);
            ASPETTA(gtk_widget_get_height(sc) > 0, 4000);
            CONTROLLA(gtk_widget_get_height(sc) <= PH_FINESTRA_MENU_TEMI_ALTEZZA);
        }
        /* Il tema in uso (default) ha la spunta; clic su un altro. */
        GtkWidget *voce = trova_dato(box, "ph-ossatura-tema", GSIZE_TO_POINTER(2 + 1)); /* "Electric Blue Dark" */
        CONTROLLA(voce != NULL && GTK_IS_BUTTON(voce));
        if (voce != NULL) {
            gtk_widget_activate(voce);
            ASPETTA(ph_cambio_tema_in_attesa(c) || strcmp(ph_cambio_tema_corrente(c), "electric-blue-dark") == 0, 4000);
            ASPETTA(strcmp(ph_cambio_tema_corrente(c), "electric-blue-dark") == 0 && !ph_cambio_tema_in_attesa(c), 4000);
            CONTROLLA(strcmp(ph_cambio_tema_corrente(c), "electric-blue-dark") == 0);
            CONTROLLA(!gtk_widget_get_visible(pop)); /* il menu si chiude alla scelta */
        }
        /* Alla riapertura la spunta e' sul nuovo. */
        gtk_menu_button_popup(GTK_MENU_BUTTON(mb));
        box = gtk_popover_get_child(GTK_POPOVER(pop));
        GtkWidget *nuova = trova_dato(box, "ph-ossatura-tema", GSIZE_TO_POINTER(2 + 1));
        /* la riga del tema in uso ha il segno: etichetta e spunta */
        GtkWidget *riga = nuova != NULL ? gtk_button_get_child(GTK_BUTTON(nuova)) : NULL;
        CONTROLLA(riga != NULL && gtk_widget_get_last_child(riga) != gtk_widget_get_first_child(riga));
        gtk_menu_button_popdown(GTK_MENU_BUTTON(mb));
    }
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
    for (int i = 0; i < 25; i++) {
        snprintf(nome, sizeof nome, "molti-%02d", i);
        togli_tema_utente(nome);
    }
}

/* ---- Importazione di un tema (PIANO §11.9) ------------------------------------------------------ */
static char *scrivi_scratch(const char *nome, const void *dati, size_t n)
{
    char *p = g_build_filename(g_getenv("XDG_CACHE_HOME"), nome, NULL);
    CONTROLLA(g_file_set_contents(p, dati, (gssize)n, NULL));
    return p;
}

/* Gli avvisi a comparsa della shell: un registratore al posto del toast (nelle prove i pezzi della shell non
 * sono tutti installati). */
static GString *avvisi_visti;
static void avviso_registra(void *io, const char *titolo, const char *testo)
{
    (void)io;
    g_string_append_printf(avvisi_visti, "[%s|%s]", titolo, testo);
}
static void registra_avvisi_shell(PhShell *sh)
{
    PhShellGestoreAvvisi ga = {.io = NULL, .avviso = avviso_registra};
    ph_shell_registra_avvisi(sh, &ga);
}
static void registra_avvisi(PhCambio *c)
{
    if (avvisi_visti == NULL)
        avvisi_visti = g_string_new("");
    g_string_truncate(avvisi_visti, 0);
    registra_avvisi_shell(ph_cambio_shell(c));
}
static bool avviso_visto(const char *testo)
{
    return avvisi_visti != NULL && strstr(avvisi_visti->str, testo) != NULL;
}

static void importa_finita(PhCambio *c)
{
    ASPETTA(ph_cambio_importa_in_corso(c) == 0 && !ph_cambio_tema_in_attesa(c), 6000);
    CONTROLLA(ph_cambio_importa_in_corso(c) == 0);
}

static bool esiste_tema_utente(const char *id)
{
    char *d = dir_temi();
    char *f = g_strdup_printf("%s/%s.toml", d, id);
    bool e = g_file_test(f, G_FILE_TEST_IS_REGULAR);
    g_free(f);
    g_free(d);
    return e;
}

static void prova_importa_flusso(void)
{
    const char *testo = "# mio\nname = \"Importato Blu\"\n[wallpaper]\nfrom = \"#0a1b2c\"\nto = \"#3d4e5f\"\n";
    char *percorso = scrivi_scratch("Importato Blu.toml", testo, strlen(testo));
    PhCambio *c = nuovo_cambio();
    PhServizi *s = ph_cambio_servizi(c);
    int pb = PREF_SALVATE(), qb = PROFILI_SALVATI();
    ev_sfondo_n = 0;
    ph_shell_ascolta(ph_cambio_shell(c), PH_SHELL_EV_SFONDO, su_ev_sfondo, NULL);
    registra_avvisi(c);
    ph_cambio_importa(c, percorso);
    CONTROLLA(ph_cambio_importa_in_corso(c) == 1 && strcmp(ph_cambio_tema_corrente(c), "default") == 0); /* il clic non lavora */
    importa_finita(c);
    /* Scritto identico, applicato come una scelta dal menu: tema in uso, preferenza salvata dai servizi, sfondo. */
    char *d = dir_temi(), *f = g_strdup_printf("%s/importato-blu.toml", d), *letto = NULL;
    CONTROLLA(g_file_get_contents(f, &letto, NULL, NULL) && strcmp(letto, testo) == 0);
    g_free(letto);
    g_free(f);
    g_free(d);
    CONTROLLA(strcmp(ph_cambio_tema_corrente(c), "importato-blu") == 0 && strcmp(ph_srv_preferenze(s)->tema, "importato-blu") == 0);
    CONTROLLA(ph_srv_profilo(s)->sfondo.colore_da == 0x0a1b2c && ph_srv_profilo(s)->sfondo.colore_a == 0x3d4e5f && ev_sfondo_n == 1);
    ASPETTA(PREF_SALVATE() >= pb + 1 && PROFILI_SALVATI() >= qb + 1, 5000);
    CONTROLLA(PREF_SALVATE() == pb + 1 && PROFILI_SALVATI() == qb + 1);
    /* Compare nel menu, con la spunta. */
    PhMenuTemi *m = g_new0(PhMenuTemi, 1);
    ph_cambio_menu_temi_elenca(c, m);
    CONTROLLA(m->n == 4 && m->voci[voce_tema(m, "Importato Blu")].attivo);
    /* L'avviso di conferma e' a schermo. */
    CONTROLLA(avviso_visto("Tema importato"));

    /* Reimportare un file corretto con lo stesso nome SOSTITUISCE il tema. */
    const char *v2 = "name = \"Importato Blu v2\"\n[wallpaper]\nfrom = \"#111111\"\nto = \"#222222\"\n";
    char *p2 = scrivi_scratch("importato-blu.toml", v2, strlen(v2));
    ph_cambio_importa(c, p2);
    importa_finita(c);
    ph_cambio_menu_temi_elenca(c, m);
    CONTROLLA(m->n == 4 && voce_tema(m, "Importato Blu v2") != (size_t)-1 && voce_tema(m, "Importato Blu") == (size_t)-1);
    CONTROLLA(ph_srv_profilo(s)->sfondo.colore_da == 0x111111);

    /* Un file chiamato come un tema di fabbrica: suffisso, quello di fabbrica intatto. */
    char *p3 = scrivi_scratch("default.toml", testo, strlen(testo));
    ph_cambio_importa(c, p3);
    importa_finita(c);
    CONTROLLA(strcmp(ph_cambio_tema_corrente(c), "default-2") == 0 && esiste_tema_utente("default-2") && !esiste_tema_utente("default"));
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
    g_free(m);
    g_unlink(percorso); g_unlink(p2); g_unlink(p3);
    g_free(percorso); g_free(p2); g_free(p3);
    togli_tema_utente("importato-blu");
    togli_tema_utente("default-2");
}

static void prova_importa_rifiuti(void)
{
    PhCfgTelefono *base = ph_cfg_telefono_nuovo();
    PhCambio *c = nuovo_cambio();
    PhServizi *s = ph_cambio_servizi(c);
    int pb = PREF_SALVATE();
    C.tema_servizi_n = 0;
    registra_avvisi(c);
    /* Non e' un tema: avviso, nulla scritto, nulla applicato. */
    char *rotto = scrivi_scratch("rotto.toml", "name = \"R\"\n[dark\n", 17);
    ph_cambio_importa(c, rotto);
    importa_finita(c);
    CONTROLLA(!esiste_tema_utente("rotto") && strcmp(ph_cambio_tema_corrente(c), "default") == 0);
    CONTROLLA(avviso_visto("Questo file non e' un tema valido"));
    /* Nessun percorso locale (NULL) e percorso troppo lungo: avviso, nessun lavoro in corso, nulla scritto. */
    g_string_truncate(avvisi_visti, 0);
    ph_cambio_importa(c, NULL);
    CONTROLLA(avviso_visto("Questo file non e' un tema valido") && ph_cambio_importa_in_corso(c) == 0);
    g_string_truncate(avvisi_visti, 0);
    {
        char lungo[1500];
        memset(lungo, 'a', sizeof lungo - 1);
        lungo[sizeof lungo - 1] = '\0';
        ph_cambio_importa(c, lungo);
        CONTROLLA(avviso_visto("Questo file non e' un tema valido") && ph_cambio_importa_in_corso(c) == 0);
    }
    /* Un file che non esiste, una cartella, un FIFO (non deve bloccare), un file oltre 64 KiB. */
    char *manca = g_build_filename(g_getenv("XDG_CACHE_HOME"), "non-c-e.toml", NULL);
    ph_cambio_importa(c, manca);
    importa_finita(c);
    ph_cambio_importa(c, g_getenv("XDG_CACHE_HOME"));
    importa_finita(c);
    char *fifo = g_build_filename(g_getenv("XDG_CACHE_HOME"), "fifo.toml", NULL);
    CONTROLLA(mkfifo(fifo, 0600) == 0);
    ph_cambio_importa(c, fifo);
    importa_finita(c);
    gsize grande = 64 * 1024 + 1;
    char *g = g_malloc(grande);
    memset(g, '\n', grande);
    memcpy(g, "name = \"G\"\n", 11);
    char *pg = scrivi_scratch("grande.toml", g, grande);
    ph_cambio_importa(c, pg);
    importa_finita(c);
    CONTROLLA(!esiste_tema_utente("fifo") && !esiste_tema_utente("grande") && !esiste_tema_utente("non-c-e"));
    CONTROLLA(strcmp(ph_cambio_tema_corrente(c), "default") == 0 && PREF_SALVATE() == pb && C.tema_servizi_n == 0);
    CONTROLLA(sfondo_uguale(&ph_srv_profilo(s)->sfondo, &base->sfondo));

    /* Scrittura fallita: la cartella di configurazione e' un file. Avviso, nessun tema applicato, nessun file a meta'. */
    const char *buono = "name = \"B\"\n";
    char *pb_ = scrivi_scratch("buono.toml", buono, strlen(buono));
    char *cfg_vero = g_strdup(g_getenv("XDG_CONFIG_HOME"));
    char *cfg_file = scrivi_scratch("cfg-file", "x", 1);
    g_setenv("XDG_CONFIG_HOME", cfg_file, TRUE);
    ph_cambio_importa(c, pb_);
    importa_finita(c);
    g_setenv("XDG_CONFIG_HOME", cfg_vero, TRUE);
    CONTROLLA(avviso_visto("Non riesco a salvare il tema"));
    CONTROLLA(!esiste_tema_utente("buono") && strcmp(ph_cambio_tema_corrente(c), "default") == 0 && PREF_SALVATE() == pb);
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
    g_unlink(rotto); g_unlink(manca); g_unlink(fifo); g_unlink(pg); g_unlink(pb_); g_unlink(cfg_file);
    g_free(rotto); g_free(manca); g_free(fifo); g_free(g); g_free(pg); g_free(pb_); g_free(cfg_vero); g_free(cfg_file);
    g_free(base);
}

/* Chiusura subito dopo la richiesta, prima che il lavoro o la sua risposta siano passati dal ciclo: la risposta
 * (annullata) non tocca il PhCambio liberato (ASan) e non applica niente. */
static atomic_bool lavoro_fermo;
static atomic_bool lavoro_in_attesa;
static atomic_bool lavoro_finito;
/* Fase 0: il lavoro aspetta che il test lo liberi; fase 1: ha messo in coda la sua risposta. */
static void lavoro_trattieni(int fase)
{
    if (fase == 1) {
        atomic_store(&lavoro_finito, true);
        return;
    }
    atomic_store(&lavoro_in_attesa, true);
    gint64 fine = g_get_monotonic_time() + 8000 * 1000;
    while (atomic_load(&lavoro_fermo) && g_get_monotonic_time() < fine)
        g_usleep(500);
}

static void lavoro_trattieni_inizia(void)
{
    atomic_store(&lavoro_fermo, true);
    atomic_store(&lavoro_in_attesa, false);
    atomic_store(&lavoro_finito, false);
    ph_cambio_prova_lavoro = lavoro_trattieni;
}

/* Libera il lavoro e aspetta (con scadenza) che abbia messo in coda la risposta. */
static void lavoro_libera_e_aspetta(void)
{
    atomic_store(&lavoro_fermo, false);
    gint64 fine = g_get_monotonic_time() + 8000 * 1000;
    while (!atomic_load(&lavoro_finito) && g_get_monotonic_time() < fine)
        g_usleep(500);
    CONTROLLA(atomic_load(&lavoro_finito));
}

static void prova_importa_chiusura(void)
{
    const char *testo = "name = \"Tardi\"\n";
    char *percorso = scrivi_scratch("tardi.toml", testo, strlen(testo));
    PhCambio *c = nuovo_cambio();
    int pb = PREF_SALVATE();
    C.tema_servizi_n = 0;
    unsigned r0 = ph_cambio_prova_risposte;
    /* Il lavoro e' tenuto fermo finche' il PhCambio non e' stato chiuso E liberato: la risposta arriva dopo. */
    lavoro_trattieni_inizia();
    ph_cambio_importa(c, percorso);
    CONTROLLA(ph_cambio_importa_in_corso(c) == 1);
    ASPETTA(atomic_load(&lavoro_in_attesa), 4000);
    CONTROLLA(atomic_load(&lavoro_in_attesa)); /* il lavoro e' partito e sta aspettando */
    ph_cambio_chiudi(c);
    ph_cambio_libera(c);
    lavoro_libera_e_aspetta(); /* ora il lavoro finisce e la sua risposta arriva a un PhCambio che non c'e' piu' */
    ph_cambio_prova_lavoro = NULL;
    /* Si aspetta il segnale POSITIVO: la risposta e' passata (annullata), poi si controlla che non abbia fatto nulla. */
    ASPETTA(ph_cambio_prova_risposte == r0 + 1, 4000);
    CONTROLLA(ph_cambio_prova_risposte == r0 + 1);
    CONTROLLA(PREF_SALVATE() == pb && C.tema_servizi_n == 0 && C.creati == C.liberati);
    g_unlink(percorso);
    g_free(percorso);
    togli_tema_utente("tardi");
}

static void libera_il_lavoro(void) { lavoro_libera_e_aspetta(); }

/* Un riavvio interno mentre l'importazione e' in corso: la risposta arriva A META' del riavvio (la shell non c'e'),
 * il tema si applica sui servizi nuovi e l'avviso «Theme imported» non si perde: compare con la shell nuova. */
static void prova_importa_riavvio(void)
{
    const char *testo = "name = \"Dopo il riavvio\"\n[wallpaper]\nfrom = \"#010203\"\nto = \"#040506\"\n";
    char *percorso = scrivi_scratch("dopo.toml", testo, strlen(testo));
    PhCambio *c = nuovo_cambio();
    elenca_telefoni(c);
    unsigned r0 = ph_cambio_prova_risposte;
    if (avvisi_visti == NULL)
        avvisi_visti = g_string_new("");
    g_string_truncate(avvisi_visti, 0);
    C.registra_su_installa = true; /* la shell NUOVA nasce col registratore: l'avviso si vede li' */
    lavoro_trattieni_inizia();
    ph_cambio_importa(c, percorso);
    ASPETTA(atomic_load(&lavoro_in_attesa), 4000);
    CONTROLLA(atomic_load(&lavoro_in_attesa));
    C.su_libera = libera_il_lavoro; /* i servizi vecchi si liberano a riavvio in corso, shell gia' liberata */
    ph_cambio_scegli(c, 1);
    riavvii_fino_a(c, 1);
    C.su_libera = NULL;
    ph_cambio_prova_lavoro = NULL;
    importa_finita(c);
    CONTROLLA(ph_cambio_prova_risposte == r0 + 1);
    CONTROLLA(strcmp(ph_cambio_tema_corrente(c), "dopo") == 0 && strcmp(ph_srv_preferenze(ph_cambio_servizi(c))->tema, "dopo") == 0);
    C.registra_su_installa = false;
    /* L'avviso c'e', una volta sola, sulla shell nuova. */
    CONTROLLA(avviso_visto("Tema importato") && strstr(strstr(avvisi_visti->str, "Tema importato") + 1, "Tema importato") == NULL);
    ph_cambio_chiudi(c);
    CONTROLLA(C.creati == C.liberati);
    ph_cambio_libera(c);
    g_unlink(percorso);
    g_free(percorso);
    togli_tema_utente("dopo");
}

#define AVVIA(f) do { fprintf(stderr, "prova_cambio: %s\n", #f); f(); } while (0)

int main(void)
{
    if (!gtk_init_check()) {
        fprintf(stderr, "nessuno schermo: prova saltata\n");
        return 77;
    }
    char *tmp = g_dir_make_tmp("yasde-prova-XXXXXX", NULL);
    CONTROLLA(tmp != NULL);
    g_setenv("XDG_CONFIG_HOME", tmp, TRUE);
    g_setenv("XDG_CACHE_HOME", tmp, TRUE);
    ph_lingua_imposta(PH_LINGUA_IT);
    C.log = g_string_new("");
    inizia_cattura(); /* il finto scrive i suoi salvataggi su stderr: li contiamo (se qualcosa fallisce si ristampano) */

    AVVIA(prova_ciclo);
    AVVIA(prova_senza_precedente);
    AVVIA(prova_chiusura_in_attesa);
    AVVIA(prova_chiusura_durante);
    AVVIA(prova_fallimenti);
    AVVIA(prova_menu_widget);
    AVVIA(prova_temi_menu);
    AVVIA(prova_tema_scelta);
    AVVIA(prova_tema_ultima_scelta);
    AVVIA(prova_tema_salvataggio_unico);
    AVVIA(prova_tema_chiusura_prima_dell_idle);
    AVVIA(prova_tema_profilo_in_attesa);
    AVVIA(prova_tema_senza_telefono);
    AVVIA(prova_tema_sparito_e_avvio);
    AVVIA(prova_tema_durante_riavvio);
    AVVIA(prova_tema_menu_widget);
    AVVIA(prova_importa_flusso);
    AVVIA(prova_importa_rifiuti);
    AVVIA(prova_importa_chiusura);
    AVVIA(prova_importa_riavvio);
    AVVIA(prova_annulla_cablata);
    AVVIA(prova_riattacca_schermo_intero);
    AVVIA(prova_striscia_con_menu);
    AVVIA(prova_menu_chiuso_nel_riavvio);
    AVVIA(prova_guasto_con_chiusura);
    AVVIA(prova_perdite);

    fine_cattura();
    g_string_free(C.log, TRUE);
    char *cmd = g_strdup_printf("rm -rf '%s'", tmp);
    CONTROLLA(system(cmd) == 0);
    g_free(cmd);
    g_free(tmp);
    if (errori == 0)
        printf("prova_cambio: tutto bene\n");
    return errori == 0 ? 0 : 1;
}
