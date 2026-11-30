/* Finestra principale (F-01, specifica 5.1, mockup righe 40-61): la finestra
 * host con la radice della shell dentro. Barra del titolo di sistema con i
 * controlli standard e UN pulsante "Schermo intero"; in schermo intero GTK
 * nasconde la barra e una striscia di 6 px sul bordo alto si espande a 36 px
 * al passaggio del mouse. Qui nasce anche lo stato host (4.14): finestra
 * minimizzata o sospesa -> ph_shell_imposta_host. */
#include <string.h>

#include "config/lingua.h"
#include "logica.h"
#include "ossatura.h"

typedef struct {
    PhShell *sh;
    GtkWindow *win;
    GtkWidget *barra;       /* GtkHeaderBar */
    GtkWidget *pulsante;    /* "Schermo intero" nella barra del titolo */
    GtkWidget *striscia;    /* PH_STRATO_TITOLO_HOST */
    GtkWidget *rivela;      /* GtkRevealer dentro la striscia */
    GtkWidget *pulsante_striscia;
    GdkSurface *superficie; /* quella a cui sono collegato "notify::state" */
    gulong id_stato;
    bool visibile;          /* ultimo stato host comunicato */
    /* Menu dei telefoni (YASDE 2.4). Due pulsanti uguali: uno nella barra del titolo, uno nella
     * striscia dello schermo intero. Ognuno ha un GtkPopover (superficie propria: i popup della
     * shell vivono sotto il velo e la scheda di connessione, e il menu serve proprio li'). */
    PhFinestraMenu menu;
    bool ha_menu;
    GtkWidget *menu_barra;      /* GtkMenuButton nella barra del titolo (resta per sempre) */
    GtkWidget *menu_striscia;   /* GtkMenuButton nella striscia (nasce con la striscia) */
    GtkEventController *mov_striscia; /* movimento del puntatore sulla striscia */
    bool popover_striscia_aperto; /* la striscia non si richiude finche' e' aperto */
    GCancellable *annulla_dialogo; /* selettore di file dell'importazione di un tema aperto (NULL = nessuno) */
    int intero_prova;           /* solo prove: -1 = lo dice la finestra, 0/1 = forzato (lo schermo
                                   virtuale di prova non da' lo schermo intero) */
} Finestra;

static bool e_intero(Finestra *f)
{
    return f->intero_prova >= 0 ? f->intero_prova == 1 : gtk_window_is_fullscreen(f->win);
}

/* Icona del menu dei telefoni: tre linee, nello stile delle altre icone della barra del titolo
 * (tratto da 1.5 su 16x16, spigoli vivi). Non e' nel mockup e non e' un file: solo un tracciato. */
static const PhShellIcona ICONA_MENU = {"M2.5 4h11M2.5 8h11M2.5 12h11", NULL, 16, 16, 1.5f, 16, 16, true};

/* ---- Stato host (4.14) --------------------------------------------------- */
static void host_aggiorna(Finestra *f)
{
    if (f->sh == NULL)
        return; /* la shell e' stata liberata: la finestra non parla piu' con lei */
    bool visibile = true;
    if (f->superficie != NULL && GDK_IS_TOPLEVEL(f->superficie))
        visibile = ph_host_visibile_da_stato(gdk_toplevel_get_state(GDK_TOPLEVEL(f->superficie)));
    bool intero = e_intero(f);
    if (visibile != f->visibile) {
        f->visibile = visibile;
        if (!visibile)
            ph_shell_decisione("schermo del PC non visibile", "finestra host minimizzata o sospesa");
        else
            ph_shell_decisione("schermo del PC visibile", "finestra host di nuovo visibile");
    }
    /* Lo imposta alla shell, che avvisa (PH_SHELL_EV_HOST) solo se cambia. */
    ph_shell_imposta_host(f->sh, visibile, intero);
}

static void su_stato_toplevel(GObject *o, GParamSpec *p, gpointer dati)
{
    (void)o;
    (void)p;
    host_aggiorna(dati);
}

