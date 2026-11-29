/* Prova del cambio di telefono (cambio.c, YASDE 2.4) con schermo (broadway; torna 77 se manca)
 * sopra il telefono finto: servizi finti creati e liberati al posto di quelli veri, la
 * finestra e la shell sono vere. Controlla: l'ordine (il vecchio e' liberato PRIMA che il nuovo
 * nasca), le preferenze correnti che passano al riavvio, il ciclo A -> B -> «altro telefono» ->
 * Cancel -> A ripetuto (sotto AddressSanitizer), la seconda richiesta ignorata (anche la
 * seconda Cancel), la chiusura dell'app con un riavvio in attesa e DURANTE un riavvio, il
 * ripiego in modo normale e la chiusura ordinata se i servizi non si ricreano, il menu vero
 * (voci, segno dell'attivo, «Connect another phone»). Nessun dormi(N): si aspetta con una
 * scadenza. Il numero di serie qui e' finto (R5CT...). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    int creati, liberati;
    GtkWidget *pop;               /* popover da tenere d'occhio: era visibile quando i servizi si liberano? */
    bool pop_visibile_in_libera;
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

static void op_installa(void *u, PhShell *sh)
{
    (void)u;
    ph_ossatura_installa_pezzi(sh);
    ph_appunti_installa(sh);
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

static PhCambio *nuovo_cambio(void)
{
    memset(&C.vivi, 0, sizeof C.vivi);
    g_string_truncate(C.log, 0);
    C.fallisci = NULL;
    C.fallisci_tutto = C.chiudi_in_libera = C.chiusura_inviata = C.uscito = false;
    C.creati = C.liberati = 0;
    C.pop = NULL;
    C.pop_visibile_in_libera = false;
    PhCfgPreferenze pref;
    ph_cfg_preferenze_predefinite(&pref);
    PhCambioOps ops = {op_crea, op_libera, op_attivo, op_installa, op_elenco, op_esci, NULL};
    PhCambio *c = ph_cambio_nuovo(NULL, &pref, &ops);
    C.cambio = c;
    PhErrore e = {{0}};
    CONTROLLA(ph_cambio_avvia(c, &e));
    return c;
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
    CONTROLLA(conta_pulsanti(box, &sens) == 4 && sens == 4);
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
    CONTROLLA(conta_pulsanti(box, &sens) == 4 && sens == 3); /* «altro» e' inattiva */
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

    prova_ciclo();
    prova_senza_precedente();
    prova_chiusura_in_attesa();
    prova_chiusura_durante();
    prova_fallimenti();
    prova_menu_widget();
    prova_annulla_cablata();
    prova_riattacca_schermo_intero();
    prova_striscia_con_menu();
    prova_menu_chiuso_nel_riavvio();
    prova_guasto_con_chiusura();
    prova_perdite();

    g_string_free(C.log, TRUE);
    char *cmd = g_strdup_printf("rm -rf '%s'", tmp);
    CONTROLLA(system(cmd) == 0);
    g_free(cmd);
    g_free(tmp);
    if (errori == 0)
        printf("prova_cambio: tutto bene\n");
    return errori == 0 ? 0 : 1;
}
