#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include <glib-unix.h>

#include "window.h"
#include "storage.h"

#ifndef NOT_X_WINDOWS
#include <X11/Xatom.h>
#include <cairo-xlib.h>
#endif

#define ANTIIDLE_SECS 60

typedef struct {
    int delay;
    bool enter;
    GString *text;
} Keys;

static void free_keys(gpointer p)
{
    g_string_free(((Keys *)p)->text, TRUE);
    g_free(p);
}

static gboolean type_next(gpointer data)
{
    GtkFrontend *inst = data;
    RhinoTerm *rt = &inst->rhino;
    Keys *k = g_queue_pop_head(&rt->typing);

    rt->typing_timer = 0;
    if (inst->term && inst->backend) {
        if (k->text->len)
            term_keyinput(inst->term, CS_UTF8, k->text->str, k->text->len);
        if (k->enter)
            term_keyinput(inst->term, -1, "\015", -2);
    }
    free_keys(k);
    if ((k = g_queue_peek_head(&rt->typing)) != NULL)
        rt->typing_timer = g_timeout_add(k->delay, type_next, inst);
    return G_SOURCE_REMOVE;
}

static void queue_keys(GtkFrontend *inst, int delay, GString *text, bool enter)
{
    RhinoTerm *rt = &inst->rhino;
    int each = conf_get_int(inst->conf, CONF_bcdelay);
    const char *p = text->str, *next;
    Keys *k;

    do {
        next = each > 0 && *p ? g_utf8_find_next_char(p, NULL) :
            text->str + text->len;
        k = g_new0(Keys, 1);
        k->delay = delay;
        k->text = g_string_new_len(p, next - p);
        k->enter = enter && !*next;
        g_queue_push_tail(&rt->typing, k);
        delay = each > 0 ? each : 0;
        p = next;
    } while (*p);
    g_string_truncate(text, 0);

    if (!rt->typing_timer) {
        k = g_queue_peek_head(&rt->typing);
        rt->typing_timer = g_timeout_add(k->delay, type_next, inst);
    }
}


static void type_text(GtkFrontend *inst, const char *s, int delay)
{
    GString *out = g_string_new(NULL);
    bool enter = true;

    for (; *s; s++) {
        int secs = 1, n = 0;

        enter = true;
        if (*s != '\\') {
            g_string_append_c(out, *s);
            continue;
        }
        switch (*++s) {
          case '\\': g_string_append_c(out, '\\'); break;
          case 't': g_string_append_c(out, '\t'); break;
          case 'r': g_string_append_c(out, '\r'); break;
          case 'h': g_string_append_c(out, '\b'); break;
          case 'c': g_string_append_c(out, 3); break;
          case 'k':
          case 'x':
            if (g_ascii_isxdigit(s[1]) && g_ascii_isxdigit(s[2])) {
                g_string_append_c(out, g_ascii_xdigit_value(s[1]) * 16 +
                                  g_ascii_xdigit_value(s[2]));
                s += 2;
            }
            break;
          case 'n':
            queue_keys(inst, delay, out, true);
            delay = 0;
            enter = false;
            break;
          case 's':
            if (sscanf(s + 1, "%2d%n", &secs, &n) == 1)
                s += n;

          case 'p':
            queue_keys(inst, delay, out, false);
            delay = secs * 1000;
            break;
          case '\0':
            enter = false;
            s--;
            break;
          default:
            g_string_append_c(out, '\\');
            g_string_append_c(out, *s);
            break;
        }
    }
    if (out->len || enter)
        queue_keys(inst, delay, out, enter);
    g_string_free(out, TRUE);
}

static void send_file(GtkFrontend *inst, const char *file)
{
    char *text, **lines;
    GString *s = g_string_new(NULL);

    if (g_file_get_contents(file, &text, NULL, NULL)) {
        lines = g_strsplit(g_strchomp(text), "\n", -1);
        for (char **l = lines; *l; l++) {
            g_string_assign(s, g_strchomp(*l));
            queue_keys(inst, 20, s, true);
        }
        g_strfreev(lines);
        g_free(text);
    }
    g_string_free(s, TRUE);
}

bool rhino_autologin(GtkFrontend *inst, prompts_t *p)
{
    RhinoTerm *rt = &inst->rhino;
    const char *pw = conf_get_str(inst->conf, CONF_password);

    if (!*pw || rt->password_sent || !p->to_server || p->n_prompts != 1 ||
        p->prompts[0]->echo || !strcasestr(p->prompts[0]->prompt, "password"))
        return false;
    prompt_set_result(p->prompts[0], pw);
    rt->password_sent = true;
    return true;
}

static void load_script(GtkFrontend *inst)
{
    RhinoTerm *rt = &inst->rhino;
    const char *file = filename_to_str(
        conf_get_filename(inst->conf, CONF_scriptfile));
    char *text = NULL;

    g_strfreev(rt->script);
    rt->script = NULL;
    rt->script_pos = 0;
    g_string_truncate(rt->seen, 0);
    if (*file && g_file_get_contents(file, &text, NULL, NULL)) {
        rt->script = g_strsplit(g_strchomp(text), "\n", -1);
        for (char **l = rt->script; *l; l++)
            g_strchomp(*l);
    } else if (*conf_get_str(inst->conf, CONF_scriptfilecontent)) {
        rt->script = g_strsplit(
            conf_get_str(inst->conf, CONF_scriptfilecontent), "\\n", -1);
    }
    g_free(text);
}

static void run_script(GtkFrontend *inst, const char *data, size_t len)
{
    RhinoTerm *rt = &inst->rhino;
    char **step = rt->script ? rt->script + rt->script_pos : NULL;

    if (!step || !step[0] || !step[1])
        return;
    for (size_t i = 0; i < len; i++)
        g_string_append_c(rt->seen, data[i] ? data[i] : ' ');
    if (strstr(rt->seen->str, step[0])) {
        type_text(inst, step[1], 0);
        rt->script_pos += 2;
        g_string_truncate(rt->seen, 0);
    } else if (rt->seen->len > 4096) {
        g_string_erase(rt->seen, 0, rt->seen->len - 1024);
    }
}

