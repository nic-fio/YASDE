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

/* Un riavvio e' in attesa o in corso. */
bool ph_cambio_occupato(PhCambio *c);
/* Quanti riavvii sono arrivati in fondo (per la prova). */
unsigned ph_cambio_riavvii(PhCambio *c);
/* I servizi attuali sono nel modo «collega un altro telefono» e nessun telefono e' ancora
 * collegato. */
bool ph_cambio_modo_altro(PhCambio *c);

#endif
