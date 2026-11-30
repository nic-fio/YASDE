/* Temi dell'aspetto (tema.h): lettura da TOML, elenco, caricamento, foglio CSS.
 * I temi di fabbrica sono testo TOML in tema_fabbrica.c, letto con lo stesso lettore dei file
 * dell'utente: un solo codice, un solo comportamento davanti agli errori. */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "config/tema.h"
#include "config/tema_interno.h"
#include "config/toml.h"

/* ---- sezioni ---- */

static const struct {
    const char *file;
    const char *selettore;
} SEZIONI[] = {
    [PH_TEMA_SEZ_SCURO] = {"dark", ".ph-shell, .ph-vetro-scuro"},
    [PH_TEMA_SEZ_CHIARO] = {"light", ".ph-vetro-chiaro"},
    [PH_TEMA_SEZ_FINESTRA] = {"window", ".ph-shell"},
    [PH_TEMA_SEZ_RADICE] = {"shell", ".ph-shell"},
    [PH_TEMA_SEZ_BARRA] = {"bar", ".ph-shell .ph-vetro-scuro"},
    [PH_TEMA_SEZ_BARRA_SFOCATA] = {"bar", ".ph-shell.ph-vetro-attivo .ph-vetro-scuro"},
};
#define N_SEZIONI (sizeof SEZIONI / sizeof SEZIONI[0])

const char *ph_tema_sezione_nome(PhTemaSezione s)
{
    return SEZIONI[s].file;
}

const char *ph_tema_sezione_selettore(PhTemaSezione s)
{
    return SEZIONI[s].selettore;
}

static const PhTemaDescrizione DESCRIZIONI[PH_TEMA_N_COLORI] = {
#define X(nome, sezione, chiave, variabile) [PH_TEMA_C_##nome] = {PH_TEMA_SEZ_##sezione, chiave, variabile},
#include "config/tema_colori.def"
#undef X
};

const PhTemaDescrizione *ph_tema_descrizione(PhTemaColore c)
{
    return &DESCRIZIONI[c];
}

/* ---- id ---- */

bool ph_tema_id_valido(const char *s)
{
    if (s == NULL)
        return false;
    size_t n = strlen(s);
    if (n < 1 || n > PH_TEMA_LUN_ID - 1)
        return false;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'))
            return false;
    }
    return true;
}

static bool id_di_fabbrica(const char *id)
{
    for (size_t i = 0; i < PH_TEMA_N_FABBRICA; i++)
        if (strcmp(id, PH_TEMA_FABBRICA[i].id) == 0)
            return true;
    return false;
}

/* ---- lettura ---- */

/* "#rrggbb" o "#rrggbbaa", cifre esadecimali maiuscole o minuscole; niente altro. */
static bool leggi_colore(const char *s, bool con_alfa, PhTemaRgba *c)
{
    size_t n = strlen(s);
    if (s[0] != '#' || (n != 7 && !(con_alfa && n == 9)))
        return false;
    unsigned v[4] = {0, 0, 0, 255};
    for (size_t i = 0; i < (n - 1) / 2; i++) {
        unsigned x = 0;
        for (size_t k = 0; k < 2; k++) {
            char h = s[1 + 2 * i + k];
            unsigned d;
            if (h >= '0' && h <= '9')
                d = (unsigned)(h - '0');
            else if (h >= 'a' && h <= 'f')
                d = (unsigned)(h - 'a') + 10u;
            else if (h >= 'A' && h <= 'F')
                d = (unsigned)(h - 'A') + 10u;
            else
                return false;
            x = x * 16u + d;
        }
        v[i] = x;
    }
    *c = (PhTemaRgba){(uint8_t)v[0], (uint8_t)v[1], (uint8_t)v[2], (uint8_t)v[3]};
    return true;
}

static const PhTomlTabella *tabella(const PhToml *doc, const char *nome)
{
    for (size_t i = 1; i < doc->n; i++)
        if (!doc->tabelle[i].ripetuta && strcmp(doc->tabelle[i].nome, nome) == 0)
            return &doc->tabelle[i];
    return NULL;
}

static const char *const NOMI_DIREZIONE[] = {"diagonal", "vertical", "horizontal", "diagonal-reverse"};

static bool nome_valido(const char *s)
{
    size_t n = strlen(s);
    if (n < 1 || n > PH_TEMA_LUN_NOME - 1)
        return false;
    for (size_t i = 0; i < n; i++)
        if ((unsigned char)s[i] < 0x20 || (unsigned char)s[i] == 0x7f)
            return false;
    return true;
}

