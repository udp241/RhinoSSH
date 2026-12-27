#include <math.h>

#include "rhinossh.h"

#define GLOW_TICK_MS   50
#define GLOW_CYCLE_MS  1800
#define SOLID_FRAME    3

static const char css[] =
    "@define-color bg " RHINO_BG_DEEP ";"
    "@define-color surface " RHINO_BG_SURFACE ";"
    "@define-color edit " RHINO_BG_EDIT ";"
    "@define-color hover " RHINO_BG_HOVER ";"
    "@define-color press " RHINO_BG_PRESS ";"
    "@define-color header " RHINO_BG_HEADER ";"
    "@define-color border " RHINO_BORDER ";"
    "@define-color border_soft " RHINO_BORDER_SOFT ";"
    "@define-color accent " RHINO_ACCENT ";"
    "@define-color accent_hover " RHINO_ACCENT_HOVER ";"
    "@define-color accent_press " RHINO_ACCENT_PRESS ";"
    "@define-color accent_dim " RHINO_ACCENT_DIM ";"
    "@define-color text " RHINO_TEXT ";"
    "@define-color muted " RHINO_TEXT_MUTED ";"
    "@define-color disabled " RHINO_TEXT_DISABLED ";"

    "window, dialog, messagedialog, menu, tooltip, popover {"
    "  font-family: 'Segoe UI', 'Noto Sans', Cantarell, 'DejaVu Sans',"
    "    sans-serif; font-size: 13px; }"
    "window, dialog, .background, viewport, stack, notebook, notebook stack {"
    "  background-color: @bg; color: @text; }"
    "decoration { box-shadow: 0 2px 10px 2px rgba(0,0,0,0.5);"
    "  border: none; border-radius: 0; }"
    ".solid-csd decoration { margin: 0; padding: 3px;"
    "  background-color: @header; box-shadow: none; }"
    "separator { background-color: @border_soft; min-height: 1px; }"
    "selection, *:selected { background-color: @accent_dim; color: @text; }"
    "tooltip, tooltip.background { background-color: @surface;"
    "  border: 1px solid @border; }"
    "tooltip * { color: @text; background-color: transparent; }"

    ".titlebar { background-image: none; background-color: @header;"
    "  border: none; border-radius: 0; box-shadow: none; padding: 0;"
    "  min-height: 32px; }"
    ".titlebar label { font-weight: normal; font-size: 13px; }"
    ".titlebar button { background-image: none; background-color: transparent;"
    "  border: none; border-radius: 0; box-shadow: none; padding: 0;"
    "  margin: 0; min-width: 46px; min-height: 32px; }"
    ".titlebar button:hover { background-color: @hover; }"
    ".titlebar button.close:hover { background-color: rgb(196,43,28); }"

    "button { background-image: none; background-color: @surface;"
    "  border: 1px solid @border; border-radius: 3px; box-shadow: none;"
    "  text-shadow: none; -gtk-icon-shadow: none; color: @text;"
    "  padding: 4px 14px; min-height: 20px; }"
    "button:hover { background-color: @hover; border-color: @accent; }"
    "button:active, button:checked { background-color: @press;"
    "  border-color: @accent; }"
    "button:disabled { color: @disabled; }"
    "button:focus { outline: 1px dotted @muted; outline-offset: -4px; }"
    "button.accent, button.default {"
    "  background-color: @accent; border-color: @accent; color: white; }"
    "button.accent:hover, button.default:hover {"
    "  background-color: @accent_hover; }"
    "button.accent:active, button.default:active {"
    "  background-color: @accent_press; }"

    "entry { background-image: none; background-color: @edit; color: @text;"
    "  border: 1px solid @border; border-radius: 2px; box-shadow: none;"
    "  padding: 0 6px; min-height: 26px; caret-color: @text; }"
    "entry:focus { border-color: @accent; box-shadow: none; }"
    "entry:disabled { color: @disabled; }"
    "entry image { color: @muted; }"
    "textview, textview text { background-color: @edit; color: @text; }"

    "treeview, treeview.view, list, iconview {"
    "  background-color: @edit; color: @text; }"
    "treeview.view:selected, treeview.view:selected:focus {"
    "  background-color: @accent_dim; color: @text; }"
    "treeview header button, treeview.view header button {"
    "  background-color: @surface; border-radius: 0; padding: 2px 6px; }"
    "frame > border, scrolledwindow { border-color: @border; }"
    "row { padding: 1px 4px; background-color: transparent; }"
    "row:hover { background-color: @hover; }"
    "row:selected { background-color: @accent_dim; color: @text; }"
    "row.folder label { color: @muted; font-size: 11px; }"

    "scrollbar { background-color: @header; border: none; }"
    "scrollbar slider { background-color: rgb(90,98,108); min-width: 6px;"
    "  min-height: 30px; border-radius: 6px; }"
    "scrollbar slider:hover { background-color: @muted; }"
    "scrollbar slider:disabled { background-color: transparent; }"

    "menu, .menu { background-color: @surface; border: 1px solid @border;"
    "  padding: 4px 0; }"
    "menuitem { padding: 4px 10px; color: @text; }"
    "menuitem:hover { background-color: @accent_dim; color: @text; }"
    "menuitem:disabled { color: @disabled; }"
    "menu separator { margin: 4px 0; }"
    "check, radio { background-image: none; background-color: @edit;"
    "  border: 1px solid @border; box-shadow: none; color: white; }"
    "check:checked, radio:checked { background-color: @accent;"
    "  border-color: @accent; }"
    "popover, popover.background { background-color: @surface;"
    "  border: 1px solid @border; box-shadow: none; }"

    ".sidebar { background-color: @surface; border: none;"
    "  border-right: 1px solid @border; }"
    ".brand { border-bottom: 1px solid @border_soft; }"
    ".brand .name { font-size: 15px; font-weight: bold; }"
    ".logo { background-color: @accent; color: @bg; font-size: 18px;"
    "  font-weight: bold; min-width: 28px; min-height: 28px; }"
    ".version { background-color: @accent_dim; color: @accent;"
    "  font-size: 10px; padding: 0 8px; }"
    ".section { color: @muted; font-size: 10px; }"
    "button.nav { background-color: transparent; border: none;"
    "  border-left: 2px solid transparent; border-radius: 0;"
    "  padding: 0 0 0 12px; min-height: 30px; }"
    "button.nav:hover { background-color: @hover; }"
    "button.nav.active { background-color: @accent_dim;"
    "  border-left-color: @accent; color: @accent; }"
    "button.collapse { background-color: transparent; border: none;"
    "  padding: 0; min-width: 20px; min-height: 20px; }"
    "button.collapse:hover { background-color: @hover; }"

    ".footer { background-color: @header; border-top: 1px solid @border_soft; }"
    ".sidebar .footer { background-color: @surface; }"
    ".footer label, .small { color: @muted; font-size: 11px; }"
    ".title { font-size: 19px; font-weight: bold; }"
    ".caption { color: @muted; font-size: 11px; font-weight: bold; }"
    ".card { background-color: @surface; border: 1px solid @border;"
    "  border-radius: 4px; padding: 13px 17px; }"
    ".status { background-color: rgb(40,44,56); border-radius: 5px;"
    "  padding: 0 8px; }"
    ".status label { color: @muted; font-size: 11px; }"
    ".status.live { background-color: rgb(20,50,30); }"
    ".status.live label { color: rgb(130,230,150); }"

    "button.pill { background-color: @edit; padding: 0 13px;"
    "  min-height: 26px; }"
    "button.pill:checked { background-color: @accent; border-color: @accent;"
    "  color: white; }"
    ".settings button.pill { font-size: 11px; padding: 0 11px;"
    "  min-height: 24px; }"
    "button.toggle { min-width: 20px; }"
    "button.toggle:not(:checked) { color: @muted; }"
    "button.swatch { padding: 0; min-width: 60px; min-height: 20px;"
    "  font-size: 11px; border-radius: 2px; }"
    "button.dim { background-color: @accent_dim; border-color: @accent_dim;"
    "  color: @accent; }"
    "button.dim:hover { background-color: @accent; color: @bg; }"
    "button.browse { padding: 0 9px; }";

