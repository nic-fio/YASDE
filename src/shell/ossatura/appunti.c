/* Appunti condivisi (specifica 4.11): tiene allineati gli appunti del PC
 * (GdkClipboard della finestra) con quelli del telefono. Solo testo. Senza
 * rimbalzi: un testo appena ricevuto dal telefono non si rimanda indietro, e
 * un testo messo negli appunti dalla shell stessa (gdk_clipboard_is_local)
 * non e' una copia dell'utente. I testi non si scrivono mai nei log.
 *
 * Finche' il canale verso il telefono non e' pronto una copia del PC resta in
 * attesa (solo l'ultima, e solo qui) e parte quando lo diventa. L'ultimo testo
 * passato di qua sta sull'oggetto degli appunti e non nella shell: cosi' al
 * cambio di telefono (shell e servizi nuovi) la copia attuale del PC parte solo
 * se non e' mai stata consegnata. */
#include <string.h>

#include "ossatura.h"

/* Testo gia' consegnato o ricevuto, sull'oggetto GdkClipboard. */
#define CHIAVE_ULTIMO "ph-ossatura-appunti-ultimo"

gboolean (*ph_appunti_prova_locale)(GdkClipboard *cb) = gdk_clipboard_is_local;
unsigned ph_appunti_prova_letture;

typedef struct {
    PhServizi *servizi;
    GdkClipboard *cb;
    guint id_ascolto, id_canale;
    gulong id_cambio;
    GCancellable *annulla; /* della lettura in corso: ogni cambio degli appunti la rinnova */
    bool morto;   /* la radice e' stata distrutta: niente piu' chiamate ai servizi */
    char *attesa; /* copia del PC non ancora consegnata (canale non pronto) */
} Appunti;

static bool gia_passato(Appunti *a, const char *testo)
{
    const char *ultimo = g_object_get_data(G_OBJECT(a->cb), CHIAVE_ULTIMO);
    return ultimo != NULL && strcmp(ultimo, testo) == 0;
}

static void segna_passato(Appunti *a, const char *testo)
{
    g_object_set_data_full(G_OBJECT(a->cb), CHIAVE_ULTIMO, g_strdup(testo), g_free);
}

/* Consegna il testo ai servizi, o lo tiene finche' il canale non e' pronto. */
static void consegna(Appunti *a, const char *testo)
{
    if (!ph_srv_appunti_pronti(a->servizi)) {
        char *copia = g_strdup(testo); /* prima: testo puo' essere a->attesa */
        g_free(a->attesa);
        a->attesa = copia;
        return;
    }
    segna_passato(a, testo);
    /* Controlla UTF-8 e lunghezza (200000 byte, 4.11) e non blocca. */
    ph_srv_appunti_imposta(a->servizi, testo);
    g_clear_pointer(&a->attesa, g_free);
}

static void su_canale(PhServizi *s, PhSrvEvento ev, const char *arg, void *u)
{
    (void)s;
    (void)ev;
    (void)arg;
    Appunti *a = u;
    if (!a->morto && a->attesa != NULL)
        consegna(a, a->attesa);
}

/* La lettura in corso e' superata: non deve piu' consegnare nulla. */
static void annulla_lettura(Appunti *a)
{
    g_cancellable_cancel(a->annulla);
    g_object_unref(a->annulla);
    a->annulla = g_cancellable_new();
}

/* "destroy" della radice (ph_shell_libera la distrugge con i servizi ancora
 * vivi): qui si smette di ascoltare e si scollega il segnale degli appunti di
 * sistema, che altrimenti chiamerebbe i servizi quando sono gia' liberati. */
static void appunti_distrutti(GtkWidget *radice, gpointer p)
{
    (void)radice;
    Appunti *a = p;
    a->morto = true;
    g_cancellable_cancel(a->annulla);
    if (a->id_cambio != 0)
        g_signal_handler_disconnect(a->cb, a->id_cambio);
    a->id_cambio = 0;
    if (a->id_ascolto != 0)
        ph_srv_smetti(a->servizi, a->id_ascolto);
    a->id_ascolto = 0;
    if (a->id_canale != 0)
        ph_srv_smetti(a->servizi, a->id_canale);
    a->id_canale = 0;
}

