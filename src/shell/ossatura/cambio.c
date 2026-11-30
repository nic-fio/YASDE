/* Cambio di telefono (cambio.h): possesso di servizi, shell e finestra, e riavvio. */
#include <stdio.h>
#include <string.h>

#include "cambio.h"
#include "config/lingua.h"
#include "ossatura.h"

struct PhCambio {
    GtkApplication *app;
    PhCambioOps ops;
    PhCfgPreferenze pref;      /* le correnti: si aggiornano a ogni riavvio */
    PhServizi *servizi;
    PhShell *sh;
    GtkWindow *win;            /* azzerato da solo alla distruzione (puntatore debole) */
    PhCfgTelefoni *elenco;     /* quello letto all'ultima apertura del menu */
    bool chiuso;               /* chiusura vera iniziata (una volta sola) */
    bool chiusura_differita;   /* chiusura chiesta durante un riavvio */
    bool in_riavvio;
    bool guasto;               /* nessun servizio si crea piu': l'app sta per chiudersi */
    guint idle;                /* riavvio in attesa (0 = nessuno) */
    /* Richiesta in attesa (valida con idle != 0). Il seriale e' un dato personale. */
    char voluto[PH_CFG_LUN_SERIALE];
    bool voluto_nessuno;       /* nessun telefono preciso: avvio normale */
    bool voluto_nuovo;         /* «collega un altro telefono» */
    bool modo_altro;           /* i servizi attuali sono stati creati con telefono_nuovo */
    char precedente[PH_CFG_LUN_SERIALE]; /* telefono attivo prima di «altro» ("" = nessuno) */
    unsigned riavvii;
    /* Temi. */
    PhTemaVoce temi[PH_TEMA_MAX]; /* l'elenco mostrato all'ultima apertura del menu */
    size_t n_temi;
    char tema_voluto[PH_CFG_LUN_TEMA]; /* scelta in attesa (valida con tema_chiesto) */
    bool tema_chiesto;
    guint tema_idle;
    /* Importazione di un tema: i lavori tengono un riferimento a `annulla`, che chiudi/libera annullano; una
     * risposta annullata non tocca piu' il PhCambio. */
    GCancellable *annulla;
    unsigned import_in_corso;
    int avviso_attesa; /* avviso dell'importazione arrivato quando la shell non c'era (riavvio): AvvisoImporta */
};

typedef enum { AVVISO_NESSUNO = 0, AVVISO_IMPORTATO, AVVISO_NON_VALIDO, AVVISO_NON_SALVATO } AvvisoImporta;
static void avviso_mostra(PhCambio *c, AvvisoImporta a);

static void svuota_coda(void)
{
    while (g_main_context_pending(NULL))
        g_main_context_iteration(NULL, FALSE);
}

/* ---- Il telefono attivo ----------------------------------------------------------- */
static void attivo_leggi(PhCambio *c, char *out, size_t cap)
{
    out[0] = '\0';
    if (c->servizi != NULL && c->ops.telefono_attivo != NULL)
        (void)c->ops.telefono_attivo(c->ops.utente, c->servizi, out, cap);
}

static bool modo_altro_effettivo(PhCambio *c, const char *attivo)
{
    /* Finito il modo appena il nuovo telefono e' collegato (allora e' lui l'attivo). */
    return c->modo_altro && attivo[0] == '\0';
}

bool ph_cambio_modo_altro(PhCambio *c)
{
    char a[PH_CFG_LUN_SERIALE];
    attivo_leggi(c, a, sizeof a);
    return modo_altro_effettivo(c, a);
}

/* ---- Creazione dei servizi ---------------------------------------------------------- */
static PhServizi *servizi_crea(PhCambio *c, const char *seriale, bool nuovo, PhErrore *e)
{
    return c->ops.servizi_crea(c->ops.utente, &c->pref, seriale, nuovo, e);
}

