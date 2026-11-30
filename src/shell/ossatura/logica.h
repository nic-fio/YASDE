/* Logica pura dell'ossatura (nessun widget, nessun thread, nessun telefono):
 * si prova senza schermo (prova_ossatura.c). Interno al pezzo shell-ossatura. */
#ifndef PH_OSSATURA_LOGICA_H
#define PH_OSSATURA_LOGICA_H

#include <gdk/gdk.h>
#include <stdbool.h>
#include <stddef.h>

#include "config/config.h"
#include "config/tema.h"
#include "shell/servizi.h"

/* 1 se in questa compilazione ci sono tutti i pezzi sotto (meson.build). */
#ifndef PH_OSSATURA_SERVIZI_VERI
#define PH_OSSATURA_SERVIZI_VERI 0
#endif

/* ---- Velo (4.8) ---------------------------------------------------------- */
typedef struct {
    bool lucchetto;      /* icona del lucchetto sopra il titolo */
    const char *titolo;  /* gia' tradotto */
    const char *testo;   /* testo fisso (solo BLOCCATO), altrimenti NULL */
    bool mostra_motivo;  /* sotto il titolo la frase del collegamento */
    bool pulsante;       /* "Riconnetti ora" */
} PhVeloContenuto;

/* true se in questo stato il velo e' visibile (e riempie *c). COLLEGATO e
 * CHIUSO: nascosto. */
bool ph_velo_contenuto(PhSrvStato stato, PhVeloContenuto *c);
/* Come sopra dalla fotografia intera: con schermo_spento (COLLEGATO o
 * BLOCCATO) il velo e' quello del blocco. */
bool ph_velo_contenuto_per(const PhSrvCollegamento *col, PhVeloContenuto *c);

/* ---- Che cosa copre la shell secondo lo stato (prima connessione, velo) ------
 * Una sola cosa alla volta in PH_STRATO_VELO: la schermata della prima
 * connessione (ph_shell_connessione_da_mostrare: NON_ABBINATO sempre; CERCO e
 * PERSO solo se in questa esecuzione non c'e' mai stato un collegamento),
 * altrimenti il velo di 4.8 (blocco, connessione persa DOPO il primo collegamento,
 * e senza la schermata anche CERCO e NON_ABBINATO), altrimenti niente.
 * COLLEGAMENTO e PERSO dopo il primo collegamento convivono cosi': la schermata
 * e' solo per l'inizio e per l'abbinamento perso/revocato, il velo per tutto il resto. */
typedef enum { PH_VISTA_NESSUNA = 0, PH_VISTA_VELO, PH_VISTA_CONNESSIONE } PhVista;
PhVista ph_ossatura_vista(const PhSrvCollegamento *col, bool collegato_in_sessione, bool ha_connessione);

/* ---- Finestra host (4.14) ------------------------------------------------ */
/* Lo stato della GdkToplevel (GdkToplevelState) dice se lo schermo del PC
 * mostra la finestra: minimizzata o sospesa = non visibile (su Wayland la
 * sospensione e' l'unico segnale). */
bool ph_host_visibile_da_stato(unsigned stato_toplevel);

/* ---- Comando di shell per creare una cartella sul telefono ---------------
 * "mkdir '<percorso>'" con il percorso tra apici singoli: un apice dentro il
 * percorso diventa '\'' , quindi nessun carattere puo' uscire dagli apici.
 * 0 riuscito; -1 se il percorso e' vuoto o non entra in capacita. */
int ph_ossatura_comando_mkdir(const char *percorso, char *out, size_t capacita);

/* ---- Macchina di un flusso video ------------------------------------------
 * Tiene la regola «un flusso persa la connessione diventa PERSO, al ritorno
 * si riapre da solo e si dice RIPRESO». Funzione pura: chi la usa (sv_flussi.c)
 * la chiama con il lucchetto del flusso preso. */
typedef enum {
    PH_FL_APRENDO = 0, /* un lavoro di apertura e' in coda o in corso */
    PH_FL_ATTIVO,
    PH_FL_PERSO,       /* senza connessione: aspetta la sessione nuova */
    PH_FL_MORTO,       /* errore del codificatore o apertura fallita: non riparte */
} PhFlStato;

typedef enum {
    PH_FL_EV_SESSIONE_PERSA = 0, /* la sessione e' caduta (o si chiude) */
    PH_FL_EV_SESSIONE_NUOVA,     /* c'e' una sessione buona */
    PH_FL_EV_APERTO,             /* il lavoro ha aperto la sessione video */
    PH_FL_EV_APERTO_SENZA_SESSIONE, /* il lavoro non ha trovato (o ha perso) la sessione */
    PH_FL_EV_APERTO_FALLITO,     /* il telefono ha rifiutato l'apertura con la connessione viva */
    PH_FL_EV_CODIFICATORE,       /* VIDEO_EVENTO 4: la sessione e' morta */
} PhFlEvento;

