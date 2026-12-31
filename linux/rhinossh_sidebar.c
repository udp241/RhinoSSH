#include "rhinossh.h"
#include "storage.h"

#define SIDEBAR_W   200
#define COLLAPSED_W  52

typedef enum {
    ICO_FOLDER, ICO_TERMINAL, ICO_WINDOW, ICO_LINK, ICO_KEY, ICO_LOG,
    ICO_PALETTE, ICO_PROXY, ICO_BRUSH, ICO_SLIDER, ICO_LINK_CHAIN, ICO_BOLT,
    ICO_DOTS, ICO_INFO
} IconType;

static const struct {
    const char *section;
    int view;
    IconType icon;
    const char *label;
} items[] = {
    { "WORKSPACE" },
    { NULL, RHINO_SESSIONS, ICO_FOLDER, "Sessions" },
    { "CONFIGURE" },
    { NULL, RHINO_SETTINGS_TERMINAL, ICO_TERMINAL, "Terminal" },
    { NULL, RHINO_SETTINGS_WINDOW, ICO_WINDOW, "Window" },
    { NULL, RHINO_SETTINGS_CONNECTION, ICO_LINK, "Connection" },
    { NULL, RHINO_SETTINGS_SSH_AUTH, ICO_KEY, "SSH Keys" },
    { NULL, RHINO_SETTINGS_LOGGING, ICO_LOG, "Logging" },
    { NULL, RHINO_SETTINGS_COLOURS, ICO_PALETTE, "Colours" },
    { NULL, RHINO_SETTINGS_PROXY, ICO_PROXY, "Proxy" },
    { NULL, RHINO_SETTINGS_APPEARANCE, ICO_BRUSH, "Appearance" },
    { NULL, RHINO_SETTINGS_BEHAVIOUR, ICO_SLIDER, "Behaviour" },
    { NULL, RHINO_SETTINGS_URLS, ICO_LINK_CHAIN, "URLs" },
    { NULL, RHINO_SETTINGS_AUTOMATION, ICO_BOLT, "Automation" },
    { NULL, RHINO_SETTINGS_ADVANCED, ICO_DOTS, "Advanced" },
    { NULL, RHINO_ABOUT, ICO_INFO, "About" },
};

static void lines(cairo_t *cr, int n, const double (*pt)[2])
{
    for (int i = 0; i < n; i++)
        cairo_line_to(cr, pt[i][0], pt[i][1]);
}
#define LINES(...) do {                                         \
        static const double pts[][2] = { __VA_ARGS__ };         \
        cairo_new_sub_path(cr);                                 \
        lines(cr, G_N_ELEMENTS(pts), pts);                      \
    } while (0)

static void circle(cairo_t *cr, double x, double y, double r)
{
    cairo_new_sub_path(cr);
    cairo_arc(cr, x, y, r, 0, 2 * G_PI);
}