/* ---- Temi ------------------------------------------------------------------------------- */
/* Carica e applica il tema con quell'id; torna quello davvero in uso (id sparito = predefinito)
 * e riempie *t. Nessun errore a schermo: l'app non si ferma mai per un tema. */
static void tema_applica(PhCambio *c, const char *id, PhTema *t)
{
    char buono[PH_CFG_LUN_TEMA]; /* id puo' essere c->pref.tema stesso: prima una copia */
    int r = ph_tema_carica(id, t);
    g_strlcpy(buono, r == 0 && id != NULL && id[0] != '\0' ? id : PH_TEMA_ID_PREDEFINITO, sizeof buono);
    ph_shell_tema_applica(t);
    g_strlcpy(c->pref.tema, buono, sizeof c->pref.tema);
}

/* Il tema delle preferenze, prima che la finestra si veda. Non tocca lo sfondo dei telefoni. */
static void tema_iniziale(PhCambio *c)
{
    PhTema t;
    /* Un id sparito diventa "default" in c->pref.tema: i servizi nuovi nascono da c->pref. */
    tema_applica(c, c->pref.tema, &t);
}

const char *ph_cambio_tema_corrente(PhCambio *c) { return c->pref.tema; }
bool ph_cambio_tema_in_attesa(PhCambio *c) { return c->tema_chiesto; }

/* ---- Vita ------------------------------------------------------------------------------ */
PhCambio *ph_cambio_nuovo(GtkApplication *app, const PhCfgPreferenze *pref, const PhCambioOps *ops)
{
    PhCambio *c = g_new0(PhCambio, 1);
    c->app = app;
    c->ops = *ops;
    c->pref = *pref;
    c->annulla = g_cancellable_new();
    return c;
}

GtkWindow *ph_cambio_finestra(PhCambio *c) { return c->win; }
PhServizi *ph_cambio_servizi(PhCambio *c) { return c->servizi; }
PhShell *ph_cambio_shell(PhCambio *c) { return c->sh; }
bool ph_cambio_occupato(PhCambio *c) { return c->in_riavvio || c->idle != 0; }
unsigned ph_cambio_riavvii(PhCambio *c) { return c->riavvii; }

static void su_annulla(void *utente);
static void menu_elenca_cb(void *utente, PhMenuTelefoni *m);
static void menu_scegli_cb(void *utente, size_t indice);
static void menu_altro_cb(void *utente);
static void menu_temi_elenca_cb(void *utente, PhMenuTemi *m);
static void menu_tema_cb(void *utente, size_t indice);
static void menu_importa_cb(void *utente, const char *percorso);
static void tema_pianifica(PhCambio *c);

static gboolean su_chiusura_finestra(GtkWindow *w, gpointer dati)
{
    (void)w;
    ph_cambio_chiudi(dati);
    return TRUE; /* o l'ha gia' distrutta ph_cambio_chiudi, o la chiusura e' differita */
}

bool ph_cambio_avvia(PhCambio *c, PhErrore *e)
{
    tema_iniziale(c); /* PRIMA della finestra: non si vede mai l'aspetto sbagliato */
    c->servizi = servizi_crea(c, NULL, false, e);
    if (c->servizi == NULL)
        return false;
    c->sh = ph_shell_nuova(c->servizi);
    c->win = ph_finestra_nuova(c->app, c->sh);
    /* Se la finestra viene distrutta prima della chiusura ordinata (uscita
     * dell'applicazione) il puntatore si azzera da solo. */
    g_object_add_weak_pointer(G_OBJECT(c->win), (gpointer *)&c->win);
    g_signal_connect(c->win, "close-request", G_CALLBACK(su_chiusura_finestra), c);
    PhFinestraMenu m = {.elenca = menu_elenca_cb, .scegli = menu_scegli_cb, .altro = menu_altro_cb,
                        .elenca_temi = menu_temi_elenca_cb, .tema = menu_tema_cb,
                        .importa = menu_importa_cb, .utente = c};
    ph_finestra_imposta_menu(c->win, &m);
    c->ops.installa(c->ops.utente, c->sh);
    return true;
}

