/* Prova dello sfondo del tema in attesa del profilo (servizi_veri.c, ph_ossatura_servizi_sfondo_telefono)
 * sopra pezzi sotto finti. Il punto delicato e' la finestra fra la pubblicazione del profilo (gestore) e la sua
 * applicazione sul thread GTK (cambio_seriale_applica): il test la tiene APERTA non facendo girare il ciclo
 * principale (le consegne al thread GTK restano in coda) finche' il gestore ha finito di gestire l'evento.
 * Controlla: (a) clic nella finestra, telefono nuovo -> lo sfondo arriva a quel profilo, salvato UNA volta, un
 * PH_SRV_EV_PROFILO in piu', nessuna attesa che resti (una riconnessione non riapplica il tema sopra uno sfondo
 * cambiato nel frattempo); (b) riconnessione dello stesso telefono con clic mentre il profilo nuovo e' in viaggio;
 * (c) clic per un altro telefono: scartato; (d) chiusura dei servizi con un profilo in viaggio (ASan);
 * (e) arrivo di un profilo senza numero di serie: l'attesa del telefono voluto resta. Nessun dormi(N): si aspetta
 * un segnale con scadenza. Seriali finti (R5CT...). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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
            fprintf(stderr, "prova_sfondo_attesa_veri: fallito: %s (riga %d)\n", #c, __LINE__);    \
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

#define SER0 "R5CT0000000"
#define SER1 "R5CT0000001"
#define SER9 "R5CT0000009"

static PhServizi *S;
static atomic_int gestiti;
static int ev_profilo;

static void su_gestito(void) { atomic_fetch_add(&gestiti, 1); }
static void su_profilo(PhServizi *s, PhSrvEvento ev, const char *arg, void *u)
{
    (void)s;
    (void)ev;
    (void)arg;
    (void)u;
    ev_profilo++;
}

typedef struct {
    int tipo;
    PhColStato stato;
} Fuoco;

static gpointer fuoco_corpo(gpointer p)
{
    Fuoco *f = p;
    if (f->tipo == 1) {
        finti.opz.in_perdita(finti.opz.utente);
    } else {
        PhColAvviso a;
        memset(&a, 0, sizeof a);
        a.stato = f->stato;
        a.ha_telefono = f->stato == PH_COL_COLLEGATO || f->stato == PH_COL_BLOCCATO;
        snprintf(a.motivo, sizeof a.motivo, "frase");
        snprintf(a.telefono.nome, sizeof a.telefono.nome, "Modello finto");
        finti.opz.avviso(&a, finti.opz.utente);
    }
    return NULL;
}

static void fuoco(int tipo, PhColStato stato)
{
    Fuoco f = {tipo, stato};
    GThread *t = g_thread_new("fuoco", fuoco_corpo, &f);
    g_thread_join(t);
}

/* Il telefono arriva e il ciclo principale NON gira: finche' il gestore non ha finito il messaggio di sessione
 * nuova (solo COLLEGATO ne mette uno in coda; CERCO no), il profilo pubblicato e la consegna del seriale
 * aspettano in coda per il thread GTK. Prima di chiamarla ogni messaggio precedente deve essere gestito (parte()). */
static void arriva_trattenuto(void)
{
    int g0 = atomic_load(&gestiti);
    finti.connesso = true;
    fuoco(0, PH_COL_CERCO);
    fuoco(0, PH_COL_COLLEGATO);
    gint64 fine = g_get_monotonic_time() + 8000 * 1000;
    while (atomic_load(&gestiti) < g0 + 1 && g_get_monotonic_time() < fine)
        g_usleep(1000);
    CONTROLLA(atomic_load(&gestiti) >= g0 + 1);
}

/* Come sopra, ma il ciclo gira: tutto arriva. */
static void arriva(void)
{
    int g0 = atomic_load(&gestiti);
    finti.connesso = true;
    fuoco(0, PH_COL_CERCO);
    fuoco(0, PH_COL_COLLEGATO);
    ASPETTA(atomic_load(&gestiti) >= g0 + 1, 8000);
}

static void parte(void)
{
    int g0 = atomic_load(&gestiti);
    finti.connesso = false;
    fuoco(1, PH_COL_PERSO);
    fuoco(0, PH_COL_PERSO);
    ASPETTA(atomic_load(&finti.presti) == 0 && atomic_load(&gestiti) >= g0 + 1, 8000);
    while (g_main_context_iteration(NULL, FALSE)) {}
}