static void superficie_scollega(Finestra *f)
{
    if (f->superficie != NULL && f->id_stato != 0)
        g_signal_handler_disconnect(f->superficie, f->id_stato);
    f->superficie = NULL;
    f->id_stato = 0;
}

static void su_realize(GtkWidget *w, gpointer dati)
{
    Finestra *f = dati;
    GdkSurface *s = gtk_native_get_surface(GTK_NATIVE(w));
    superficie_scollega(f);
    if (s != NULL) {
        f->superficie = s;
        f->id_stato = g_signal_connect(s, "notify::state", G_CALLBACK(su_stato_toplevel), f);
    }
    host_aggiorna(f);
}

static void su_unrealize(GtkWidget *w, gpointer dati)
{
    (void)w;
    superficie_scollega(dati);
}

/* ---- Schermo intero -------------------------------------------------------- */
static void schermo_intero_alterna(Finestra *f)
{
    if (gtk_window_is_fullscreen(f->win))
        gtk_window_unfullscreen(f->win);
    else
        gtk_window_fullscreen(f->win);
}

static void su_pulsante(GtkButton *b, gpointer dati)
{
    (void)b;
    schermo_intero_alterna(dati);
}

static void aspetto_intero(Finestra *f)
{
    bool intero = e_intero(f);
    /* Nella barra del titolo l'etichetta cambia; in schermo intero la barra
     * non c'e' e compare la striscia. Entrare e uscire non tocca i flussi. */
    if (intero)
        ph_shell_etichetta(f->pulsante, ph_t("Esci da schermo intero"), ph_t("Esci da schermo intero"));
    else
        ph_shell_etichetta(f->pulsante, ph_t("Schermo intero"), ph_t("Schermo intero"));
    /* Un menu aperto in una delle due sedi si chiude: il suo pulsante sta per sparire. */
    ph_finestra_chiudi_menu(f->win);
    gtk_widget_set_visible(f->barra, !intero);
    gtk_widget_set_visible(f->striscia, intero);
    if (!intero)
        gtk_revealer_set_reveal_child(GTK_REVEALER(f->rivela), FALSE);
}

static void su_schermo_intero(GObject *o, GParamSpec *p, gpointer dati)
{
    (void)o;
    (void)p;
    Finestra *f = dati;
    if (f->sh == NULL)
        return;
    aspetto_intero(f);
    host_aggiorna(f);
}

static gboolean su_tasto(GtkEventControllerKey *k, guint tasto, guint codice, GdkModifierType stato,
                         gpointer dati)
{
    (void)k;
    (void)codice;
    (void)stato;
    /* F11 e' della shell: non va al telefono (4.10). */
    if (tasto == GDK_KEY_F11) {
        schermo_intero_alterna(dati);
        return TRUE;
    }
    return FALSE;
}

/* ---- Striscia: 6 px che si espandono a 36 px al passaggio del mouse ------- */
static void su_entra(GtkEventControllerMotion *c, double x, double y, gpointer dati)
{
    (void)c;
    (void)x;
    (void)y;
    Finestra *f = dati;
    if (f->rivela != NULL)
        gtk_revealer_set_reveal_child(GTK_REVEALER(f->rivela), TRUE);
}

static void su_esce(GtkEventControllerMotion *c, gpointer dati)
{
    (void)c;
    Finestra *f = dati;
    /* Con il menu aperto il puntatore sta sul popover (altra superficie): la striscia
     * resta com'e' e si richiude alla chiusura del menu. */
    if (f->popover_striscia_aperto || f->rivela == NULL)
        return;
    gtk_revealer_set_reveal_child(GTK_REVEALER(f->rivela), FALSE);
}

/* ---- Importazione di un tema: selettore di file ----------------------------------------------------- */
typedef struct {
    Finestra *f;
    GCancellable *annulla; /* un riferimento nostro; lo stesso oggetto sta in f->annulla_dialogo */
} DialogoImporta;