static gboolean draw_icon(GtkWidget *w, cairo_t *cr, gpointer icon)
{
    GdkRGBA c;

    gtk_style_context_get_color(gtk_widget_get_style_context(w),
                                gtk_widget_get_state_flags(w), &c);
    if (!gtk_style_context_has_class(gtk_widget_get_style_context(
                                         gtk_widget_get_ancestor(
                                             w, GTK_TYPE_BUTTON)), "active"))
        gdk_rgba_parse(&c, RHINO_TEXT_MUTED);
    gdk_cairo_set_source_rgba(cr, &c);
    cairo_translate(cr, (gtk_widget_get_allocated_width(w) - 14) / 2,
                    (gtk_widget_get_allocated_height(w) - 14) / 2);
    cairo_set_line_width(cr, 1.5);

    switch ((IconType)GPOINTER_TO_INT(icon)) {
      case ICO_FOLDER:
        LINES({1,11}, {1,4}, {5,4}, {6,5}, {13,5}, {13,11}, {1,11});
        break;
      case ICO_TERMINAL:
        cairo_rectangle(cr, 1, 2, 12, 8);
        LINES({7,10}, {7,12});
        LINES({4,12.5}, {10,12.5});
        LINES({3,6}, {7,6});
        break;
      case ICO_WINDOW:
        cairo_rectangle(cr, 1, 2, 12, 10.5);
        LINES({1,5}, {13,5});
        break;
      case ICO_LINK:
        cairo_new_sub_path(cr);
        cairo_arc(cr, 4.5, 7, 3.5, G_PI / 2, 3 * G_PI / 2);
        cairo_new_sub_path(cr);
        cairo_arc(cr, 9.5, 7, 3.5, -G_PI / 2, G_PI / 2);
        LINES({4,7}, {10,7});
        break;
      case ICO_KEY:
        circle(cr, 4, 9, 3);
        LINES({6.5,7.5}, {13,3});
        LINES({10,5}, {12,7.5});
        break;
      case ICO_LOG:
        LINES({1,3}, {13,3});
        LINES({1,7}, {11,7});
        LINES({1,11}, {13,11});
        break;
      case ICO_PALETTE:
        cairo_rectangle(cr, 1, 2.5, 12, 9.5);
        cairo_stroke(cr);
        circle(cr, 4.5, 5.5, 1);
        circle(cr, 9.5, 5.5, 1);
        circle(cr, 7, 9, 1);
        cairo_fill(cr);
        break;
      case ICO_PROXY:
        circle(cr, 7, 7, 6);
        LINES({1,7}, {13,7});
        LINES({7,1}, {7,13});
        cairo_stroke(cr);
        cairo_save(cr);
        cairo_translate(cr, 7, 7);
        cairo_scale(cr, 0.5, 1);
        cairo_arc(cr, 0, 0, 6, 0, 2 * G_PI);
        cairo_restore(cr);
        break;
      case ICO_BRUSH:
        cairo_set_line_width(cr, 2.5);
        LINES({12.5,1.5}, {8,6});
        cairo_stroke(cr);
        LINES({6,7}, {9,10}, {1,13});
        cairo_fill(cr);
        break;
      case ICO_SLIDER:
        LINES({1,4}, {13,4});
        LINES({1,10}, {13,10});
        cairo_stroke(cr);
        cairo_rectangle(cr, 8, 1.5, 3, 5);
        cairo_rectangle(cr, 3, 7.5, 3, 5);
        cairo_fill(cr);
        break;
      case ICO_LINK_CHAIN:
        circle(cr, 4, 4.5, 2.5);
        circle(cr, 10, 8.5, 2.5);
        LINES({1,13}, {13,13});
        break;
      case ICO_BOLT:
        LINES({8,1}, {3,7}, {7,7}, {5,13}, {11,6}, {7,6}, {8,1});
        cairo_fill(cr);
        break;
      case ICO_DOTS:
        circle(cr, 2.5, 7, 1.5);
        circle(cr, 7, 7, 1.5);
        circle(cr, 11.5, 7, 1.5);
        cairo_fill(cr);
        break;
      case ICO_INFO:
        circle(cr, 7, 7, 6);
        cairo_stroke(cr);
        cairo_rectangle(cr, 6.2, 3.5, 1.6, 1.8);
        cairo_rectangle(cr, 6.2, 6.3, 1.6, 4.5);
        cairo_fill(cr);
        break;
    }
    cairo_stroke(cr);
    return FALSE;
}

static gboolean draw_chevron(GtkWidget *w, cairo_t *cr, gpointer dir)
{
    double x = gtk_widget_get_allocated_width(w) / 2;
    double y = gtk_widget_get_allocated_height(w) / 2;
    int d = GPOINTER_TO_INT(dir);

    rhino_set_colour(cr, RHINO_TEXT_MUTED);
    cairo_set_line_width(cr, 1.5);
    cairo_move_to(cr, x - d, y - 4);
    cairo_line_to(cr, x + d, y);
    cairo_line_to(cr, x - d, y + 4);
    cairo_stroke(cr);
    return FALSE;
}

static gboolean draw_dot(GtkWidget *w, cairo_t *cr, gpointer data)
{
    rhino_set_colour(cr, RHINO_SUCCESS);
    cairo_arc(cr, 3.5, gtk_widget_get_allocated_height(w) / 2.0, 3.5,
              0, 2 * G_PI);
    cairo_fill(cr);
    return FALSE;
}

/* text goes in "wide" and is only shown while the sidebar is expanded */
static void show_wide(GtkWidget *w, gpointer wide)
{
    const char *when = g_object_get_data(G_OBJECT(w), "when");

    if (when)
        gtk_widget_set_visible(w, !strcmp(when, wide ? "wide" : "narrow"));
    if (GTK_IS_CONTAINER(w))
        gtk_container_foreach(GTK_CONTAINER(w), show_wide, wide);
}

static GtkWidget *only(GtkWidget *w, const char *when)
{
    g_object_set_data(G_OBJECT(w), "when", (gpointer)when);
    return w;
}

static void toggle_collapse(GtkButton *button, gpointer sidebar)
{
    bool wide = g_object_get_data(sidebar, "collapsed") != NULL;

    g_object_set_data(sidebar, "collapsed", GINT_TO_POINTER(!wide));
    show_wide(sidebar, GINT_TO_POINTER(wide));
    gtk_widget_set_size_request(sidebar, wide ? SIDEBAR_W : COLLAPSED_W, -1);
}

