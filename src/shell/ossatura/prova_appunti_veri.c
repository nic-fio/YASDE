/* Prova degli appunti dalla shell al telefono con i servizi veri (pezzi sotto finti,
 * finti_sotto.c), con schermo (broadway; torna 77 se manca): una copia fatta prima che il canale
 * sia aperto arriva una volta sola, anche se la sessione cade o l'apertura fallisce, e due copie
 * ravvicinate non si invertono. Nessun dormi(N): apertura e invio stanno fermi a un cancello e si
 * aspettano i segnali, con una scadenza. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config/lingua.h"
#include "finti_sotto.h"
#include "ossatura.h"
#include "shell/servizi_backend.h"
#include "shell/shell.h"

static int errori;
#define CONTROLLA(c)                                                                               \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "prova_appunti_veri: fallito: %s (riga %d)\n", #c, __LINE__);          \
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

/* Ogni contenuto messo qui vale come una copia «di un altro programma». */
static gboolean finto_locale(GdkClipboard *cb)
{
    (void)cb;
    return FALSE;
}

static gpointer avviso_corpo(gpointer p)
{
    PhColAvviso a;
    memset(&a, 0, sizeof a);
    a.stato = (PhColStato)GPOINTER_TO_INT(p);
    a.ha_telefono = a.stato == PH_COL_COLLEGATO || a.stato == PH_COL_BLOCCATO;
    snprintf(a.motivo, sizeof a.motivo, "frase");
    snprintf(a.telefono.nome, sizeof a.telefono.nome, "Modello finto");
    finti.opz.avviso(&a, finti.opz.utente);
    return NULL;
}

static gpointer perdita_corpo(gpointer p)
{
    (void)p;
    finti.opz.in_perdita(finti.opz.utente);
    return NULL;
}

static gpointer lettore_finito_corpo(gpointer p)
{
    (void)p;
    finti.appunti_avviso(NULL, 0, finti.appunti_utente);
    return NULL;
}

static void in_un_thread(GThreadFunc fn, gpointer dati)
{
    GThread *t = g_thread_new("finto", fn, dati);
    g_thread_join(t);
}

/* Lo stato dal collegamento; torna quando la shell l'ha visto. */
static void avvisa(PhServizi *s, PhColStato stato, PhSrvStato atteso)
{
    in_un_thread(avviso_corpo, GINT_TO_POINTER((int)stato));
    PhSrvCollegamento c;
    ASPETTA((ph_srv_collegamento(s, &c), c.stato == atteso), 4000);
    CONTROLLA(c.stato == atteso);
}

static void collega(PhServizi *s)
{
    finti.connesso = true;
    avvisa(s, PH_COL_COLLEGATO, PH_SRV_COLLEGATO);
}

static void cade(PhServizi *s)
{
    finti.connesso = false;
    in_un_thread(perdita_corpo, NULL);
    avvisa(s, PH_COL_PERSO, PH_SRV_PERSO);
}

static void copia(const char *testo)
{
    gdk_clipboard_set_text(gdk_display_get_clipboard(gdk_display_get_default()), testo);
    ASPETTA(ph_appunti_prova_letture == 0, 4000);
    CONTROLLA(ph_appunti_prova_letture == 0);
}

static void copia_password(void)
{
    GBytes *segno = g_bytes_new_static("secret", 6);
    GdkContentProvider *v[] = {gdk_content_provider_new_typed(G_TYPE_STRING, "password finta"),
                               gdk_content_provider_new_for_bytes("x-kde-passwordManagerHint", segno)};
    g_bytes_unref(segno);
    GdkContentProvider *p = gdk_content_provider_new_union(v, 2);
    CONTROLLA(gdk_clipboard_set_content(gdk_display_get_clipboard(gdk_display_get_default()), p));
    g_object_unref(p);
}

/* Aspetta n invii riusciti e controlla tutto cio' che e' arrivato dall'inizio. */
static void arrivati(int n, const char *storia)
{
    ASPETTA(atomic_load(&finti.appunti_imposta_n) >= n, 6000);
    char avuta[sizeof finti.appunti_storia];
    finti_appunti_storia(avuta, sizeof avuta);
    CONTROLLA(atomic_load(&finti.appunti_imposta_n) == n);
    if (strcmp(avuta, storia) != 0) {
        fprintf(stderr, "prova_appunti_veri: arrivato '%s', atteso '%s'\n", avuta, storia);
        errori++;
    }
}

static void pronti(PhServizi *s, bool v)
{
    ASPETTA(ph_srv_appunti_pronti(s) == v, 6000);
    CONTROLLA(ph_srv_appunti_pronti(s) == v);
}

