/* Interno dell'ossatura (non e' un contratto: lo includono solo i file di
 * questa cartella). */
#ifndef PH_SHELL_OSSATURA_H
#define PH_SHELL_OSSATURA_H

#include <gtk/gtk.h>

#include "config/config.h"
#include "logica.h"
#include "shell/shell.h"

/* Il programma YASDE 2.5.1: applicazione GTK a istanza unica, finestra
 * principale F-01, servizi veri, pezzi installati. Torna il codice d'uscita. */
int ph_ossatura_esegui(int argc, char **argv);

/* Installa i pezzi presenti in questa compilazione (pezzi_presenti.h), nell'ordine
 * di pezzi.h. Lo usano il programma e il demo. */
void ph_ossatura_installa_pezzi(PhShell *sh);

/* I servizi veri (servizi_veri.c) sopra collegamento, dati, componente,
 * video, audio, trasferimenti, config. NULL con la frase in e se non sono
 * disponibili in questa compilazione. Thread GTK, dopo che il ciclo
 * principale di GTK e' pronto. pref sono le preferenze lette all'avvio;
 * pref_salvabile = false se il file era illeggibile in modo grave (esito -1 di
 * ph_cfg_preferenze_carica: mai salvare, config.h). */
PhServizi *ph_ossatura_servizi_veri(const PhCfgPreferenze *pref, bool pref_salvabile, PhErrore *e);
/* Come sopra, con il telefono scelto (menu dei telefoni, YASDE 2.4):
 *  - seriale_voluto (NULL o "" = nessuno): il collegamento vale solo per quel
 *    telefono (PhColOpzioni.seriale_voluto, collegamento.h); copiato. Piu' lungo
 *    di PH_CFG_LUN_SERIALE: NULL. Il seriale non entra mai in un log o nei
 *    messaggi d'errore.
 *  - telefono_nuovo: «collega un altro telefono» (PhColOpzioni.telefono_nuovo);
 *    con questo vero seriale_voluto si ignora. I servizi lo pubblicano in
 *    PhSrvCollegamento.telefono_nuovo, VERO in ogni stato per tutta la loro vita.
 * Dopo ph_servizi_libera dei servizi precedenti: due servizi veri vivi insieme
 * non sono previsti.
 * GARANZIA alla chiusura: quando ph_servizi_libera torna, il telefono e' gia' ripristinato anche
 * se ph_col_chiudi ha tornato 1 (nel log resta una riga generica). L'unico a tenere un
 * prestito e' il gestore delle sessioni: sv_chiudi lo aspetta (join) DOPO ph_col_chiudi, lo
 * smontaggio della sessione restituisce il prestito (chiudendo prima ricerche e appunti)
 * prima che il gestore finisca, e l'ultima restituzione di una sessione orfana la distrugge
 * in modo sincrono. */
PhServizi *ph_ossatura_servizi_veri_per(const PhCfgPreferenze *pref, bool pref_salvabile,
                                        const char *seriale_voluto, bool telefono_nuovo, PhErrore *e);
/* Il telefono «attivo» di questi servizi, per segnarlo nel menu e per tornarci:
 * il seriale del telefono collegato (anche se la connessione e' poi caduta), altrimenti
 * quello scelto alla creazione, altrimenti "" (nessuno ancora). Scrive in out (cap
 * byte, sempre terminato); false se s non e' un servizio vero vivo (out = ""). Thread
 * GTK. Il seriale e' un dato personale: chi lo riceve non lo mostra e non lo scrive nei log. */
bool ph_ossatura_servizi_telefono(PhServizi *s, char *out, size_t cap);
/* Lo sfondo del tema in uso, per i servizi veri s: il profilo di un telefono MAI VISTO (nessun file)
 * parte con questo invece dello sfondo fisso (PIANO §11.3). Alla creazione i servizi lo prendono dal
 * tema delle preferenze; questa lo aggiorna quando il tema cambia. Thread GTK. Non fa nulla se s non e'
 * un servizio vero vivo. */
void ph_ossatura_servizi_tema_sfondo(PhServizi *s, const PhCfgSfondo *sfondo);
/* Lo sfondo di un tema scelto per il telefono `seriale` (quello in uso). true: il suo profilo e' gia'
 * caricato, chi chiama lo scrive subito (ph_srv_profilo + ph_srv_profilo_salva). false: il profilo non
 * e' ancora arrivato (o i servizi non sono veri): lo sfondo resta in attesa, legato a quel telefono, e i
 * servizi lo assegnano al profilo appena arriva, lo salvano e il desktop lo riceve con il profilo;
 * l'ultima chiamata vince, un altro telefono non lo riceve mai, non sopravvive ai servizi. Thread GTK. */
bool ph_ossatura_servizi_sfondo_telefono(PhServizi *s, const char *seriale, const PhCfgSfondo *sfondo);

/* ---- Finestra principale (finestra.c) ------------------------------------
 * La finestra host F-01 con la radice della shell dentro, il pulsante di
 * schermo intero (F11), la striscia da 6 px in schermo intero, il velo di
 * blocco / connessione (velo.c) e lo stato host (visibile, schermo intero)
 * verso la shell. app puo' essere NULL (demo: finestra semplice). Non la
 * presenta. Thread GTK. */
GtkWindow *ph_finestra_nuova(GtkApplication *app, PhShell *sh);
/* Da chiamare prima di ph_shell_libera: la finestra smette di parlare con la
 * shell (la finestra puo' restare viva ancora un poco). */
void ph_finestra_distacca(GtkWindow *win);

