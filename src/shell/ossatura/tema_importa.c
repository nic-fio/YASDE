/* Importazione di un tema da un file scelto dall'utente (PIANO §11.9): lettura limitata e controllo del
 * file. Interno al pezzo shell-ossatura. Blocca (disco, magari rete): chi la usa nell'app la chiama FUORI dal
 * thread GTK (cambio.c); il passo `importa:` del demo la chiama direttamente. */
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <glib.h>

#include "config/tema.h"
#include "logica.h"

static ssize_t lettura_fd(void *utente, void *buf, size_t n)
{
    return read(GPOINTER_TO_INT(utente), buf, n);
}

int ph_ossatura_leggi_limitato(PhLetturaFn leggi, void *utente, char *buf, size_t cap, size_t *letti)
{
    size_t n = 0;
    while (n < cap) {
        ssize_t r = leggi(utente, buf + n, cap - n);
        if (r < 0 && errno == EINTR)
            continue; /* interrotta da un segnale: si ritenta */
        if (r < 0) {
            *letti = n;
            return -1; /* errore vero: NON e' la fine del file */
        }
        if (r == 0)
            break; /* fine del file */
        n += (size_t)r;
    }
    *letti = n;
    return 0;
}

int ph_ossatura_tema_importa_file(const char *percorso, char *id_out, PhErrore *e)
{
    if (percorso == NULL || percorso[0] == '\0') {
        ph_errore(e, "nessun file");
        return -1;
    }
    /* O_NONBLOCK: un FIFO non blocca l'apertura; i controlli sono sul descrittore aperto (nessuna finestra
     * fra controllo e lettura). Un collegamento simbolico scelto dall'utente nel selettore si segue. */
    int fd = open(percorso, O_RDONLY | O_NONBLOCK | O_NOCTTY | O_CLOEXEC);
    if (fd < 0) {
        ph_errore(e, "non riesco ad aprire il file");
        return -1;
    }
    struct stat st;
    if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode)) {
        close(fd);
        ph_errore(e, "non e' un file normale");
        return -1;
    }
    /* Al massimo PH_TEMA_MAX_FILE + 1 byte: uno in piu' basta per sapere che e' troppo grande. */
    char *buf = malloc((size_t)PH_TEMA_MAX_FILE + 1);
    if (buf == NULL) {
        close(fd);
        ph_errore(e, "memoria esaurita");
        return -1;
    }
    size_t n = 0;
    int lettura = ph_ossatura_leggi_limitato(lettura_fd, GINT_TO_POINTER(fd), buf, (size_t)PH_TEMA_MAX_FILE + 1, &n);
    close(fd);
    if (lettura < 0) { /* errore di lettura (disco, rete, chiavetta tolta): mai importare un file a meta' */
        free(buf);
        ph_errore(e, "non riesco a leggere il file");
        return -1;
    }
    int r = ph_tema_importa(percorso, buf, n, id_out, e); /* n > PH_TEMA_MAX_FILE: -1, nulla scritto */
    free(buf);
    return r;
}
