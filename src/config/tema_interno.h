/* Interno al pezzo `config` (tema.c, tema_fabbrica.c, prova_tema.c): i temi di fabbrica come testo e il
 * lettore con una base a scelta. Gli altri pezzi usano tema.h. */
#ifndef PH_TEMA_INTERNO_H
#define PH_TEMA_INTERNO_H

#include "config/tema.h"

#define PH_TEMA_N_FABBRICA 3

typedef struct {
    const char *id;
    const char *testo; /* TOML, stesso formato dei file dell'utente */
    size_t lunghezza;
} PhTemaFabbrica;

/* Il primo e' "default" e nomina OGNI chiave: e' la base degli altri. */
extern const PhTemaFabbrica PH_TEMA_FABBRICA[PH_TEMA_N_FABBRICA];

/* Come ph_tema_da_testo, ma le chiavi mancanti prendono il valore di `base`. Torna 0 o -1; in caso
 * di errore *t non e' toccato. id e di_fabbrica di *t sono quelli di base. */
int ph_tema_da_testo_base(const char *testo, size_t lunghezza, const PhTema *base, PhTema *t, PhErrore *e);

/* Voci di cartella scorse al massimo da ph_tema_elenca. */
#define PH_TEMA_LETTURE_MAX 8192u
/* Il corpo di ph_tema_elenca; se letti != NULL ci scrive quante voci della cartella ha scorso (per la
 * prova del tetto). Nessuno stato globale. */
size_t ph_tema_elenca_conta(PhTemaVoce *voci, size_t max, size_t *letti);

/* Nome della sezione nel file ("dark", "light", "window", "shell", "bar") e selettore CSS. */
const char *ph_tema_sezione_nome(PhTemaSezione s);
const char *ph_tema_sezione_selettore(PhTemaSezione s);

#endif