static void dialogo_importa_finito(GObject *sorgente, GAsyncResult *r, gpointer dati)
{
    DialogoImporta *d = dati;
    GFile *file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(sorgente), r, NULL); /* NULL: annullato o errore */
    /* Annullato (la finestra e' stata liberata): f potrebbe non esistere piu', non si tocca. */
    if (!g_cancellable_is_cancelled(d->annulla)) {
        Finestra *f = d->f;
        g_clear_object(&f->annulla_dialogo);
        if (file != NULL && f->ha_menu && f->menu.importa != NULL) {
            /* Un file senza percorso locale (altra origine): percorso NULL, e chi riceve lo dice all'utente. */
            char *percorso = g_file_get_path(file);
            f->menu.importa(f->menu.utente, percorso);
            g_free(percorso);
        }
    }
    g_clear_object(&file);
    g_object_unref(d->annulla);
    g_free(d);
}

static void dialogo_importa_apri(Finestra *f)
{
    if (f->annulla_dialogo != NULL)
        return; /* gia' aperto (e modale) */
    GtkFileDialog *dlg = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dlg, ph_t("Importa tema"));
    gtk_file_dialog_set_modal(dlg, TRUE);
    GListStore *filtri = g_list_store_new(GTK_TYPE_FILE_FILTER);
    GtkFileFilter *toml = gtk_file_filter_new();
    gtk_file_filter_set_name(toml, ph_t("File di tema (*.toml)"));
    gtk_file_filter_add_pattern(toml, "*.toml");
    g_list_store_append(filtri, toml);
    GtkFileFilter *tutti = gtk_file_filter_new();
    gtk_file_filter_set_name(tutti, ph_t("Tutti i file"));
    gtk_file_filter_add_pattern(tutti, "*");
    g_list_store_append(filtri, tutti);
    gtk_file_dialog_set_filters(dlg, G_LIST_MODEL(filtri));
    gtk_file_dialog_set_default_filter(dlg, toml);
    g_object_unref(toml);
    g_object_unref(tutti);
    g_object_unref(filtri);
    DialogoImporta *d = g_new0(DialogoImporta, 1);
    d->f = f;
    d->annulla = g_cancellable_new();
    f->annulla_dialogo = g_object_ref(d->annulla);
    gtk_file_dialog_open(dlg, f->win, d->annulla, dialogo_importa_finito, d);
    g_object_unref(dlg);
}

/* ---- Menu dei telefoni ---------------------------------------------------------- */
static void menu_voce_clic(GtkButton *b, gpointer dati)
{
    Finestra *f = dati;
    GtkWidget *pop = gtk_widget_get_ancestor(GTK_WIDGET(b), GTK_TYPE_POPOVER);
    gpointer v = g_object_get_data(G_OBJECT(b), "ph-ossatura-voce");
    /* La scelta e' un clic: chi la riceve non fa nulla qui dentro (il riavvio parte da un
     * giro successivo del ciclo principale). Il menu si chiude prima. */
    if (pop != NULL)
        gtk_popover_popdown(GTK_POPOVER(pop));
    if (f->sh == NULL || !f->ha_menu)
        return;
    if (g_object_get_data(G_OBJECT(b), "ph-ossatura-importa") != NULL) {
        dialogo_importa_apri(f);
        return;
    }
    gpointer t = g_object_get_data(G_OBJECT(b), "ph-ossatura-tema");
    if (t != NULL) {
        if (f->menu.tema != NULL)
            f->menu.tema(f->menu.utente, GPOINTER_TO_SIZE(t) - 1);
        return;
    }
    if (v == NULL)
        f->menu.altro(f->menu.utente);
    else
        f->menu.scegli(f->menu.utente, GPOINTER_TO_SIZE(v) - 1);
}