static GtkWidget *chevron(GtkWidget *sidebar, int dir)
{
    GtkWidget *b = gtk_button_new(), *area = gtk_drawing_area_new();

    gtk_container_add(GTK_CONTAINER(b), area);
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "collapse");
    gtk_widget_set_valign(b, GTK_ALIGN_START);
    gtk_widget_set_margin_top(b, 6);
    g_signal_connect(area, "draw", G_CALLBACK(draw_chevron),
                     GINT_TO_POINTER(dir));
    g_signal_connect(b, "clicked", G_CALLBACK(toggle_collapse), sidebar);
    return b;
}

static void nav_clicked(GtkButton *button, gpointer data)
{
    rhino_config_show(data, GPOINTER_TO_INT(
                          g_object_get_data(G_OBJECT(button), "view")));
}

static void connect_clicked(GtkButton *button, gpointer data)
{
    RhinoConfig *rc = data;
    if (rc->midsession)
        rhino_config_finish(rc, 1);
    else
        rhino_content_connect(rc);
}

static GtkWidget *row(GtkWidget *sidebar, int height)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_size_request(box, -1, height);
    gtk_box_pack_start(GTK_BOX(sidebar), box, FALSE, FALSE, 0);
    return box;
}

static GtkWidget *sidebar_new(RhinoConfig *rc)
{
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *box, *names, *w;

    gtk_style_context_add_class(gtk_widget_get_style_context(bar), "sidebar");
    gtk_widget_set_size_request(bar, SIDEBAR_W, -1);

    box = row(bar, 56);
    gtk_style_context_add_class(gtk_widget_get_style_context(box), "brand");
    w = gtk_label_new("R");
    gtk_style_context_add_class(gtk_widget_get_style_context(w), "logo");
    g_object_set(w, "valign", GTK_ALIGN_CENTER, "margin-start", 12, NULL);
    gtk_box_pack_start(GTK_BOX(box), w, FALSE, FALSE, 0);
    names = only(gtk_box_new(GTK_ORIENTATION_VERTICAL, 1), "wide");
    g_object_set(names, "valign", GTK_ALIGN_CENTER, "margin-start", 8, NULL);
    gtk_box_pack_start(GTK_BOX(names), rhino_label("RhinoSSH", "name"),
                       FALSE, FALSE, 0);
    w = rhino_label("v" RHINO_VERSION, "version");
    gtk_widget_set_halign(w, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(names), w, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), names, TRUE, TRUE, 0);
    w = only(chevron(bar, -3), "wide");
    gtk_widget_set_margin_end(w, 6);
    gtk_box_pack_end(GTK_BOX(box), w, FALSE, FALSE, 0);

    box = row(bar, 48);
    w = only(rhino_button(rc->midsession ? "APPLY" : "CONNECT", "accent"),
             "wide");
    g_object_set(w, "margin", 8, "margin-start", 12, "margin-end", 12, NULL);
    g_signal_connect(w, "clicked", G_CALLBACK(connect_clicked), rc);
    gtk_box_pack_start(GTK_BOX(box), w, TRUE, TRUE, 0);
    gtk_box_set_center_widget(GTK_BOX(box), only(chevron(bar, 3), "narrow"));

    for (int i = 0; i < G_N_ELEMENTS(items); i++) {
        if (items[i].section) {
            if (rc->midsession && !strcmp(items[i].section, "WORKSPACE"))
                continue;
            w = only(rhino_label(items[i].section, "section"), "wide");
            gtk_widget_set_margin_start(w, 14);
            gtk_label_set_yalign(GTK_LABEL(w), 0.8);
            gtk_container_add(GTK_CONTAINER(row(bar, 22)), w);
            continue;
        }
        if (rc->midsession && items[i].view == RHINO_SESSIONS)
            continue;
        box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 9);
        w = gtk_drawing_area_new();
        gtk_widget_set_size_request(w, 14, 14);
        g_signal_connect(w, "draw", G_CALLBACK(draw_icon),
                         GINT_TO_POINTER(items[i].icon));
        gtk_box_pack_start(GTK_BOX(box), w, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(box),
                           only(rhino_label(items[i].label, NULL), "wide"),
                           TRUE, TRUE, 0);
        w = gtk_button_new();
        gtk_container_add(GTK_CONTAINER(w), box);
        gtk_style_context_add_class(gtk_widget_get_style_context(w), "nav");
        g_object_set_data(G_OBJECT(w), "view",
                          GINT_TO_POINTER(items[i].view));
        g_signal_connect(w, "clicked", G_CALLBACK(nav_clicked), rc);
        gtk_box_pack_start(GTK_BOX(bar), w, FALSE, FALSE, 0);
        rc->nav[items[i].view + 1] = w;
    }

    box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(box), "footer");
    gtk_widget_set_size_request(box, -1, 24);
    w = gtk_drawing_area_new();
    gtk_widget_set_size_request(w, 7, -1);
    gtk_widget_set_margin_start(w, 12);
    g_signal_connect(w, "draw", G_CALLBACK(draw_dot), NULL);
    gtk_box_pack_start(GTK_BOX(box), w, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), only(rhino_label("Ready", NULL), "wide"),
                       FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(bar), box, FALSE, FALSE, 0);

    gtk_widget_show_all(bar);
    show_wide(bar, GINT_TO_POINTER(1));
    return bar;
}