void rhino_session_started(GtkFrontend *inst)
{
    RhinoTerm *rt = &inst->rhino;
    Conf *conf = inst->conf;
    int delay = conf_get_int(conf, CONF_initdelay);
    const char *pw = conf_get_str(conf, CONF_password);

    if (rt->running)
        return;
    rt->running = rt->connected = true;
    if (conf_get_int(conf, CONF_protocol) == PROT_TELNET &&
        *conf_get_str_ambi(conf, CONF_username, NULL) && *pw) {
        GString *s = g_string_new(pw);
        queue_keys(inst, delay, s, true);
        g_string_free(s, TRUE);
        delay = 1000;
    }
    if (*conf_get_str(conf, CONF_autocommand))
        type_text(inst, conf_get_str(conf, CONF_autocommand), delay);
}


bool rhino_output(GtkFrontend *inst, const void *data, size_t len,
                  size_t *backlog)
{
    inst->rhino.answered = true;
    if (inst->rhino.zmodem) {
        *backlog = rhino_zmodem_data(inst, data, len);
        return true;
    }
    if (conf_get_int(inst->conf, CONF_protocol) != PROT_SSH)
        rhino_session_started(inst);
    run_script(inst, data, len);
    return false;
}

static gboolean anti_idle(gpointer data)
{
    GtkFrontend *inst = data;
    const char *text = conf_get_str(inst->conf, CONF_antiidle);

    gint64 now = g_get_monotonic_time();

    if (*text && inst->rhino.running && !inst->rhino.zmodem &&
        now - inst->rhino.last_key >= ANTIIDLE_SECS * G_USEC_PER_SEC) {
        type_text(inst, text, 0);
        inst->rhino.last_key = now;
    }
    return G_SOURCE_CONTINUE;
}

static gboolean reconnect(gpointer data)
{
    GtkFrontend *inst = data;

    inst->rhino.reconnect_timer = 0;
    if (!inst->backend && inst->exited)
        restart_session_menuitem(NULL, inst);
    return G_SOURCE_REMOVE;
}

static void reconnect_after(GtkFrontend *inst, int secs)
{
    if (!inst->rhino.reconnect_timer)
        inst->rhino.reconnect_timer = g_timeout_add(secs * 1000 + 100,
                                                    reconnect, inst);
}

const char *rhino_host(GtkFrontend *inst)
{
    const char *alt = conf_get_str(inst->conf, CONF_host_alt);
    return inst->rhino.use_alias && *alt ? alt :
        conf_get_str(inst->conf, CONF_host);
}


bool rhino_lost_connection(GtkFrontend *inst, const char *msg)
{
    RhinoTerm *rt = &inst->rhino;
    const char *alt = conf_get_str(inst->conf, CONF_host_alt);
    int secs = conf_get_int(inst->conf, CONF_failure_reconnect);
    char *text;

    if (!rt->answered && *alt && !rt->use_alias) {
        text = dupprintf("%s - trying %s instead", msg, alt);
        rt->use_alias = true;
        secs = 0;
    } else {
        if (rt->woke && g_get_monotonic_time() < rt->woke)
            secs = conf_get_int(inst->conf, CONF_wakeup_reconnect);
        if (!rt->connected || secs <= 0)
            return false;
        text = dupprintf("%s - reconnecting in %d seconds", msg, secs);
    }
    logevent(inst->logctx, text);
    sfree(text);
    reconnect_after(inst, secs);
    return true;
}

static double suspended_secs(void)
{
    struct timespec boot, mono;
    clock_gettime(CLOCK_BOOTTIME, &boot);
    clock_gettime(CLOCK_MONOTONIC, &mono);
    return boot.tv_sec - mono.tv_sec + (boot.tv_nsec - mono.tv_nsec) / 1e9;
}

static gboolean check_wakeup(gpointer data)
{
    GtkFrontend *inst = data;
    RhinoTerm *rt = &inst->rhino;
    int secs = conf_get_int(inst->conf, CONF_wakeup_reconnect);
    double now = suspended_secs();

    if (now - rt->suspended > 2 && secs > 0 && rt->connected) {
        logevent(inst->logctx, "Woken up from suspend");

        rt->woke = g_get_monotonic_time() + 120 * G_USEC_PER_SEC;
        if (inst->exited)
            reconnect_after(inst, secs);
    }
    rt->suspended = now;
    return G_SOURCE_CONTINUE;
}

struct RhinoKnock {
    GtkFrontend *inst;
    char *host, *sequence;
    void (*then)(GtkFrontend *);
};

static void knock(const char *host, const char *port, bool udp)
{
    struct addrinfo hints = { .ai_socktype = udp ? SOCK_DGRAM : SOCK_STREAM };
    struct addrinfo *ai;
    int fd;

    if (getaddrinfo(host, port, &hints, &ai))
        return;
    fd = socket(ai->ai_family, ai->ai_socktype | SOCK_NONBLOCK, 0);
    if (fd >= 0) {
        if (!connect(fd, ai->ai_addr, ai->ai_addrlen) && udp)
            send(fd, "", 0, 0);
        g_usleep(40000);
        close(fd);
    }
    freeaddrinfo(ai);
}

static gboolean knock_done(gpointer data)
{
    struct RhinoKnock *k = data;

    if (k->inst) {
        k->inst->rhino.knock = NULL;
        k->then(k->inst);
    }
    g_free(k->host);
    g_free(k->sequence);
    g_free(k);
    return G_SOURCE_REMOVE;
}

static gpointer knock_thread(gpointer data)
{
    struct RhinoKnock *k = data;
    char **steps = g_strsplit_set(k->sequence, ", ;", -1);

    for (char **s = steps; *s; s++) {
        char *proto = strchr(*s, ':');
        if (proto)
            *proto++ = '\0';
        if (!**s)
            continue;
        if (proto && !strcmp(proto, "s"))
            g_usleep(CLAMP(atof(*s), 0, 60) * G_USEC_PER_SEC);
        else
            knock(k->host, *s, proto && !g_ascii_strcasecmp(proto, "udp"));
    }
    g_strfreev(steps);
    g_idle_add(knock_done, k);
    return NULL;
}


bool rhino_knock(GtkFrontend *inst, void (*then)(GtkFrontend *))
{
    const char *seq = conf_get_str(inst->conf, CONF_portknockingoptions);
    struct RhinoKnock *k;

    if (!seq[strspn(seq, " ,;")] ||
        conf_get_int(inst->conf, CONF_protocol) == PROT_SERIAL)
        return false;
    if (!inst->rhino.knock) {
        k = g_new0(struct RhinoKnock, 1);
        k->inst = inst;
        k->host = g_strdup(rhino_host(inst));
        k->sequence = g_strdup(seq);
        k->then = then;
        inst->rhino.knock = k;
        logevent(inst->logctx, "Knocking on the host's ports");
        g_thread_unref(g_thread_new("knock", knock_thread, k));
    }
    return true;
}


