/* Pezzo shell-ossatura (F-01, 4.8, 4.14): applicazione GTK a istanza unica,
 * finestra principale, servizi veri, chiusura ordinata. */
#include <glib-unix.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

#include "cambio.h"
#include "config/lingua.h"
#include "logica.h"
#include "ossatura.h"
#include "pezzi_presenti.h"
#include "shell/pezzi.h"
#include "shell/servizi_backend.h"

/* Generata da glib-compile-resources (--manual-register): il CSS del pezzo. */
void ph_risorse_ossatura_register_resource(void);

void ph_ossatura_installa_pezzi(PhShell *sh)
{
    static gsize risorse = 0;
    if (g_once_init_enter(&risorse)) {
        ph_risorse_ossatura_register_resource();
        g_once_init_leave(&risorse, 1);
    }
    ph_shell_stile_carica("/it/yasde/shell/ossatura.css");
#if PH_SHELL_HA_DESKTOP
    ph_desktop_installa(sh);
#endif
#if PH_SHELL_HA_FINESTRA_APP
    ph_finestra_app_installa(sh);
#endif
#if PH_SHELL_HA_SISTEMA
    ph_sistema_installa(sh);
#endif
#if PH_SHELL_HA_LAUNCHER
    ph_launcher_installa(sh);
#endif
#if PH_SHELL_HA_TRASFERIMENTO
    ph_trasferimento_installa(sh);
#endif
#if PH_SHELL_HA_BARRA
    ph_barra_installa(sh);
#endif
    (void)sh;
}

/* ---- Applicazione ------------------------------------------------------------- */
typedef struct {
    GtkApplication *app;
    PhCfgPreferenze pref;
    bool pref_salvabile;
    PhCambio *cambio; /* servizi, shell, finestra e cambio di telefono (cambio.c) */
    int uscita;
} Ossatura;

static void svuota_coda_chiusura(void)
{
    while (g_main_context_pending(NULL))
        g_main_context_iteration(NULL, FALSE);
}

void ph_ossatura_chiudi(GtkWindow *win, PhShell *sh, PhOssaturaLiberaServizi libera_servizi, void *utente)
{
    if (win != NULL) {
        gtk_widget_set_visible(GTK_WIDGET(win), FALSE);
        ph_finestra_distacca(win);
        gtk_window_destroy(win);
        svuota_coda_chiusura();
    }
    if (sh != NULL) {
        ph_shell_libera(sh);
        svuota_coda_chiusura();
    }
    if (libera_servizi != NULL) {
        libera_servizi(utente);
        svuota_coda_chiusura();
    }
}

/* ---- Le operazioni del cambio sui servizi veri ------------------------------------- */
static PhServizi *op_crea(void *utente, const PhCfgPreferenze *pref, const char *seriale, bool nuovo,
                          PhErrore *e)
{
    Ossatura *o = utente;
    return ph_ossatura_servizi_veri_per(pref, o->pref_salvabile, seriale, nuovo, e);
}

static void op_libera(void *utente, PhServizi *s)
{
    (void)utente;
    ph_servizi_libera(s);
}

static bool op_attivo(void *utente, PhServizi *s, char *out, size_t cap)
{
    (void)utente;
    return ph_ossatura_servizi_telefono(s, out, cap);
}

static void op_installa(void *utente, PhShell *sh)
{
    (void)utente;
    ph_ossatura_installa_pezzi(sh);
    ph_appunti_installa(sh);
}

static void op_tema_servizi(void *utente, PhServizi *s, const PhCfgSfondo *sfondo)
{
    (void)utente;
    ph_ossatura_servizi_tema_sfondo(s, sfondo);
}

static bool op_sfondo_telefono(void *utente, PhServizi *s, const char *seriale, const PhCfgSfondo *sfondo)
{
    (void)utente;
    return ph_ossatura_servizi_sfondo_telefono(s, seriale, sfondo);
}

/* Dopo un cambio fallito non si riesce piu' a creare nessun servizio: chiusura ordinata. */
static void op_esci(void *utente)
{
    Ossatura *o = utente;
    o->uscita = 1;
    g_application_quit(G_APPLICATION(o->app));
}

/* Chiusura ordinata (una volta sola): la finestra si distrugge (i pezzi
 * agganciano la pulizia alla distruzione della radice e smettono di ascoltare
 * i servizi), POI si libera PhShell (i flussi si chiudono), POI i servizi (il
 * collegamento chiude e il telefono torna com'era grazie ai guardiani). Qui il
 * thread GTK puo' aspettare qualche secondo: la finestra non c'e' piu'. Se
 * arriva durante un cambio di telefono parte appena il cambio e' finito. */
static void chiudi_tutto(Ossatura *o)
{
    if (o->cambio != NULL)
        ph_cambio_chiudi(o->cambio);
}

