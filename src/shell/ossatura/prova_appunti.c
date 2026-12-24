/* Prova di appunti.c (specifica 4.11) con schermo (broadway; torna 77 se manca): shell e appunti
 * di GTK veri, servizi che registrano soltanto i testi mandati al telefono. Una copia «di un
 * altro programma» si fa mettendo il contenuto e dicendo che non e' locale. Nessun dormi(N):
 * si aspetta la fine delle letture o l'arrivo dello stato, con una scadenza. */
#include <stdio.h>
#include <string.h>

#include "ossatura.h"
#include "shell/servizi_backend.h"
#include "shell/shell.h"

static int errori;
#define CONTROLLA(c)                                                                               \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "prova_appunti: fallito: %s (riga %d)\n", #c, __LINE__);               \
            errori++;                                                                              \
        }                                                                                          \
    } while (0)

#define ASPETTA(cond, ms)                                                                          \
    do {                                                                                           \
        gint64 _fine = g_get_monotonic_time() + (gint64)(ms)*1000;                                 \
        while (!(cond) && g_get_monotonic_time() < _fine)                                          \
            g_main_context_iteration(NULL, FALSE);                                                 \
    } while (0)

static GString *mandati; /* "testo;testo;" nell'ordine in cui arrivano ai servizi */
static gboolean copia_locale;

static gboolean finto_locale(GdkClipboard *cb)
{
    (void)cb;
    return copia_locale;
}

static void imposta(void *b, const char *testo)
{
    (void)b;
    g_string_append_printf(mandati, "%s;", testo);
}

static void gira(void)
{
    while (g_main_context_iteration(NULL, FALSE)) {}
}

static void letture_finite(void)
{
    gira();
    ASPETTA(ph_appunti_prova_letture == 0, 4000);
    CONTROLLA(ph_appunti_prova_letture == 0);
}

/* Cio' che i servizi hanno ricevuto da quando si e' guardato l'ultima volta. */
static bool mandato(const char *atteso)
{
    bool r = strcmp(mandati->str, atteso) == 0;
    if (!r)
        fprintf(stderr, "prova_appunti: mandato '%s', atteso '%s'\n", mandati->str, atteso);
    g_string_truncate(mandati, 0);
    return r;
}

static GdkClipboard *cb(void)
{
    return gdk_display_get_clipboard(gdk_display_get_default());
}

static void copia(const char *testo)
{
    gdk_clipboard_set_text(cb(), testo);
    letture_finite();
}

static void copia_contenuto(GdkContentProvider *p)
{
    CONTROLLA(gdk_clipboard_set_content(cb(), p));
    g_clear_object(&p);
    letture_finite();
}

static void copia_password(const char *testo)
{
    GBytes *segno = g_bytes_new_static("secret", 6);
    GdkContentProvider *v[] = {gdk_content_provider_new_typed(G_TYPE_STRING, testo),
                               gdk_content_provider_new_for_bytes("x-kde-passwordManagerHint", segno)};
    g_bytes_unref(segno);
    copia_contenuto(gdk_content_provider_new_union(v, 2));
}

/* Lo stato del collegamento, senza toccare il canale degli appunti. */
static void collegamento(PhServizi *s, PhSrvStato st)
{
    PhSrvCollegamento c;
    ph_srv_collegamento(s, &c);
    c.stato = st;
    ph_servizi_pubblica_collegamento(s, &c);
    ASPETTA((ph_srv_collegamento(s, &c), c.stato == st), 4000);
    CONTROLLA(c.stato == st);
    gira();
}

static void canale(PhServizi *s, bool pronto)
{
    ph_servizi_pubblica_appunti_pronti(s, pronto);
    ASPETTA(ph_srv_appunti_pronti(s) == pronto, 4000);
    CONTROLLA(ph_srv_appunti_pronti(s) == pronto);
    gira();
}

/* Come i servizi veri: a collegamento riuscito il canale si apre subito dopo. */
static void stato(PhServizi *s, PhSrvStato st)
{
    collegamento(s, st);
    if (st == PH_SRV_COLLEGATO || st == PH_SRV_BLOCCATO)
        canale(s, true);
}

/* Il testo arriva dal telefono: si aspetta l'avviso dei servizi. */
static void su_appunti(PhServizi *s, PhSrvEvento ev, const char *arg, void *u)
{
    (void)s;
    (void)ev;
    (void)arg;
    (*(int *)u)++;
}

static void dal_telefono(PhServizi *s, const char *testo)
{
    int n = 0;
    guint id = ph_srv_ascolta(s, PH_SRV_EV_APPUNTI, su_appunti, &n);
    copia_locale = TRUE; /* il testo lo mette negli appunti la shell */
    ph_servizi_pubblica_appunti(s, testo);
    ASPETTA(n == 1, 4000);
    CONTROLLA(n == 1);
    letture_finite();
    copia_locale = FALSE;
    ph_srv_smetti(s, id);
}

typedef struct {
    PhServizi *s;
    PhShell *sh;
} Telefono;