static char *run_dir(void)
{
    return g_build_filename(g_get_user_runtime_dir(), "rhinossh", NULL);
}

static GArray *running(void)
{
    GArray *pids = g_array_new(FALSE, FALSE, sizeof(int));
    char *dir = run_dir();
    GDir *d = g_dir_open(dir, 0, NULL);
    const char *name;

    while (d && (name = g_dir_read_name(d)) != NULL) {
        char *path = g_build_filename(dir, name, NULL);
        int fd = open(path, O_RDONLY), pid = atoi(name);
        if (fd >= 0) {
            if (pid == getpid() || flock(fd, LOCK_EX | LOCK_NB) < 0)
                g_array_append_val(pids, pid);
            else
                unlink(path);
            close(fd);
        }
        g_free(path);
    }
    if (d)
        g_dir_close(d);
    g_free(dir);
    return pids;
}

int rhino_running_sessions(void)
{
    GArray *pids = running();
    int n = pids->len;
    g_array_free(pids, TRUE);
    return n;
}

static void register_window(RhinoTerm *rt)
{
    char *dir = run_dir(), *pid = g_strdup_printf("%d", (int)getpid());

    g_mkdir_with_parents(dir, 0700);
    rt->run_file = g_build_filename(dir, pid, NULL);
    rt->run_fd = open(rt->run_file, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (rt->run_fd >= 0)
        flock(rt->run_fd, LOCK_EX | LOCK_NB);
    g_free(dir);
    g_free(pid);
}

static void switch_window(bool back)
{
    GArray *pids = running();
    int me = getpid(), next = 0, wrap = me;

    for (int i = 0; i < pids->len; i++) {
        int pid = g_array_index(pids, int, i);
        if (back ? pid < me && pid > next : pid > me && (!next || pid < next))
            next = pid;
        if (back ? pid > wrap : pid < wrap)
            wrap = pid;
    }
    if (!next)
        next = wrap;
    if (next != me)
        kill(next, SIGUSR1);
    g_array_free(pids, TRUE);
}

static void raise_window(GtkFrontend *inst)
{
    guint32 when = GDK_CURRENT_TIME;
    GdkWindow *w = gtk_widget_get_window(inst->window);

    if (inst->rhino.tray)
        rhino_from_tray(inst);
#ifndef NOT_X_WINDOWS
    if (w && GDK_IS_X11_WINDOW(w))
        when = gdk_x11_get_server_time(w);
#endif
    gtk_window_present_with_time(GTK_WINDOW(inst->window), when);
}

static gboolean raise_signal(gpointer inst)
{
    raise_window(inst);
    return G_SOURCE_CONTINUE;
}

void rhino_from_tray(GtkFrontend *inst)
{
    if (!inst->rhino.tray)
        return;
    g_object_unref(inst->rhino.tray);
    inst->rhino.tray = NULL;
    gtk_widget_show(inst->window);
    gtk_window_deiconify(GTK_WINDOW(inst->window));
}

static void tray_activate(GtkStatusIcon *icon, gpointer inst)
{
    raise_window(inst);
}

static gboolean check_tray(gpointer data)
{
    GtkFrontend *inst = data;
    RhinoTerm *rt = &inst->rhino;

    rt->tray_timer = 0;
    if (!rt->tray)
        return G_SOURCE_REMOVE;
    if (gtk_status_icon_is_embedded(rt->tray)) {
        gtk_widget_hide(inst->window);
    } else {

        logevent(inst->logctx, "This desktop has no system tray");
        g_object_unref(rt->tray);
        rt->tray = NULL;
    }
    return G_SOURCE_REMOVE;
}

static void to_tray(GtkFrontend *inst)
{
    RhinoTerm *rt = &inst->rhino;

    if (rt->tray)
        return;
    rt->tray = gtk_status_icon_new_from_pixbuf(
        gtk_window_get_icon(GTK_WINDOW(inst->window)));
    gtk_status_icon_set_tooltip_text(rt->tray, inst->wintitle);
    g_signal_connect(rt->tray, "activate", G_CALLBACK(tray_activate), inst);
    rt->tray_timer = g_timeout_add(300, check_tray, inst);
}

void rhino_window_state(GtkFrontend *inst, GdkEventWindowState *event)
{
    GdkWindowState on = event->changed_mask & event->new_window_state;

    if ((on & GDK_WINDOW_STATE_ICONIFIED) &&
        conf_get_bool(inst->conf, CONF_sendtotray))
        to_tray(inst);
}

static void next_picture(GtkFrontend *inst)
{
    RhinoTerm *rt = &inst->rhino;
    char *dir = g_path_get_dirname(rt->picture_file);
    GDir *d = g_dir_open(dir, 0, NULL);
    char *next = NULL, *first = NULL;
    const char *name;

    while (d && (name = g_dir_read_name(d)) != NULL) {
        char *path = g_build_filename(dir, name, NULL);
        if (!gdk_pixbuf_get_file_info(path, NULL, NULL)) {
            g_free(path);
            continue;
        }
        if (strcmp(path, rt->picture_file) > 0 &&
            (!next || strcmp(path, next) < 0)) {
            g_free(next);
            next = g_strdup(path);
        }
        if (!first || strcmp(path, first) < 0) {
            g_free(first);
            first = g_strdup(path);
        }
        g_free(path);
    }
    if (d)
        g_dir_close(d);
    if (next || first) {
        g_free(rt->picture_file);
        rt->picture_file = g_strdup(next ? next : first);
        g_clear_object(&rt->picture);
        rhino_background(inst);
        term_invalidate(inst->term);
        gtk_widget_queue_draw(inst->area);
    }
    g_free(first);
    g_free(next);
    g_free(dir);
}

static gboolean slideshow(gpointer inst)
{
    next_picture(inst);
    return G_SOURCE_CONTINUE;
}

static void draw_picture(cairo_t *cr, GdkPixbuf *pic, int style, int w, int h)
{
    double pw = gdk_pixbuf_get_width(pic), ph = gdk_pixbuf_get_height(pic);

    if (style == 1) {
        cairo_translate(cr, (int)(w - pw) / 2, (int)(h - ph) / 2);
    } else if (style == 2) {
        cairo_scale(cr, w / pw, h / ph);
    } else if (style == 5) {
        double s = MAX(w / pw, h / ph);
        cairo_translate(cr, (w - pw * s) / 2, (h - ph * s) / 2);
        cairo_scale(cr, s, s);
    }
    gdk_cairo_set_source_pixbuf(cr, pic, 0, 0);
    if (style == 0)
        cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_REPEAT);
    cairo_paint(cr);
}