static unsigned in_arrivo(void)
{
    g_mutex_lock(&sv_prova_sv->tema_m);
    unsigned n = sv_prova_sv->profili_in_arrivo;
    g_mutex_unlock(&sv_prova_sv->tema_m);
    return n;
}

static bool attesa_presente(void)
{
    g_mutex_lock(&sv_prova_sv->tema_m);
    bool a = sv_prova_sv->sfondo_attesa.attesa;
    g_mutex_unlock(&sv_prova_sv->tema_m);
    return a;
}

static PhCfgSfondo sfondo(uint32_t da)
{
    PhCfgSfondo s;
    memset(&s, 0, sizeof s);
    s.tipo = PH_CFG_SFONDO_SFUMATO;
    s.colore_da = da;
    s.colore_a = da + 1;
    s.direzione = PH_CFG_DIR_VERTICALE;
    return s;
}

static uint32_t su_disco(const char *seriale)
{
    PhCfgTelefono *t = ph_cfg_telefono_nuovo();
    PhErrore e = {{0}};
    uint32_t da = 0;
    if (ph_cfg_telefono_carica(seriale, t, &e) == 0)
        da = t->sfondo.colore_da;
    ph_cfg_telefono_libera(t);
    return da;
}

/* Aspetta (con scadenza) che i salvataggi siano arrivati a n e che il file del telefono abbia lo sfondo `da`. */
static void salvato_fino_a(int n, const char *seriale, uint32_t da)
{
    ASPETTA(atomic_load(&sv_prova_profili_salvati) >= n && su_disco(seriale) == da, 6000);
    CONTROLLA(atomic_load(&sv_prova_profili_salvati) == n && su_disco(seriale) == da);
}