typedef struct {
    PhFlStato stato;         /* stato dopo l'evento */
    bool ha_avviso;
    PhSrvFlussoEvento avviso;/* avviso per la shell, se ha_avviso */
    bool riapri;             /* mettere in coda un lavoro di apertura */
} PhFlPasso;

/* gia_aperto: il flusso e' gia' stato aperto almeno una volta (la seconda e'
 * una ripresa: RIPRESO invece di APERTO). */
PhFlPasso ph_fl_passo(PhFlStato stato, PhFlEvento ev, bool gia_aperto);

/* Misura del flusso per lo specchio (nessuna misura dalla shell): schermo del
 * telefono portato a multipli di 8 dentro 64..2560, senza deformarlo. */
void ph_ossatura_misura_specchio(int schermo_w, int schermo_h, int *w, int *h);

#if PH_OSSATURA_SERVIZI_VERI
#include "collegamento/collegamento.h"
#include "dati/dati.h"
#include "file/file.h"

/* Esito di file.h -> esito dei servizi. */
PhSrvEsito ph_ossatura_esito_file(PhFileEsito e);
/* Stato del collegamento -> stato dei servizi. */
PhSrvStato ph_ossatura_stato_da_collegamento(PhColStato s);
/* Avviso del collegamento -> fotografia dei servizi (nessun seriale, nessun
 * indirizzo: solo modello, misure e densita'). */
void ph_ossatura_collegamento_da_avviso(const PhColAvviso *a, PhSrvCollegamento *c);
/* Stato del telefono (dati.h) -> fotografia dei servizi (resta com'e' il
 * pannello). */
void ph_ossatura_telefono_da_stato(const PhDatiStato *s, PhSrvTelefono *t);
/* Motivo del rifiuto di PANNELLO_IMPOSTA dalla frase del telefono (il
 * protocollo 2.9 non ha un codice: le frasi sono quelle di
 * telefono/pannello/it/yasde/Pannello.java e NascostePannello.java; il
 * riconoscimento sta in UN punto solo, ph_ossatura_esito_pannello). */
PhSrvPannelloEsito ph_ossatura_esito_pannello(const char *frase);
/* Corpo di PANNELLO_EVENTO (0x6e): aggiorna acceso e in_mano. false se il
 * corpo e' troppo corto. */
bool ph_ossatura_pannello_da_evento(const unsigned char *corpo, size_t n, PhSrvTelefono *t);
/* Corpo dell'OK di PANNELLO_STATO (0x61). */
bool ph_ossatura_pannello_da_stato(const unsigned char *corpo, size_t n, PhSrvTelefono *t);
#endif

/* ---- Menu dei telefoni (YASDE 2.4) ---------------------------------------
 * L'elenco che il menu mostra, dai telefoni abbinati (telefoni.toml). Per
 * ogni voce: il NOME (mai il numero di serie, che e' un dato personale), un
 * segno se e' il telefono attivo, e l'indice nell'elenco di partenza (chi
 * riceve il clic lo ritrova li'). Due telefoni con lo stesso nome: il secondo
 * prende « (2)», il terzo « (3)», ecc. Un nome vuoto diventa nome_vuoto (gia'
 * tradotto). Il nome arriva dal telefono: i caratteri di controllo diventano
 * spazi e il testo e' reso UTF-8 valido.
 *  attivo: seriale del telefono attivo ("" o NULL = nessuno).
 *  modo_altro: l'utente ha scelto «Connect another phone» e il nuovo telefono
 *    non e' ancora collegato: nessuno e' attivo e quella voce e' inattiva. */
typedef struct {
    char etichetta[PH_CFG_LUN_NOME * 2 + 16];
    bool attivo;
    size_t indice;
} PhVoceTelefono;

typedef struct {
    PhVoceTelefono voci[PH_CFG_MAX_TELEFONI];
    size_t n;
    bool altro_attiva; /* «Connect another phone» si puo' scegliere */
} PhMenuTelefoni;

void ph_ossatura_menu_telefoni(const PhCfgTelefoni *t, const char *attivo, bool modo_altro,
                               const char *nome_vuoto, PhMenuTelefoni *m);