static GdkPixbuf *load_wallpaper(GdkMonitor *mon, const GdkRectangle *screen)
{
    const char *desktop = g_getenv("XDG_CURRENT_DESKTOP");
    char *cmd = NULL, *out = NULL, *file;
    GdkPixbuf *pic = NULL, *scaled = NULL;

    if (desktop && strcasestr(desktop, "xfce"))
        cmd = g_strdup_printf("xfconf-query -c xfce4-desktop -p /backdrop/"
                              "screen0/monitor%s/workspace0/last-image",
                              gdk_monitor_get_model(mon));
    else if (desktop && strcasestr(desktop, "gnome"))
        cmd = g_strdup("gsettings get org.gnome.desktop.background "
                       "picture-uri");
    if (cmd && g_spawn_command_line_sync(cmd, &out, NULL, NULL, NULL)) {
        g_strdelimit(out, "'\n", ' ');
        g_strstrip(out);
        file = g_filename_from_uri(out, NULL, NULL);
        pic = gdk_pixbuf_new_from_file(file ? file : out, NULL);
        g_free(file);
    }
    if (pic) {
        double pw = gdk_pixbuf_get_width(pic), ph = gdk_pixbuf_get_height(pic);
        double s = MAX(screen->width / pw, screen->height / ph);
        scaled = gdk_pixbuf_scale_simple(pic, pw * s + 0.5, ph * s + 0.5,
                                         GDK_INTERP_BILINEAR);
        g_object_unref(pic);
    }
    g_free(out);
    g_free(cmd);
    return scaled;
}


static void draw_root_picture(cairo_t *cr, GtkWidget *area, int x, int y)
{
#ifndef NOT_X_WINDOWS
    static const char *const props[] = { "_XROOTPMAP_ID", "ESETROOT_PMAP_ID" };
    GdkDisplay *gd = gtk_widget_get_display(area);
    Display *d;
    int unused;

    if (!GDK_IS_X11_DISPLAY(gd))
        return;
    d = GDK_DISPLAY_XDISPLAY(gd);
    gdk_x11_display_error_trap_push(gd);
    for (int i = 0; i < 2; i++) {
        Atom type;
        int format;
        unsigned long n, left;
        unsigned char *data = NULL;
        Pixmap pm = None;
        Window root;
        unsigned w, h, border, depth;

        if (XGetWindowProperty(d, DefaultRootWindow(d),
                               XInternAtom(d, props[i], False), 0, 1, False,
                               XA_PIXMAP, &type, &format, &n, &left,
                               &data) == Success && data) {
            if (n)
                pm = *(Pixmap *)data;
            XFree(data);
        }
        if (pm && XGetGeometry(d, pm, &root, &unused, &unused, &w, &h,
                               &border, &depth) && depth == DefaultDepth(d, 0)) {
            cairo_surface_t *s = cairo_xlib_surface_create(
                d, pm, DefaultVisual(d, 0), w, h);
            cairo_set_source_surface(cr, s, -x, -y);
            cairo_pattern_set_extend(cairo_get_source(cr),
                                     CAIRO_EXTEND_REPEAT);
            cairo_paint(cr);
            cairo_surface_destroy(s);
            break;
        }
    }
    gdk_x11_display_error_trap_pop_ignored(gd);
#endif
}

static void draw_wallpaper(GtkFrontend *inst, cairo_t *cr)
{
    RhinoTerm *rt = &inst->rhino;
    GdkWindow *win = gtk_widget_get_window(inst->area);
    GdkMonitor *mon = gdk_display_get_monitor_at_window(
        gdk_window_get_display(win), win);
    GdkRectangle screen;
    int x, y;

    gdk_monitor_get_geometry(mon, &screen);
    gdk_window_get_origin(win, &x, &y);
    if (!rt->picture)
        rt->picture = load_wallpaper(mon, &screen);
    if (rt->picture) {
        cairo_translate(cr, screen.x - x, screen.y - y);
        draw_picture(cr, rt->picture, 5, screen.width, screen.height);
    } else {
        draw_root_picture(cr, inst->area, x, y);
    }
}


void rhino_background(GtkFrontend *inst)
{
    RhinoTerm *rt = &inst->rhino;
    int type = conf_get_int(inst->conf, CONF_bg_type);
    int solid = CLAMP(conf_get_int(inst->conf, CONF_bg_opacity), 0, 100);
    const GdkColor *c = &inst->cols[258];
    cairo_t *cr;

    g_clear_pointer(&rt->background, cairo_surface_destroy);
    if (!type || inst->backing_w <= 0 || !gtk_widget_get_window(inst->area))
        return;
    if (type == 2 && !rt->picture && rt->picture_file)
        rt->picture = gdk_pixbuf_new_from_file(rt->picture_file, NULL);
    if (type == 2 && !rt->picture)
        return;

    rt->background = gdk_window_create_similar_surface(
        gtk_widget_get_window(inst->area), CAIRO_CONTENT_COLOR,
        inst->backing_w, inst->backing_h);
    cr = cairo_create(rt->background);
    cairo_set_source_rgb(cr, c->red / 65535.0, c->green / 65535.0,
                         c->blue / 65535.0);
    cairo_paint(cr);
    cairo_save(cr);
    if (type == 2)
        draw_picture(cr, rt->picture,
                     conf_get_int(inst->conf, CONF_bg_image_style),
                     inst->backing_w, inst->backing_h);
    else
        draw_wallpaper(inst, cr);
    cairo_restore(cr);
    cairo_set_source_rgba(cr, c->red / 65535.0, c->green / 65535.0,
                          c->blue / 65535.0, solid / 100.0);
    cairo_paint(cr);
    cairo_destroy(cr);
}

