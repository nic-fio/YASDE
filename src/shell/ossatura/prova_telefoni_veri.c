/* Prova dei servizi veri per il menu dei telefoni (YASDE 2.4), sopra pezzi sotto finti
 * (finti_sotto.c): il telefono scelto arriva al collegamento, il modo «collega un altro
 * telefono» e' pubblicato VERO e STABILE in ogni stato (contratto della scheda di connessione),
 * il telefono attivo si legge dai servizi. Nessun dormi(N): si aspetta con una scadenza. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config/lingua.h"
#include "finti_sotto.h"
#include "ossatura.h"
#include "shell/servizi_backend.h"
#include "shell/shell.h"
#include "sv_interno.h"

static int errori;
#define CONTROLLA(c)                                                                               \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "prova_telefoni_veri: fallito: %s (riga %d)\n", #c, __LINE__);         \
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

/* L'avviso arriva da un thread del collegamento, come nel programma vero. */
static void avvisa(PhColStato stato)
{
    GThread *t = g_thread_new("avviso", avviso_corpo, GINT_TO_POINTER((int)stato));
    g_thread_join(t);
}

static int n_stati, n_senza_flag;
static void su_stato(PhServizi *s, PhSrvEvento ev, const char *arg, void *u)
{
    (void)ev;
    (void)arg;
    (void)u;
    PhSrvCollegamento c;
    ph_srv_collegamento(s, &c);
    n_stati++;
    if (!c.telefono_nuovo)
        n_senza_flag++;
}

static void cb_trovato(PhServizi *s, const PhSrvTrovato *v, size_t n, void *u)
{
    (void)s; (void)v; (void)n; (void)u;
}

typedef struct {
    int n_fine;
} CercaFine;

static void cb_cerca_fine(PhServizi *s, PhSrvEsito es, const char *frase, bool massimo, void *u)
{
    (void)s; (void)es; (void)frase; (void)massimo;
    ((CercaFine *)u)->n_fine++;
}

/* La richiamata di fine ricerca, da un thread suo come nel pezzo vero (dati.h). */
static gpointer fine_ricerca_corpo(gpointer p)
{
    (void)p;
    finti_annulla_blocca_questo_thread(); /* solo l'annullamento di QUESTA richiamata si ferma al cancello */
    finti.fine[0](PH_DATI_CERCA_FINITA, finti.utente_ricerca[0]);
    return NULL;
}

static gpointer perdita_corpo(gpointer p)
{
    (void)p;
    finti.opz.in_perdita(finti.opz.utente);
    return NULL;
}

static PhServizi *crea(const char *voluto, bool nuovo)
{
    PhCfgPreferenze pref;
    ph_cfg_preferenze_predefinite(&pref);
    PhErrore e = {{0}};
    PhServizi *s = ph_ossatura_servizi_veri_per(&pref, false, voluto, nuovo, &e);
    CONTROLLA(s != NULL);
    return s;
}

/* Il telefono cade mentre la richiamata di fine di una ricerca e' ferma a meta' annullamento.
 * scade = false: l'attesa dello smontaggio e' lunga e si apre il cancello PRIMA che scada: il prestito
 * si restituisce solo dopo. scade = true: l'attesa e' di 100 ms, il cancello resta chiuso: il
 * prestito torna lo stesso (si prosegue) e la sessione NON si libera; aperto il cancello, la
 * richiamata in ritardo finisce senza toccare memoria liberata (lo controlla AddressSanitizer). */
