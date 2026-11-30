/* Prove dei temi (tema.h): lettura, regole degli errori, file dell'utente, elenco, CSS e
 * confronto con base.css. Ogni testo passato al lettore sta in un buffer della lunghezza
 * esatta (senza terminatore). HOME e XDG_* puntano a una cartella temporanea. Argomento:
 * percorso di src/shell/ossatura/base.css. Valori tutti finti. */
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <ftw.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "config/config.h"
#include "config/tema.h"
#include "config/tema_interno.h"

static int errori;

#define CONTROLLA(cond)                                                          \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "%s:%d: fallito: %s\n", __FILE__, __LINE__, #cond); \
            errori++;                                                            \
        }                                                                        \
    } while (0)

static char radice[256];

static int rm_voce(const char *p, const struct stat *st, int tipo, struct FTW *f)
{
    (void)st;
    (void)tipo;
    (void)f;
    return remove(p);
}

/* Legge `testo` da un buffer esatto. */
static int leggi(const char *testo, size_t n, PhTema *t, PhErrore *e)
{
    char *c = malloc(n ? n : 1);
    if (c == NULL)
        abort();
    if (n)
        memcpy(c, testo, n);
    int r = ph_tema_da_testo(c, n, t, e);
    free(c);
    return r;
}
static int leggi_s(const char *testo, PhTema *t, PhErrore *e)
{
    return leggi(testo, strlen(testo), t, e);
}

static bool colori_uguali(const PhTema *a, const PhTema *b)
{
    return memcmp(a->colori, b->colori, sizeof a->colori) == 0;
}
static bool sfondo_uguale(const PhTema *a, const PhTema *b)
{
    return a->sfondo.colore_da == b->sfondo.colore_da && a->sfondo.colore_a == b->sfondo.colore_a &&
           a->sfondo.direzione == b->sfondo.direzione;
}
static bool rgba_e(PhTemaRgba c, unsigned r, unsigned g, unsigned b, unsigned a)
{
    return c.r == r && c.g == g && c.b == b && c.a == a;
}
/* Indice del colore con quella sezione-file e chiave. */
static int indice(const char *sezione, const char *chiave)
{
    for (int k = 0; k < PH_TEMA_N_COLORI; k++) {
        const PhTemaDescrizione *d = ph_tema_descrizione((PhTemaColore)k);
        if (strcmp(ph_tema_sezione_nome(d->sezione), sezione) == 0 && strcmp(d->chiave, chiave) == 0)
            return k;
    }
    return -1;
}

static void scrivi_file(const char *percorso, const char *testo, size_t n)
{
    FILE *f = fopen(percorso, "wb");
    if (f == NULL || fwrite(testo, 1, n, f) != n || fclose(f) != 0) {
        fprintf(stderr, "impossibile scrivere %s\n", percorso);
        abort();
    }
}

/* ---------- elenco dei colori ---------- */

static void prova_elenco_colori(void)
{
    CONTROLLA(PH_TEMA_N_COLORI > 90);
    for (int a = 0; a < PH_TEMA_N_COLORI; a++) {
        const PhTemaDescrizione *d = ph_tema_descrizione((PhTemaColore)a);
        CONTROLLA(d != NULL && d->chiave != NULL && d->variabile != NULL);
        CONTROLLA(strncmp(d->variabile, "--ph-", 5) == 0);
        for (const char *c = d->chiave; *c; c++)
            CONTROLLA((*c >= 'a' && *c <= 'z') || *c == '-');
        for (int b = a + 1; b < PH_TEMA_N_COLORI; b++) {
            const PhTemaDescrizione *e = ph_tema_descrizione((PhTemaColore)b);
            CONTROLLA(!(strcmp(ph_tema_sezione_nome(d->sezione), ph_tema_sezione_nome(e->sezione)) == 0 &&
                        strcmp(d->chiave, e->chiave) == 0));
            CONTROLLA(!(d->sezione == e->sezione && strcmp(d->variabile, e->variabile) == 0));
        }
    }
    /* Il testo di "default" nomina OGNI chiave: leggendolo su una base finta nessun colore resta com'era. */
    PhTema base, t;
    memset(&base, 0, sizeof base);
    for (int k = 0; k < PH_TEMA_N_COLORI; k++)
        base.colori[k] = (PhTemaRgba){1, 2, 3, 4};
    CONTROLLA(ph_tema_da_testo_base(PH_TEMA_FABBRICA[0].testo, PH_TEMA_FABBRICA[0].lunghezza, &base, &t, NULL) == 0);
    for (int k = 0; k < PH_TEMA_N_COLORI; k++)
        CONTROLLA(!rgba_e(t.colori[k], 1, 2, 3, 4));
    CONTROLLA(strcmp(PH_TEMA_FABBRICA[0].id, "default") == 0);
}

/* ---------- confronto con base.css ---------- */

typedef struct {
    char sel[128];
    char var[64];
    char val[96];
} Dich;

/* Dichiarazioni di colore "--ph-x: valore" di un foglio: i commenti si tolgono, il selettore si
 * normalizza (spazi). Solo valori che iniziano per '#' o "rgb". */