void rhino_font_rendering(Conf *conf)
{
    int q = conf_get_int(conf, CONF_font_quality);
    cairo_font_options_t *o;

    if (q == FQ_DEFAULT) {
        gdk_screen_set_font_options(gdk_screen_get_default(), NULL);
        return;
    }
    o = cairo_font_options_create();
    cairo_font_options_set_antialias(o, q == FQ_NONANTIALIASED ?
                                     CAIRO_ANTIALIAS_NONE :
                                     q == FQ_CLEARTYPE ?
                                     CAIRO_ANTIALIAS_SUBPIXEL :
                                     CAIRO_ANTIALIAS_GRAY);
    gdk_screen_set_font_options(gdk_screen_get_default(), o);
    cairo_font_options_destroy(o);
}


void rhino_apply(GtkFrontend *inst)
{
    RhinoTerm *rt = &inst->rhino;
    Conf *conf = inst->conf;
    const char *icon = filename_to_str(conf_get_filename(conf, CONF_iconefile));
    const char *pic = filename_to_str(
        conf_get_filename(conf, CONF_bg_image_filename));
    int clear = CLAMP(conf_get_int(conf, CONF_transparencynumber), 0, 255);
    int secs = conf_get_int(conf, CONF_bg_slideshow);

    gtk_widget_set_opacity(inst->window, 1 - clear / 255.0);
    gtk_window_set_keep_above(GTK_WINDOW(inst->window),
                              conf_get_bool(conf, CONF_alwaysontop));
    gtk_window_set_resizable(GTK_WINDOW(inst->window),
                             conf_get_int(conf, CONF_resize_action) !=
                             RESIZE_DISABLED);
    rhino_set_icon(inst->window, conf_get_bool(conf, CONF_icone) && *icon ?
                   icon : NULL);

    g_free(rt->picture_file);
    rt->picture_file = *pic ? g_strdup(pic) : NULL;
    g_clear_object(&rt->picture);
    if (rt->slide_timer)
        g_source_remove(rt->slide_timer);
    rt->slide_timer = secs > 0 && rt->picture_file &&
        conf_get_int(conf, CONF_bg_type) == 2 ?
        g_timeout_add_seconds(secs, slideshow, inst) : 0;
    rhino_background(inst);
}

static void append_part(GString *s, char c, Conf *conf)
{
    const char *name = conf_get_str(conf, CONF_sessionname);

    switch (c) {
      case 'h':
        g_string_append(s, conf_get_int(conf, CONF_protocol) == PROT_SERIAL ?
                        conf_get_str(conf, CONF_serline) :
                        conf_get_str(conf, CONF_host));
        break;
      case 'u':
        g_string_append(s, conf_get_str_ambi(conf, CONF_username, NULL));
        break;
      case 'p':
        g_string_append_printf(s, "%d", conf_get_int(conf, CONF_port));
        break;
      case 'P':
        g_string_append(s, backend_vt_from_proto(
                            conf_get_int(conf, CONF_protocol))->id);
        break;
      case 'f':
        g_string_append(s, conf_get_str(conf, CONF_folder));
        break;
      case 's':
        g_string_append(s, *name ? name : conf_get_str(conf, CONF_saved_as));
        break;
    }
}


char *rhino_title(GtkFrontend *inst, const char *title)
{
    GString *s = g_string_new(NULL);
    char *key, *val;

    for (; *title; title++) {
        if (title[0] == '%' && title[1] == '%' && title[2] &&
            strchr("hupPfs", title[2])) {
            append_part(s, title[2], inst->conf);
            title += 2;
        } else {
            g_string_append_c(s, *title);
        }
    }
    if (inst->rhino.protect)
        g_string_append(s, " (PROTECTED)");
    if (conf_get_bool(inst->conf, CONF_ssh_tunnel_print_in_title)) {
        bool any = false;
        for (val = conf_get_str_strs(inst->conf, CONF_portfwd, NULL, &key);
             val; val = conf_get_str_strs(inst->conf, CONF_portfwd, key,
                                          &key)) {
            const char *p = strpbrk(key, "LR");
            if (!p)
                continue;
            g_string_append(s, any ? ", " : " (");
            if (!strcmp(val, "D"))
                g_string_append_printf(s, "SOCKS: %s", p + 1);
            else
                g_string_append_printf(s, "%s%s%s", p + 1,
                                       *p == 'L' ? " > " : " < ", val);
            any = true;
        }
        if (any)
            g_string_append_c(s, ')');
    }
    key = dupstr(s->str);
    g_string_free(s, TRUE);
    return key;
}

int rhino_scroll_lines(GtkFrontend *inst)
{
    int n = conf_get_int(inst->conf, CONF_scrolllines);
    return MAX(1, n == -1 ? inst->height / 2 : n == -2 ? inst->height :
               n < -2 ? 3 : n);
}

void rhino_bell(GtkFrontend *inst)
{
    if (!inst->term->has_focus &&
        conf_get_bool(inst->conf, CONF_foreground_on_bell))
        raise_window(inst);
}

static gboolean set_clipboard(gpointer data)
{
    GtkFrontend *inst = data;
    int allow = GTK_RESPONSE_YES;

    if (conf_get_bool(inst->conf, CONF_osc52_warn))
        allow = rhino_msgbox(inst->window, "The server wants to put text in "
                             "your clipboard. Allow it?",
                             GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO);
    if (allow == GTK_RESPONSE_NONE)
        return G_SOURCE_REMOVE;
    if (allow == GTK_RESPONSE_YES)
        gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD),
                               inst->rhino.server_clip, -1);
    g_clear_pointer(&inst->rhino.server_clip, g_free);
    inst->rhino.clip_source = 0;
    return G_SOURCE_REMOVE;
}

void rhino_osc52(TermWin *tw, const char *arg)
{
    GtkFrontend *inst = container_of(tw, GtkFrontend, termwin);
    RhinoTerm *rt = &inst->rhino;
    const char *b64 = strchr(arg, ';');
    gsize len;
    char *raw;


    if (!b64 || !b64[1] || b64[1] == '?')
        return;
    raw = (char *)g_base64_decode(b64 + 1, &len);
    g_free(rt->server_clip);
    rt->server_clip = g_utf8_make_valid(raw, len);
    g_free(raw);

    if (!rt->clip_source)
        rt->clip_source = g_idle_add(set_clipboard, inst);
}

static void clip_history(GtkFrontend *inst)
{
    const char *text = rhino_clip_pick(inst->window);

    if (text) {
        gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD),
                               text, -1);
        term_request_paste(inst->term, CLIP_CLIPBOARD);
    }
}

