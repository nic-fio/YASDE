/* Cambio di telefono (YASDE 2.4): chi possiede servizi, shell e finestra principale e sa
 * RIAVVIARLI verso un altro telefono dentro lo stesso processo. Interno al pezzo
 * shell-ossatura; lo usano il programma (ossatura.c) e la prova (prova_cambio.c).
 *
 * Il cambio NON e' «dal vivo»: si chiude tutto lo stato come all'uscita (il primo telefono
 * torna com'era, con il ripristino gia' provato) e si riparte come all'avvio verso il
 * telefono scelto, tenendo viva la GtkWindow (distruggerla farebbe terminare la
 * GtkApplication). Ordine di un riavvio (sempre da un giro idle del ciclo principale, mai da
 * un gestore di clic):
 *   1. il menu si chiude; le preferenze CORRENTI dei servizi vecchi si copiano qui;
 *   2. ph_finestra_distacca, ph_shell_libera (i flussi si chiudono), coda svuotata;
 *   3. servizi_libera: torna solo a chiusura finita, quindi il telefono vecchio e' gia'
 *      ripristinato PRIMA che il nuovo si colleghi; coda svuotata;
 *   4. servizi_crea per il telefono scelto; ph_shell_nuova; ph_finestra_riattacca; installa.
 * Se servizi_crea fallisce: nuovo tentativo in modo normale (come all'avvio); se fallisce
 * anche quello, messaggio generico su stderr e ops.esci (chiusura ordinata dell'app).
 * Durante il riavvio il thread GTK resta fermo qualche secondo (servizi_libera): accettato.
 *
 * Tutto dal thread GTK. Il seriale e' un dato personale: resta qui dentro, mai in un log. */
#ifndef PH_OSSATURA_CAMBIO_H
#define PH_OSSATURA_CAMBIO_H

#include <gtk/gtk.h>

#include "config/config.h"
#include "logica.h"
#include "shell/servizi_backend.h"
#include "shell/shell.h"

typedef struct {
    /* Crea i servizi per il telefono scelto (seriale NULL = modo normale, come all'avvio;
     * nuovo = «collega un altro telefono»). NULL con la frase in e se non riesce. */
    PhServizi *(*servizi_crea)(void *utente, const PhCfgPreferenze *pref, const char *seriale, bool nuovo,
                               PhErrore *e);
    /* Libera i servizi; torna solo a chiusura finita (come ph_servizi_libera). */
    void (*servizi_libera)(void *utente, PhServizi *s);
    /* Telefono attivo o voluto di s ("" = nessuno ancora). false = non lo sa (out = ""). */
    bool (*telefono_attivo)(void *utente, PhServizi *s, char *out, size_t cap);
    /* Installa i pezzi (e gli appunti) su una shell nuova. */
    void (*installa)(void *utente, PhShell *sh);
    /* Elenco dei telefoni abbinati; NULL = ph_cfg_telefoni_carica. 0 riuscito, < 0 errore. */
    int (*elenco)(void *utente, PhCfgTelefoni *t);
    /* Comunica ai servizi lo sfondo del tema in uso, per il profilo di un telefono mai visto
     * (PIANO §11.3). NULL = niente. Thread GTK. */
    void (*tema_servizi)(void *utente, PhServizi *s, const PhCfgSfondo *sfondo);
    /* Sfondo del tema per il telefono in uso `seriale` (ph_ossatura_servizi_sfondo_telefono): true =
     * scrivilo subito nel profilo; false = e' in attesa del profilo, ci pensano i servizi. NULL = true. */
    bool (*sfondo_telefono)(void *utente, PhServizi *s, const char *seriale, const PhCfgSfondo *sfondo);
    /* Non si riesce a continuare (nessun servizio si crea piu'): l'app deve chiudersi. */
    void (*esci)(void *utente);
    void *utente;
} PhCambioOps;

typedef struct PhCambio PhCambio;

/* app puo' essere NULL (prova). pref: le preferenze di partenza (copiate; il cambio le tiene
 * aggiornate con quelle correnti a ogni riavvio). */
PhCambio *ph_cambio_nuovo(GtkApplication *app, const PhCfgPreferenze *pref, const PhCambioOps *ops);
/* Crea servizi (modo normale), shell, finestra (non la presenta), menu e pezzi.
 * false con la frase in e: niente resta in piedi. */
bool ph_cambio_avvia(PhCambio *c, PhErrore *e);
/* La finestra principale (NULL se distrutta). */
GtkWindow *ph_cambio_finestra(PhCambio *c);
PhServizi *ph_cambio_servizi(PhCambio *c);
PhShell *ph_cambio_shell(PhCambio *c);

/* LA chiusura vera, una volta sola (la stessa sequenza di ph_ossatura_chiudi). Se arriva
 * DURANTE un riavvio si ricorda e parte appena il riavvio e' finito (la finestra resta com'e'
 * fino ad allora); se un riavvio e' solo in attesa, lo annulla. */
void ph_cambio_chiudi(PhCambio *c);
/* Dopo ph_cambio_chiudi (o senza avvio). */
void ph_cambio_libera(PhCambio *c);