/* Collega con l'apertura del canale ferma al cancello. */
static void collega_fermo(PhServizi *s)
{
    atomic_store(&finti.appunti_gate, true);
    collega(s);
    ASPETTA(atomic_load(&finti.appunti_in_apertura), 6000);
    CONTROLLA(atomic_load(&finti.appunti_in_apertura));
}

int main(void)
{
    if (!gtk_init_check()) {
        fprintf(stderr, "prova_appunti_veri: nessuno schermo, saltata\n");
        return 77;
    }
    char *tmp = g_dir_make_tmp("yasde-prova-XXXXXX", NULL);
    CONTROLLA(tmp != NULL);
    g_setenv("XDG_CONFIG_HOME", tmp, TRUE);
    g_setenv("XDG_CACHE_HOME", tmp, TRUE);
    ph_lingua_imposta(PH_LINGUA_IT);
    ph_shell_segna_thread_gtk();
    finti.connesso = false;
    ph_appunti_prova_locale = finto_locale;

    PhCfgPreferenze pref;
    ph_cfg_preferenze_predefinite(&pref);
    PhErrore e = {{0}};
    PhServizi *s = ph_ossatura_servizi_veri_per(&pref, false, "R5CT0000001", false, &e);
    if (s == NULL)
        return 1;
    PhShell *sh = ph_shell_nuova(s);
    ph_appunti_installa(sh);

    /* ---- La sessione cade prima che il canale sia aperto: al ricollegamento, una volta sola. */
    collega_fermo(s);
    CONTROLLA(!ph_srv_appunti_pronti(s));
    copia("in attesa");
    cade(s);
    atomic_store(&finti.appunti_gate, false);
    ASPETTA(atomic_load(&finti.appunti_chiusi) == 1, 6000);
    CONTROLLA(atomic_load(&finti.appunti_chiusi) == 1 && !ph_srv_appunti_pronti(s));
    collega(s);
    pronti(s, true);
    arrivati(1, "in attesa;");
    cade(s);
    CONTROLLA(!ph_srv_appunti_pronti(s));
    collega(s);
    pronti(s, true);
    copia("sentinella 1");
    arrivati(2, "in attesa;sentinella 1;");

    /* ---- Una password (non testo per noi) copiata mentre si aspetta il canale annulla l'attesa. */
    cade(s);
    collega_fermo(s);
    copia("da annullare");
    copia_password();
    atomic_store(&finti.appunti_gate, false);
    pronti(s, true);
    copia("sentinella 2");
    arrivati(3, "in attesa;sentinella 1;sentinella 2;");

    /* ---- L'apertura del canale fallisce: il testo resta in attesa per la sessione dopo. */
    cade(s);
    atomic_store(&finti.appunti_rifiuta, true);
    int tentativi = atomic_load(&finti.appunti_tentativi);
    collega(s);
    ASPETTA(atomic_load(&finti.appunti_tentativi) == tentativi + 1, 6000);
    CONTROLLA(atomic_load(&finti.appunti_tentativi) == tentativi + 1);
    copia("canale rifiutato");
    CONTROLLA(!ph_srv_appunti_pronti(s));
    atomic_store(&finti.appunti_rifiuta, false);
    cade(s);
    collega(s);
    pronti(s, true);
    arrivati(4, "in attesa;sentinella 1;sentinella 2;canale rifiutato;");

    /* ---- Il lettore finisce da solo a sessione viva: non pronto, e la copia aspetta. */
    in_un_thread(lettore_finito_corpo, NULL);
    pronti(s, false);
    copia("lettore finito");
    cade(s);
    collega(s);
    pronti(s, true);
    arrivati(5, "in attesa;sentinella 1;sentinella 2;canale rifiutato;lettore finito;");

    /* ---- Copie ravvicinate con il primo invio fermo: nell'ordine, e la superata si salta. */
    atomic_store(&finti.appunti_imposta_gate, true);
    copia("uno");
    ASPETTA(atomic_load(&finti.appunti_imposta_ferma), 6000);
    CONTROLLA(atomic_load(&finti.appunti_imposta_ferma));
    copia("due");
    copia("tre");
    atomic_store(&finti.appunti_imposta_avanti, true);
    ASPETTA(atomic_load(&finti.appunti_imposta_n) >= 7, 6000);

    ph_shell_libera(sh);
    ph_servizi_libera(s); /* aspetta tutti i lavori: cio' che doveva partire e' partito */
    arrivati(7, "in attesa;sentinella 1;sentinella 2;canale rifiutato;lettore finito;uno;tre;");

    if (errori != 0)
        fprintf(stderr, "prova_appunti_veri: %d controlli falliti\n", errori);
    char *cmd = g_strdup_printf("rm -rf '%s'", tmp);
    CONTROLLA(system(cmd) == 0);
    g_free(cmd);
    g_free(tmp);
    return errori == 0 ? 0 : 1;
}
