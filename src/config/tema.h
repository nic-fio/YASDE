/* Temi dell'aspetto (PIANO.md §11). CONTRATTO del pezzo `config`.
 *
 * Un tema e' un file TOML: un nome, lo sfondo del desktop (sfumatura) e un
 * elenco di colori con nome. I temi di fabbrica sono DENTRO il programma (testo
 * TOML compilato, stesso formato dei file dell'utente): "default" (l'aspetto di
 * sempre), "electric-blue", "electric-blue-dark". Quelli dell'utente sono i
 * file <cartella config>/themes/<id>.toml; la cartella non viene mai creata.
 *
 * Formato del file (chiavi in inglese: le vede l'utente):
 *   name = "Electric Blue"            obbligatorio, 1-63 byte, UTF-8
 *   [wallpaper]
 *   from = "#030c1a"                  colori "#rrggbb"
 *   to = "#0b3d6b"
 *   direction = "diagonal"            diagonal | vertical | horizontal | diagonal-reverse
 *   [dark]   colori delle superfici scure (radice, barra, widget)
 *   [light]  colori delle superfici "chiare" (drawer, pannelli, menu, dialoghi)
 *   [window] colori della cornice delle finestre delle app (anche gli alone e il colore delle ombre)
 *   [shell]  colori della radice della shell (titoli della finestra host, velo, filo e alone della barra)
 *   [bar]    fondi della barra: `fill` (senza sfocatura dietro) e `fill-blur` (con la sfocatura)
 *   chiave = "#rrggbb" oppure "#rrggbbaa" (aa = opacita')
 * L'elenco delle chiavi e' PH_TEMA_COLORI qui sotto: una riga per colore, con
 * sezione, chiave del file e variabile CSS che riceve il valore.
 *
 * Regola degli errori: l'app non si ferma mai per un tema.
 *  - TOML illeggibile, `name` mancante o non valido, file oltre 64 KiB: il tema
 *    non esiste (errore, non compare negli elenchi).
 *  - chiave mancante, di tipo sbagliato o con un colore scritto male: vale il
 *    valore del tema "default" per quella chiave; chiavi e sezioni sconosciute si
 *    ignorano. Stessa regola per [wallpaper], voce per voce.
 * L'id e' il nome del file senza ".toml": [a-z0-9-]{1,48}; un file con un altro
 * nome non e' un tema. Un file dell'utente con l'id di un tema di fabbrica si
 * ignora (quelli di fabbrica non si sostituiscono). Si leggono solo file normali
 * dell'utente (mai collegamenti simbolici, FIFO, cartelle).
 *
 * PRIORITA': il foglio del tema (ph_shell_tema_applica) ha priorita' APPLICATION + 1, sopra i fogli
 * dei pezzi. Nessun pezzo deve quindi ridefinire nei propri CSS una variabile dell'elenco
 * PH_TEMA_COLORI (ne' --ph-sfondo-da/--ph-sfondo-a): verrebbe sempre battuta dal tema. I pezzi
 * le USANO con var(...); le variabili nuove si aggiungono all'elenco.
 *
 * Tutte le funzioni sono senza stato e si possono chiamare da qualunque thread. */
#ifndef PH_TEMA_H
#define PH_TEMA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "comune/buffer.h"
#include "comune/errore.h"
#include "config/config.h"

#define PH_TEMA_LUN_ID PH_CFG_LUN_TEMA /* in config.h: la preferenza `tema` lo usa e config.h non puo' includere questo file */
#define PH_TEMA_LUN_NOME 64
#define PH_TEMA_MAX 64            /* temi elencati al massimo (fabbrica compresi) */
#define PH_TEMA_MAX_FILE (64u * 1024u)
#define PH_TEMA_ID_PREDEFINITO "default"

/* Elenco dei colori: X(NOME_ENUM, sezione, "chiave-del-file", "--ph-variabile-css").
 * sezione: SCURO (regola CSS ".ph-shell, .ph-vetro-scuro"), CHIARO (".ph-vetro-chiaro"),
 * FINESTRA e RADICE (".ph-shell"), BARRA (".ph-shell .ph-vetro-scuro") e BARRA_SFOCATA
 * (".ph-shell.ph-vetro-attivo .ph-vetro-scuro"). L'elenco sta in tema_colori.def (stesso pezzo) e copre
 * OGNI variabile di colore di src/shell/ossatura/base.css piu' quelle nuove del tema
 * (alone e bordo dei widget, filo e alone della barra, alone delle finestre, fondi
 * della barra con e senza sfocatura). */
typedef enum {
    PH_TEMA_SEZ_SCURO,
    PH_TEMA_SEZ_CHIARO,
    PH_TEMA_SEZ_FINESTRA,
    PH_TEMA_SEZ_RADICE,
    PH_TEMA_SEZ_BARRA,
    PH_TEMA_SEZ_BARRA_SFOCATA
} PhTemaSezione;