static void scenario_annullo(bool scade)
{
    PhServizi *s = crea("R5CT0000001", false);
    if (s == NULL)
        return;
    finti.connesso = true;
    atomic_store(&finti.ricerche_avviate, 0);
    int rest1 = atomic_load(&finti.restituiti);
    int att1 = atomic_load(&sv_prova_annulli_attesa_n);
    avvisa(PH_COL_COLLEGATO);
    ASPETTA(atomic_load(&finti.presti) == 1, 6000);
    CONTROLLA(atomic_load(&finti.presti) == 1);
    CercaFine cf = {0};
    /* la sessione puo' nascere un attimo dopo il prestito: si riprova finche' la ricerca parte */
    ASPETTA((ph_srv_tel_cerca(s, "/sdcard", "x", false, 0, NULL, cb_trovato, cb_cerca_fine, &cf),
             atomic_load(&finti.ricerche_avviate) >= 1),
            4000);
    CONTROLLA(atomic_load(&finti.ricerche_avviate) >= 1);
    if (scade)
        sv_prova_annulli_attesa_ms = 100;
    /* L'indicatore resta vero dallo scenario precedente: va azzerato, altrimenti l'attesa qui sotto
     * passa subito e lo smontaggio puo' arrivare prima che la richiamata abbia reclamato la ricerca. */
    atomic_store(&finti.cerca_annulla_dentro, false);
    atomic_store(&finti.cerca_annulla_gate, true);
    GThread *tf = g_thread_new("fine-ricerca", fine_ricerca_corpo, NULL);
    ASPETTA(atomic_load(&finti.cerca_annulla_dentro), 4000);
    CONTROLLA(atomic_load(&finti.cerca_annulla_dentro)); /* l'annullamento e' fermo a meta' */
    finti.connesso = false;
    GThread *tp = g_thread_new("perdita", perdita_corpo, NULL);
    g_thread_join(tp);
    /* Lo smontaggio entra in attesa dell'annullamento (nessuna pausa: si aspetta il segnale). */
    ASPETTA(atomic_load(&sv_prova_annulli_attesa_n) == att1 + 1, 6000);
    CONTROLLA(atomic_load(&sv_prova_annulli_attesa_n) == att1 + 1);
    if (!scade) {
        /* In attesa, cancello chiuso: il prestito e' ancora preso (l'attesa e' ben piu' lunga di
         * questo controllo, che non aspetta nulla). */
        CONTROLLA(atomic_load(&finti.restituiti) == rest1);
        finti_apri_cancello_annulla();
        ASPETTA(atomic_load(&finti.restituiti) == rest1 + 1, 6000);
        CONTROLLA(atomic_load(&finti.restituiti) == rest1 + 1 && atomic_load(&finti.presti) == 0);
    } else {
        /* L'attesa scade con il cancello ancora chiuso: il prestito torna lo stesso. */
        ASPETTA(atomic_load(&finti.restituiti) == rest1 + 1, 6000);
        CONTROLLA(atomic_load(&finti.restituiti) == rest1 + 1 && atomic_load(&finti.presti) == 0);
        finti_apri_cancello_annulla(); /* ora la richiamata in ritardo puo' finire */
    }
    g_thread_join(tf); /* la richiamata e' finita (con la sessione ancora viva se era scaduta) */
    atomic_store(&finti.cerca_annulla_gate, false);
    sv_prova_annulli_attesa_ms = 2000;
    ph_servizi_libera(s);
}