/* Le tre richieste del menu e della scheda di connessione (le stesse funzioni che i pulsanti
 * chiamano; qui per la prova). Non fanno nulla di pesante: al piu' mettono in coda un riavvio
 * da un giro idle. Una richiesta mentre un riavvio e' in attesa o in corso si ignora.
 *  scegli: indice nell'elenco letto all'ultima apertura del menu (PhVoceTelefono.indice);
 *    scegliere il telefono gia' attivo non fa nulla;
 *  altro: «Connect another phone» (inattiva senza telefoni abbinati e gia' in quel modo);
 *  annulla: «Cancel» della scheda: riavvio verso il telefono di prima (nessuno: avvio normale);
 *    regge la seconda chiamata. */
void ph_cambio_scegli(PhCambio *c, size_t indice);
void ph_cambio_altro(PhCambio *c);
void ph_cambio_annulla(PhCambio *c);
/* Riempie il menu come all'apertura (rilegge l'elenco e lo tiene per ph_cambio_scegli). */
void ph_cambio_menu_elenca(PhCambio *c, PhMenuTelefoni *m);

/* ---- Temi (PIANO §11, fase 2) ---------------------------------------------------------
 * Il tema in uso e' pref.tema (id). All'avvio e dopo ogni riavvio si carica e si applica PRIMA che
 * la finestra si veda (id sparito = predefinito, senza errori a schermo); l'avvio NON tocca lo
 * sfondo dei telefoni. Una scelta dal menu:
 *  a) l'aspetto cambia subito (ph_shell_tema_applica);
 *  b) l'id va nelle preferenze correnti dei servizi e si salva con ph_srv_preferenze_salva: UN solo
 *     scrittore (la coda dei servizi, fuori dal thread GTK, con i suoi controlli e il suo registro
 *     degli errori); se il salvataggio fallisce il tema resta applicato per la sessione;
 *  c) se un telefono e' in uso (telefono_attivo non vuoto) e il suo profilo e' gia' caricato, il profilo
 *     prende lo sfondo del tema (ph_srv_profilo + ph_srv_profilo_salva: lo stesso percorso di «Change
 *     wallpaper…») e la shell emette PH_SHELL_EV_SFONDO perche' il desktop lo riapplichi. Se il profilo non
 *     e' ancora arrivato lo sfondo resta in attesa nei servizi (ops.sfondo_telefono) e vale per quel
 *     telefono appena arriva. Nessun telefono in uso: solo a) e b).
 * Il clic non fa lavoro: mette in coda un giro idle (l'ultima scelta vince; durante un riavvio la
 * scelta aspetta che sia finito). */
/* Riempie il menu dei temi come all'apertura (rilegge la cartella e tiene l'elenco per ph_cambio_tema). */
void ph_cambio_menu_temi_elenca(PhCambio *c, PhMenuTemi *m);
/* Un clic sul tema indice dell'elenco mostrato nel menu. */
void ph_cambio_tema(PhCambio *c, size_t indice);
/* Importa un tema da un file scelto dall'utente (menu «Import theme…», PIANO §11.9): la lettura (al
 * massimo 64 KiB + 1 byte, solo file normali), il controllo e la scrittura in <config>/themes/<id>.toml
 * stanno in un thread di lavoro (ph_ossatura_tema_importa_file), mai nel clic. A riuscita: avviso
 * «Theme imported» e il tema si applica come una scelta dal menu (ph_cambio_tema: aspetto, preferenza
 * salvata dai servizi, sfondo del telefono in uso con le sue regole di attesa). Non valido: avviso, nulla
 * scritto, nulla applicato; scrittura fallita: avviso, nulla applicato. La risposta puo' arrivare dopo un
 * riavvio (vale lo stesso) o dopo la chiusura (ph_cambio_chiudi / ph_cambio_libera la annullano: nessuna
 * callback tocca piu' il PhCambio). */
void ph_cambio_importa(PhCambio *c, const char *percorso);
/* Solo per le prove: chiamata dal thread di lavoro con fase 0 prima di cominciare l'importazione (puo' tenerlo
 * fermo) e con fase 1 dopo aver messo in coda la risposta. */
extern void (*ph_cambio_prova_lavoro)(int fase);
/* Solo per le prove: risposte di importazione arrivate al thread GTK (anche quelle annullate). */
extern unsigned ph_cambio_prova_risposte;
/* Importazioni in corso (per la prova). */
unsigned ph_cambio_importa_in_corso(PhCambio *c);
/* Id del tema in uso (mai NULL; vale fino alla prossima chiamata che lo cambia). */
const char *ph_cambio_tema_corrente(PhCambio *c);
/* Una scelta di tema e' in attesa o in corso (per la prova). */
bool ph_cambio_tema_in_attesa(PhCambio *c);

/* Un riavvio e' in attesa o in corso. */
bool ph_cambio_occupato(PhCambio *c);
/* Quanti riavvii sono arrivati in fondo (per la prova). */
unsigned ph_cambio_riavvii(PhCambio *c);
/* I servizi attuali sono nel modo «collega un altro telefono» e nessun telefono e' ancora
 * collegato. */
bool ph_cambio_modo_altro(PhCambio *c);

#endif