static void libera_servizi_cb(void *utente)
{
    PhCambio *c = utente;
    if (c->servizi != NULL) {
        PhServizi *s = c->servizi;
        c->servizi = NULL;
        c->ops.servizi_libera(c->ops.utente, s);
    }
}

void ph_cambio_chiudi(PhCambio *c)
{
    if (c->chiuso)
        return;
    if (c->in_riavvio) {
        /* La chiusura vera parte appena il riavvio e' finito: ora i servizi sono a meta'. */
        c->chiusura_differita = true;
        return;
    }
    c->chiuso = true;
    if (c->idle != 0) {
        g_source_remove(c->idle);
        c->idle = 0;
    }
    if (c->tema_idle != 0) {
        g_source_remove(c->tema_idle);
        c->tema_idle = 0;
    }
    c->tema_chiesto = false;
    g_cancellable_cancel(c->annulla); /* nessuna risposta di importazione arrivera' a toccarci */
    GtkWindow *win = c->win; /* il puntatore debole lo azzera alla distruzione */
    PhShell *sh = c->sh;
    c->sh = NULL;
    ph_ossatura_chiudi(win, sh, libera_servizi_cb, c);
}

void ph_cambio_libera(PhCambio *c)
{
    if (c == NULL)
        return;
    if (c->idle != 0)
        g_source_remove(c->idle);
    if (c->tema_idle != 0)
        g_source_remove(c->tema_idle);
    g_cancellable_cancel(c->annulla);
    g_object_unref(c->annulla);
    if (c->win != NULL)
        g_object_remove_weak_pointer(G_OBJECT(c->win), (gpointer *)&c->win);
    g_free(c->elenco);
    g_free(c);
}

/* ---- Riavvio ------------------------------------------------------------------------------ */
/* Chiusura vera rimandata durante il riavvio: parte ora (anche dopo un guasto). */
static void chiusura_differita_esegui(PhCambio *c)
{
    if (c->chiusura_differita) {
        c->chiusura_differita = false;
        ph_cambio_chiudi(c);
    }
}