static size_t estrai(const char *css, Dich *out, size_t max)
{
    size_t n = strlen(css);
    char *c = malloc(n + 1);
    if (c == NULL)
        abort();
    size_t j = 0;
    for (size_t i = 0; i < n;) {
        if (css[i] == '/' && css[i + 1] == '*') {
            const char *f = strstr(css + i + 2, "*/");
            i = f ? (size_t)(f - css) + 2 : n;
            c[j++] = ' ';
        } else
            c[j++] = css[i++];
    }
    c[j] = '\0';
    size_t k = 0;
    char *p = c;
    while (*p) {
        char *ap = strchr(p, '{');
        if (ap == NULL)
            break;
        char *ch = strchr(ap, '}');
        if (ch == NULL)
            break;
        char sel[128];
        size_t sl = 0;
        int spazio = 1;
        for (char *q = p; q < ap && sl < sizeof sel - 1; q++) {
            if (isspace((unsigned char)*q)) {
                if (!spazio)
                    sel[sl++] = ' ';
                spazio = 1;
            } else {
                sel[sl++] = *q;
                spazio = 0;
            }
        }
        while (sl > 0 && sel[sl - 1] == ' ')
            sl--;
        sel[sl] = '\0';
        *ch = '\0';
        char *d = ap + 1;
        while (d != NULL && *d) {
            char *fine = strchr(d, ';');
            if (fine != NULL)
                *fine = '\0';
            while (isspace((unsigned char)*d))
                d++;
            char *due = strchr(d, ':');
            if (due != NULL && strncmp(d, "--ph-", 5) == 0) {
                char var[64], val[96];
                size_t vl = (size_t)(due - d);
                while (vl > 0 && isspace((unsigned char)d[vl - 1]))
                    vl--;
                char *v = due + 1;
                while (isspace((unsigned char)*v))
                    v++;
                size_t ll = strlen(v);
                while (ll > 0 && isspace((unsigned char)v[ll - 1]))
                    ll--;
                if (vl < sizeof var && ll < sizeof val && (v[0] == '#' || strncmp(v, "rgb", 3) == 0) && k < max) {
                    memcpy(var, d, vl);
                    var[vl] = '\0';
                    memcpy(val, v, ll);
                    val[ll] = '\0';
                    snprintf(out[k].sel, sizeof out[k].sel, "%s", sel);
                    snprintf(out[k].var, sizeof out[k].var, "%s", var);
                    snprintf(out[k].val, sizeof out[k].val, "%s", val);
                    k++;
                }
            }
            d = fine ? fine + 1 : NULL;
        }
        p = ch + 1;
    }
    free(c);
    return k;
}

static bool leggi_valore(const char *v, PhTemaRgba *c)
{
    unsigned r, g, b;
    double a;
    if (v[0] == '#' && strlen(v) == 7 && sscanf(v + 1, "%2x%2x%2x", &r, &g, &b) == 3) {
        *c = (PhTemaRgba){(uint8_t)r, (uint8_t)g, (uint8_t)b, 255};
        return true;
    }
    if (sscanf(v, "rgba(%u, %u, %u, %lf)", &r, &g, &b, &a) == 4 || sscanf(v, "rgba(%u,%u,%u,%lf)", &r, &g, &b, &a) == 4) {
        *c = (PhTemaRgba){(uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)(a * 255.0 + 0.5)};
        return true;
    }
    return false;
}

static void prova_contro_base_css(const char *percorso)
{
    PhBuffer b = PH_BUFFER_VUOTO;
    CONTROLLA(ph_cfg_leggi_file(percorso, 1u << 20, &b, NULL) == 0);
    if (b.dati == NULL)
        return;
    static Dich base[400], gen[400];
    size_t nb = estrai((const char *)b.dati, base, 400);
    PhTema t;
    ph_tema_predefinito(&t);
    PhBuffer css = PH_BUFFER_VUOTO;
    CONTROLLA(ph_tema_css(&t, &css) == 0);
    size_t ng = estrai((const char *)css.dati, gen, 400);
    CONTROLLA(nb > 80);
    int confrontati = 0;
    for (size_t i = 0; i < nb; i++) {
        PhTemaRgba cb, cg;
        bool ok_b = leggi_valore(base[i].val, &cb);
        CONTROLLA(ok_b);
        bool trovato = false;
        for (size_t k = 0; k < ng; k++) {
            if (strcmp(base[i].sel, gen[k].sel) != 0 || strcmp(base[i].var, gen[k].var) != 0)
                continue;
            trovato = true;
            CONTROLLA(leggi_valore(gen[k].val, &cg) && ok_b && memcmp(&cb, &cg, sizeof cb) == 0);
            if (memcmp(&cb, &cg, sizeof cb) != 0)
                fprintf(stderr, "  %s { %s: base %s, tema %s }\n", base[i].sel, base[i].var, base[i].val, gen[k].val);
            confrontati++;
        }
        if (!trovato)
            fprintf(stderr, "  base.css: %s { %s } non e' nel CSS del tema\n", base[i].sel, base[i].var);
        CONTROLLA(trovato);
    }
    CONTROLLA(confrontati == (int)nb);
    /* Controllo inverso: ogni variabile di colore del tema (anche quelle derivate, come
     * --ph-barra-sfuma-0, e le due dello sfondo) esiste in base.css, allo stesso selettore e con lo
     * stesso valore: una variabile solo nel tema, o un valore cambiato solo di la', si vede. */
    for (size_t k = 0; k < ng; k++) {
        PhTemaRgba cg, cb;
        bool trovato = false;
        bool ok_g = leggi_valore(gen[k].val, &cg);
        CONTROLLA(ok_g);
        for (size_t i = 0; i < nb; i++) {
            if (strcmp(base[i].sel, gen[k].sel) != 0 || strcmp(base[i].var, gen[k].var) != 0)
                continue;
            trovato = true;
            CONTROLLA(leggi_valore(base[i].val, &cb) && ok_g && memcmp(&cb, &cg, sizeof cb) == 0);
        }
        if (!trovato)
            fprintf(stderr, "  tema: %s { %s } non e' in base.css\n", gen[k].sel, gen[k].var);
        CONTROLLA(trovato);
    }
    /* Il testo e' lo stesso anche per i valori scritti a due cifre (0.94 resta 0.94). */
    CONTROLLA(strstr((const char *)css.dati, "--ph-vetro-riempimento: rgba(233, 238, 241, 0.94);") != NULL);
    CONTROLLA(strstr((const char *)css.dati, "--ph-sfondo-da: #0e2638;") != NULL);
    CONTROLLA(strstr((const char *)css.dati, "--ph-sfondo-a: #1a625f;") != NULL);
    ph_buffer_libera(&css);
    ph_buffer_libera(&b);
}

/* ---------- regole degli errori ---------- */