static GtkWidget *menu_riga_nuova(const char *testo, bool segno)
{
    GtkWidget *b = gtk_button_new();
    gtk_widget_add_css_class(b, "ph-riga");
    GtkWidget *riga = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *l = gtk_label_new(testo);
    gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 32);
    gtk_widget_set_hexpand(l, TRUE);
    gtk_box_append(GTK_BOX(riga), l);
    if (segno) {
        GtkWidget *c = gtk_label_new("\u2713");
        gtk_widget_add_css_class(c, "ph-ossatura-menu-segno");
        gtk_box_append(GTK_BOX(riga), c);
    }
    gtk_button_set_child(GTK_BUTTON(b), riga);
    return b;
}

/* Sezione dei temi: separatore, intestazione (non cliccabile) e l'elenco, che oltre una certa altezza
 * scorre. Riletto a ogni apertura (menu_riempi). */
static void menu_riempi_temi(Finestra *f, GtkWidget *box)
{
    if (f->menu.elenca_temi == NULL || f->menu.tema == NULL)
        return;
    PhMenuTemi *t = g_new0(PhMenuTemi, 1);
    f->menu.elenca_temi(f->menu.utente, t);
    GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_add_css_class(sep, "ph-ossatura-menu-sep");
    gtk_box_append(GTK_BOX(box), sep);
    GtkWidget *titolo = gtk_label_new(ph_t("Tema"));
    gtk_widget_add_css_class(titolo, "ph-ossatura-menu-titolo");
    gtk_label_set_xalign(GTK_LABEL(titolo), 0.0f);
    gtk_box_append(GTK_BOX(box), titolo);
    GtkWidget *elenco = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    for (size_t i = 0; i < t->n; i++) {
        GtkWidget *b = menu_riga_nuova(t->voci[i].etichetta, t->voci[i].attivo);
        g_object_set_data(G_OBJECT(b), "ph-ossatura-tema", GSIZE_TO_POINTER(t->voci[i].indice + 1));
        ph_shell_premuto(b, t->voci[i].attivo);
        g_signal_connect(b, "clicked", G_CALLBACK(menu_voce_clic), f);
        gtk_box_append(GTK_BOX(elenco), b);
    }
    GtkWidget *scorri = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scorri), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scorri), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scorri), PH_FINESTRA_MENU_TEMI_ALTEZZA);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scorri), elenco);
    gtk_widget_add_css_class(scorri, "ph-ossatura-menu-temi");
    gtk_box_append(GTK_BOX(box), scorri);
    g_free(t);
    if (f->menu.importa != NULL) { /* sotto l'elenco, sempre (anche senza telefoni) */
        GtkWidget *imp = menu_riga_nuova(ph_t("Importa tema…"), false);
        g_object_set_data(G_OBJECT(imp), "ph-ossatura-importa", GINT_TO_POINTER(1));
        g_signal_connect(imp, "clicked", G_CALLBACK(menu_voce_clic), f);
        gtk_box_append(GTK_BOX(box), imp);
    }
}

/* A ogni apertura l'elenco si rilegge e il contenuto si rifa'. */
static void menu_riempi(Finestra *f, GtkWidget *pop)
{
    GtkWidget *box = gtk_popover_get_child(GTK_POPOVER(pop));
    for (GtkWidget *c = gtk_widget_get_first_child(box); c != NULL; c = gtk_widget_get_first_child(box))
        gtk_box_remove(GTK_BOX(box), c);
    if (!f->ha_menu)
        return;
    PhMenuTelefoni *m = g_new0(PhMenuTelefoni, 1);
    f->menu.elenca(f->menu.utente, m);
    for (size_t i = 0; i < m->n; i++) {
        GtkWidget *b = menu_riga_nuova(m->voci[i].etichetta, m->voci[i].attivo);
        g_object_set_data(G_OBJECT(b), "ph-ossatura-voce", GSIZE_TO_POINTER(m->voci[i].indice + 1));
        ph_shell_premuto(b, m->voci[i].attivo);
        g_signal_connect(b, "clicked", G_CALLBACK(menu_voce_clic), f);
        gtk_box_append(GTK_BOX(box), b);
    }
    if (m->n > 0) {
        GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
        gtk_widget_add_css_class(sep, "ph-ossatura-menu-sep");
        gtk_box_append(GTK_BOX(box), sep);
    }
    GtkWidget *altro = menu_riga_nuova(ph_t("Collega un altro telefono"), false);
    gtk_widget_set_sensitive(altro, m->altro_attiva);
    g_signal_connect(altro, "clicked", G_CALLBACK(menu_voce_clic), f);
    gtk_box_append(GTK_BOX(box), altro);
    g_free(m);
    menu_riempi_temi(f, box);
}