static void riavvia(PhCambio *c)
{
    char attuale[PH_CFG_LUN_SERIALE];
    attivo_leggi(c, attuale, sizeof attuale);
    bool eravamo_altro = modo_altro_effettivo(c, attuale);
    /* Il telefono di prima, per «Cancel»: quello attivo ora (nessuno se non ce n'e'). */
    if (c->voluto_nuovo && !eravamo_altro)
        g_strlcpy(c->precedente, attuale, sizeof c->precedente);
    char voluto[PH_CFG_LUN_SERIALE];
    g_strlcpy(voluto, c->voluto, sizeof voluto);
    bool nessuno = c->voluto_nessuno, nuovo = c->voluto_nuovo;
    memset(c->voluto, 0, sizeof c->voluto);

    c->in_riavvio = true;
    /* c->win si rilegge dopo ogni svuotamento della coda: la finestra puo' sparire da sola
     * (puntatore debole). */
    if (c->win != NULL) {
        /* Prima di fermarsi il menu si chiude. */
        ph_finestra_chiudi_menu(c->win);
        svuota_coda();
    }
    if (c->win != NULL)
        ph_finestra_distacca(c->win);
    PhShell *sh = c->sh;
    c->sh = NULL;
    if (sh != NULL) {
        ph_shell_libera(sh);
        svuota_coda();
    }
    /* Le preferenze CORRENTI, dopo la liberazione della shell (i servizi sono ancora vivi:
     * una modifica fatta da un pezzo mentre si chiude non si perde). Senza, il riavvio
     * rimetterebbe quelle dell'avvio. */
    if (c->servizi != NULL)
        c->pref = *ph_srv_preferenze(c->servizi);
    tema_iniziale(c); /* il tema (anche se il file e' cambiato) torna a posto prima della shell nuova */
    /* Torna solo a chiusura finita, e a quel punto il telefono vecchio e' ripristinato anche se
     * ph_col_chiudi ha tornato 1 (sv_chiudi, servizi_veri.c): l'unico a tenere un prestito e'
     * il gestore delle sessioni, che sv_chiudi aspetta (join) DOPO ph_col_chiudi; lo smontaggio
     * restituisce il prestito prima che il gestore finisca, e l'ultima restituzione di una
     * sessione orfana la distrugge in modo sincrono. Su stderr resta la riga di sv_chiudi
     * (senza dati personali). */
    libera_servizi_cb(c);
    svuota_coda();

    PhErrore e = {{0}};
    const char *ser = (nessuno || nuovo || voluto[0] == '\0') ? NULL : voluto;
    PhServizi *s = servizi_crea(c, ser, nuovo, &e);
    if (s == NULL && (ser != NULL || nuovo)) {
        /* Mai una finestra vuota: ripiego in modo normale, come all'avvio. */
        fprintf(stderr, "YASDE 2.5.1: cambio di telefono non riuscito, riparto in modo normale\n");
        nuovo = false;
        s = servizi_crea(c, NULL, false, &e);
    }
    if (s == NULL || c->win == NULL) {
        if (s != NULL)
            c->ops.servizi_libera(c->ops.utente, s);
        fprintf(stderr, "YASDE 2.5.1: i servizi non si sono riavviati\n");
        c->guasto = true;
        c->in_riavvio = false;
        c->modo_altro = false;
        if (c->ops.esci != NULL)
            c->ops.esci(c->ops.utente);
        chiusura_differita_esegui(c);
        return;
    }
    /* Lo stato iniziale dei servizi nuovi (per esempio «altro telefono») arriva prima della shell. */
    svuota_coda();
    if (c->win == NULL) { /* sparita durante lo svuotamento */
        c->ops.servizi_libera(c->ops.utente, s);
        fprintf(stderr, "YASDE 2.5.1: i servizi non si sono riavviati\n");
        c->guasto = true;
        c->in_riavvio = false;
        if (c->ops.esci != NULL)
            c->ops.esci(c->ops.utente);
        chiusura_differita_esegui(c);
        return;
    }
    c->servizi = s;
    c->modo_altro = nuovo;
    c->sh = ph_shell_nuova(s);
    ph_finestra_riattacca(c->win, c->sh);
    c->ops.installa(c->ops.utente, c->sh);
    if (nuovo)
        ph_velo_imposta_annulla(c->sh, su_annulla, c);
    avviso_mostra(c, (AvvisoImporta)c->avviso_attesa); /* un avviso dell'importazione arrivato durante il riavvio */
    c->riavvii++;
    c->in_riavvio = false;
    tema_pianifica(c); /* una scelta arrivata durante il riavvio */
    chiusura_differita_esegui(c);
}

static gboolean riavvio_idle(gpointer dati)
{
    PhCambio *c = dati;
    c->idle = 0;
    if (!c->chiuso && !c->guasto)
        riavvia(c);
    return G_SOURCE_REMOVE;
}

/* Mette in coda un riavvio (da un gestore di clic: il lavoro vero e' nell'idle). */
static void richiedi(PhCambio *c, const char *seriale, bool nuovo)
{
    if (c->chiuso || c->guasto || c->chiusura_differita || ph_cambio_occupato(c))
        return; /* una seconda richiesta durante un riavvio in attesa o in corso si ignora */
    memset(c->voluto, 0, sizeof c->voluto);
    if (seriale != NULL)
        g_strlcpy(c->voluto, seriale, sizeof c->voluto);
    c->voluto_nessuno = seriale == NULL || seriale[0] == '\0';
    c->voluto_nuovo = nuovo;
    c->idle = g_idle_add(riavvio_idle, c);
}