static void prova_errori(void)
{
    PhTema def, t;
    PhErrore e = {{0}};
    ph_tema_predefinito(&def);
    CONTROLLA(strcmp(def.id, "default") == 0 && strcmp(def.nome, "Default") == 0 && def.di_fabbrica);
    CONTROLLA(def.sfondo.tipo == PH_CFG_SFONDO_SFUMATO && def.sfondo.colore_da == 0x0e2638 &&
              def.sfondo.colore_a == 0x1a625f && def.sfondo.direzione == PH_CFG_DIR_DIAGONALE);

    /* TOML rotto: il tema non esiste, *t = predefinito, il messaggio c'e' */
    memset(&t, 0xAB, sizeof t);
    CONTROLLA(leggi_s("name = \"X\"\n[dark\naccent = 1\n", &t, &e) == -1 && e.testo[0] != '\0');
    CONTROLLA(colori_uguali(&t, &def) && sfondo_uguale(&t, &def) && strcmp(t.id, "default") == 0);
    CONTROLLA(leggi_s("name = \"X\"\nname = \"Y\"\n", &t, NULL) == -1); /* chiave doppia: errore di TOML, e NULL regge */
    CONTROLLA(leggi("", 0, &t, NULL) == -1);
    /* testo NULL con una lunghezza qualunque: niente lettura (sarebbe fuori da ogni buffer), tema inesistente */
    memset(&t, 0xAB, sizeof t);
    CONTROLLA(ph_tema_da_testo(NULL, 4096, &t, &e) == -1 && colori_uguali(&t, &def) && strcmp(t.id, "default") == 0);
    CONTROLLA(ph_tema_da_testo(NULL, 0, &t, NULL) == -1);

    /* name mancante, di tipo sbagliato, vuoto, troppo lungo, con caratteri di controllo */
    CONTROLLA(leggi_s("[dark]\naccent = \"#112233\"\n", &t, &e) == -1 && colori_uguali(&t, &def));
    CONTROLLA(leggi_s("name = 3\n", &t, &e) == -1);
    CONTROLLA(leggi_s("name = \"\"\n", &t, &e) == -1);
    CONTROLLA(leggi_s("name = \"a\\nb\"\n", &t, &e) == -1);
    CONTROLLA(leggi_s("name = \"a\\u007fb\"\n", &t, &e) == -1);
    char lungo[200];
    snprintf(lungo, sizeof lungo, "name = \"%0*d\"\n", 64, 0);
    CONTROLLA(leggi_s(lungo, &t, &e) == -1); /* 64 byte */
    snprintf(lungo, sizeof lungo, "name = \"%0*d\"\n", 63, 0);
    CONTROLLA(leggi_s(lungo, &t, &e) == 0 && strlen(t.nome) == 63); /* 63 byte: il massimo */
    CONTROLLA(leggi_s("name = \"Elettrico \xC3\xA8\"\n", &t, &e) == 0 && strcmp(t.nome, "Elettrico \xC3\xA8") == 0);
    CONTROLLA(colori_uguali(&t, &def) && sfondo_uguale(&t, &def)); /* solo il nome: tutto il resto e' default */

    /* file troppo grande */
    char *grande = malloc(PH_TEMA_MAX_FILE + 1);
    if (grande == NULL)
        abort();
    memset(grande, '\n', PH_TEMA_MAX_FILE + 1); /* righe vuote: una riga da 64 KiB supererebbe il limite di riga del lettore */
    memcpy(grande, "name = \"X\"\n", 11);
    CONTROLLA(ph_tema_da_testo(grande, PH_TEMA_MAX_FILE + 1, &t, &e) == -1 && colori_uguali(&t, &def));
    CONTROLLA(ph_tema_da_testo(grande, PH_TEMA_MAX_FILE, &t, &e) == 0); /* esattamente al limite: va */
    free(grande);

    /* colore scritto male: il valore di default per QUELLA chiave, le altre valgono */
    int i_acc = indice("dark", "accent"), i_txt = indice("dark", "text"), i_bor = indice("dark", "border"),
        i_wid = indice("dark", "widget"), i_pan = indice("dark", "panel"), i_hov = indice("dark", "hover"),
        i_sep = indice("dark", "separator"), i_item = indice("dark", "item");
    CONTROLLA(i_acc >= 0 && i_txt >= 0 && i_bor >= 0 && i_wid >= 0 && i_pan >= 0 && i_hov >= 0 && i_sep >= 0 && i_item >= 0);
    const char *male =
        "name = \"Male\"\n"
        "[dark]\n"
        "accent = \"red\"\n"          /* nome di colore: no */
        "text = \"#12\"\n"            /* troppo corto */
        "border = 5\n"                /* tipo sbagliato */
        "widget = \"#gggggg\"\n"      /* cifre non esadecimali */
        "hover = \"#1122334\"\n"      /* 7 cifre */
        "separator = \"112233\"\n"    /* senza # */
        "item = \"#11223344556\"\n"   /* troppo lungo */
        "panel = \"#AbCdEf\"\n";      /* giusto, maiuscole e minuscole */
    CONTROLLA(leggi_s(male, &t, &e) == 0);
    CONTROLLA(rgba_e(t.colori[i_acc], def.colori[i_acc].r, def.colori[i_acc].g, def.colori[i_acc].b, def.colori[i_acc].a));
    CONTROLLA(memcmp(&t.colori[i_txt], &def.colori[i_txt], sizeof t.colori[0]) == 0);
    CONTROLLA(memcmp(&t.colori[i_bor], &def.colori[i_bor], sizeof t.colori[0]) == 0);
    CONTROLLA(memcmp(&t.colori[i_wid], &def.colori[i_wid], sizeof t.colori[0]) == 0);
    CONTROLLA(memcmp(&t.colori[i_hov], &def.colori[i_hov], sizeof t.colori[0]) == 0);
    CONTROLLA(memcmp(&t.colori[i_sep], &def.colori[i_sep], sizeof t.colori[0]) == 0);
    CONTROLLA(memcmp(&t.colori[i_item], &def.colori[i_item], sizeof t.colori[0]) == 0);
    CONTROLLA(rgba_e(t.colori[i_pan], 0xAB, 0xCD, 0xEF, 255));

    /* opacita' #rrggbbaa */
    const char *op = "name = \"Op\"\n[dark]\naccent = \"#11223380\"\ntext = \"#112233\"\nborder = \"#11223300\"\n"
                     "hover = \"#112233FF\"\n";
    CONTROLLA(leggi_s(op, &t, &e) == 0);
    CONTROLLA(rgba_e(t.colori[i_acc], 0x11, 0x22, 0x33, 0x80));
    CONTROLLA(rgba_e(t.colori[i_txt], 0x11, 0x22, 0x33, 0xFF));
    CONTROLLA(rgba_e(t.colori[i_bor], 0x11, 0x22, 0x33, 0x00));
    CONTROLLA(rgba_e(t.colori[i_hov], 0x11, 0x22, 0x33, 0xFF));
    PhBuffer css = PH_BUFFER_VUOTO;
    CONTROLLA(ph_tema_css(&t, &css) == 0);
    CONTROLLA(strstr((char *)css.dati, "--ph-accento: rgba(17, 34, 51, 0.5);") != NULL);
    CONTROLLA(strstr((char *)css.dati, "--ph-testo: #112233;") != NULL);
    CONTROLLA(strstr((char *)css.dati, "--ph-bordo: rgba(17, 34, 51, 0);") != NULL);
    CONTROLLA(strstr((char *)css.dati, "--ph-sopra: #112233;") != NULL);
    ph_buffer_libera(&css);

    /* chiavi e sezioni sconosciute si ignorano; una sezione ripetuta [[dark]] non vale */
    const char *ignote = "name = \"Ignote\"\nbanana = \"#000000\"\n[dark]\nfoo = \"#000000\"\n[dark2]\naccent = \"#000000\"\n"
                         "[wallpaper]\ncolour = \"#000000\"\n[[window]]\nfill = \"#000000\"\n[[light]]\naccent = \"#000000\"\n";
    CONTROLLA(leggi_s(ignote, &t, &e) == 0 && colori_uguali(&t, &def) && sfondo_uguale(&t, &def));
    /* la stessa chiave in un'altra sezione e' un'altra chiave */
    const char *altra = "name = \"Altra\"\n[light]\naccent = \"#000001\"\n";
    int i_lacc = indice("light", "accent");
    CONTROLLA(leggi_s(altra, &t, &e) == 0 && rgba_e(t.colori[i_lacc], 0, 0, 1, 255) &&
              memcmp(&t.colori[i_acc], &def.colori[i_acc], sizeof t.colori[0]) == 0);
    /* fill (sezione bar) e fill (sezione window) sono colori diversi */
    CONTROLLA(indice("bar", "fill") >= 0 && indice("bar", "fill-blur") >= 0 && indice("window", "fill") >= 0);

    /* sfondo: voce per voce */
    const char *w = "name = \"W\"\n[wallpaper]\nfrom = \"#010203\"\nto = \"#12345678\"\ndirection = \"vertical\"\n";
    CONTROLLA(leggi_s(w, &t, &e) == 0 && t.sfondo.colore_da == 0x010203 && t.sfondo.colore_a == 0x1a625f &&
              t.sfondo.direzione == PH_CFG_DIR_VERTICALE && t.sfondo.tipo == PH_CFG_SFONDO_SFUMATO);
    const char *dirs[] = {"diagonal", "vertical", "horizontal", "diagonal-reverse"};
    for (int d = 0; d < 4; d++) {
        char tx[128];
        snprintf(tx, sizeof tx, "name = \"D\"\n[wallpaper]\nfrom = \"#ABCDEF\"\ndirection = \"%s\"\n", dirs[d]);
        CONTROLLA(leggi_s(tx, &t, &e) == 0 && (int)t.sfondo.direzione == d && t.sfondo.colore_da == 0xABCDEF);
    }
    CONTROLLA(leggi_s("name = \"D\"\n[wallpaper]\ndirection = \"sideways\"\nfrom = 7\n", &t, &e) == 0 &&
              t.sfondo.direzione == PH_CFG_DIR_DIAGONALE && t.sfondo.colore_da == 0x0e2638);
    /* un nome con caratteri da CSS non arriva nel CSS */
    CONTROLLA(leggi_s("name = \"x}{; evil\"\n", &t, &e) == 0);
    CONTROLLA(ph_tema_css(&t, &css) == 0 && strstr((char *)css.dati, "evil") == NULL);
    ph_buffer_libera(&css);
}