int main(void)
{
    char *tmp = g_dir_make_tmp("yasde-prova-XXXXXX", NULL);
    CONTROLLA(tmp != NULL);
    g_setenv("XDG_CONFIG_HOME", tmp, TRUE);
    g_setenv("XDG_CACHE_HOME", tmp, TRUE);
    ph_lingua_imposta(PH_LINGUA_IT);
    ph_shell_segna_thread_gtk();
    sv_prova_evento_gestito = su_gestito;

    PhCfgPreferenze pref;
    ph_cfg_preferenze_predefinite(&pref);
    PhErrore e = {{0}};
    finti.connesso = false;
    S = ph_ossatura_servizi_veri(&pref, true, &e);
    CONTROLLA(S != NULL);
    if (S == NULL)
        return 1;
    ph_srv_ascolta(S, PH_SRV_EV_PROFILO, su_profilo, NULL);
    /* Le preferenze iniziali arrivano al thread GTK con un PH_SRV_EV_PROFILO (PUB_PREFERENZE): prima di misurare. */
    ASPETTA(ev_profilo >= 1, 4000);
    CONTROLLA(ev_profilo == 1);
    PhCfgSfondo sfondo_tema = sfondo(0x100000);
    ph_ossatura_servizi_tema_sfondo(S, &sfondo_tema);

    /* (c) Primo telefono (SER0); nella finestra arriva un clic per un ALTRO telefono: scartato, nulla applicato, nessun
     * salvataggio; e' anche la misura degli eventi di profilo di un arrivo normale. */
    PhCfgSfondo altro = sfondo(0x200000);
    int ev0 = ev_profilo;
    arriva_trattenuto();
    CONTROLLA(in_arrivo() == 1);
    CONTROLLA(!ph_ossatura_servizi_sfondo_telefono(S, SER9, &altro)); /* in viaggio: in attesa, per SER9 */
    CONTROLLA(attesa_presente());
    ASPETTA(in_arrivo() == 0, 6000);
    CONTROLLA(in_arrivo() == 0 && !attesa_presente()); /* l'arrivo di SER0 ha scartato l'attesa di SER9 */
    CONTROLLA(ph_srv_profilo(S)->sfondo.colore_da == 0x100000); /* il profilo e' quello del telefono nuovo col tema */
    ASPETTA(ev_profilo > ev0, 4000);
    int per_arrivo = ev_profilo - ev0; /* eventi di un arrivo senza clic */
    CONTROLLA(per_arrivo >= 1);
    CONTROLLA(atomic_load(&sv_prova_profili_salvati) == 0);

    /* (a) Un altro telefono (SER1, mai visto) arriva e il clic cade nella finestra. */
    PhCfgSfondo a = sfondo(0x300000);
    parte();
    atomic_store(&finti.altro_seriale, true);
    ev0 = ev_profilo;
    arriva_trattenuto();
    CONTROLLA(in_arrivo() == 1);
    CONTROLLA(!ph_ossatura_servizi_sfondo_telefono(S, SER1, &a));
    ASPETTA(in_arrivo() == 0, 6000);
    CONTROLLA(ph_srv_profilo(S)->sfondo.colore_da == 0x300000 && ph_srv_profilo(S)->sfondo.colore_a == 0x300001);
    ASPETTA(ev_profilo >= ev0 + per_arrivo + 1, 4000);
    CONTROLLA(ev_profilo == ev0 + per_arrivo + 1); /* un evento in piu' */
    CONTROLLA(!attesa_presente());
    salvato_fino_a(1, SER1, 0x300000); /* UNA volta */
    /* L'utente cambia lo sfondo e lo salva; la riconnessione dello stesso telefono NON riapplica il tema. */
    ph_srv_profilo(S)->sfondo = sfondo(0x400000);
    ph_srv_profilo_salva(S);
    salvato_fino_a(2, SER1, 0x400000);
    parte();
    ev0 = ev_profilo;
    arriva();
    ASPETTA(in_arrivo() == 0, 6000);
    CONTROLLA(ph_srv_profilo(S)->sfondo.colore_da == 0x400000);
    ASPETTA(ev_profilo > ev0, 4000);
    CONTROLLA(ev_profilo - ev0 == per_arrivo && atomic_load(&sv_prova_profili_salvati) == 2);

    /* (b) Riconnessione dello STESSO telefono (SER1, profilo gia' caricato) con il clic mentre il nuovo e' in viaggio:
     * "caricato" vorrebbe dire scrivere sul profilo vecchio, che il nuovo sostituisce: invece e' in attesa. */
    PhCfgSfondo b = sfondo(0x500000);
    parte();
    ev0 = ev_profilo;
    arriva_trattenuto();
    CONTROLLA(in_arrivo() == 1);
    CONTROLLA(!ph_ossatura_servizi_sfondo_telefono(S, SER1, &b));
    ASPETTA(in_arrivo() == 0, 6000);
    CONTROLLA(ph_srv_profilo(S)->sfondo.colore_da == 0x500000);
    ASPETTA(ev_profilo >= ev0 + per_arrivo + 1, 4000);
    CONTROLLA(ev_profilo == ev0 + per_arrivo + 1 && !attesa_presente());
    salvato_fino_a(3, SER1, 0x500000);
    /* A profilo caricato e nulla in viaggio, un clic si scrive subito (true). */
    CONTROLLA(ph_ossatura_servizi_sfondo_telefono(S, SER1, &b));

    /* (e) Arriva un profilo SENZA numero di serie mentre c'e' un'attesa per un telefono voluto (SER0): l'attesa
     * resta e si applica quando arriva il profilo di SER0. */
    PhCfgSfondo e_sf = sfondo(0x600000);
    parte();
    CONTROLLA(!ph_ossatura_servizi_sfondo_telefono(S, SER0, &e_sf)); /* SER0 non e' quello caricato (SER1) */
    CONTROLLA(attesa_presente());
    atomic_store(&finti.seriale_vuoto, true);
    arriva();
    ASPETTA(in_arrivo() == 0, 6000);
    CONTROLLA(in_arrivo() == 0 && attesa_presente());
    parte();
    atomic_store(&finti.seriale_vuoto, false);
    atomic_store(&finti.altro_seriale, false);
    arriva();
    ASPETTA(in_arrivo() == 0 && ph_srv_profilo(S)->sfondo.colore_da == 0x600000, 6000);
    CONTROLLA(ph_srv_profilo(S)->sfondo.colore_da == 0x600000 && !attesa_presente());
    salvato_fino_a(4, SER0, 0x600000);

    /* (d) Chiusura dei servizi con un profilo in viaggio (la consegna al thread GTK salta): nessun uso di memoria
     * liberata (ASan), e dopo la liberazione il ciclo si svuota senza incidenti. */
    parte();
    arriva_trattenuto();
    CONTROLLA(!ph_ossatura_servizi_sfondo_telefono(S, SER0, &b));
    ph_servizi_libera(S);
    while (g_main_context_iteration(NULL, FALSE)) {}

    char *cmd = g_strdup_printf("rm -rf '%s'", tmp);
    CONTROLLA(system(cmd) == 0);
    g_free(cmd);
    g_free(tmp);
    if (errori == 0)
        printf("prova_sfondo_attesa_veri: tutto bene\n");
    return errori == 0 ? 0 : 1;
}