/* ---- Le tre richieste --------------------------------------------------------------------- */
void ph_cambio_menu_elenca(PhCambio *c, PhMenuTelefoni *m)
{
    if (c->elenco == NULL)
        c->elenco = g_new0(PhCfgTelefoni, 1);
    ph_cfg_telefoni_predefiniti(c->elenco);
    PhErrore e = {{0}};
    int r = c->ops.elenco != NULL ? c->ops.elenco(c->ops.utente, c->elenco) : ph_cfg_telefoni_carica(c->elenco, &e);
    if (r < 0)
        ph_cfg_telefoni_predefiniti(c->elenco); /* illeggibile: nessun telefono da mostrare */
    char attivo[PH_CFG_LUN_SERIALE];
    attivo_leggi(c, attivo, sizeof attivo);
    ph_ossatura_menu_telefoni(c->elenco, attivo, modo_altro_effettivo(c, attivo), ph_t("Telefono"), m);
}

void ph_cambio_scegli(PhCambio *c, size_t indice)
{
    /* L'elenco e' quello mostrato nel menu (non riletto): il clic vale per la voce vista. */
    if (c->elenco == NULL || indice >= c->elenco->n)
        return;
    char attivo[PH_CFG_LUN_SERIALE];
    attivo_leggi(c, attivo, sizeof attivo);
    const char *ser = c->elenco->voci[indice].seriale;
    if (!modo_altro_effettivo(c, attivo) && attivo[0] != '\0' && strcmp(attivo, ser) == 0)
        return; /* il telefono gia' attivo: nulla */
    richiedi(c, ser, false);
}

void ph_cambio_altro(PhCambio *c)
{
    char attivo[PH_CFG_LUN_SERIALE];
    attivo_leggi(c, attivo, sizeof attivo);
    /* Inattiva se e' gia' quel modo o se non c'e' nessun telefono abbinato. */
    if (modo_altro_effettivo(c, attivo))
        return;
    if (c->elenco == NULL || c->elenco->n == 0)
        return;
    richiedi(c, NULL, true);
}

void ph_cambio_annulla(PhCambio *c)
{
    if (!c->modo_altro)
        return;
    /* Torna al telefono di prima; nessuno: avvio normale. */
    richiedi(c, c->precedente[0] != '\0' ? c->precedente : NULL, false);
}

static void su_annulla(void *utente) { ph_cambio_annulla(utente); }
static void menu_elenca_cb(void *utente, PhMenuTelefoni *m) { ph_cambio_menu_elenca(utente, m); }
static void menu_scegli_cb(void *utente, size_t indice) { ph_cambio_scegli(utente, indice); }
static void menu_altro_cb(void *utente) { ph_cambio_altro(utente); }

/* ---- Scelta del tema ---------------------------------------------------------------------- */
void ph_cambio_menu_temi_elenca(PhCambio *c, PhMenuTemi *m)
{
    c->n_temi = ph_tema_elenca(c->temi, PH_TEMA_MAX);
    ph_ossatura_menu_temi(c->temi, c->n_temi, c->pref.tema, ph_t("Tema"), m);
}