static void prova_id(void)
{
    CONTROLLA(ph_tema_id_valido("default") && ph_tema_id_valido("a") && ph_tema_id_valido("a-b-9") &&
              ph_tema_id_valido("-"));
    char max[PH_TEMA_LUN_ID + 1];
    memset(max, 'a', PH_TEMA_LUN_ID);
    max[48] = '\0';
    CONTROLLA(ph_tema_id_valido(max)); /* 48 */
    max[48] = 'a';
    max[49] = '\0';
    CONTROLLA(!ph_tema_id_valido(max)); /* 49 */
    CONTROLLA(!ph_tema_id_valido(NULL) && !ph_tema_id_valido("") && !ph_tema_id_valido("A") &&
              !ph_tema_id_valido("a b") && !ph_tema_id_valido("a_b") && !ph_tema_id_valido("a.b") &&
              !ph_tema_id_valido("../x") && !ph_tema_id_valido("a/b") && !ph_tema_id_valido("\xC3\xA8") &&
              !ph_tema_id_valido("a\n"));
    PhTema t;
    CONTROLLA(ph_tema_carica("../default", &t) == 1 && strcmp(t.id, "default") == 0);
    CONTROLLA(ph_tema_carica("A", &t) == 1);
    CONTROLLA(ph_tema_carica(max, &t) == 1);
}

/* ---------- fabbrica ---------- */