/* Finalizzazione: solo memoria. */
static void appunti_libera(gpointer p)
{
    Appunti *a = p;
    g_object_unref(a->annulla);
    g_object_unref(a->cb);
    g_free(a->attesa);
    g_free(a);
}

/* Dal telefono: negli appunti del PC. */
static void su_dal_telefono(PhServizi *s, PhSrvEvento ev, const char *arg, void *u)
{
    (void)s;
    (void)ev;
    Appunti *a = u;
    if (a->morto || arg == NULL || *arg == '\0')
        return;
    /* Il telefono ha un testo piu' recente: ne' la copia in attesa ne' quella che si sta
     * leggendo servono piu', anche se il testo e' uguale all'ultimo passato. */
    annulla_lettura(a);
    g_clear_pointer(&a->attesa, g_free);
    if (gia_passato(a, arg))
        return;
    segna_passato(a, arg);
    gdk_clipboard_set_text(a->cb, arg);
}

static void letto(GObject *o, GAsyncResult *r, gpointer dati)
{
    GError *err = NULL;
    char *testo = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(o), r, &err);
    ph_appunti_prova_letture--;
    if (testo == NULL) {
        /* Annullato (la shell si chiude, o gli appunti sono gia' cambiati di
         * nuovo) o contenuto non testuale: niente. */
        g_clear_error(&err);
        return;
    }
    Appunti *a = dati; /* valido: l'annullamento arriva prima della liberazione */
    if (!a->morto && *testo != '\0' && !gia_passato(a, testo))
        consegna(a, testo);
    g_free(testo);
}

static void su_cambio(GdkClipboard *cb, gpointer dati)
{
    Appunti *a = dati;
    if (a->morto)
        return;
    /* Qualunque cambio supera la lettura in corso e la copia in attesa: se il
     * contenuto nuovo puo' passare, la lettura qui sotto lo rimette. */
    annulla_lettura(a);
    g_clear_pointer(&a->attesa, g_free);
    /* Il cambio l'ha fatto la shell (testo arrivato dal telefono): niente eco. */
    if (ph_appunti_prova_locale(cb))
        return;
    GdkContentFormats *f = gdk_clipboard_get_formats(cb);
    if (!gdk_content_formats_contain_gtype(f, G_TYPE_STRING))
        return;
    /* Copie marcate come sensibili da un gestore di password (convenzione
     * comune dei gestori sul PC): non passano mai al telefono. */
    if (gdk_content_formats_contain_mime_type(f, "x-kde-passwordManagerHint"))
        return;
    ph_appunti_prova_letture++;
    gdk_clipboard_read_text_async(cb, a->annulla, letto, a);
}

void ph_appunti_installa(PhShell *sh)
{
    GdkDisplay *d = gdk_display_get_default();
    if (d == NULL)
        return;
    Appunti *a = g_new0(Appunti, 1);
    a->servizi = ph_shell_servizi(sh);
    a->cb = g_object_ref(gdk_display_get_clipboard(d));
    a->annulla = g_cancellable_new();
    g_object_set_data_full(G_OBJECT(ph_shell_radice(sh)), "ph-ossatura-appunti", a, appunti_libera);
    a->id_ascolto = ph_srv_ascolta(a->servizi, PH_SRV_EV_APPUNTI, su_dal_telefono, a);
    a->id_canale = ph_srv_ascolta(a->servizi, PH_SRV_EV_CANALE_APPUNTI, su_canale, a);
    a->id_cambio = g_signal_connect(a->cb, "changed", G_CALLBACK(su_cambio), a);
    g_signal_connect(ph_shell_radice(sh), "destroy", G_CALLBACK(appunti_distrutti), a);
    /* Cio' che e' gia' negli appunti: dopo un cambio di telefono non arriva nessun "changed". */
    su_cambio(a->cb, a);
}