int ph_tema_da_testo_base(const char *testo, size_t lunghezza, const PhTema *base, PhTema *t, PhErrore *e)
{
    if (lunghezza > PH_TEMA_MAX_FILE)
        return ph_errore(e, "tema troppo grande (oltre %u byte)", PH_TEMA_MAX_FILE);
    PhToml doc;
    if (ph_toml_leggi(testo, lunghezza, &doc, e) < 0)
        return -1;
    const PhTomlVoce *nome = ph_toml_voce(&doc.tabelle[0], "name", PH_TOML_STRINGA);
    if (nome == NULL || !nome_valido(nome->s)) {
        ph_toml_libera(&doc);
        return ph_errore(e, "tema senza `name` valido (1-63 byte, senza caratteri di controllo)");
    }
    PhTema r = *base;
    memcpy(r.nome, nome->s, strlen(nome->s) + 1);

    const PhTomlTabella *w = tabella(&doc, "wallpaper");
    if (w != NULL) {
        PhTemaRgba c;
        const PhTomlVoce *v = ph_toml_voce(w, "from", PH_TOML_STRINGA);
        if (v != NULL && leggi_colore(v->s, false, &c))
            r.sfondo.colore_da = ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b;
        v = ph_toml_voce(w, "to", PH_TOML_STRINGA);
        if (v != NULL && leggi_colore(v->s, false, &c))
            r.sfondo.colore_a = ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b;
        v = ph_toml_voce(w, "direction", PH_TOML_STRINGA);
        if (v != NULL)
            for (size_t i = 0; i < sizeof NOMI_DIREZIONE / sizeof NOMI_DIREZIONE[0]; i++)
                if (strcmp(v->s, NOMI_DIREZIONE[i]) == 0)
                    r.sfondo.direzione = (PhCfgDirezione)i;
    }
    for (size_t k = 0; k < PH_TEMA_N_COLORI; k++) {
        const PhTemaDescrizione *d = &DESCRIZIONI[k];
        const PhTomlTabella *tab = tabella(&doc, SEZIONI[d->sezione].file);
        if (tab == NULL)
            continue;
        const PhTomlVoce *v = ph_toml_voce(tab, d->chiave, PH_TOML_STRINGA);
        PhTemaRgba c;
        if (v != NULL && leggi_colore(v->s, true, &c))
            r.colori[k] = c;
    }
    ph_toml_libera(&doc);
    *t = r;
    return 0;
}

void ph_tema_predefinito(PhTema *t)
{
    PhTema z;
    memset(&z, 0, sizeof z);
    z.sfondo.tipo = PH_CFG_SFONDO_SFUMATO;
    z.sfondo.colore_solido = 0x1f2430;
    z.sfondo.colore_da = 0x0e2638;
    z.sfondo.colore_a = 0x1a625f;
    z.sfondo.direzione = PH_CFG_DIR_DIAGONALE;
    z.sfondo.adattamento = PH_CFG_ADATT_RIEMPI;
    memcpy(z.nome, "Default", 8);
    memcpy(z.id, PH_TEMA_ID_PREDEFINITO, sizeof PH_TEMA_ID_PREDEFINITO);
    z.di_fabbrica = true;
    /* Il testo di "default" nomina ogni chiave (la prova lo controlla): i valori di partenza
     * qui sopra non contano. Se per un errore di programmazione non si leggesse, restano i
     * colori nulli, ma il tema esiste e l'app non si ferma. */
    (void)ph_tema_da_testo_base(PH_TEMA_FABBRICA[0].testo, PH_TEMA_FABBRICA[0].lunghezza, &z, &z, NULL);
    *t = z;
}

int ph_tema_da_testo(const char *testo, size_t lunghezza, PhTema *t, PhErrore *e)
{
    PhTema base;
    ph_tema_predefinito(&base);
    base.id[0] = '\0';
    base.di_fabbrica = false;
    if (testo == NULL) { /* nessun testo = testo vuoto: la lunghezza data non si usa mai per leggere */
        testo = "";
        lunghezza = 0;
    }
    if (ph_tema_da_testo_base(testo, lunghezza, &base, t, e) < 0) {
        ph_tema_predefinito(t);
        return -1;
    }
    return 0;
}

/* ---- importazione ---- */

static int percorso_tema(const char *id, char *out, size_t cap);