static void menu_su_mostra(GtkWidget *pop, gpointer dati)
{
    Finestra *f = dati;
    if (g_object_get_data(G_OBJECT(pop), "ph-ossatura-striscia") != NULL)
        f->popover_striscia_aperto = true;
    menu_riempi(f, pop);
}

static void menu_su_chiuso(GtkPopover *pop, gpointer dati)
{
    Finestra *f = dati;
    if (g_object_get_data(G_OBJECT(pop), "ph-ossatura-striscia") == NULL)
        return;
    f->popover_striscia_aperto = false;
    /* Il puntatore e' uscito dalla striscia mentre il menu era aperto: ora si richiude. */
    if (f->rivela != NULL && f->mov_striscia != NULL &&
        !gtk_event_controller_motion_contains_pointer(GTK_EVENT_CONTROLLER_MOTION(f->mov_striscia)))
        gtk_revealer_set_reveal_child(GTK_REVEALER(f->rivela), FALSE);
}

static GtkWidget *menu_pulsante_nuovo(Finestra *f, bool striscia)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), ph_shell_icona_nuova(&ICONA_MENU));
    gtk_menu_button_set_always_show_arrow(GTK_MENU_BUTTON(mb), FALSE);
    ph_shell_etichetta(mb, ph_t("Telefoni"), ph_t("Telefoni"));
    if (striscia)
        gtk_widget_add_css_class(mb, "ph-ossatura-wc");

    GtkWidget *pop = gtk_popover_new();
    gtk_widget_add_css_class(pop, "ph-ossatura-menu");
    gtk_popover_set_has_arrow(GTK_POPOVER(pop), FALSE);
    /* Il pulsante sta al bordo sinistro della finestra: il menu si allinea al suo lato sinistro, altrimenti,
     * centrato sul pulsante, uscirebbe per meta' dalla finestra (visto nelle schermate: voci tagliate). */
    gtk_widget_set_halign(pop, GTK_ALIGN_START);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_add_css_class(box, "ph-vetro-scuro"); /* le variabili --ph-* valgono anche fuori dalla shell */
    gtk_widget_add_css_class(box, "ph-menu");
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    if (striscia)
        g_object_set_data(G_OBJECT(pop), "ph-ossatura-striscia", GINT_TO_POINTER(1));
    g_signal_connect(pop, "show", G_CALLBACK(menu_su_mostra), f);
    g_signal_connect(pop, "closed", G_CALLBACK(menu_su_chiuso), f);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    gtk_widget_set_visible(mb, f->ha_menu);
    return mb;
}

void ph_finestra_imposta_menu(GtkWindow *win, const PhFinestraMenu *menu)
{
    Finestra *f = g_object_get_data(G_OBJECT(win), "ph-ossatura-finestra");
    if (f == NULL)
        return;
    f->ha_menu = menu != NULL && menu->elenca != NULL && menu->scegli != NULL && menu->altro != NULL;
    if (f->ha_menu)
        f->menu = *menu;
    else
        memset(&f->menu, 0, sizeof f->menu);
    gtk_widget_set_visible(f->menu_barra, f->ha_menu);
    if (f->menu_striscia != NULL)
        gtk_widget_set_visible(f->menu_striscia, f->ha_menu);
}

