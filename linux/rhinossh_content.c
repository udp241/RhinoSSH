#include <sys/utsname.h>

#include "rhinossh.h"
#include "storage.h"

#define REFRESH_MS 1500

static const struct {
    const char *name;
    int prot;
} protos[] = {
    { "SSH", PROT_SSH },
    { "Telnet", PROT_TELNET },
    { "Raw", PROT_RAW },
    { "Rlogin", PROT_RLOGIN },
    { "Serial", PROT_SERIAL },
    { "ADB", PROT_ADB },
};
#define N_PROTOS G_N_ELEMENTS(protos)

static struct {
    GtkWidget *host, *port, *name, *search, *list;
    GtkWidget *host_label, *port_label, *subtitle, *status, *ready;
    GtkWidget *pill[N_PROTOS];
    int proto;                         /* index into protos[] */
    int active;
} g;

static const char *entry(GtkWidget *w)
{
    return gtk_entry_get_text(GTK_ENTRY(w));
}

static void set_entry(GtkWidget *w, const char *text)
{
    gtk_entry_set_text(GTK_ENTRY(w), text);
}

static int default_port(int i)
{
    const BackendVtable *vt = backend_vt_from_proto(protos[i].prot);
    return vt && vt->default_port > 0 ? vt->default_port : 0;
}

static void proto_clicked(GtkToggleButton *button, gpointer data)
{
    int i = GPOINTER_TO_INT(data), old = g.proto;
    bool serial = protos[i].prot == PROT_SERIAL;

    if (!gtk_toggle_button_get_active(button))
        return;
    g.proto = i;
    if (atoi(entry(g.port)) == default_port(old) ||
        protos[old].prot == PROT_SERIAL || serial) {
        char *port = serial ? dupstr("9600") :
            dupprintf("%d", default_port(i));
        set_entry(g.port, atoi(port) ? port : "");
        sfree(port);
    }
    if (serial != (protos[old].prot == PROT_SERIAL))
        set_entry(g.host, serial ? "/dev/ttyUSB0" : "");
    gtk_label_set_text(GTK_LABEL(g.host_label),
                       serial ? "SERIAL LINE" :
                       protos[i].prot == PROT_ADB ? "DEVICE" : "HOST");
    gtk_label_set_text(GTK_LABEL(g.port_label), serial ? "SPEED" : "PORT");
    gtk_entry_set_placeholder_text(GTK_ENTRY(g.host),
                                   protos[i].prot == PROT_ADB ?
                                   "serial number, or blank for any device" :
                                   "hostname or IP");
}

static void to_conf(Conf *conf)
{
    char *host = g_strstrip(g_strdup(entry(g.host)));
    int port = atoi(entry(g.port));
    int prot = protos[g.proto].prot;

    conf_set_int(conf, CONF_protocol, prot);
    if (prot == PROT_SERIAL) {
        conf_set_str(conf, CONF_serline, host);
        conf_set_int(conf, CONF_serspeed, port > 0 ? port : 9600);
    } else {
        if (prot == PROT_ADB && !*host) {
            g_free(host);
            host = g_strdup("transport-any");
        }
        conf_set_str(conf, CONF_host, host);
        conf_set_int(conf, CONF_port, port > 0 && port <= 65535 ?
                     port : default_port(g.proto));
    }
    g_free(host);
}

static void from_conf(Conf *conf)
{
    int prot = conf_get_int(conf, CONF_protocol);
    bool serial = prot == PROT_SERIAL;
    char *port;

    for (int i = 0; i < N_PROTOS; i++)
        if (protos[i].prot == prot)
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g.pill[i]), TRUE);
    set_entry(g.host, conf_get_str(conf, serial ? CONF_serline : CONF_host));
    port = dupprintf("%d", conf_get_int(conf, serial ? CONF_serspeed :
                                        CONF_port));
    set_entry(g.port, port);
    sfree(port);
}

static void set_loaded(RhinoConfig *rc, const char *name)
{
    char *text;

    g_free(rc->loaded);
    rc->loaded = g_strdup(name);
    text = name ? dupprintf("Editing saved session \"%s\" \xe2\x80\x94 change "
                            "settings, then click SAVE to update.", name) :
        dupstr("Connect to a host, or pick a saved session below.");
    gtk_label_set_text(GTK_LABEL(g.subtitle), text);
    sfree(text);
}

static char *session_field(const char *name, const char *key)
{
    settings_r *r = open_settings_r(name);
    char *value = r ? read_setting_s(r, key) : NULL;

    if (r)
        close_settings_r(r);
    return value;
}

static const char *row_data(gpointer row, const char *key)
{
    return g_object_get_data(row, key);
}