static void prova_fabbrica(void)
{
    PhTema def, a, b, t;
    ph_tema_predefinito(&def);
    CONTROLLA(ph_tema_carica(NULL, &t) == 0 && strcmp(t.id, "default") == 0);
    CONTROLLA(ph_tema_carica("", &t) == 0 && strcmp(t.id, "default") == 0);
    CONTROLLA(ph_tema_carica("default", &t) == 0 && t.di_fabbrica && colori_uguali(&t, &def));
    CONTROLLA(ph_tema_carica("electric-blue", &a) == 0 && a.di_fabbrica && strcmp(a.id, "electric-blue") == 0 &&
              strcmp(a.nome, "Electric Blue") == 0);
    CONTROLLA(ph_tema_carica("electric-blue-dark", &b) == 0 && b.di_fabbrica &&
              strcmp(b.nome, "Electric Blue Dark") == 0);
    CONTROLLA(a.sfondo.colore_da == 0x030c1a && a.sfondo.colore_a == 0x0b3d6b && a.sfondo.direzione == PH_CFG_DIR_DIAGONALE);
    CONTROLLA(sfondo_uguale(&a, &b));
    CONTROLLA(rgba_e(a.colori[indice("dark", "accent")], 0x38, 0xc6, 0xff, 255));
    CONTROLLA(rgba_e(a.colori[indice("light", "accent")], 0x0a, 0x74, 0xc2, 255));
    CONTROLLA(rgba_e(b.colori[indice("light", "accent")], 0x38, 0xc6, 0xff, 255));
    /* "electric-blue" non nomina [window]: e' quella di default; "electric-blue-dark" la cambia */
    CONTROLLA(memcmp(&a.colori[indice("window", "fill")], &def.colori[indice("window", "fill")], sizeof a.colori[0]) == 0);
    CONTROLLA(rgba_e(b.colori[indice("window", "fill")], 5, 20, 40, 240));
    CONTROLLA(!colori_uguali(&a, &def) && !colori_uguali(&b, &def) && !colori_uguali(&a, &b));
    /* ogni tema di fabbrica produce un CSS con tutte le variabili, una volta per regola */
    const char *id[] = {"default", "electric-blue", "electric-blue-dark"};
    for (int k = 0; k < 3; k++) {
        CONTROLLA(ph_tema_carica(id[k], &t) == 0);
        PhBuffer css = PH_BUFFER_VUOTO;
        CONTROLLA(ph_tema_css(&t, &css) == 0 && css.dati != NULL);
        int apri = 0, chiudi = 0;
        for (size_t q = 0; q < css.lunghezza; q++) {
            apri += css.dati[q] == '{';
            chiudi += css.dati[q] == '}';
            CONTROLLA(css.dati[q] != ',' || css.dati[q + 1] == ' ' || css.dati[q + 1] == '\n');
        }
        CONTROLLA(apri == chiudi && apri == 7);
        for (int c = 0; c < PH_TEMA_N_COLORI; c++) {
            char riga[96];
            snprintf(riga, sizeof riga, "  %s: ", ph_tema_descrizione((PhTemaColore)c)->variabile);
            CONTROLLA(strstr((char *)css.dati, riga) != NULL);
        }
        ph_buffer_libera(&css);
    }
    /* il CSS non usa la virgola decimale nemmeno con una locale che la ha (se esiste) */
    if (setlocale(LC_NUMERIC, "it_IT.UTF-8") != NULL || setlocale(LC_NUMERIC, "de_DE.UTF-8") != NULL) {
        PhBuffer css = PH_BUFFER_VUOTO;
        CONTROLLA(ph_tema_css(&def, &css) == 0 && strstr((char *)css.dati, "0,94") == NULL &&
                  strstr((char *)css.dati, "0.94") != NULL);
        ph_buffer_libera(&css);
        setlocale(LC_NUMERIC, "C");
    }
}

/* ---------- file dell'utente ---------- */

static void tema_utente(const char *dir, const char *id, const char *nome)
{
    char p[700], tx[200];
    snprintf(p, sizeof p, "%s/%s.toml", dir, id);
    int n = snprintf(tx, sizeof tx, "name = \"%s\"\n[dark]\naccent = \"#0a0b0c\"\n", nome);
    scrivi_file(p, tx, (size_t)n);
}

static bool nell_elenco(const PhTemaVoce *v, size_t n, const char *id)
{
    for (size_t i = 0; i < n; i++)
        if (strcmp(v[i].id, id) == 0)
            return true;
    return false;
}