void ph_tema_id_da_nome_file(const char *nome_file, char *id_out)
{
    const char *nome = nome_file != NULL ? nome_file : "";
    const char *barra = strrchr(nome, '/');
    if (barra != NULL)
        nome = barra + 1;
    size_t l = strlen(nome);
    const char *punto = memrchr(nome, '.', l);
    if (punto != NULL && punto != nome) /* ".toml", ".TOML", qualunque ultima estensione; ".nascosto" resta */
        l = (size_t)(punto - nome);
    char base[PH_TEMA_LUN_ID];
    size_t b = 0;
    bool trattino = true; /* niente trattino in testa */
    for (size_t i = 0; i < l && b < PH_TEMA_LUN_ID - 1; i++) {
        unsigned char c = (unsigned char)nome[i];
        if (c >= 'A' && c <= 'Z')
            c = (unsigned char)(c - 'A' + 'a');
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (ok) {
            base[b++] = (char)c;
            trattino = false;
        } else if (!trattino) {
            base[b++] = '-';
            trattino = true;
        }
    }
    while (b > 0 && base[b - 1] == '-')
        b--;
    base[b] = '\0';
    if (b == 0)
        snprintf(base, sizeof base, "theme");
    /* Fabbrica: suffisso -2, -3... (il troncamento fa posto al suffisso). */
    char id[PH_TEMA_LUN_ID];
    snprintf(id, sizeof id, "%s", base);
    for (int k = 2; id_di_fabbrica(id) && k < 1000; k++) {
        char suf[8];
        int ns = snprintf(suf, sizeof suf, "-%d", k);
        size_t tieni = strlen(base);
        if (tieni + (size_t)ns > PH_TEMA_LUN_ID - 1)
            tieni = PH_TEMA_LUN_ID - 1 - (size_t)ns;
        snprintf(id, sizeof id, "%.*s%s", (int)tieni, base, suf);
    }
    memcpy(id_out, id, sizeof id);
}

int ph_tema_importa(const char *nome_file, const char *testo, size_t n, char *id_out, PhErrore *e)
{
    PhTema t;
    if (testo == NULL || n == 0 || n > PH_TEMA_MAX_FILE || ph_tema_da_testo(testo, n, &t, NULL) < 0) {
        ph_errore(e, "il file non e' un tema valido");
        return -1;
    }
    char id[PH_TEMA_LUN_ID], percorso[PH_CFG_LUN_PERCORSO + 128];
    ph_tema_id_da_nome_file(nome_file, id);
    if (percorso_tema(id, percorso, sizeof percorso) < 0) {
        ph_errore(e, "non trovo la cartella dei temi");
        return -2;
    }
    if (ph_cfg_scrivi_file(percorso, testo, n, e) != 0)
        return -2;
    memcpy(id_out, id, sizeof id);
    return 0;
}

/* ---- file dell'utente ---- */

static int percorso_tema(const char *id, char *out, size_t cap)
{
    char cartella[PH_CFG_LUN_PERCORSO + 64];
    if (ph_cfg_cartella_config(cartella, sizeof cartella, NULL) < 0)
        return -1;
    int n = snprintf(out, cap, "%s/themes/%s.toml", cartella, id);
    return (n < 0 || (size_t)n >= cap) ? -1 : 0;
}

/* Legge un file dell'utente SENZA finestre fra controllo e lettura: si apre una volta sola con
 * O_NOFOLLOW (un collegamento simbolico non si segue) e O_NONBLOCK (un FIFO non blocca), e i
 * controlli (file normale, dell'utente che esegue, al massimo PH_TEMA_MAX_FILE byte) si fanno con
 * fstat sul descrittore aperto. 0 letto, 1 rifiutato o illeggibile. */
static int leggi_file_utente(const char *percorso, PhBuffer *b)
{
    int fd = open(percorso, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return 1;
    struct stat st;
    if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_uid != geteuid() || st.st_size < 0 ||
        (uint64_t)st.st_size > PH_TEMA_MAX_FILE) {
        close(fd);
        return 1;
    }
    char buf[4096];
    for (;;) {
        ssize_t k = read(fd, buf, sizeof buf);
        if (k < 0 && errno == EINTR)
            continue;
        if (k < 0 || (k > 0 && (b->lunghezza + (size_t)k > PH_TEMA_MAX_FILE || ph_buffer_aggiungi(b, buf, (size_t)k) < 0))) {
            close(fd);
            return 1;
        }
        if (k == 0)
            break;
    }
    close(fd);
    return 0;
}

/* 0 letto, 1 non e' un tema valido. */
static int carica_utente(const char *id, PhTema *t)
{
    char percorso[PH_CFG_LUN_PERCORSO + 128];
    if (percorso_tema(id, percorso, sizeof percorso) < 0)
        return 1;
    PhBuffer b = PH_BUFFER_VUOTO;
    if (leggi_file_utente(percorso, &b) != 0) {
        ph_buffer_libera(&b);
        return 1;
    }
    int r = ph_tema_da_testo(b.dati != NULL ? (const char *)b.dati : "", b.lunghezza, t, NULL);
    ph_buffer_libera(&b);
    if (r < 0)
        return 1;
    memcpy(t->id, id, strlen(id) + 1);
    t->di_fabbrica = false;
    return 0;
}