/* SIGTERM e SIGINT: passano da g_application_quit, quindi da chiudi_tutto, e il
 * telefono torna com'era subito (i guardiani restano la rete di sicurezza). */
static gboolean su_segnale(gpointer app)
{
    fprintf(stderr, "YASDE 2.5.1: segnale di chiusura ricevuto\n");
    g_application_quit(G_APPLICATION(app));
    return G_SOURCE_REMOVE;
}

/* Solo l'istanza principale, una volta, prima dei thread: un secondo avvio non
 * deve pulire i temporanei dell'istanza gia' aperta. */
static void su_avvio(GApplication *a, gpointer dati)
{
    (void)dati;
    g_unix_signal_add(SIGTERM, su_segnale, a);
    g_unix_signal_add(SIGINT, su_segnale, a);
    (void)ph_cfg_pulisci_temporanei(3600, NULL);
    int r = ph_cfg_pulisci_sfondi(NULL);
    if (r == -2)
        fprintf(stderr, "YASDE 2.5.1: un profilo illeggibile: nessuna immagine di sfondo tolta\n");
    else if (r < 0)
        fprintf(stderr, "YASDE 2.5.1: pulizia delle immagini di sfondo non riuscita\n");
}

static void su_attiva(GApplication *a, gpointer dati)
{
    (void)a;
    Ossatura *o = dati;
    /* Secondo avvio: la finestra esiste, si porta in primo piano (e nessuna
     * seconda connessione). */
    if (o->cambio != NULL) {
        GtkWindow *w = ph_cambio_finestra(o->cambio);
        if (w != NULL)
            gtk_window_present(w);
        return;
    }
    PhCambioOps ops = {.servizi_crea = op_crea,
                       .servizi_libera = op_libera,
                       .telefono_attivo = op_attivo,
                       .installa = op_installa,
                       .elenco = NULL,
                       .tema_servizi = op_tema_servizi,
                       .sfondo_telefono = op_sfondo_telefono,
                       .esci = op_esci,
                       .utente = o};
    o->cambio = ph_cambio_nuovo(o->app, &o->pref, &ops);
    PhErrore e = {{0}};
    if (!ph_cambio_avvia(o->cambio, &e)) {
        /* Il dettaglio puo' contenere percorsi della cartella personale: non si stampa. */
        fprintf(stderr, "YASDE 2.5.1: i servizi non si sono avviati\n");
        ph_cambio_libera(o->cambio);
        o->cambio = NULL;
        o->uscita = 1;
        g_application_quit(a);
        return;
    }
    gtk_window_present(ph_cambio_finestra(o->cambio));
}

static void su_fine(GApplication *a, gpointer dati)
{
    (void)a;
    /* Chiusura senza passare dal pulsante (segnale di sistema, quit). */
    chiudi_tutto(dati);
}

int ph_ossatura_esegui(int argc, char **argv)
{
    Ossatura o = {0};

    /* Prima di creare thread: preferenze, lingua, temporanei vecchi. */
    PhErrore e = {{0}};
    ph_cfg_preferenze_predefinite(&o.pref);
    int r = ph_cfg_preferenze_carica(&o.pref, &e);
    o.pref_salvabile = r != -1;
    if (r == 1)
        fprintf(stderr, "YASDE 2.5.1: preferenze illeggibili messe da parte, uso i valori predefiniti\n");
    else if (r == -1)
        fprintf(stderr, "YASDE 2.5.1: preferenze non lette, uso i valori predefiniti e non li salvo\n");
    if (r == -1)
        ph_cfg_preferenze_predefinite(&o.pref);
    ph_lingua_inizializza(o.pref.lingua);
    /* Scala della shell scelta dall'utente: GTK4 non ha una scala frazionaria
     * dei widget, si applica ai caratteri (GDK_DPI_SCALE, prima di gtk_init). */
    if (!o.pref.scala_automatica) {
        char s[32];
        ph_ossatura_scala_testo(o.pref.scala, s, sizeof s);
        g_setenv("GDK_DPI_SCALE", s, TRUE);
    }

    o.app = gtk_application_new("it.yasde.YASDE", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(o.app, "startup", G_CALLBACK(su_avvio), &o);
    g_signal_connect(o.app, "activate", G_CALLBACK(su_attiva), &o);
    g_signal_connect(o.app, "shutdown", G_CALLBACK(su_fine), &o);
    int stato = g_application_run(G_APPLICATION(o.app), argc, argv);
    chiudi_tutto(&o);
    ph_cambio_libera(o.cambio);
    g_object_unref(o.app);
    fprintf(stderr, "YASDE 2.5.1: chiusura pulita\n");
    return stato != 0 ? stato : o.uscita;
}