void rhino_theme_init(void)
{
    GtkCssProvider *provider = gtk_css_provider_new();

    g_object_set(gtk_settings_get_default(),
                 "gtk-theme-name", "Adwaita",
                 "gtk-application-prefer-dark-theme", TRUE, NULL);
    gtk_css_provider_load_from_data(provider, css, -1, NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(), GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_USER);
    g_object_unref(provider);
}

void rhino_set_colour(cairo_t *cr, const char *colour)
{
    GdkRGBA c;
    gdk_rgba_parse(&c, colour);
    gdk_cairo_set_source_rgba(cr, &c);
}

GtkWidget *rhino_label(const char *text, const char *style)
{
    GtkWidget *w = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(w), 0);
    if (style)
        gtk_style_context_add_class(gtk_widget_get_style_context(w), style);
    return w;
}

GtkWidget *rhino_button(const char *text, const char *style)
{
    GtkWidget *w = gtk_button_new_with_label(text);
    if (style)
        gtk_style_context_add_class(gtk_widget_get_style_context(w), style);
    return w;
}

static gboolean draw_glyph(GtkWidget *w, cairo_t *cr, gpointer glyph)
{
    double x = gtk_widget_get_allocated_width(w) / 2 - 4.5;
    double y = gtk_widget_get_allocated_height(w) / 2 - 4.5;
    GtkWidget *win = gtk_widget_get_toplevel(w);

    rhino_set_colour(cr, gtk_window_is_active(GTK_WINDOW(win)) ?
                     RHINO_TEXT : RHINO_TEXT_MUTED);
    cairo_set_line_width(cr, 1);
    switch (GPOINTER_TO_INT(glyph)) {
      case '_':
        cairo_move_to(cr, x, y + 5);
        cairo_line_to(cr, x + 10, y + 5);
        break;
      case '+':
        if (gtk_window_is_maximized(GTK_WINDOW(win))) {
            cairo_rectangle(cr, x, y + 2, 8, 8);
            cairo_move_to(cr, x + 2, y + 2);
            cairo_line_to(cr, x + 2, y);
            cairo_line_to(cr, x + 10, y);
            cairo_line_to(cr, x + 10, y + 8);
            cairo_line_to(cr, x + 8, y + 8);
        } else {
            cairo_rectangle(cr, x, y, 9, 9);
        }
        break;
      case 'x':
        cairo_move_to(cr, x, y);
        cairo_line_to(cr, x + 9, y + 9);
        cairo_move_to(cr, x + 9, y);
        cairo_line_to(cr, x, y + 9);
        break;
    }
    cairo_stroke(cr);
    return FALSE;
}