int ph_tema_carica(const char *id, PhTema *t)
{
    if (id == NULL || id[0] == '\0') {
        ph_tema_predefinito(t);
        return 0;
    }
    if (!ph_tema_id_valido(id)) {
        ph_tema_predefinito(t);
        return 1;
    }
    for (size_t i = 0; i < PH_TEMA_N_FABBRICA; i++) {
        if (strcmp(id, PH_TEMA_FABBRICA[i].id) != 0)
            continue;
        PhTema base;
        ph_tema_predefinito(&base);
        if (ph_tema_da_testo_base(PH_TEMA_FABBRICA[i].testo, PH_TEMA_FABBRICA[i].lunghezza, &base, t, NULL) < 0) {
            ph_tema_predefinito(t);
            return 1;
        }
        memcpy(t->id, PH_TEMA_FABBRICA[i].id, strlen(PH_TEMA_FABBRICA[i].id) + 1);
        t->di_fabbrica = true;
        return 0;
    }
    if (carica_utente(id, t) != 0) {
        ph_tema_predefinito(t);
        return 1;
    }
    return 0;
}

/* ---- elenco ---- */

#define ELENCA_NOMI_MAX 1024 /* file con un nome da tema che si guardano al massimo */
#define ELENCA_PROVE_MAX 256 /* di questi se ne aprono al massimo (in ordine di id) */
/* Voci della cartella scorse al massimo (nomi qualunque): una cartella con milioni di file non si
 * scorre tutta. Vale PH_TEMA_LETTURE_MAX (tema_interno.h). */

static int cmp_stringhe(const void *a, const void *b)
{
    return strcmp(a, b);
}

static int cmp_nome_ascii(const char *a, const char *b)
{
    for (;; a++, b++) {
        int x = tolower((unsigned char)*a), y = tolower((unsigned char)*b);
        if (x != y)
            return x - y;
        if (x == 0)
            return 0;
    }
}

static int cmp_voci(const void *a, const void *b)
{
    const PhTemaVoce *x = a, *y = b;
    int r = cmp_nome_ascii(x->nome, y->nome);
    if (r == 0)
        r = strcmp(x->nome, y->nome);
    if (r == 0)
        r = strcmp(x->id, y->id);
    return r;
}

size_t ph_tema_elenca(PhTemaVoce *voci, size_t max)
{
    return ph_tema_elenca_conta(voci, max, NULL);
}

size_t ph_tema_elenca_conta(PhTemaVoce *voci, size_t max, size_t *letti_out)
{
    if (letti_out != NULL)
        *letti_out = 0;
    size_t n = 0;
    if (max > PH_TEMA_MAX)
        max = PH_TEMA_MAX;
    for (size_t i = 0; i < PH_TEMA_N_FABBRICA && n < max; i++) {
        PhTema t;
        if (ph_tema_carica(PH_TEMA_FABBRICA[i].id, &t) != 0)
            continue;
        memcpy(voci[n].id, t.id, sizeof voci[n].id);
        memcpy(voci[n].nome, t.nome, sizeof voci[n].nome);
        voci[n].di_fabbrica = true;
        n++;
    }
    if (n >= max)
        return n;

    char cartella[PH_CFG_LUN_PERCORSO + 64], temi[PH_CFG_LUN_PERCORSO + 128];
    if (ph_cfg_cartella_config(cartella, sizeof cartella, NULL) < 0 ||
        snprintf(temi, sizeof temi, "%s/themes", cartella) >= (int)sizeof temi)
        return n;
    DIR *d = opendir(temi);
    if (d == NULL)
        return n;
    char(*nomi)[PH_TEMA_LUN_ID] = malloc(sizeof *nomi * ELENCA_NOMI_MAX);
    PhTemaVoce *utente = malloc(sizeof *utente * ELENCA_PROVE_MAX);
    if (nomi == NULL || utente == NULL) {
        free(nomi);
        free(utente);
        closedir(d);
        return n;
    }
    size_t nn = 0, letti = 0;
    struct dirent *v;
    while (letti < PH_TEMA_LETTURE_MAX && (v = readdir(d)) != NULL && nn < ELENCA_NOMI_MAX) {
        letti++;
        size_t l = strlen(v->d_name);
        if (l < 6 || strcmp(v->d_name + l - 5, ".toml") != 0 || l - 5 > PH_TEMA_LUN_ID - 1)
            continue;
        char id[PH_TEMA_LUN_ID];
        memcpy(id, v->d_name, l - 5);
        id[l - 5] = '\0';
        if (!ph_tema_id_valido(id) || id_di_fabbrica(id))
            continue;
        memcpy(nomi[nn++], id, sizeof nomi[0]);
    }
    closedir(d);
    if (letti_out != NULL)
        *letti_out = letti;
    qsort(nomi, nn, sizeof nomi[0], cmp_stringhe);
    size_t nu = 0;
    for (size_t i = 0; i < nn && i < ELENCA_PROVE_MAX; i++) {
        PhTema t;
        if (carica_utente(nomi[i], &t) != 0)
            continue;
        memcpy(utente[nu].id, t.id, sizeof utente[nu].id);
        memcpy(utente[nu].nome, t.nome, sizeof utente[nu].nome);
        utente[nu].di_fabbrica = false;
        nu++;
    }
    qsort(utente, nu, sizeof *utente, cmp_voci);
    for (size_t i = 0; i < nu && n < max; i++)
        voci[n++] = utente[i];
    free(nomi);
    free(utente);
    return n;
}