/* ---- Menu dei temi (PIANO §11, fase 2) -----------------------------------
 * L'elenco dei temi per il menu (ph_tema_elenca, riletto a ogni apertura): per ogni voce il NOME
 * (arriva da un file dell'utente: caratteri di controllo e di direzione diventano spazi, UTF-8
 * reso valido, tagliato a un confine di carattere, come i nomi dei telefoni), un segno se e' il
 * tema in uso e l'indice nell'elenco di partenza. Un nome che resta vuoto prende nome_vuoto
 * (gia' tradotto). attivo: id del tema in uso ("" o NULL = nessuno). Si fermano a PH_TEMA_MAX. */
typedef struct {
    char etichetta[PH_TEMA_LUN_NOME * 2 + 16];
    bool attivo;
    size_t indice;
} PhVoceTema;

typedef struct {
    PhVoceTema voci[PH_TEMA_MAX];
    size_t n;
} PhMenuTemi;

void ph_ossatura_menu_temi(const PhTemaVoce *voci, size_t n, const char *attivo, const char *nome_vuoto,
                           PhMenuTemi *m);

/* ---- Profilo di un telefono senza file ---------------------------------
 * Un telefono mai visto (nessun profilo salvato) parte con lo sfondo del tema in uso invece di
 * quello fisso; uno col profilo salvato tiene il suo. esisteva: il file del profilo c'era prima
 * della lettura. sfondo_tema NULL = non si conosce un tema: nulla cambia. */
void ph_ossatura_profilo_sfondo_iniziale(PhCfgTelefono *p, bool esisteva, const PhCfgSfondo *sfondo_tema);

/* ---- Importazione di un tema da file (PIANO §11.9) ------------------------
 * Legge il file (file normale, al massimo PH_TEMA_MAX_FILE + 1 byte letti) e lo passa a ph_tema_importa
 * (config/tema.h: controllo, id dal nome del file, scrittura sicura, sostituzione). Blocca: da un thread
 * di lavoro. 0 riuscito (id_out: PH_TEMA_LUN_ID byte); -1 non e' un tema valido (o illeggibile, non e' un
 * file normale, troppo grande): nulla scritto; -2 scrittura fallita. */
/* Lettura limitata con distinzione fra fine del file e errore: legge con `leggi` (come read: byte letti, 0 =
 * fine, < 0 = errore con errno; EINTR si ritenta) fino a cap byte. 0 = fine del file o cap raggiunto (*letti =
 * quanti); -1 = errore di lettura (*letti = quelli arrivati prima, da NON usare). */
typedef ssize_t (*PhLetturaFn)(void *utente, void *buf, size_t n);
int ph_ossatura_leggi_limitato(PhLetturaFn leggi, void *utente, char *buf, size_t cap, size_t *letti);
int ph_ossatura_tema_importa_file(const char *percorso, char *id_out, PhErrore *e);

/* ---- Sfondo del tema in attesa del profilo del telefono ------------------
 * Un tema scelto quando il telefono in uso e' gia' deciso ma il suo profilo non e' ancora arrivato:
 * lo sfondo si tiene da parte, legato a QUEL telefono, e si assegna al profilo appena arriva.
 * Un solo posto (l'ultima scelta vince); mai su un altro telefono; non si salva su disco (muore
 * con i servizi). Funzioni pure: le chiama servizi_veri.c con il suo lucchetto. */
typedef struct {
    bool attesa;
    char seriale[PH_CFG_LUN_SERIALE];
    PhCfgSfondo sfondo;
} PhSfondoAttesa;

/* Chiede lo sfondo per il telefono `seriale`. caricato = seriale del profilo caricato ora ("" =
 * nessuno). true = e' gia' il suo profilo: scrivere SUBITO (nessuna attesa resta); false = tenuto da
 * parte (sostituisce un'attesa precedente, anche di un altro telefono), oppure seriale vuoto
 * (nessun telefono: l'attesa si toglie). */
bool ph_sfondo_attesa_chiedi(PhSfondoAttesa *a, const char *caricato, const char *seriale,
                             const PhCfgSfondo *sfondo);
/* Arriva il profilo di `arrivato`. L'attesa si toglie SEMPRE; true (e *out = lo sfondo) solo se era
 * per quel telefono. */
bool ph_sfondo_attesa_profilo(PhSfondoAttesa *a, const char *arrivato, PhCfgSfondo *out);

/* Scala per GDK_DPI_SCALE: sempre col punto decimale, qualunque sia la lingua
 * del PC (con la virgola GDK leggerebbe «1,25» come 1). */
void ph_ossatura_scala_testo(double scala, char *out, size_t cap);

#endif