static void toggle_fullscreen(GtkFrontend *inst)
{
    GdkWindow *w = gtk_widget_get_window(inst->window);

    if (gdk_window_get_state(w) & GDK_WINDOW_STATE_FULLSCREEN)
        gtk_window_unfullscreen(GTK_WINDOW(inst->window));
    else
        gtk_window_fullscreen(GTK_WINDOW(inst->window));
}

static void change_colours(GtkFrontend *inst, bool negative)
{
    static const int plain[] = { 0,0,0, 0,0,0, 255,255,255, 224,224,224 };
    RhinoTerm *rt = &inst->rhino;

    for (int i = 0; i < 22 * 3; i++) {
        int now = conf_get_int_int(inst->conf, CONF_colours, i);
        if (negative) {
            conf_set_int_int(inst->conf, CONF_colours, i, 255 - now);
        } else if (i < G_N_ELEMENTS(plain)) {
            if (!rt->black_on_white)
                rt->old_colours[i] = now;
            conf_set_int_int(inst->conf, CONF_colours, i,
                             rt->black_on_white ? rt->old_colours[i] :
                             plain[i]);
        }
    }
    if (!negative)
        rt->black_on_white = !rt->black_on_white;
    term_reconfig(inst->term, inst->conf);
    rhino_background(inst);
    term_invalidate(inst->term);
}

static void show_tunnels(GtkFrontend *inst)
{
    GString *s = g_string_new(NULL);
    char *key, *val;

    for (val = conf_get_str_strs(inst->conf, CONF_portfwd, NULL, &key); val;
         val = conf_get_str_strs(inst->conf, CONF_portfwd, key, &key)) {
        const char *p = strpbrk(key, "LR");
        if (p)
            g_string_append_printf(s, "%s%s  %s  %s", s->len ? "\n" : "",
                                   p + 1, *p == 'L' ? "\xe2\x86\x92" :
                                   "\xe2\x86\x90",
                                   strcmp(val, "D") ? val : "SOCKS proxy");
    }
    rhino_msgbox(inst->window, s->len ? s->str :
                 "This session has no port forwarding.", GTK_MESSAGE_INFO,
                 GTK_BUTTONS_OK);
    g_string_free(s, TRUE);
}

static void print_clipboard(GtkFrontend *inst)
{
    const char *printer = conf_get_str(inst->conf, CONF_printer);
    char *text = gtk_clipboard_wait_for_text(
        gtk_clipboard_get(GDK_SELECTION_CLIPBOARD));
    printer_job *job;

    if (!*printer) {
        rhino_msgbox(inst->window, "Set a printer command under Advanced "
                     "first, for example lpr.", GTK_MESSAGE_INFO,
                     GTK_BUTTONS_OK);
    } else if (text && (job = printer_start_job((char *)printer)) != NULL) {
        printer_job_data(job, text, strlen(text));
        printer_finish_job(job);
    }
    g_free(text);
}

static void send_script(GtkFrontend *inst)
{
    GtkWidget *d = gtk_file_chooser_dialog_new(
        "Send script file", GTK_WINDOW(inst->window),
        GTK_FILE_CHOOSER_ACTION_OPEN, "Cancel", GTK_RESPONSE_CANCEL,
        "Send", GTK_RESPONSE_OK, NULL);
    char *file = NULL;
    int r;

    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d),
                                        g_get_home_dir());
    r = rhino_run_dialog(d);
    if (r == GTK_RESPONSE_OK)
        file = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    if (r != GTK_RESPONSE_NONE)
        gtk_widget_destroy(d);
    if (file)
        send_file(inst, file);
    g_free(file);
}

static void set_on_top(GtkFrontend *inst, bool on)
{
    conf_set_bool(inst->conf, CONF_alwaysontop, on);
    gtk_window_set_keep_above(GTK_WINDOW(inst->window), on);
}

static void set_protect(GtkFrontend *inst, bool on)
{
    char *title = dupstr(inst->rhino.raw_title ? inst->rhino.raw_title : "");

    inst->rhino.protect = on;
    win_set_title(&inst->termwin, title, CP_UTF8);
    sfree(title);
}

enum {
    CMD_HISTORY, CMD_SCRIPT, CMD_CLEARLOG, CMD_FULLSCREEN, CMD_PRINT,
    CMD_TRAY, CMD_ONTOP, CMD_PROTECT, CMD_FONTUP, CMD_FONTDOWN, CMD_NEGATIVE,
    CMD_BLACKWHITE, CMD_TUNNELS, CMD_KNOCK, CMD_ZRECEIVE, CMD_ZSEND,
    CMD_ZABORT, CMD_NEXTPIC, CMD_AUTOCMD
};

static void ignore(GtkFrontend *inst)
{
}

static void command(GtkFrontend *inst, int cmd)
{
    RhinoTerm *rt = &inst->rhino;

    switch (cmd) {
      case CMD_HISTORY: clip_history(inst); break;
      case CMD_SCRIPT: send_script(inst); break;
      case CMD_CLEARLOG: logclear(inst->logctx); break;
      case CMD_FULLSCREEN: toggle_fullscreen(inst); break;
      case CMD_PRINT: print_clipboard(inst); break;
      case CMD_TRAY: to_tray(inst); break;
      case CMD_ONTOP:
        set_on_top(inst, !conf_get_bool(inst->conf, CONF_alwaysontop));
        break;
      case CMD_PROTECT: set_protect(inst, !rt->protect); break;
      case CMD_FONTUP: change_font_size(inst, +1); break;
      case CMD_FONTDOWN: change_font_size(inst, -1); break;
      case CMD_NEGATIVE: change_colours(inst, true); break;
      case CMD_BLACKWHITE: change_colours(inst, false); break;
      case CMD_TUNNELS: show_tunnels(inst); break;
      case CMD_KNOCK: rhino_knock(inst, ignore); break;
      case CMD_ZRECEIVE: rhino_zmodem_receive(inst); break;
      case CMD_ZSEND: rhino_zmodem_send(inst); break;
      case CMD_ZABORT: rhino_zmodem_abort(inst); break;
      case CMD_NEXTPIC:
        if (rt->picture_file)
            next_picture(inst);
        break;
      case CMD_AUTOCMD:
        if (*conf_get_str(inst->conf, CONF_autocommand))
            type_text(inst, conf_get_str(inst->conf, CONF_autocommand), 0);
        break;
    }
}

static void menu_command(GtkMenuItem *item, gpointer inst)
{
    command(inst, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(item), "cmd")));
}