static void title_button(GtkButton *button, gpointer glyph)
{
    GtkWindow *win = GTK_WINDOW(gtk_widget_get_toplevel(GTK_WIDGET(button)));

    switch (GPOINTER_TO_INT(glyph)) {
      case '_':
        gtk_window_iconify(win);
        break;
      case '+':
        if (gtk_window_is_maximized(win))
            gtk_window_unmaximize(win);
        else
            gtk_window_maximize(win);
        break;
      case 'x':
        gtk_window_close(win);
        break;
    }
}

static void frame_rect(GtkWidget *win, GdkRectangle *r)
{
    GtkWidget *bar = gtk_window_get_titlebar(GTK_WINDOW(win));
    GtkWidget *child = gtk_bin_get_child(GTK_BIN(win));
    GtkAllocation a;

    gtk_widget_get_allocation(bar, r);
    if (child && gtk_widget_get_visible(child)) {
        gtk_widget_get_allocation(child, &a);
        gdk_rectangle_union(r, &a, r);
    }
    if (gtk_style_context_has_class(gtk_widget_get_style_context(win),
                                    "solid-csd")) {
        r->x -= SOLID_FRAME;
        r->y -= SOLID_FRAME;
        r->width += 2 * SOLID_FRAME;
        r->height += 2 * SOLID_FRAME;
    }
}

static bool has_frame(GtkWidget *win)
{
    GdkWindow *w = gtk_widget_get_window(win);
    return w && !(gdk_window_get_state(w) &
                  (GDK_WINDOW_STATE_MAXIMIZED | GDK_WINDOW_STATE_FULLSCREEN));
}

static gboolean draw_glow(GtkWidget *win, cairo_t *cr, gpointer data)
{
    double s = 0;
    GdkRectangle r;

    if (!has_frame(win))
        return FALSE;
    if (gtk_window_is_active(GTK_WINDOW(win))) {
        double phase = g_get_monotonic_time() / 1000 % GLOW_CYCLE_MS;
        s = (sin(phase / GLOW_CYCLE_MS * 2 * G_PI) + 1) / 2;
    }
    frame_rect(win, &r);
    cairo_set_source_rgb(cr, (20 + 160 * s) / 255, (140 + 100 * s) / 255,
                         (210 + 45 * s) / 255);
    cairo_set_line_width(cr, 1);
    cairo_rectangle(cr, r.x + 0.5, r.y + 0.5, r.width - 1, r.height - 1);
    cairo_stroke(cr);
    return FALSE;
}