static void add_session(const char *name)
{
    GtkWidget *row = gtk_list_box_row_new();
    char *folder = session_field(name, "Folder");
    char *comment = session_field(name, "Comment");

    gtk_container_add(GTK_CONTAINER(row), rhino_label(name, NULL));
    if (comment && *comment)
        gtk_widget_set_tooltip_text(row, comment);
    if (folder && (!*folder || !strcmp(folder, "Default"))) {
        sfree(folder);
        folder = NULL;
    }
    g_object_set_data_full(G_OBJECT(row), "name", g_strdup(name), g_free);
    g_object_set_data_full(G_OBJECT(row), "folder", g_strdup(folder), g_free);
    gtk_container_add(GTK_CONTAINER(g.list), row);
    sfree(folder);
    sfree(comment);
}

static void populate_list(void)
{
    settings_e *e;
    strbuf *sb = strbuf_new();

    gtk_container_foreach(GTK_CONTAINER(g.list),
                          (GtkCallback)gtk_widget_destroy, NULL);
    if ((e = enum_settings_start()) != NULL) {
        while (enum_settings_next(e, sb)) {
            if (sb->len)
                add_session(sb->s);
            strbuf_clear(sb);
        }
        enum_settings_finish(e);
    }
    strbuf_free(sb);
    gtk_widget_show_all(g.list);
}

static int sort_rows(GtkListBoxRow *a, GtkListBoxRow *b, gpointer data)
{
    int d = g_strcmp0(row_data(a, "folder"), row_data(b, "folder"));
    return d ? d : g_ascii_strcasecmp(row_data(a, "name"),
                                      row_data(b, "name"));
}

static gboolean filter_row(GtkListBoxRow *row, gpointer data)
{
    char *name = g_utf8_casefold(row_data(row, "name"), -1);
    char *want = g_utf8_casefold(entry(g.search), -1);
    gboolean show = strstr(name, want) != NULL;

    g_free(name);
    g_free(want);
    return show;
}

static void folder_header(GtkListBoxRow *row, GtkListBoxRow *before,
                          gpointer data)
{
    const char *folder = row_data(row, "folder");
    GtkWidget *w = NULL;

    if (folder && g_strcmp0(folder, before ? row_data(before, "folder") :
                            NULL)) {
        w = rhino_label(folder, "caption");
        g_object_set(w, "margin-top", 8, "margin-start", 5, NULL);
        gtk_widget_show(w);
    }
    gtk_list_box_row_set_header(row, w);
}

static const char *selected(void)
{
    GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(g.list));
    return row ? row_data(row, "name") : NULL;
}

static bool load_into(RhinoConfig *rc, const char *name)
{
    char *msg;

    if (load_settings(name, rc->conf))
        return true;
    msg = dupprintf("Could not open session \"%s\".", name);
    rhino_msgbox(rc->window, msg, GTK_MESSAGE_WARNING, GTK_BUTTONS_OK);
    sfree(msg);
    return false;
}

static void connect_saved(GtkWidget *w, gpointer data)
{
    RhinoConfig *rc = data;
    const char *name = selected();

    if (!name || !load_into(rc, name))
        return;
    if (!conf_launchable(rc->conf)) {
        rhino_msgbox(rc->window, "That session has no host saved in it.",
                     GTK_MESSAGE_WARNING, GTK_BUTTONS_OK);
        return;
    }
    rhino_config_finish(rc, 1);
}

static void row_activated(GtkListBox *list, GtkListBoxRow *row, gpointer data)
{
    connect_saved(NULL, data);
}

static void load_saved(GtkWidget *w, gpointer data)
{
    RhinoConfig *rc = data;
    const char *name = selected();

    if (name && load_into(rc, name)) {
        from_conf(rc->conf);
        set_entry(g.name, name);
        set_loaded(rc, name);
    }
}

static void delete_saved(GtkWidget *w, gpointer data)
{
    RhinoConfig *rc = data;
    const char *name = selected();
    char *msg;

    if (!name)
        return;
    msg = dupprintf("Delete session \"%s\"?", name);
    if (rhino_msgbox(rc->window, msg, GTK_MESSAGE_QUESTION,
                     GTK_BUTTONS_YES_NO) == GTK_RESPONSE_YES) {
        del_settings(name);
        rhino_recent(NULL);
        if (!g_strcmp0(rc->loaded, name))
            set_loaded(rc, NULL);
        populate_list();
    }
    sfree(msg);
}

static char *save_as(RhinoConfig *rc, const char *name)
{
    to_conf(rc->conf);
    return save_settings(name, rc->conf);
}