/* Il lavoro vero, da un giro idle. */
static void tema_esegui(PhCambio *c)
{
    char id[PH_CFG_LUN_TEMA];
    g_strlcpy(id, c->tema_voluto, sizeof id);
    c->tema_chiesto = false;
    if (c->chiuso || c->guasto)
        return;
    PhTema t;
    tema_applica(c, id, &t); /* a) subito; c->pref.tema = l'id davvero in uso */
    /* b) le preferenze correnti dei servizi, poi il salvataggio dalla loro coda (un solo scrittore:
     * nessuna gara con un'altra scrittura di preferenze, nessun fsync sul thread GTK). */
    if (c->servizi != NULL) {
        PhCfgPreferenze *pr = ph_srv_preferenze(c->servizi);
        g_strlcpy(pr->tema, c->pref.tema, sizeof pr->tema);
    }
    if (c->servizi != NULL)
        ph_srv_preferenze_salva(c->servizi); /* l'unico scrittore: la coda dei servizi */
    if (c->servizi == NULL)
        return;
    if (c->ops.tema_servizi != NULL)
        c->ops.tema_servizi(c->ops.utente, c->servizi, &t.sfondo);
    /* c) lo sfondo del telefono in uso: stesso percorso di «Change wallpaper…» (profilo dei servizi,
     * salvataggio differito); il desktop lo riapplica all'avviso. La foto vecchia non si tocca: la
     * pulizia degli sfondi toglie da sola quelle che nessun profilo usa piu'. */
    char attivo[PH_CFG_LUN_SERIALE];
    attivo_leggi(c, attivo, sizeof attivo);
    if (attivo[0] == '\0') {
        /* Nessun telefono in uso: uno sfondo rimasto in attesa da una scelta precedente non vale
         * piu' (seriale vuoto = l'attesa si toglie): vale l'ultimo tema scelto. */
        if (c->ops.sfondo_telefono != NULL)
            (void)c->ops.sfondo_telefono(c->ops.utente, c->servizi, "", &t.sfondo);
        return;
    }
    /* Il profilo del telefono in uso e' gia' caricato? Altrimenti i servizi tengono lo sfondo da parte
     * per quel telefono e lo assegnano al profilo quando arriva. */
    if (c->ops.sfondo_telefono != NULL &&
        !c->ops.sfondo_telefono(c->ops.utente, c->servizi, attivo, &t.sfondo))
        return;
    PhCfgTelefono *p = ph_srv_profilo(c->servizi);
    if (p == NULL)
        return;
    p->sfondo = t.sfondo;
    ph_srv_profilo_salva(c->servizi);
    if (c->sh != NULL)
        ph_shell_emetti(c->sh, PH_SHELL_EV_SFONDO);
}

static gboolean tema_idle_cb(gpointer dati)
{
    PhCambio *c = dati;
    c->tema_idle = 0;
    /* Durante un riavvio i servizi e la shell sono a meta': la scelta resta chiesta e riparte alla
     * fine (non si rimette in coda qui: svuota_coda girerebbe all'infinito). */
    if (!c->in_riavvio)
        tema_esegui(c);
    return G_SOURCE_REMOVE;
}

static void tema_pianifica(PhCambio *c)
{
    if (c->tema_chiesto && c->tema_idle == 0 && !c->chiuso && !c->guasto)
        c->tema_idle = g_idle_add(tema_idle_cb, c);
}

/* Una scelta di tema per id (dal menu o da un'importazione): l'ultima vince. */
static void tema_richiedi(PhCambio *c, const char *id)
{
    if (c->chiuso || c->guasto)
        return;
    g_strlcpy(c->tema_voluto, id, sizeof c->tema_voluto);
    c->tema_chiesto = true;
    tema_pianifica(c);
}

void ph_cambio_tema(PhCambio *c, size_t indice)
{
    /* Come per i telefoni: il clic vale per la voce vista nel menu. */
    if (indice >= c->n_temi)
        return;
    tema_richiedi(c, c->temi[indice].id);
}

/* ---- Importazione di un tema (PIANO §11.9) ---- */
typedef struct {
    PhCambio *c;           /* valido solo se `annulla` non e' annullato */
    GCancellable *annulla; /* riferimento nostro */
    char percorso[PH_CFG_LUN_PERCORSO];
    int esito;             /* 0 riuscito, -1 non e' un tema, -2 scrittura fallita */
    char id[PH_TEMA_LUN_ID];
} Importa;

/* Solo per le prove (vedi cambio.h). */
void (*ph_cambio_prova_lavoro)(int fase) = NULL;
unsigned ph_cambio_prova_risposte = 0;

/* Gli avvisi dell'importazione. Se la shell non c'e' (riavvio interno in corso) si tiene da parte l'ultimo e si
 * mostra appena la shell nuova c'e'. */