static gboolean glow_tick(gpointer win)
{
    GdkRectangle r;

    if (gtk_window_is_active(GTK_WINDOW(win)) && has_frame(win)) {
        frame_rect(win, &r);
        gtk_widget_queue_draw_area(win, r.x, r.y, r.width, 1);
        gtk_widget_queue_draw_area(win, r.x, r.y + r.height - 1, r.width, 1);
        gtk_widget_queue_draw_area(win, r.x, r.y, 1, r.height);
        gtk_widget_queue_draw_area(win, r.x + r.width - 1, r.y, 1, r.height);
    }
    return G_SOURCE_CONTINUE;
}

static void stop_glow(GtkWidget *win, gpointer id)
{
    g_source_remove(GPOINTER_TO_UINT(id));
}

void rhino_set_icon(GtkWidget *window, const char *file)
{
    static const int sizes[] = { 128, 64, 48, 32, 16 };
    GdkPixbuf *big = NULL;
    GList *list = NULL;

    if (file)
        big = gdk_pixbuf_new_from_file(file, NULL);
    if (!big)
        big = gdk_pixbuf_new_from_resource("/rhinossh/icon.png", NULL);
    for (int i = 0; i < G_N_ELEMENTS(sizes); i++)
        list = g_list_prepend(list, gdk_pixbuf_scale_simple(
                                  big, sizes[i], sizes[i],
                                  GDK_INTERP_HYPER));
    gtk_window_set_icon_list(GTK_WINDOW(window), list);
    gtk_window_set_icon(GTK_WINDOW(window), big);
    g_list_free_full(list, g_object_unref);
    g_object_unref(big);
}

static void icon_changed(GtkWindow *win, GParamSpec *spec, gpointer image)
{
    GdkPixbuf *icon = gtk_window_get_icon(win), *small;

    if (icon) {
        small = gdk_pixbuf_scale_simple(icon, 18, 18, GDK_INTERP_BILINEAR);
        gtk_image_set_from_pixbuf(image, small);
        g_object_unref(small);
    }
}

/* our own title bar, plus the glowing border. Dialogs just get a close
 * button. */
void rhino_frame(GtkWidget *window, bool dialog)
{
    const char *glyphs = dialog ? "x" : "x+_";
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *icon = gtk_image_new();
    GtkWidget *title = gtk_label_new(NULL);
    guint id;

    if (!gtk_window_get_icon(GTK_WINDOW(window)))
        rhino_set_icon(window, NULL);
    gtk_widget_set_margin_start(icon, 6);
    gtk_box_pack_start(GTK_BOX(bar), icon, FALSE, FALSE, 0);
    gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
    gtk_label_set_xalign(GTK_LABEL(title), 0);
    gtk_widget_set_margin_start(title, 7);
    gtk_box_pack_start(GTK_BOX(bar), title, TRUE, TRUE, 0);
    g_object_bind_property(window, "title", title, "label",
                           G_BINDING_SYNC_CREATE);

    for (const char *p = glyphs; *p; p++) {
        GtkWidget *b = gtk_button_new(), *area = gtk_drawing_area_new();
        gtk_container_add(GTK_CONTAINER(b), area);
        gtk_widget_set_can_focus(b, FALSE);
        if (*p == 'x')
            gtk_style_context_add_class(gtk_widget_get_style_context(b),
                                        "close");
        if (*p == '+')
            g_object_bind_property(window, "resizable", b, "visible",
                                   G_BINDING_SYNC_CREATE);
        g_signal_connect(area, "draw", G_CALLBACK(draw_glyph),
                         GINT_TO_POINTER(*p));
        g_signal_connect(b, "clicked", G_CALLBACK(title_button),
                         GINT_TO_POINTER(*p));
        gtk_box_pack_end(GTK_BOX(bar), b, FALSE, FALSE, 0);
        gtk_widget_show(area);
    }
    gtk_widget_show_all(bar);
    gtk_window_set_titlebar(GTK_WINDOW(window), bar);

    g_signal_connect(window, "notify::icon", G_CALLBACK(icon_changed), icon);
    icon_changed(GTK_WINDOW(window), NULL, icon);
    g_signal_connect_after(window, "draw", G_CALLBACK(draw_glow), NULL);
    g_signal_connect(window, "notify::is-active",
                     G_CALLBACK(gtk_widget_queue_draw), NULL);
    id = g_timeout_add(GLOW_TICK_MS, glow_tick, window);
    g_signal_connect(window, "destroy", G_CALLBACK(stop_glow),
                     GUINT_TO_POINTER(id));
}