/* ---- CSS ---- */

static int scrivi(PhBuffer *b, const char *formato, ...) __attribute__((format(printf, 2, 3)));
static int scrivi(PhBuffer *b, const char *formato, ...)
{
    char tmp[512];
    va_list ap;
    va_start(ap, formato);
    int n = vsnprintf(tmp, sizeof tmp, formato, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= sizeof tmp)
        return -1;
    return ph_buffer_aggiungi(b, tmp, (size_t)n);
}

/* Opacita' 0-255 come decimale CSS piu' corto che torna alla stessa a (0, 0.1, 0.94, 0.451): con
 * soli interi, perche' printf userebbe la virgola decimale se la locale del processo la ha. I valori
 * a due cifre di base.css tornano esattamente com'erano scritti. */
static void formatta_alfa(uint8_t a, char *out, size_t cap)
{
    unsigned scala = 1;
    for (int cifre = 0; cifre <= 3; cifre++, scala *= 10) {
        unsigned q = ((unsigned)a * scala * 2u + 255u) / 510u;
        if ((q * 255u * 2u + scala) / (2u * scala) != a)
            continue;
        if (cifre == 0)
            snprintf(out, cap, "%u", q);
        else
            snprintf(out, cap, "%u.%0*u", q / scala, cifre, q % scala);
        return;
    }
    snprintf(out, cap, "%u.%03u", (unsigned)a * 1000u / 255u / 1000u, (unsigned)a * 1000u / 255u % 1000u);
}

static void formatta_colore(PhTemaRgba c, char *out, size_t cap)
{
    if (c.a == 255) {
        snprintf(out, cap, "#%02x%02x%02x", c.r, c.g, c.b);
        return;
    }
    char alfa[16];
    formatta_alfa(c.a, alfa, sizeof alfa);
    snprintf(out, cap, "rgba(%u, %u, %u, %s)", c.r, c.g, c.b, alfa);
}

int ph_tema_css(const PhTema *t, PhBuffer *out)
{
    if (scrivi(out, ".ph-shell {\n  --ph-sfondo-da: #%06x;\n  --ph-sfondo-a: #%06x;\n}\n",
               (unsigned)(t->sfondo.colore_da & 0xffffffu), (unsigned)(t->sfondo.colore_a & 0xffffffu)) < 0)
        return -1;
    for (size_t s = 0; s < N_SEZIONI; s++) {
        if (scrivi(out, "%s {\n", SEZIONI[s].selettore) < 0)
            return -1;
        for (size_t k = 0; k < PH_TEMA_N_COLORI; k++) {
            if ((size_t)DESCRIZIONI[k].sezione != s)
                continue;
            char col[64];
            formatta_colore(t->colori[k], col, sizeof col);
            if (scrivi(out, "  %s: %s;\n", DESCRIZIONI[k].variabile, col) < 0)
                return -1;
            if (strcmp(DESCRIZIONI[k].variabile, "--ph-barra-sfuma") == 0) {
                PhTemaRgba z = t->colori[k];
                z.a = 0;
                formatta_colore(z, col, sizeof col);
                if (scrivi(out, "  --ph-barra-sfuma-0: %s;\n", col) < 0)
                    return -1;
            }
        }
        if (ph_buffer_aggiungi(out, "}\n", 2) < 0)
            return -1;
    }
    return 0;
}