/* Menu dei telefoni nella barra del titolo (a sinistra) e nella striscia dello
 * schermo intero (YASDE 2.4). Le funzioni sono dell'ossatura (cambio.c); thread GTK.
 *  elenca: a OGNI apertura del menu riempie *m (rilegge telefoni.toml, segna l'attivo);
 *  scegli: un clic su una voce di telefono; indice = PhVoceTelefono.indice di m;
 *  altro: un clic su «Connect another phone».
 * scegli e altro girano DENTRO un gestore di clic: non devono fare nulla di pesante (il
 * riavvio parte da un giro successivo). Il menu e' un GtkPopover (superficie propria:
 * i popup della shell vivono sotto il velo e la scheda di connessione, e il menu serve
 * proprio allora); in schermo intero la striscia non si richiude finche' e' aperto. */
typedef struct {
    void (*elenca)(void *utente, PhMenuTelefoni *m);
    void (*scegli)(void *utente, size_t indice);
    void (*altro)(void *utente);
    /* Temi (PIANO §11, fase 2; facoltativi, ma o tutti e due o nessuno): sotto i telefoni, un
     * separatore, l'intestazione «Theme» e l'elenco.
     *  elenca_temi: a OGNI apertura riempie *m (rilegge la cartella dei temi, segna quello in uso);
     *  tema: un clic su un tema; indice = PhVoceTema.indice di m. Come scegli, gira dentro un
     *    gestore di clic: niente di pesante. Il menu dei temi c'e' anche senza telefoni.
     * Oltre PH_FINESTRA_MENU_TEMI_ALTEZZA pixel l'elenco dei temi scorre (il menu non esce dallo
     * schermo). */
    void (*elenca_temi)(void *utente, PhMenuTemi *m);
    void (*tema)(void *utente, size_t indice);
    /* Importa un tema (PIANO §11.9): sotto l'elenco dei temi la voce «Import theme…» (c'e' se importa non
     * e' NULL). Il clic chiude il menu e apre il selettore di file del sistema (modale sulla finestra host,
     * annullabile: la risposta puo' arrivare dopo un riavvio o la chiusura e non tocca nulla di liberato);
     * scelto un file, importa(utente, percorso) gira sul thread GTK e non deve fare lavoro pesante (la
     * lettura va in un thread di lavoro); percorso e' NULL se il file scelto non ha un percorso locale (chi riceve
     * lo dice all'utente). Annullare il selettore non chiama nulla. */
    void (*importa)(void *utente, const char *percorso);
    void *utente;
} PhFinestraMenu;
#define PH_FINESTRA_MENU_TEMI_ALTEZZA 220
/* NULL (o funzioni mancanti) toglie i pulsanti: all'inizio non ci sono (demo). */
void ph_finestra_imposta_menu(GtkWindow *win, const PhFinestraMenu *menu);
/* Chiude il menu se e' aperto (prima di una chiusura che ferma il thread GTK). */
void ph_finestra_chiudi_menu(GtkWindow *win);
/* Dopo un riavvio: la finestra resta viva, la shell e' nuova (dopo ph_finestra_distacca e
 * ph_shell_libera). Rimette radice, velo, scheda di connessione e striscia (menu compreso),
 * ricollega lo stato host e ricomunica alla shell nuova schermo intero e visibilita'. */
void ph_finestra_riattacca(GtkWindow *win, PhShell *sh);
/* Solo per le prove: finge lo schermo intero (lo schermo virtuale di prova non lo da'):
 * da qui la finestra si comporta come se lo fosse (striscia, barra, stato host). */
void ph_finestra_prova_intero(GtkWindow *win, bool intero);

/* La funzione di annullamento della scheda di connessione (modo «altro telefono»):
 * ph_connessione_imposta_annulla sulla scheda di QUESTA shell. Non fa nulla senza il pezzo
 * connessione. */
void ph_velo_imposta_annulla(PhShell *sh, void (*annulla)(void *utente), void *utente);
/* Solo per le prove: la funzione di annullamento data di recente a questa shell
 * (true se ce n'e' una). */
bool ph_velo_annulla_data(PhShell *sh, void (**annulla)(void *utente), void **utente);
/* Il velo (velo.c): lo mette la finestra in PH_STRATO_VELO. Si libera con la
 * radice. */
void ph_velo_installa(PhShell *sh);

/* LA chiusura ordinata, una funzione sola: la usano il programma (ossatura.c) e
 * demo-ossatura, cosi' il demo prova la sequenza vera. Da chiamare dal thread
 * GTK, anche dentro il segnale close-request:
 *  1. la finestra si nasconde e si distrugge (win puo' essere NULL);
 *  2. ph_shell_libera: distrugge la radice ("destroy" dei pezzi) con shell e
 *     servizi ancora vivi, chiude i flussi;
 *  3. libera_servizi(utente) (puo' essere NULL): i servizi, MAI prima.
 * Dopo ogni passo si svuota la coda dei lavori in sospeso. */
typedef void (*PhOssaturaLiberaServizi)(void *utente);
void ph_ossatura_chiudi(GtkWindow *win, PhShell *sh, PhOssaturaLiberaServizi libera_servizi, void *utente);

/* Allinea gli appunti del PC (GdkClipboard) con quelli del telefono (4.11,
 * appunti.c). Si libera con la radice. */
void ph_appunti_installa(PhShell *sh);
/* Solo per le prove: chi ha messo il contenuto (gdk_clipboard_is_local; una prova non sa fare
 * una copia «di un altro programma») e le letture degli appunti ancora in corso. */
extern gboolean (*ph_appunti_prova_locale)(GdkClipboard *cb);
extern unsigned ph_appunti_prova_letture;

#endif