int main(void)
{
    char *tmp = g_dir_make_tmp("yasde-prova-XXXXXX", NULL);
    CONTROLLA(tmp != NULL);
    g_setenv("XDG_CONFIG_HOME", tmp, TRUE);
    g_setenv("XDG_CACHE_HOME", tmp, TRUE);
    ph_lingua_imposta(PH_LINGUA_IT);
    ph_shell_segna_thread_gtk();
    finti.connesso = false;
    char att[PH_CFG_LUN_SERIALE];

    /* ---- Telefono scelto: arriva al collegamento; modo normale = flag falso. */
    PhServizi *s = crea("R5CT0000001", false);
    if (s == NULL)
        return 1;
    CONTROLLA(finti.opz.seriale_voluto != NULL && strcmp(finti.opz.seriale_voluto, "R5CT0000001") == 0);
    CONTROLLA(!finti.opz.telefono_nuovo);
    CONTROLLA(ph_ossatura_servizi_telefono(s, att, sizeof att) && strcmp(att, "R5CT0000001") == 0);
    ph_srv_ascolta(s, PH_SRV_EV_COLLEGAMENTO, su_stato, NULL);
    avvisa(PH_COL_CERCO);
    ASPETTA(n_stati >= 1, 4000);
    CONTROLLA(n_stati >= 1 && n_senza_flag == n_stati); /* modo normale: mai il flag */
    ph_servizi_libera(s);
    /* Dopo la chiusura i servizi non sono piu' nel registro. */
    CONTROLLA(!ph_ossatura_servizi_telefono(s, att, sizeof att) && att[0] == '\0');

    /* ---- Senza telefono scelto: nessun voluto, "" finche' non si collega. */
    s = crea(NULL, false);
    if (s == NULL)
        return 1;
    CONTROLLA(finti.opz.seriale_voluto == NULL);
    CONTROLLA(ph_ossatura_servizi_telefono(s, att, sizeof att) && att[0] == '\0');
    ph_servizi_libera(s);

    /* ---- Seriale troppo lungo: rifiutato, nulla creato. */
    char lungo[PH_CFG_LUN_SERIALE + 8];
    memset(lungo, 'x', sizeof lungo - 1);
    lungo[sizeof lungo - 1] = '\0';
    PhCfgPreferenze pref;
    ph_cfg_preferenze_predefinite(&pref);
    PhErrore e = {{0}};
    CONTROLLA(ph_ossatura_servizi_veri_per(&pref, false, lungo, false, &e) == NULL);
    CONTROLLA(strstr(e.testo, "xxx") == NULL); /* il seriale non esce nel messaggio */

    /* ---- «Collega un altro telefono»: flag vero in OGNI stato pubblicato; il seriale si ignora. */
    s = crea("R5CT0000001", true);
    if (s == NULL)
        return 1;
    CONTROLLA(finti.opz.telefono_nuovo && finti.opz.seriale_voluto == NULL);
    CONTROLLA(ph_ossatura_servizi_telefono(s, att, sizeof att) && att[0] == '\0');
    /* Il PRIMO stato pubblicato (prima di qualunque avviso del collegamento) ha gia' il flag. */
    {
        PhSrvCollegamento c0;
        ASPETTA((ph_srv_collegamento(s, &c0), c0.telefono_nuovo), 2000);
        CONTROLLA(c0.telefono_nuovo);
    }
    n_stati = n_senza_flag = 0;
    ph_srv_ascolta(s, PH_SRV_EV_COLLEGAMENTO, su_stato, NULL);
    PhColStato giro[] = {PH_COL_CERCO, PH_COL_NON_ABBINATO, PH_COL_CERCO, PH_COL_COLLEGATO,
                         PH_COL_BLOCCATO, PH_COL_PERSO, PH_COL_COLLEGATO};
    int attesi = 0;
    for (size_t i = 0; i < sizeof giro / sizeof giro[0]; i++) {
        avvisa(giro[i]);
        attesi++;
        ASPETTA(n_stati >= attesi, 4000);
        PhSrvCollegamento c;
        ph_srv_collegamento(s, &c);
        CONTROLLA(c.telefono_nuovo); /* anche COLLEGATO e dopo l'abbinamento */
    }
    CONTROLLA(n_stati >= attesi);
    CONTROLLA(n_senza_flag == 0);
    ph_servizi_libera(s);

    /* ---- Chiusura non pulita: ph_col_chiudi torna 1 con il prestito ancora del gestore. Quando
     * ph_servizi_libera torna, il prestito e' GIA' restituito (il gestore e' stato aspettato). */
    s = crea("R5CT0000001", false);
    if (s == NULL)
        return 1;
    finti.connesso = true;
    int rest0 = atomic_load(&finti.restituiti);
    avvisa(PH_COL_COLLEGATO);
    ASPETTA(atomic_load(&finti.presti) == 1, 6000);
    CONTROLLA(atomic_load(&finti.presti) == 1);
    atomic_store(&finti.chiudi_senza_attesa, true);
    ph_servizi_libera(s);
    atomic_store(&finti.chiudi_senza_attesa, false);
    CONTROLLA(atomic_load(&finti.chiudi_esito) == 1); /* la chiusura NON era pulita */
    CONTROLLA(atomic_load(&finti.restituiti) == rest0 + 1 && atomic_load(&finti.presti) == 0); /* subito, senza aspettare */

    /* ---- Ricerca la cui richiamata ha gia' tolto la ricerca dall'elenco e sta ancora annullandola
     * mentre il telefono cade: il prestito NON si restituisce prima che l'annullamento finisca
     * (altrimenti ph_dati_chiudi troverebbe la ricerca aperta). Poi il ramo «attesa scaduta». */
    scenario_annullo(false);
    scenario_annullo(true);

    if (errori == 0)
        printf("prova_telefoni_veri: tutto bene\n");
    char *cmd = g_strdup_printf("rm -rf '%s'", tmp);
    CONTROLLA(system(cmd) == 0);
    g_free(cmd);
    g_free(tmp);
    return errori == 0 ? 0 : 1;
}