static void prova_utente(void)
{
    char c[300], k[300], dir[600], h[300];
    snprintf(h, sizeof h, "%s/home", radice);
    snprintf(c, sizeof c, "%s/cfg", radice);
    snprintf(k, sizeof k, "%s/cache", radice);
    mkdir(h, 0700);
    setenv("HOME", h, 1);
    setenv("XDG_CONFIG_HOME", c, 1);
    setenv("XDG_CACHE_HOME", k, 1);
    PhTemaVoce voci[PH_TEMA_MAX];
    PhTema t;

    /* niente cartella: solo i tre di fabbrica, default per primo; la cartella non viene creata */
    size_t n = ph_tema_elenca(voci, PH_TEMA_MAX);
    CONTROLLA(n == 3 && strcmp(voci[0].id, "default") == 0 && strcmp(voci[1].id, "electric-blue") == 0 &&
              strcmp(voci[2].id, "electric-blue-dark") == 0 && voci[0].di_fabbrica && voci[2].di_fabbrica);
    CONTROLLA(strcmp(voci[0].nome, "Default") == 0 && strcmp(voci[1].nome, "Electric Blue") == 0);
    snprintf(dir, sizeof dir, "%s/YASDE/themes", c);
    CONTROLLA(access(dir, F_OK) != 0);
    CONTROLLA(ph_tema_elenca(voci, 2) == 2 && ph_tema_elenca(voci, 0) == 0);
    CONTROLLA(ph_tema_carica("manca", &t) == 1 && strcmp(t.id, "default") == 0);

    char base[600];
    snprintf(base, sizeof base, "%s/YASDE", c);
    mkdir(c, 0700);
    mkdir(base, 0700);
    mkdir(dir, 0700);
    /* validi, con nomi in ordine diverso da quello degli id; "alpha" minuscolo prima di "Beta" */
    tema_utente(dir, "b-tema", "Beta");
    tema_utente(dir, "a-tema", "Zulu");
    tema_utente(dir, "c-tema", "alpha");
    tema_utente(dir, "d2", "Beta");
    tema_utente(dir, "d1", "Beta");
    /* da scartare */
    char p[700];
    snprintf(p, sizeof p, "%s/rotto.toml", dir);
    scrivi_file(p, "name = \"R\"\n[dark\n", 17);
    snprintf(p, sizeof p, "%s/senzanome.toml", dir);
    scrivi_file(p, "[dark]\naccent = \"#000000\"\n", 25);
    snprintf(p, sizeof p, "%s/Maiuscole.toml", dir);
    scrivi_file(p, "name = \"M\"\n", 11);
    snprintf(p, sizeof p, "%s/con_trattino_basso.toml", dir);
    scrivi_file(p, "name = \"M\"\n", 11);
    snprintf(p, sizeof p, "%s/nota.txt", dir);
    scrivi_file(p, "name = \"N\"\n", 11);
    snprintf(p, sizeof p, "%s/senza-estensione", dir);
    scrivi_file(p, "name = \"N\"\n", 11);
    snprintf(p, sizeof p, "%s/.toml", dir);
    scrivi_file(p, "name = \"N\"\n", 11);
    /* id di fabbrica: il file dell'utente si ignora */
    snprintf(p, sizeof p, "%s/default.toml", dir);
    scrivi_file(p, "name = \"Hacked\"\n[dark]\naccent = \"#000000\"\n", 41);
    snprintf(p, sizeof p, "%s/electric-blue.toml", dir);
    scrivi_file(p, "name = \"Hacked\"\n", 15);
    /* collegamento simbolico a un file valido, cartella, FIFO, file troppo grande */
    char vero[700];
    snprintf(vero, sizeof vero, "%s/b-tema.toml", dir);
    snprintf(p, sizeof p, "%s/link.toml", dir);
    CONTROLLA(symlink(vero, p) == 0);
    snprintf(p, sizeof p, "%s/cartella.toml", dir);
    CONTROLLA(mkdir(p, 0700) == 0);
    snprintf(p, sizeof p, "%s/fifo.toml", dir);
    CONTROLLA(mkfifo(p, 0600) == 0);
    snprintf(p, sizeof p, "%s/grande.toml", dir);
    {
        size_t g = PH_TEMA_MAX_FILE + 1;
        char *b = malloc(g);
        if (b == NULL)
            abort();
        memset(b, '\n', g);
        memcpy(b, "name = \"G\"\n", 11);
        scrivi_file(p, b, g);
        free(b);
    }

    n = ph_tema_elenca(voci, PH_TEMA_MAX);
    const char *attesi[] = {"default", "electric-blue", "electric-blue-dark", "c-tema", "b-tema", "d1", "d2", "a-tema"};
    CONTROLLA(n == 8);
    for (size_t i = 0; i < n && i < 8; i++) {
        if (strcmp(voci[i].id, attesi[i]) != 0)
            fprintf(stderr, "  elenco[%zu] = %s, atteso %s\n", i, voci[i].id, attesi[i]);
        CONTROLLA(strcmp(voci[i].id, attesi[i]) == 0);
        CONTROLLA(voci[i].di_fabbrica == (i < 3));
    }
    CONTROLLA(strcmp(voci[3].nome, "alpha") == 0 && strcmp(voci[7].nome, "Zulu") == 0);
    const char *no[] = {"rotto", "senzanome", "Maiuscole", "link", "cartella", "fifo", "grande", "nota"};
    for (size_t i = 0; i < 8; i++)
        CONTROLLA(!nell_elenco(voci, n, no[i]));
    CONTROLLA(ph_tema_elenca(voci, 5) == 5);

    /* carica: utente valido */
    CONTROLLA(ph_tema_carica("b-tema", &t) == 0 && !t.di_fabbrica && strcmp(t.id, "b-tema") == 0 &&
              strcmp(t.nome, "Beta") == 0 && rgba_e(t.colori[indice("dark", "accent")], 0x0a, 0x0b, 0x0c, 255));
    /* gli id di fabbrica restano quelli di fabbrica */
    CONTROLLA(ph_tema_carica("default", &t) == 0 && strcmp(t.nome, "Default") == 0 && t.di_fabbrica &&
              !rgba_e(t.colori[indice("dark", "accent")], 0, 0, 0, 255));
    CONTROLLA(ph_tema_carica("electric-blue", &t) == 0 && strcmp(t.nome, "Electric Blue") == 0);
    /* da scartare: 1 e predefinito */
    PhTema def;
    ph_tema_predefinito(&def);
    const char *rifiutati[] = {"rotto", "senzanome", "link", "cartella", "fifo", "grande", "Maiuscole", "nota", "manca"};
    for (size_t i = 0; i < sizeof rifiutati / sizeof rifiutati[0]; i++) {
        memset(&t, 0x5A, sizeof t);
        CONTROLLA(ph_tema_carica(rifiutati[i], &t) == 1 && strcmp(t.id, "default") == 0 && colori_uguali(&t, &def));
    }
    /* il tema dell'utente puo' essere piu' di PH_TEMA_MAX: l'elenco si ferma, i di fabbrica ci sono sempre */
    for (int i = 0; i < PH_TEMA_MAX + 10; i++) {
        char id[32], nome[32];
        snprintf(id, sizeof id, "molti-%03d", i);
        snprintf(nome, sizeof nome, "Molti %03d", i);
        tema_utente(dir, id, nome);
    }
    n = ph_tema_elenca(voci, PH_TEMA_MAX);
    CONTROLLA(n == PH_TEMA_MAX && strcmp(voci[0].id, "default") == 0 && strcmp(voci[2].id, "electric-blue-dark") == 0);
}

/* Una cartella con moltissimi file dal nome valido: l'elenco non va in crash, si ferma a PH_TEMA_MAX,
 * i temi di fabbrica ci sono sempre e non si scorre piu' di PH_TEMA_LETTURE_MAX voci. File minimi. */
static void prova_molti_file(void)
{
    char c[300], dir[600], base[600];
    snprintf(c, sizeof c, "%s/cfg2", radice);
    setenv("XDG_CONFIG_HOME", c, 1);
    snprintf(base, sizeof base, "%s/YASDE", c);
    snprintf(dir, sizeof dir, "%s/YASDE/themes", c);
    mkdir(c, 0700);
    mkdir(base, 0700);
    mkdir(dir, 0700);
    const size_t quanti = PH_TEMA_LETTURE_MAX + 300; /* piu' del tetto di voci scorse, e di 1024 nomi validi */
    for (size_t i = 0; i < quanti; i++) {
        char p[700], nome[16];
        snprintf(p, sizeof p, "%s/m%05zu.toml", dir, i);
        snprintf(nome, sizeof nome, "n%zu", i);
        char tx[48];
        int n = snprintf(tx, sizeof tx, "name = \"%s\"\n", nome);
        scrivi_file(p, tx, (size_t)n);
    }
    static PhTemaVoce voci[PH_TEMA_MAX + 8];
    size_t letti = 0;
    size_t n = ph_tema_elenca_conta(voci, PH_TEMA_MAX + 8, &letti);
    CONTROLLA(n == PH_TEMA_MAX);
    CONTROLLA(n >= 3 && strcmp(voci[0].id, "default") == 0 && strcmp(voci[1].id, "electric-blue") == 0 &&
              strcmp(voci[2].id, "electric-blue-dark") == 0);
    CONTROLLA(letti <= PH_TEMA_LETTURE_MAX && letti > 1024);

    /* Tetto sulle voci scorse in totale: una cartella piena di file che non sono temi (nomi non
     * validi, che il tetto dei nomi non conta) non si scorre tutta. */
    snprintf(c, sizeof c, "%s/cfg3", radice);
    setenv("XDG_CONFIG_HOME", c, 1);
    snprintf(base, sizeof base, "%s/YASDE", c);
    snprintf(dir, sizeof dir, "%s/YASDE/themes", c);
    mkdir(c, 0700);
    mkdir(base, 0700);
    mkdir(dir, 0700);
    for (size_t i = 0; i < PH_TEMA_LETTURE_MAX + 300; i++) {
        char p[700];
        snprintf(p, sizeof p, "%s/x%05zu.txt", dir, i);
        scrivi_file(p, "x", 1);
    }
    n = ph_tema_elenca_conta(voci, PH_TEMA_MAX + 8, &letti);
    CONTROLLA(n >= 3 && strcmp(voci[0].id, "default") == 0);
    CONTROLLA(letti == PH_TEMA_LETTURE_MAX);
}

