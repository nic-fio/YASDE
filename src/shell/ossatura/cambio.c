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
};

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

/* ---- Vita ------------------------------------------------------------------------------ */
PhCambio *ph_cambio_nuovo(GtkApplication *app, const PhCfgPreferenze *pref, const PhCambioOps *ops)
{
    PhCambio *c = g_new0(PhCambio, 1);
    c->app = app;
    c->ops = *ops;
    c->pref = *pref;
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

static gboolean su_chiusura_finestra(GtkWindow *w, gpointer dati)
{
    (void)w;
    ph_cambio_chiudi(dati);
    return TRUE; /* o l'ha gia' distrutta ph_cambio_chiudi, o la chiusura e' differita */
}

bool ph_cambio_avvia(PhCambio *c, PhErrore *e)
{
    c->servizi = servizi_crea(c, NULL, false, e);
    if (c->servizi == NULL)
        return false;
    c->sh = ph_shell_nuova(c->servizi);
    c->win = ph_finestra_nuova(c->app, c->sh);
    /* Se la finestra viene distrutta prima della chiusura ordinata (uscita
     * dell'applicazione) il puntatore si azzera da solo. */
    g_object_add_weak_pointer(G_OBJECT(c->win), (gpointer *)&c->win);
    g_signal_connect(c->win, "close-request", G_CALLBACK(su_chiusura_finestra), c);
    PhFinestraMenu m = {menu_elenca_cb, menu_scegli_cb, menu_altro_cb, c};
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
        fprintf(stderr, "YASDE 2.4: cambio di telefono non riuscito, riparto in modo normale\n");
        nuovo = false;
        s = servizi_crea(c, NULL, false, &e);
    }
    if (s == NULL || c->win == NULL) {
        if (s != NULL)
            c->ops.servizi_libera(c->ops.utente, s);
        fprintf(stderr, "YASDE 2.4: i servizi non si sono riavviati\n");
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
        fprintf(stderr, "YASDE 2.4: i servizi non si sono riavviati\n");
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
    c->riavvii++;
    c->in_riavvio = false;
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