void ph_finestra_chiudi_menu(GtkWindow *win)
{
    Finestra *f = g_object_get_data(G_OBJECT(win), "ph-ossatura-finestra");
    if (f == NULL)
        return;
    GtkWidget *mb[2] = {f->menu_barra, f->menu_striscia};
    for (int i = 0; i < 2; i++) {
        if (mb[i] != NULL)
            gtk_menu_button_popdown(GTK_MENU_BUTTON(mb[i]));
    }
    f->popover_striscia_aperto = false;
}

static GtkWidget *striscia_nuova(Finestra *f)
{
    GtkWidget *s = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(s, "ph-ossatura-striscia");
    gtk_widget_set_halign(s, GTK_ALIGN_FILL);
    gtk_widget_set_valign(s, GTK_ALIGN_START);

    f->rivela = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(f->rivela), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    /* Criterio 5.1: espansione in meno di 150 ms. */
    gtk_revealer_set_transition_duration(GTK_REVEALER(f->rivela), 100);
    gtk_box_append(GTK_BOX(s), f->rivela);

    /* La riga da 36 px del mockup: nome a sinistra, pulsante a destra. In testa il menu dei telefoni. */
    GtkWidget *riga = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_add_css_class(riga, "ph-ossatura-titolo-riga");
    gtk_revealer_set_child(GTK_REVEALER(f->rivela), riga);

    f->menu_striscia = menu_pulsante_nuovo(f, true);
    gtk_widget_set_valign(f->menu_striscia, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(riga), f->menu_striscia);

    GtkWidget *nome = gtk_label_new("YASDE");
    gtk_widget_add_css_class(nome, "ph-ossatura-titolo-nome");
    gtk_widget_set_hexpand(nome, TRUE);
    gtk_widget_set_halign(nome, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(riga), nome);

    f->pulsante_striscia = gtk_button_new();
    gtk_widget_add_css_class(f->pulsante_striscia, "ph-ossatura-wc");
    gtk_button_set_child(GTK_BUTTON(f->pulsante_striscia), ph_shell_icona_nuova(&PH_ICONA_SCHERMO_INTERO));
    ph_shell_etichetta(f->pulsante_striscia, ph_t("Esci da schermo intero"), ph_t("Esci da schermo intero"));
    g_signal_connect(f->pulsante_striscia, "clicked", G_CALLBACK(su_pulsante), f);
    gtk_box_append(GTK_BOX(riga), f->pulsante_striscia);

    GtkEventController *m = gtk_event_controller_motion_new();
    g_signal_connect(m, "enter", G_CALLBACK(su_entra), f);
    g_signal_connect(m, "leave", G_CALLBACK(su_esce), f);
    gtk_widget_add_controller(s, m);
    f->mov_striscia = m; /* proprieta' del widget: muore con la striscia */
    f->popover_striscia_aperto = false;

    gtk_widget_set_visible(s, FALSE);
    return s;
}

/* ---- Vita --------------------------------------------------------------------- */
static void finestra_libera(gpointer p)
{
    Finestra *f = p;
    superficie_scollega(f);
    /* Un selettore ancora aperto: la sua risposta, se arrivera', vedra' l'annullamento e non tocchera' f. */
    if (f->annulla_dialogo != NULL) {
        g_cancellable_cancel(f->annulla_dialogo);
        g_clear_object(&f->annulla_dialogo);
    }
    g_free(f);
}

/* Mette la radice della shell nella finestra con velo, scheda di connessione e striscia
 * (strati della radice: il velo sopra la striscia no, la striscia sta piu' in alto, 9500, e
 * resta usabile per uscire). Alla nascita e dopo ogni riavvio. */
static void shell_attacca(Finestra *f, PhShell *sh)
{
    f->sh = sh;
    gtk_window_set_child(f->win, ph_shell_radice(sh));
    ph_velo_installa(sh);
    f->striscia = striscia_nuova(f);
    ph_shell_strato_aggiungi(sh, PH_STRATO_TITOLO_HOST, f->striscia);
}