/* ---- Importazione (PIANO §11.9) ---- */
static void id_nome(const char *nome, const char *atteso, int riga)
{
    char id[PH_TEMA_LUN_ID];
    ph_tema_id_da_nome_file(nome, id);
    if (strcmp(id, atteso) != 0) {
        fprintf(stderr, "%s:%d: id di \"%s\": atteso \"%s\", trovato \"%s\"\n", __FILE__, riga, nome != NULL ? nome : "(null)",
                atteso, id);
        errori++;
    }
    CONTROLLA(ph_tema_id_valido(id));
}
#define ID_NOME(n, a) id_nome(n, a, __LINE__)

static bool file_uguale(const char *percorso, const char *testo, size_t n)
{
    FILE *f = fopen(percorso, "rb");
    if (f == NULL)
        return false;
    char buf[70000];
    size_t r = fread(buf, 1, sizeof buf, f);
    fclose(f);
    return r == n && memcmp(buf, testo, n) == 0;
}

static void prova_importa(void)
{
    /* Id dal nome del file. */
    ID_NOME("mio.toml", "mio");
    ID_NOME("/home/utente/Scaricati/Mio Tema.TOML", "mio-tema");
    ID_NOME("Blu__Notte!!v2.toml", "blu-notte-v2");
    ID_NOME("--ab--.toml", "ab");
    ID_NOME("caff\xc3\xa8 \xe6\x97\xa5\xe6\x9c\xac.toml", "caff");   /* unicode: ogni byte fuori da [a-z0-9] e' un trattino */
    ID_NOME("\xe6\x97\xa5\xe6\x9c\xac.toml", "theme");               /* resta vuoto */
    ID_NOME("!!!.toml", "theme");
    ID_NOME(".toml", "toml"); /* un nome che inizia col punto non ha estensione */
    ID_NOME("", "theme");
    ID_NOME(NULL, "theme");
    ID_NOME("senza-estensione", "senza-estensione");
    ID_NOME("a.b.toml", "a-b");
    ID_NOME("dir.d/nome", "nome");
    /* fabbrica: suffisso */
    ID_NOME("default.toml", "default-2");
    ID_NOME("Default.TOML", "default-2");
    ID_NOME("electric-blue.toml", "electric-blue-2");
    ID_NOME("Electric Blue Dark.toml", "electric-blue-dark-2");
    /* lunghissimo: al massimo 48, niente trattino in coda dopo il taglio */
    {
        char lungo[300];
        memset(lungo, 'a', 100);
        lungo[100] = '\0';
        char atteso[64];
        memset(atteso, 'a', 48);
        atteso[48] = '\0';
        strcat(lungo, ".toml");
        ID_NOME(lungo, atteso);
        char l2[300];
        memset(l2, 'a', 47);
        l2[47] = ' ';
        memset(l2 + 48, 'b', 20);
        l2[68] = '\0';
        memset(atteso, 'a', 47);
        atteso[47] = '\0'; /* il 48-esimo sarebbe un trattino: tolto */
        ID_NOME(l2, atteso);
    }

    char c[300], k[300], dir[400], p[500];
    snprintf(c, sizeof c, "%s/imp-config", radice);
    snprintf(k, sizeof k, "%s/imp-cache", radice);
    setenv("XDG_CONFIG_HOME", c, 1);
    setenv("XDG_CACHE_HOME", k, 1);
    snprintf(dir, sizeof dir, "%s/YASDE/themes", c);
    char id[PH_TEMA_LUN_ID];
    PhErrore e;
    memset(&e, 0, sizeof e);
    PhTemaVoce voci[PH_TEMA_MAX];

    /* non valido: nulla scritto, nemmeno la cartella */
    const char *rotto = "name = \"R\"\n[dark\n";
    CONTROLLA(ph_tema_importa("rotto.toml", rotto, strlen(rotto), id, &e) == -1);
    CONTROLLA(ph_tema_importa("vuoto.toml", "", 0, id, &e) == -1);
    CONTROLLA(ph_tema_importa("nonome.toml", "[dark]\naccent = \"#ffffff\"\n", 26, id, &e) == -1);
    CONTROLLA(ph_tema_importa("n.toml", NULL, 5, id, &e) == -1);
    CONTROLLA(access(dir, F_OK) != 0);

    /* valido: scritto IDENTICO (con il file che aveva anche chiavi sconosciute e un commento), elencato */
    const char *buono = "# il mio tema\nname = \"Mio Blu\"\nchiave-sconosciuta = 1\n[wallpaper]\nfrom = \"#102030\"\nto = \"#405060\"\n";
    CONTROLLA(ph_tema_importa("/x/Mio Blu.toml", buono, strlen(buono), id, &e) == 0 && strcmp(id, "mio-blu") == 0);
    snprintf(p, sizeof p, "%s/mio-blu.toml", dir);
    CONTROLLA(file_uguale(p, buono, strlen(buono)));
    size_t n = ph_tema_elenca(voci, PH_TEMA_MAX);
    bool trovato = false;
    for (size_t i = 0; i < n; i++)
        trovato = trovato || (strcmp(voci[i].id, "mio-blu") == 0 && strcmp(voci[i].nome, "Mio Blu") == 0 && !voci[i].di_fabbrica);
    CONTROLLA(n == 4 && trovato);
    PhTema t;
    CONTROLLA(ph_tema_carica("mio-blu", &t) == 0 && t.sfondo.colore_da == 0x102030);

    /* un id di fabbrica: suffisso, il tema di fabbrica resta intatto */
    CONTROLLA(ph_tema_importa("default.toml", buono, strlen(buono), id, &e) == 0 && strcmp(id, "default-2") == 0);
    CONTROLLA(ph_tema_carica("default", &t) == 0 && t.di_fabbrica && strcmp(t.nome, "Default") == 0);
    CONTROLLA(ph_tema_carica("default-2", &t) == 0 && !t.di_fabbrica && strcmp(t.nome, "Mio Blu") == 0);

    /* sostituzione di un tema dell'utente esistente */
    const char *nuovo = "name = \"Mio Blu v2\"\n[wallpaper]\nfrom = \"#aabbcc\"\nto = \"#112233\"\n";
    CONTROLLA(ph_tema_importa("mio-blu.toml", nuovo, strlen(nuovo), id, &e) == 0 && strcmp(id, "mio-blu") == 0);
    CONTROLLA(file_uguale(p, nuovo, strlen(nuovo)));
    CONTROLLA(ph_tema_carica("mio-blu", &t) == 0 && strcmp(t.nome, "Mio Blu v2") == 0 && t.sfondo.colore_da == 0xaabbcc);
    CONTROLLA(ph_tema_elenca(voci, PH_TEMA_MAX) == 5);

    /* un collegamento simbolico gia' presente in themes/<id>.toml, verso un file FUORI dalla cartella: l'importazione
     * lo sostituisce con un file normale e il file esterno resta INTATTO (mai scrivere "attraverso" il collegamento) */
    {
        char esterno[500], lnk[600];
        snprintf(esterno, sizeof esterno, "%s/esterno.toml", radice);
        scrivi_file(esterno, "NON TOCCARE", 11);
        snprintf(lnk, sizeof lnk, "%s/collegato.toml", dir);
        CONTROLLA(symlink(esterno, lnk) == 0);
        CONTROLLA(ph_tema_importa("collegato.toml", buono, strlen(buono), id, &e) == 0 && strcmp(id, "collegato") == 0);
        CONTROLLA(file_uguale(esterno, "NON TOCCARE", 11));
        struct stat sl;
        CONTROLLA(lstat(lnk, &sl) == 0 && S_ISREG(sl.st_mode) && !S_ISLNK(sl.st_mode));
        CONTROLLA(file_uguale(lnk, buono, strlen(buono)));
        CONTROLLA(ph_tema_carica("collegato", &t) == 0 && strcmp(t.nome, "Mio Blu") == 0);
        remove(lnk);
    }

    /* un file non valido sopra uno esistente: il vecchio resta com'era */
    CONTROLLA(ph_tema_importa("mio-blu.toml", rotto, strlen(rotto), id, &e) == -1);
    CONTROLLA(file_uguale(p, nuovo, strlen(nuovo)));

    /* oltre 64 KiB: rifiutato (anche se l'inizio e' valido), nulla scritto */
    {
        size_t grande = PH_TEMA_MAX_FILE + 1;
        char *g = malloc(grande);
        memset(g, '\n', grande); /* righe vuote: nessuna riga oltre il limite del lettore */
        memcpy(g, buono, strlen(buono));
        CONTROLLA(ph_tema_importa("grande.toml", g, grande, id, &e) == -1);
        snprintf(p, sizeof p, "%s/grande.toml", dir);
        CONTROLLA(access(p, F_OK) != 0);
        /* esattamente 64 KiB: passa */
        CONTROLLA(ph_tema_importa("limite.toml", g, PH_TEMA_MAX_FILE, id, &e) == 0 && strcmp(id, "limite") == 0);
        free(g);
    }

    /* scrittura fallita: la cartella di configurazione e' un FILE (non si puo' creare themes/): -2, nessun
     * tema nuovo, nessun file a meta' */
    char c2[300];
    snprintf(c2, sizeof c2, "%s/imp-config-file", radice);
    scrivi_file(c2, "x", 1);
    setenv("XDG_CONFIG_HOME", c2, 1);
    CONTROLLA(ph_tema_importa("nuovo.toml", buono, strlen(buono), id, &e) == -2 && e.testo[0] != '\0');
    CONTROLLA(ph_tema_carica("nuovo", &t) == 1);
    n = ph_tema_elenca(voci, PH_TEMA_MAX);
    CONTROLLA(n == 3);
    setenv("XDG_CONFIG_HOME", c, 1);
    /* la scrittura fallita sopra un tema esistente non lo tocca: cartella themes in sola lettura */
    if (geteuid() != 0) {
        snprintf(p, sizeof p, "%s/mio-blu.toml", dir);
        chmod(dir, 0500);
        CONTROLLA(ph_tema_importa("mio-blu.toml", buono, strlen(buono), id, &e) == -2);
        CONTROLLA(file_uguale(p, nuovo, strlen(nuovo)));
        chmod(dir, 0700);
        DIR *d = opendir(dir);
        int temp = 0;
        for (struct dirent *v; d != NULL && (v = readdir(d)) != NULL;)
            if (strcmp(v->d_name, ".") != 0 && strcmp(v->d_name, "..") != 0 &&
                (strlen(v->d_name) < 5 || strcmp(v->d_name + strlen(v->d_name) - 5, ".toml") != 0))
                temp++;
        if (d != NULL)
            closedir(d);
        CONTROLLA(temp == 0); /* nessun file temporaneo a meta' */
    }
}

int main(int argc, char **argv)
{
    snprintf(radice, sizeof radice, "/tmp/prova_tema_XXXXXX");
    if (mkdtemp(radice) == NULL) {
        perror("mkdtemp");
        return 2;
    }
    prova_elenco_colori();
    prova_errori();
    prova_id();
    prova_fabbrica();
    if (argc > 1)
        prova_contro_base_css(argv[1]);
    else {
        fprintf(stderr, "manca il percorso di base.css\n");
        errori++;
    }
    prova_utente();
    prova_molti_file();
    prova_importa();
    nftw(radice, rm_voce, 16, FTW_DEPTH | FTW_PHYS);
    if (errori == 0)
        printf("prova_tema: tutto bene\n");
    return errori == 0 ? 0 : 1;
}