static GtkWidget *menu_item(GtkFrontend *inst, GtkWidget *menu,
                            const char *text, int cmd)
{
    GtkWidget *w = text ? gtk_menu_item_new_with_label(text) :
        gtk_separator_menu_item_new();

    if (cmd >= 0) {
        g_object_set_data(G_OBJECT(w), "cmd", GINT_TO_POINTER(cmd));
        g_signal_connect(w, "activate", G_CALLBACK(menu_command), inst);
    }
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), w);
    gtk_widget_show(w);
    return w;
}

static void show_menu(GtkWidget *menu, gpointer data)
{
    GtkFrontend *inst = data;
    RhinoTerm *rt = &inst->rhino;
    bool busy = rt->zmodem != NULL;

    gtk_menu_item_set_label(GTK_MENU_ITEM(rt->ontop_item),
                            conf_get_bool(inst->conf, CONF_alwaysontop) ?
                            "\xe2\x9c\x93 Always on Top" : "Always on Top");
    gtk_menu_item_set_label(GTK_MENU_ITEM(rt->protect_item), rt->protect ?
                            "\xe2\x9c\x93 Protect" : "Protect");
    gtk_widget_set_sensitive(rt->log_item, conf_get_int(
                                 inst->conf, CONF_logtype) != LGTYP_NONE);
    gtk_widget_set_sensitive(rt->zreceive_item, !busy && inst->backend);
    gtk_widget_set_sensitive(rt->zsend_item, !busy && inst->backend);
    gtk_widget_set_sensitive(rt->zabort_item, busy);
}

void rhino_history_item(GtkFrontend *inst)
{
    menu_item(inst, inst->menu, "Clipboard History  (Ctrl+Shift+H)",
              CMD_HISTORY);
    menu_item(inst, inst->menu, NULL, -1);
}

void rhino_menu(GtkFrontend *inst)
{
    RhinoTerm *rt = &inst->rhino;
    GtkWidget *m = inst->menu, *sub, *w;

    menu_item(inst, m, NULL, -1);
    rt->log_item = menu_item(inst, m, "Clear Log File", CMD_CLEARLOG);
    menu_item(inst, m, "Full Screen", CMD_FULLSCREEN);
    menu_item(inst, m, "Send to Tray", CMD_TRAY);
    rt->ontop_item = menu_item(inst, m, "Always on Top", CMD_ONTOP);
    rt->protect_item = menu_item(inst, m, "Protect", CMD_PROTECT);

    w = menu_item(inst, m, "Font Settings", -1);
    sub = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(w), sub);
    menu_item(inst, sub, "Font Up", CMD_FONTUP);
    menu_item(inst, sub, "Font Down", CMD_FONTDOWN);
    menu_item(inst, sub, "Negative", CMD_NEGATIVE);
    menu_item(inst, sub, "Black and White", CMD_BLACKWHITE);

    w = menu_item(inst, m, "Tools", -1);
    sub = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(w), sub);
    menu_item(inst, sub, "Send Script File...", CMD_SCRIPT);
    menu_item(inst, sub, "Print Clipboard", CMD_PRINT);
    menu_item(inst, sub, "Port Forwarding", CMD_TUNNELS);
    menu_item(inst, sub, "Port Knock", CMD_KNOCK);
    menu_item(inst, sub, NULL, -1);
    rt->zreceive_item = menu_item(inst, sub, "ZModem Receive", CMD_ZRECEIVE);
    rt->zsend_item = menu_item(inst, sub, "ZModem Upload...", CMD_ZSEND);
    rt->zabort_item = menu_item(inst, sub, "ZModem Abort", CMD_ZABORT);
    menu_item(inst, m, NULL, -1);
    g_signal_connect(m, "show", G_CALLBACK(show_menu), inst);
}


bool rhino_key(GtkFrontend *inst, GdkEventKey *event)
{
    static const struct {
        guint key, mods;
        int cmd;
    } keys[] = {
        { GDK_KEY_h, GDK_CONTROL_MASK | GDK_SHIFT_MASK, CMD_HISTORY },
        { GDK_KEY_F6, GDK_SHIFT_MASK, CMD_TUNNELS },
        { GDK_KEY_F7, GDK_SHIFT_MASK, CMD_PRINT },
        { GDK_KEY_F12, GDK_SHIFT_MASK, CMD_AUTOCMD },
        { GDK_KEY_F2, GDK_CONTROL_MASK, CMD_SCRIPT },
        { GDK_KEY_F6, GDK_CONTROL_MASK, CMD_TRAY },
        { GDK_KEY_F7, GDK_CONTROL_MASK, CMD_ONTOP },
        { GDK_KEY_F9, GDK_CONTROL_MASK, CMD_PROTECT },
        { GDK_KEY_F11, GDK_CONTROL_MASK, CMD_NEXTPIC },
    };
    guint mods = event->state & (GDK_CONTROL_MASK | GDK_SHIFT_MASK |
                                 GDK_MOD1_MASK);
    guint key = gdk_keyval_to_lower(event->keyval);

    if (event->type != GDK_KEY_PRESS)
        return false;
    inst->rhino.last_key = g_get_monotonic_time();

    if ((key == GDK_KEY_Return || key == GDK_KEY_KP_Enter) &&
        mods == GDK_MOD1_MASK &&
        conf_get_bool(inst->conf, CONF_fullscreenonaltenter)) {
        toggle_fullscreen(inst);
        return true;
    }
    if ((key == GDK_KEY_Tab || key == GDK_KEY_ISO_Left_Tab) &&
        (mods & GDK_CONTROL_MASK) &&
        conf_get_int(inst->conf, CONF_ctrl_tab_switch)) {
        switch_window(mods & GDK_SHIFT_MASK);
        return true;
    }
    for (int i = 0; i < G_N_ELEMENTS(keys); i++) {
        if (key == keys[i].key && mods == keys[i].mods) {
            command(inst, keys[i].cmd);
            return true;
        }
    }
    if (inst->rhino.protect && !event->is_modifier)
        return true;

    if ((event->state & GDK_MOD5_MASK) &&
        conf_get_bool(inst->conf, CONF_disablealtgr)) {
        guint plain;
        event->state = (event->state & ~GDK_MOD5_MASK) | GDK_MOD1_MASK;
        if (gdk_keymap_translate_keyboard_state(
                gdk_keymap_get_for_display(gdk_display_get_default()),
                event->hardware_keycode, event->state & ~GDK_MOD1_MASK,
                event->group, &plain, NULL, NULL, NULL)) {
            char buf[7] = "";
            event->keyval = plain;
            g_unichar_to_utf8(gdk_keyval_to_unicode(plain), buf);
            g_free(event->string);
            event->string = g_strdup(buf);
            event->length = strlen(buf);
        }
    }
    return false;
}


