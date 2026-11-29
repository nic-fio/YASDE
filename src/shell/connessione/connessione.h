/* CONTRATTO del pezzo shell-connessione (prima connessione): la schermata che
 * l'utente vede quando non c'e' ancora un telefono abbinato o collegato.
 * Header di contratto: lo scrive chi coordina, lo include l'ossatura; chi
 * scrive il pezzo lo realizza e non lo modifica. Vedi COMPITO.md (stessa
 * cartella) e src/shell/CONTRATTI.md §15.
 *
 * Quando mostrarla lo decide l'ossatura con ph_shell_connessione_da_mostrare
 * (shell.h). Tutto dal thread GTK. */
#ifndef PH_SHELL_CONNESSIONE_H
#define PH_SHELL_CONNESSIONE_H

#include <gtk/gtk.h>

#include "shell/shell.h"

/* Crea la schermata: un widget a tutta area (halign/valign FILL), opaco, da
 * aggiungere dall'ossatura a PH_STRATO_VELO (al posto del velo, mai insieme).
 * Si aggiorna da sola ascoltando PH_SRV_EV_COLLEGAMENTO; carica il proprio CSS.
 * Ogni ascolto e ogni richiesta in corso (ph_srv_abbina) si chiudono nel suo
 * dispose: dopo, nessuna funzione di ritorno la tocca piu'. Non chiama mai
 * gtk_widget_set_visible su se' stessa: mostrarla o nasconderla e' dell'ossatura.
 * Quando torna visibile riparte dallo stato attuale (campo del codice vuoto). */
GtkWidget *ph_connessione_nuova(PhShell *sh);

/* Aggiunta il 29 nov 2026 (YASDE 2.4, menu dei telefoni). Quando il
 * collegamento e' nel modo «collega un altro telefono»
 * (PhSrvCollegamento.telefono_nuovo) la scheda non dice mai «cerco il telefono
 * gia' abbinato»: mostra le istruzioni per abbinarne uno nuovo (titolo
 * «Connect another phone») o il campo del codice, e un pulsante «Cancel».
 * Il pulsante c'e' SOLO se telefono_nuovo e' vero e qui e' stata data una
 * funzione; al clic la scheda annulla la propria richiesta in corso
 * (ph_srv_abbina), disattiva i comandi e chiama annulla(utente) una volta sola
 * (thread GTK, da un gestore di clic: chi la riceve puo' distruggere la scheda,
 * ma solo da un giro successivo del ciclo principale, non dentro la chiamata).
 * annulla NULL toglie il pulsante. Dopo il dispose della scheda la funzione non
 * viene piu' chiamata.
 * Dopo il clic i comandi restano spenti solo finche' l'annullamento non e'
 * compiuto: tornano attivi appena il collegamento pubblica uno stato con
 * telefono_nuovo falso, oppure quando si richiama questa funzione (che
 * riattiva anche «Cancel»: serve a chi non e' riuscito a tornare al telefono
 * di prima), oppure quando la scheda viene nascosta e rimostrata. Mai una
 * scheda visibile con tutto spento per sempre. */
void ph_connessione_imposta_annulla(GtkWidget *scheda, void (*annulla)(void *utente), void *utente);

#endif