static void save_clicked(GtkWidget *w, gpointer data)
{
    RhinoConfig *rc = data;
    char *name = g_strstrip(g_strdup(entry(g.name)));
    char *err;

    if (!*name) {
        rhino_msgbox(rc->window, "Enter a session name.", GTK_MESSAGE_INFO,
                     GTK_BUTTONS_OK);
    } else if ((err = save_as(rc, name)) != NULL) {
        char *msg = dupprintf("Could not save session \"%s\".\n%s", name, err);
        rhino_msgbox(rc->window, msg, GTK_MESSAGE_WARNING, GTK_BUTTONS_OK);
        sfree(msg);
        sfree(err);
    } else {
        populate_list();
        set_entry(g.name, "");
        set_loaded(rc, NULL);
        rhino_msgbox(rc->window, "Session saved.", GTK_MESSAGE_INFO,
                     GTK_BUTTONS_OK);
    }
    g_free(name);
}

void rhino_content_autosave(RhinoConfig *rc)
{
    if (rc->sessions && rc->loaded)
        sfree(save_as(rc, rc->loaded));
}

void rhino_content_connect(RhinoConfig *rc)
{
    to_conf(rc->conf);
    if (!conf_launchable(rc->conf)) {
        rhino_msgbox(rc->window, protos[g.proto].prot == PROT_SERIAL ?
                     "Enter a serial line." :
                     "Enter a hostname or IP address.",
                     GTK_MESSAGE_INFO, GTK_BUTTONS_OK);
        return;
    }
    rhino_config_finish(rc, 1);
}

static void entry_activate(GtkEntry *w, gpointer data)
{
    rhino_content_connect(data);
}

static gboolean refresh_status(gpointer data)
{
    int n = rhino_running_sessions();
    GtkStyleContext *c = gtk_widget_get_style_context(g.status);
    GList *kids;
    char *s;

    if (n == g.active)
        return G_SOURCE_CONTINUE;
    g.active = n;

    kids = gtk_container_get_children(GTK_CONTAINER(g.status));
    if (n)
        gtk_style_context_add_class(c, "live");
    else
        gtk_style_context_remove_class(c, "live");
    s = n ? dupprintf("%d ACTIVE", n) : dupstr("NO SESSIONS");
    gtk_label_set_text(GTK_LABEL(kids->next->data), s);
    sfree(s);
    g_list_free(kids);

    s = n ? dupprintf("Ready  -  %d active session%s", n, n > 1 ? "s" : "") :
        dupstr("Ready  -  No active sessions");
    gtk_label_set_text(GTK_LABEL(g.ready), s);
    sfree(s);
    return G_SOURCE_CONTINUE;
}

static gboolean draw_dot(GtkWidget *w, cairo_t *cr, gpointer data)
{
    GdkRGBA c;

    gdk_rgba_parse(&c, g.active ? "rgb(130,230,150)" : RHINO_TEXT_MUTED);
    gdk_cairo_set_source_rgba(cr, &c);
    cairo_arc(cr, 3, gtk_widget_get_allocated_height(w) / 2.0, 3, 0,
              2 * G_PI);
    cairo_fill(cr);
    return FALSE;
}

static void stop_timer(GtkWidget *w, gpointer id)
{
    g_source_remove(GPOINTER_TO_UINT(id));
}

static GtkWidget *card(void)
{
    GtkWidget *w = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_style_context_add_class(gtk_widget_get_style_context(w), "card");
    return w;
}

static void pack(GtkWidget *box, GtkWidget *w, bool expand)
{
    gtk_box_pack_start(GTK_BOX(box), w, expand, expand, 0);
}

static GtkWidget *field(GtkWidget *box, GtkWidget **label, const char *text,
                        const char *hint, int width)
{
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    GtkWidget *w = gtk_entry_new(), *l = rhino_label(text, "caption");

    if (hint)
        gtk_entry_set_placeholder_text(GTK_ENTRY(w), hint);
    if (width) {
        gtk_entry_set_width_chars(GTK_ENTRY(w), 6);
        gtk_widget_set_size_request(w, width, -1);
    }
    pack(col, l, false);
    pack(col, w, false);
    pack(box, col, !width);
    if (label)
        *label = l;
    return w;
}

static void list_button(GtkWidget *box, const char *text, const char *style,
                        GCallback clicked, RhinoConfig *rc)
{
    GtkWidget *w = rhino_button(text, style);

    gtk_widget_set_size_request(w, 80, -1);
    g_signal_connect(w, "clicked", clicked, rc);
    pack(box, w, false);
}