bool rhino_click(GtkFrontend *inst, GdkEventButton *event, int x, int y)
{
    RhinoTerm *rt = &inst->rhino;
    bool need_ctrl = conf_get_int(inst->conf, CONF_url_ctrl_click);
    bool ctrl = event->state & GDK_CONTROL_MASK;
    const char *url = rhino_url_at(inst->term, x, y);

    if (event->button != 1)
        return false;
    if (event->type == GDK_BUTTON_PRESS) {
        rt->press_x = url && ctrl == need_ctrl ? x : -1;
        rt->press_y = y;
        return rt->press_x >= 0 && need_ctrl;
    }
    if (event->type == GDK_BUTTON_RELEASE && rt->press_x >= 0) {
        bool same = rt->press_x == x && rt->press_y == y;
        rt->press_x = -1;
        if (url && same) {
            char *copy = g_strdup(url);
            term_cancel_selection_drag(inst->term);
            rhino_open_url(inst->window, inst->conf, copy);
            g_free(copy);
        }
        return need_ctrl;
    }
    return false;
}

static gboolean close_now(gpointer data)
{
    GtkFrontend *inst = data;
    inst->rhino.close_timer = 0;
    gtk_widget_destroy(inst->window);
    return G_SOURCE_REMOVE;
}

bool rhino_protected(GtkFrontend *inst)
{
    bool protect = inst->rhino.protect;

    if (protect)
        rhino_msgbox(inst->window, "This window is protected. Turn Protect "
                     "off in the menu to close it.", GTK_MESSAGE_WARNING,
                     GTK_BUTTONS_OK);
    return protect;
}


bool rhino_closing(GtkFrontend *inst)
{
    RhinoTerm *rt = &inst->rhino;
    const char *bye = conf_get_str(inst->conf, CONF_autocommandout);

    if (!rt->close_timer && !inst->exited && rt->running && *bye) {
        type_text(inst, bye, 0);
        rt->close_timer = g_timeout_add(700, close_now, inst);
        return true;
    }
    return rt->close_timer != 0;
}

void rhino_moved(GtkFrontend *inst)
{
    int x, y;

    gtk_window_get_position(GTK_WINDOW(inst->window), &x, &y);
    if (x == inst->rhino.x && y == inst->rhino.y)
        return;
    inst->rhino.x = x;
    inst->rhino.y = y;
    if (conf_get_int(inst->conf, CONF_bg_type) == 1) {
        rhino_background(inst);
        term_invalidate(inst->term);
    }
}

void rhino_saved_position(GtkFrontend *inst)
{
    if (!inst->gotpos && conf_get_bool(inst->conf, CONF_save_windowpos) &&
        conf_get_int(inst->conf, CONF_xpos) >= 0) {
        inst->xpos = conf_get_int(inst->conf, CONF_xpos);
        inst->ypos = conf_get_int(inst->conf, CONF_ypos);
        inst->gotpos = true;
    }
}

void rhino_start(GtkFrontend *inst)
{
    RhinoTerm *rt = &inst->rhino;
    Conf *conf = inst->conf;

    rt->alive = true;
    rt->seen = g_string_new(NULL);
    rt->press_x = -1;
    rt->last_key = g_get_monotonic_time();
    rt->suspended = suspended_secs();
    register_window(rt);
    rt->idle_timer = g_timeout_add_seconds(5, anti_idle, inst);
    rt->wake_timer = g_timeout_add_seconds(5, check_wakeup, inst);
    rt->raise_source = g_unix_signal_add(SIGUSR1, raise_signal, inst);

    if (conf_get_bool(conf, CONF_maximize))
        gtk_window_maximize(GTK_WINDOW(inst->window));
    if (conf_get_bool(conf, CONF_fullscreen))
        gtk_window_fullscreen(GTK_WINDOW(inst->window));
}

void rhino_before_connect(GtkFrontend *inst)
{
    inst->rhino.running = inst->rhino.password_sent = false;
    load_script(inst);
}

static void save_on_exit(GtkFrontend *inst)
{
    const char *name = conf_get_str(inst->conf, CONF_saved_as);
    bool all = conf_get_bool(inst->conf, CONF_saveonexit);
    Conf *conf;

    if (!*name || !(all || conf_get_bool(inst->conf, CONF_save_windowpos)))
        return;
    conf = all ? conf_copy(inst->conf) : conf_new();
    if (!all && !load_settings(name, conf)) {
        conf_free(conf);
        return;
    }
    if (conf_get_bool(conf, CONF_save_windowpos)) {
        conf_set_int(conf, CONF_xpos, MAX(inst->rhino.x, 0));
        conf_set_int(conf, CONF_ypos, MAX(inst->rhino.y, 0));
    }
    sfree(save_settings(name, conf));
    conf_free(conf);
}

void rhino_end(GtkFrontend *inst)
{
    RhinoTerm *rt = &inst->rhino;
    guint *timers[] = {
        &rt->typing_timer, &rt->reconnect_timer, &rt->idle_timer,
        &rt->wake_timer, &rt->tray_timer, &rt->slide_timer, &rt->close_timer,
        &rt->raise_source, &rt->clip_source
    };

    if (!rt->alive)
        return;
    rt->alive = false;
    save_on_exit(inst);
    rhino_zmodem_stop(inst);
    for (int i = 0; i < G_N_ELEMENTS(timers); i++)
        if (*timers[i])
            g_source_remove(*timers[i]);
    if (rt->knock)
        rt->knock->inst = NULL;
    g_queue_clear_full(&rt->typing, free_keys);
    g_strfreev(rt->script);
    g_string_free(rt->seen, TRUE);
    g_clear_object(&rt->tray);
    g_clear_object(&rt->picture);
    g_clear_pointer(&rt->background, cairo_surface_destroy);
    g_free(rt->picture_file);
    g_free(rt->server_clip);
    sfree(rt->raw_title);
    unlink(rt->run_file);
    g_free(rt->run_file);
    if (rt->run_fd >= 0)
        close(rt->run_fd);
}