typedef enum {
#define X(nome, sezione, chiave, variabile) PH_TEMA_C_##nome,
#include "config/tema_colori.def"
#undef X
    PH_TEMA_N_COLORI
} PhTemaColore;

typedef struct {
    uint8_t r, g, b, a;
} PhTemaRgba;

typedef struct {
    PhTemaSezione sezione;
    const char *chiave;    /* nel file */
    const char *variabile; /* CSS */
} PhTemaDescrizione;

/* Descrizione del colore c (mai NULL per c < PH_TEMA_N_COLORI). */
const PhTemaDescrizione *ph_tema_descrizione(PhTemaColore c);

typedef struct {
    char id[PH_TEMA_LUN_ID];
    char nome[PH_TEMA_LUN_NOME];
    bool di_fabbrica;
    PhCfgSfondo sfondo; /* sempre PH_CFG_SFONDO_SFUMATO: colore_da, colore_a, direzione */
    PhTemaRgba colori[PH_TEMA_N_COLORI];
} PhTema;

typedef struct {
    char id[PH_TEMA_LUN_ID];
    char nome[PH_TEMA_LUN_NOME];
    bool di_fabbrica;
} PhTemaVoce;

/* Il tema "default": i valori di sempre (quelli di base.css prima dei temi e lo
 * sfondo 135 gradi #0e2638 -> #1a625f). Non puo' fallire. */
void ph_tema_predefinito(PhTema *t);

/* Legge un tema da testo TOML (regola degli errori sopra). testo NULL = testo vuoto (lunghezza
 * ignorata: -1, il tema non ha `name`). id e di_fabbrica li mette chi chiama dopo. 0 riuscito; -1 il tema non esiste (*t = predefinito). */
int ph_tema_da_testo(const char *testo, size_t lunghezza, PhTema *t, PhErrore *e);

/* Elenco per il menu: prima quelli di fabbrica (default per primo), poi quelli
 * dell'utente in ordine alfabetico di nome (a parita', di id). I file che non sono
 * temi validi si saltano in silenzio. Torna quanti ne ha scritti in voci (<= max,
 * <= PH_TEMA_MAX); i temi di fabbrica ci sono sempre, anche se la cartella non si
 * legge. */
size_t ph_tema_elenca(PhTemaVoce *voci, size_t max);

/* Carica il tema con quell'id (fabbrica o utente). 0 riuscito; 1 non c'e' o non e'
 * valido: *t = predefinito (chi chiama puo' usarlo cosi'); mai -1. id NULL o "" =
 * predefinito, torna 0. */
int ph_tema_carica(const char *id, PhTema *t);

/* Il foglio CSS del tema: una regola per sezione, piu' una prima con le due variabili
 * dello sfondo (--ph-sfondo-da e --ph-sfondo-a, "#rrggbb": la schermata di connessione e
 * gli sfondi finti le usano). Per i fondi della barra scrive anche --ph-barra-sfuma-0
 * (stesso colore, opacita' 0: un gradiente non puo' togliere l'alfa a una variabile).
 * 0 riuscito, -1 memoria finita (out non valido). Il testo e' fatto solo di nomi
 * dell'elenco e di numeri (scritti senza la locale: mai la virgola decimale): nulla del
 * file dell'utente arriva nel CSS come testo. */
int ph_tema_css(const PhTema *t, PhBuffer *out);

/* true se s e' un id valido ([a-z0-9-]{1,48}). */
bool ph_tema_id_valido(const char *s);

/* ---- Importazione di un tema scelto dall'utente (PIANO §11.9) ----
 * Id per un file importato, dal NOME del file (percorso e ultima estensione tolti): minuscole
 * ASCII, ogni altro byte (maiuscole a parte: queste si abbassano) diventa '-', trattini ripetuti
 * compressi, niente trattino in testa o in coda, al massimo 48; se non resta nulla "theme"; se
 * coincide con un tema di fabbrica prende il suffisso "-2" (poi "-3"...). Funzione pura: non guarda
 * il disco, quindi NON evita i temi gia' importati (quelli si sostituiscono). out: PH_TEMA_LUN_ID byte. */
void ph_tema_id_da_nome_file(const char *nome_file, char *id_out);

/* Importa un tema: controlla il testo (n al massimo PH_TEMA_MAX_FILE, tema valido come per
 * ph_tema_da_testo) e lo scrive IDENTICO, byte per byte, in <cartella config>/themes/<id>.toml con
 * ph_cfg_scrivi_file (scrittura sicura: crea la cartella, nessun file a meta'); un tema dell'utente
 * con quell'id viene SOSTITUITO. L'app non lo applica: lo fa chi chiama.
 * 0 riuscito (id_out = l'id, PH_TEMA_LUN_ID byte); -1 il testo non e' un tema valido o e' troppo
 * grande: nulla scritto; -2 scrittura fallita: nulla di nuovo sul disco, frase in e. nome_file puo'
 * essere NULL o vuoto ("theme"). */
int ph_tema_importa(const char *nome_file, const char *testo, size_t n, char *id_out, PhErrore *e);

#endif