GtkWindow *ph_finestra_nuova(GtkApplication *app, PhShell *sh)
{
    Finestra *f = g_new0(Finestra, 1);
    f->intero_prova = -1;
    f->sh = sh;
    f->visibile = true;

    GtkWidget *w = app != NULL ? gtk_application_window_new(app) : gtk_window_new();
    f->win = GTK_WINDOW(w);
    gtk_window_set_title(f->win, "YASDE");
    /* 980x584 (mockup); minima 640x420 (limiti di onRootMove). */
    gtk_window_set_default_size(f->win, 980, 584);
    gtk_widget_set_size_request(w, 640, 420);
    g_object_set_data_full(G_OBJECT(w), "ph-ossatura-finestra", f, finestra_libera);

    /* Barra del titolo di sistema: controlli standard e un solo pulsante. */
    f->barra = gtk_header_bar_new();
    f->pulsante = gtk_button_new();
    gtk_button_set_child(GTK_BUTTON(f->pulsante), ph_shell_icona_nuova(&PH_ICONA_SCHERMO_INTERO));
    ph_shell_etichetta(f->pulsante, ph_t("Schermo intero"), ph_t("Schermo intero"));
    g_signal_connect(f->pulsante, "clicked", G_CALLBACK(su_pulsante), f);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(f->barra), f->pulsante);
    /* A sinistra il menu dei telefoni (nascosto finche' l'ossatura non gli da' le funzioni). */
    f->menu_barra = menu_pulsante_nuovo(f, false);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(f->barra), f->menu_barra);
    gtk_window_set_titlebar(f->win, f->barra);

    shell_attacca(f, sh);

    /* F11 in cattura sulla finestra: arriva prima di qualunque finestra interna. */
    GtkEventController *k = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(k, GTK_PHASE_CAPTURE);
    g_signal_connect(k, "key-pressed", G_CALLBACK(su_tasto), f);
    gtk_widget_add_controller(w, k);

    g_signal_connect(w, "notify::fullscreened", G_CALLBACK(su_schermo_intero), f);
    g_signal_connect(w, "realize", G_CALLBACK(su_realize), f);
    g_signal_connect(w, "unrealize", G_CALLBACK(su_unrealize), f);
    return f->win;
}

void ph_finestra_distacca(GtkWindow *win)
{
    Finestra *f = g_object_get_data(G_OBJECT(win), "ph-ossatura-finestra");
    if (f == NULL)
        return;
    superficie_scollega(f);
    f->sh = NULL;
    /* Il menu si chiude e la striscia (che muore con la radice) non resta pendente. */
    ph_finestra_chiudi_menu(win);
    f->striscia = NULL;
    f->rivela = NULL;
    f->pulsante_striscia = NULL;
    f->menu_striscia = NULL;
    f->mov_striscia = NULL;
    f->popover_striscia_aperto = false;
}

void ph_finestra_riattacca(GtkWindow *win, PhShell *sh)
{
    Finestra *f = g_object_get_data(G_OBJECT(win), "ph-ossatura-finestra");
    if (f == NULL || sh == NULL)
        return;
    shell_attacca(f, sh);
    /* La finestra e' rimasta com'era (schermo intero compreso): la shell nuova parte da qui. */
    if (f->superficie == NULL && gtk_widget_get_realized(GTK_WIDGET(win)))
        su_realize(GTK_WIDGET(win), f);
    aspetto_intero(f);
    host_aggiorna(f);
}

void ph_finestra_prova_intero(GtkWindow *win, bool intero)
{
    Finestra *f = g_object_get_data(G_OBJECT(win), "ph-ossatura-finestra");
    if (f == NULL)
        return;
    f->intero_prova = intero ? 1 : 0;
    if (f->sh != NULL) { /* come il segnale notify::fullscreened */
        aspetto_intero(f);
        host_aggiorna(f);
    }
}