GtkWidget *rhino_content_new(RhinoConfig *rc)
{
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    GtkWidget *box, *c, *w;
    struct utsname un;
    char *text;

    g_object_set(body, "margin", 28, "margin-top", 20, "margin-bottom", 20,
                 NULL);
    pack(page, body, true);

    w = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    pack(body, w, false);
    box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    pack(w, box, false);
    g.subtitle = rhino_label(NULL, "small");
    gtk_label_set_ellipsize(GTK_LABEL(g.subtitle), PANGO_ELLIPSIZE_END);
    pack(w, g.subtitle, false);

    w = rhino_label("Sessions", "title");
    gtk_widget_set_size_request(w, 210, -1);
    pack(box, w, false);
    g.status = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(g.status),
                                "status");
    gtk_widget_set_size_request(g.status, 130, 20);
    gtk_widget_set_valign(g.status, GTK_ALIGN_CENTER);
    w = gtk_drawing_area_new();
    gtk_widget_set_size_request(w, 6, -1);
    g_signal_connect(w, "draw", G_CALLBACK(draw_dot), NULL);
    pack(g.status, w, false);
    pack(g.status, rhino_label("NO SESSIONS", NULL), false);
    pack(box, g.status, false);

    c = card();
    pack(body, c, false);
    box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 20);
    pack(c, box, false);
    g.host = field(box, &g.host_label, "HOST", "hostname or IP", 0);
    g.port = field(box, &g.port_label, "PORT", NULL, 90);
    g_signal_connect(g.host, "activate", G_CALLBACK(entry_activate), rc);
    g_signal_connect(g.port, "activate", G_CALLBACK(entry_activate), rc);

    w = rhino_label("PROTOCOL", "caption");
    gtk_widget_set_margin_top(w, 10);
    pack(c, w, false);
    box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    pack(c, box, false);
    for (int i = 0; i < N_PROTOS; i++) {
        g.pill[i] = gtk_radio_button_new_with_label_from_widget(
            i ? GTK_RADIO_BUTTON(g.pill[0]) : NULL, protos[i].name);
        gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(g.pill[i]), FALSE);
        gtk_style_context_add_class(
            gtk_widget_get_style_context(g.pill[i]), "pill");
        g_signal_connect(g.pill[i], "toggled", G_CALLBACK(proto_clicked),
                         GINT_TO_POINTER(i));
        pack(box, g.pill[i], false);
    }

    box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_margin_top(box, 10);
    pack(c, box, false);
    g.name = field(box, NULL, "SAVE AS", "Session name (optional)", 0);
    w = rhino_button("SAVE", "accent");
    gtk_widget_set_size_request(w, 70, -1);
    gtk_widget_set_valign(w, GTK_ALIGN_END);
    g_signal_connect(w, "clicked", G_CALLBACK(save_clicked), rc);
    g_signal_connect(g.name, "activate", G_CALLBACK(save_clicked), rc);
    pack(box, w, false);

    c = card();
    gtk_box_set_spacing(GTK_BOX(c), 10);
    pack(body, c, true);
    g.search = field(c, NULL, "SAVED SESSIONS", "Search saved sessions...", 0);
    gtk_container_child_set(GTK_CONTAINER(c), gtk_widget_get_parent(g.search),
                            "expand", FALSE, NULL);
    g.list = gtk_list_box_new();
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(g.list), FALSE);
    gtk_list_box_set_sort_func(GTK_LIST_BOX(g.list), sort_rows, NULL, NULL);
    gtk_list_box_set_filter_func(GTK_LIST_BOX(g.list), filter_row, NULL, NULL);
    gtk_list_box_set_header_func(GTK_LIST_BOX(g.list), folder_header, NULL,
                                 NULL);
    g_signal_connect(g.list, "row-activated", G_CALLBACK(row_activated), rc);
    g_signal_connect_swapped(g.search, "changed",
                             G_CALLBACK(gtk_list_box_invalidate_filter),
                             g.list);
    w = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(w),
                                        GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(w), g.list);
    pack(c, w, true);

    box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(box, GTK_ALIGN_END);
    pack(c, box, false);
    list_button(box, "Load", NULL, G_CALLBACK(load_saved), rc);
    list_button(box, "Connect", "accent", G_CALLBACK(connect_saved), rc);
    list_button(box, "Delete", NULL, G_CALLBACK(delete_saved), rc);

    box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(box), "footer");
    gtk_widget_set_size_request(box, -1, 24);
    g.ready = rhino_label("Ready  -  No active sessions", NULL);
    gtk_widget_set_margin_start(g.ready, 16);
    pack(box, g.ready, false);
    uname(&un);
    un.release[strcspn(un.release, "-+")] = '\0';
    text = dupprintf("v" RHINO_VERSION "  -  Linux %s", un.release);
    w = rhino_label(text, NULL);
    sfree(text);
    gtk_widget_set_margin_end(w, 16);
    gtk_box_pack_end(GTK_BOX(box), w, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(page), box, FALSE, FALSE, 0);

    g.proto = 0;
    from_conf(rc->conf);
    set_loaded(rc, NULL);
    populate_list();
    g.active = -1;
    refresh_status(NULL);
    g_signal_connect(page, "destroy", G_CALLBACK(stop_timer),
                     GUINT_TO_POINTER(g_timeout_add(REFRESH_MS,
                                                    refresh_status, NULL)));
    return page;
}