static void avviso_mostra(PhCambio *c, AvvisoImporta a)
{
    if (a == AVVISO_NESSUNO)
        return;
    if (c->sh == NULL) {
        c->avviso_attesa = a;
        return;
    }
    c->avviso_attesa = AVVISO_NESSUNO;
    const char *testo = a == AVVISO_IMPORTATO ? ph_t("Tema importato")
                        : a == AVVISO_NON_SALVATO ? ph_t("Non riesco a salvare il tema")
                                                  : ph_t("Questo file non e' un tema valido");
    ph_shell_avviso(c->sh, ph_t("Tema"), testo);
}

static void importa_lavoro(GTask *t, gpointer sorgente, gpointer dati, GCancellable *annulla)
{
    (void)sorgente;
    Importa *j = dati;
    if (ph_cambio_prova_lavoro != NULL)
        ph_cambio_prova_lavoro(0);
    if (g_cancellable_is_cancelled(annulla)) { /* chiuso prima di cominciare: niente da fare ne' da scrivere */
        j->esito = -1;
    } else {
        PhErrore e = {{0}};
        j->esito = ph_ossatura_tema_importa_file(j->percorso, j->id, &e);
    }
    g_task_return_boolean(t, TRUE);
    if (ph_cambio_prova_lavoro != NULL)
        ph_cambio_prova_lavoro(1); /* la risposta e' gia' in coda per il thread GTK */
}

static void importa_fatto(GObject *sorgente, GAsyncResult *r, gpointer dati)
{
    (void)sorgente;
    (void)r;
    Importa *j = dati;
    /* Prima di tutto: dopo ph_cambio_chiudi / ph_cambio_libera il PhCambio puo' non esserci piu'. */
    if (!g_cancellable_is_cancelled(j->annulla)) {
        PhCambio *c = j->c;
        if (c->import_in_corso > 0)
            c->import_in_corso--;
        if (j->esito == 0)
            tema_richiedi(c, j->id); /* come una scelta dal menu: aspetto, preferenza, sfondo */
        avviso_mostra(c, j->esito == 0 ? AVVISO_IMPORTATO : j->esito == -2 ? AVVISO_NON_SALVATO : AVVISO_NON_VALIDO);
    }
    ph_cambio_prova_risposte++; /* anche se annullata: la prova aspetta questo segnale */
    g_object_unref(j->annulla);
    g_free(j);
}

void ph_cambio_importa(PhCambio *c, const char *percorso)
{
    /* Chiusura o app guasta: l'app sta per chiudersi, nessun avviso. */
    if (c->chiuso || c->guasto)
        return;
    /* Nessun percorso locale (file di un'altra origine) o troppo lungo: non si importa, e si dice. */
    if (percorso == NULL || strlen(percorso) >= PH_CFG_LUN_PERCORSO) {
        avviso_mostra(c, AVVISO_NON_VALIDO);
        return;
    }
    Importa *j = g_new0(Importa, 1);
    j->c = c;
    j->annulla = g_object_ref(c->annulla);
    g_strlcpy(j->percorso, percorso, sizeof j->percorso);
    c->import_in_corso++;
    /* La lettura (disco, magari rete) e la scrittura stanno in un thread di lavoro, mai nel clic. */
    GTask *t = g_task_new(NULL, c->annulla, importa_fatto, j);
    g_task_set_return_on_cancel(t, FALSE);
    g_task_set_task_data(t, j, NULL); /* la libera importa_fatto */
    g_task_run_in_thread(t, importa_lavoro);
    g_object_unref(t);
}

unsigned ph_cambio_importa_in_corso(PhCambio *c) { return c->import_in_corso; }

static void menu_temi_elenca_cb(void *utente, PhMenuTemi *m) { ph_cambio_menu_temi_elenca(utente, m); }
static void menu_tema_cb(void *utente, size_t indice) { ph_cambio_tema(utente, indice); }
static void menu_importa_cb(void *utente, const char *percorso) { ph_cambio_importa(utente, percorso); }