static Telefono nuovo_telefono(void)
{
    static const PhServiziBackend tabella = {.appunti_imposta = imposta};
    Telefono t;
    t.s = ph_servizi_nuovi(&tabella, NULL);
    t.sh = ph_shell_nuova(t.s);
    ph_appunti_installa(t.sh);
    letture_finite();
    return t;
}

static void libera_telefono(Telefono t)
{
    ph_shell_libera(t.sh);
    ph_servizi_libera(t.s);
    gira();
}

int main(void)
{
    if (!gtk_init_check()) {
        fprintf(stderr, "prova_appunti: nessuno schermo, saltata\n");
        return 77;
    }
    mandati = g_string_new(NULL);
    ph_appunti_prova_locale = finto_locale;
    Telefono t = nuovo_telefono();

    /* ---- Copie prima del collegamento: al collegamento parte solo l'ultima. */
    copia("prima");
    copia("seconda");
    CONTROLLA(mandato(""));
    collegamento(t.s, PH_SRV_COLLEGATO);
    CONTROLLA(mandato("")); /* collegato, ma il canale non c'e' ancora */
    canale(t.s, true);
    CONTROLLA(mandato("seconda;"));
    canale(t.s, false); /* caduto a sessione viva */
    copia("canale caduto");
    CONTROLLA(mandato(""));
    canale(t.s, true);
    CONTROLLA(mandato("canale caduto;"));

    /* ---- Il «pronto» arriva prima dello stato collegato: non si perde, e parte una volta sola. */
    collegamento(t.s, PH_SRV_PERSO);
    copia("pronto in anticipo");
    CONTROLLA(mandato(""));
    canale(t.s, true);
    collegamento(t.s, PH_SRV_COLLEGATO);
    CONTROLLA(ph_srv_appunti_pronti(t.s));
    CONTROLLA(mandato("pronto in anticipo;"));

    /* ---- Ricollegamento: la copia consegnata non si rimanda. */
    stato(t.s, PH_SRV_PERSO);
    stato(t.s, PH_SRV_COLLEGATO);
    CONTROLLA(mandato(""));
    copia("terza");
    CONTROLLA(mandato("terza;"));

    /* ---- Nessun rimbalzo, neanche se un gestore degli appunti ripropone il testo come suo. */
    dal_telefono(t.s, "dal telefono");
    CONTROLLA(mandato(""));
    copia("dal telefono");
    CONTROLLA(mandato(""));
    copia_locale = TRUE;
    copia("messo dalla shell, mai passato");
    copia_locale = FALSE;
    CONTROLLA(mandato(""));

    /* ---- Il telefono manda l'ultimo testo passato mentre il PC sta leggendo una copia: la
     * copia e' superata. L'avviso e' in coda PRIMA della fine della lettura. */
    ph_servizi_pubblica_appunti(t.s, "dal telefono");
    copia("in lettura");
    CONTROLLA(mandato(""));

    /* ---- La copia in attesa si annulla: testo dal telefono, password, non testo, vuota. */
    stato(t.s, PH_SRV_PERSO);
    copia("da annullare 1");
    dal_telefono(t.s, "piu' recente");
    stato(t.s, PH_SRV_COLLEGATO);
    CONTROLLA(mandato(""));
    stato(t.s, PH_SRV_PERSO);
    copia("da annullare 2");
    copia_password("password finta");
    stato(t.s, PH_SRV_COLLEGATO);
    CONTROLLA(mandato(""));
    stato(t.s, PH_SRV_PERSO);
    copia("da annullare 3");
    GValue numero = G_VALUE_INIT;
    g_value_init(&numero, G_TYPE_INT);
    copia_contenuto(gdk_content_provider_new_for_value(&numero));
    stato(t.s, PH_SRV_COLLEGATO);
    CONTROLLA(mandato(""));
    stato(t.s, PH_SRV_PERSO);
    copia("da annullare 4");
    copia_contenuto(NULL);
    stato(t.s, PH_SRV_BLOCCATO);
    CONTROLLA(mandato(""));

    /* ---- Gestore di password da collegati: non passa. */
    copia_password("password finta");
    CONTROLLA(mandato(""));

    /* ---- La lettura vecchia non vince su un cambio successivo. */
    gdk_clipboard_set_text(cb(), "vecchia");
    copia("nuova");
    CONTROLLA(mandato("nuova;"));

    /* ---- Cambio di telefono: la copia mai consegnata va al nuovo, quella consegnata no. */
    stato(t.s, PH_SRV_PERSO);
    copia("per il prossimo");
    libera_telefono(t);
    t = nuovo_telefono();
    stato(t.s, PH_SRV_COLLEGATO);
    CONTROLLA(mandato("per il prossimo;"));
    libera_telefono(t);
    t = nuovo_telefono();
    stato(t.s, PH_SRV_COLLEGATO);
    CONTROLLA(mandato(""));
    libera_telefono(t);

    g_string_free(mandati, TRUE);
    if (errori != 0)
        fprintf(stderr, "prova_appunti: %d controlli falliti\n", errori);
    return errori == 0 ? 0 : 1;
}