void rhino_config_show(RhinoConfig *rc, int view)
{
    char *title;

    if (view == RHINO_ABOUT) {
        about_box(rc->window);
        return;
    }

    for (int i = 0; i < G_N_ELEMENTS(rc->nav); i++) {
        GtkStyleContext *c;
        if (!rc->nav[i])
            continue;
        c = gtk_widget_get_style_context(rc->nav[i]);
        if (i == view + 1)
            gtk_style_context_add_class(c, "active");
        else
            gtk_style_context_remove_class(c, "active");
    }

    if (rc->page)
        gtk_widget_destroy(rc->page);
    rc->page = NULL;
    if (rc->sessions)
        gtk_widget_set_visible(rc->sessions, view == RHINO_SESSIONS);
    if (view != RHINO_SESSIONS) {
        rc->page = rhino_settings_new(rc, view);
        gtk_box_pack_start(GTK_BOX(rc->body), rc->page, TRUE, TRUE, 0);
        gtk_widget_show_all(rc->page);
    }

    title = dupprintf("RhinoSSH " RHINO_VERSION " - %s",
                      rhino_settings_title(view));
    gtk_window_set_title(GTK_WINDOW(rc->window), title);
    sfree(title);
}

void rhino_config_finish(RhinoConfig *rc, int result)
{
    rc->result = result;
    gtk_widget_destroy(rc->window);
}

static gboolean config_delete(GtkWidget *w, GdkEvent *event, gpointer data)
{
    rhino_content_autosave(data);
    return FALSE;
}

static gboolean config_key(GtkWidget *w, GdkEventKey *event, gpointer data)
{
    if (event->keyval != GDK_KEY_Escape)
        return FALSE;
    rhino_config_finish(data, 0);
    return TRUE;
}

static void config_destroy(GtkWidget *w, gpointer data)
{
    RhinoConfig *rc = data;
    rc->after(rc->afterctx, rc->result);
    g_free(rc->loaded);
    g_free(rc);
}

GtkWidget *rhino_config_box(Conf *conf, bool midsession,
                            post_dialog_fn_t after, void *afterctx)
{
    RhinoConfig *rc = g_new0(RhinoConfig, 1);
    GdkRectangle area;
    int w = 1025;
    int h = 850;

    rc->conf = conf;
    rc->midsession = midsession;
    rc->after = after;
    rc->afterctx = afterctx;

    gdk_monitor_get_workarea(
        gdk_display_get_monitor(gdk_display_get_default(), 0), &area);
    if (area.width && w > area.width - 60)
        w = area.width - 60;
    if (area.height && h > area.height - 60)
        h = area.height - 60;

    rc->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_default_size(GTK_WINDOW(rc->window), w, h);
    gtk_window_set_position(GTK_WINDOW(rc->window), GTK_WIN_POS_CENTER);
    rhino_frame(rc->window, false);

    rc->body = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_container_add(GTK_CONTAINER(rc->window), rc->body);
    gtk_box_pack_start(GTK_BOX(rc->body), sidebar_new(rc), FALSE, FALSE, 0);
    if (!midsession) {
        rc->sessions = rhino_content_new(rc);
        gtk_box_pack_start(GTK_BOX(rc->body), rc->sessions, TRUE, TRUE, 0);
        gtk_widget_show_all(rc->sessions);
    }
    gtk_widget_show(rc->body);

    g_signal_connect(rc->window, "delete-event", G_CALLBACK(config_delete),
                     rc);
    g_signal_connect(rc->window, "key-press-event", G_CALLBACK(config_key),
                     rc);
    g_signal_connect(rc->window, "destroy", G_CALLBACK(config_destroy), rc);

    rhino_config_show(rc, midsession ? RHINO_SETTINGS_TERMINAL :
                      RHINO_SESSIONS);
    gtk_widget_show(rc->window);
    return rc->window;
}
