#define _GNU_SOURCE
#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <signal.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <glib-unix.h>

#include "window.h"
#include "ssh.h"
#include "pageant.h"
#include "proxy/proxy.h"

#define PSCP "rhinossh-pscp"

/* one of these per pscp, like the console windows on Windows */
typedef struct {
    GtkWidget *window, *view, *answer, *button;
    GtkTextMark *mark;                 /* start of the line being printed */
    GString *line;
    bool cr, progress;
    int tty;
    GPid pid;
    guint tty_watch, child_watch, close_timer;
} Transfer;

static int transfers;
static bool quit_after;

static void show_line(Transfer *t)
{
    GtkTextBuffer *buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(t->view));
    GtkTextIter from, to;
    char *text = g_utf8_make_valid(t->line->str, t->line->len);

    gtk_text_buffer_get_iter_at_mark(buf, &from, t->mark);
    gtk_text_buffer_get_end_iter(buf, &to);
    gtk_text_buffer_delete(buf, &from, &to);
    gtk_text_buffer_insert(buf, &from, text, -1);
    gtk_text_view_scroll_mark_onscreen(GTK_TEXT_VIEW(t->view), t->mark);
    g_free(text);
}

static void add_text(Transfer *t, const char *data, ssize_t len)
{
    GtkTextBuffer *buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(t->view));
    GtkTextIter end;

    for (ssize_t i = 0; i < len; i++) {
        if (data[i] == '\r') {
            t->cr = true;
        } else if (data[i] == '\n') {
            show_line(t);
            gtk_text_buffer_get_end_iter(buf, &end);
            gtk_text_buffer_insert(buf, &end, "\n", 1);
            gtk_text_buffer_move_mark(buf, t->mark, &end);
            g_string_truncate(t->line, 0);
            t->cr = t->progress = false;
        } else if ((unsigned char)data[i] >= ' ') {
            if (t->cr)
                g_string_truncate(t->line, 0);
            t->progress |= t->cr;
            t->cr = false;
            g_string_append_c(t->line, data[i]);
        }
    }
    show_line(t);
}

static gboolean from_pscp(gint fd, GIOCondition cond, gpointer data)
{
    Transfer *t = data;
    char buf[4096];
    ssize_t n = read(fd, buf, sizeof(buf));
    struct termios tio;

    if (n <= 0) {
        t->tty_watch = 0;
        return G_SOURCE_REMOVE;
    }
    add_text(t, buf, n);
    /* it only stops in the middle of a line to ask something */
    if (t->line->len && !t->progress) {
        gtk_entry_set_visibility(GTK_ENTRY(t->answer), !tcgetattr(fd, &tio) &&
                                 (tio.c_lflag & ECHO));
        gtk_widget_show(t->answer);
        gtk_widget_grab_focus(t->answer);
    } else {
        gtk_widget_hide(t->answer);
    }
    return G_SOURCE_CONTINUE;
}

static void answered(GtkEntry *entry, gpointer data)
{
    Transfer *t = data;
    char *text = dupcat(gtk_entry_get_text(entry), "\n");

    if (write(t->tty, text, strlen(text)) < 0)
        add_text(t, "\n", 1);
    smemclr(text, strlen(text));
    sfree(text);
    gtk_entry_set_text(entry, "");
    gtk_widget_hide(GTK_WIDGET(entry));
}

static gboolean close_done(gpointer data)
{
    Transfer *t = data;
    t->close_timer = 0;
    gtk_widget_destroy(t->window);
    return G_SOURCE_REMOVE;
}

static void pscp_exit(GPid pid, gint status, gpointer data)
{
    Transfer *t = data;
    struct pollfd p = { t->tty, POLLIN };

    t->child_watch = 0;
    while (t->tty_watch && poll(&p, 1, 0) > 0 && (p.revents & POLLIN) &&
           from_pscp(t->tty, G_IO_IN, t));
    gtk_widget_hide(t->answer);
    gtk_button_set_label(GTK_BUTTON(t->button), "Close");
    if (status)
        add_text(t, "\nThe transfer failed.", 21);
    else
        t->close_timer = g_timeout_add(1500, close_done, t);
}

static void transfer_closed(GtkWidget *w, gpointer data)
{
    Transfer *t = data;

    if (t->child_watch) {
        g_source_remove(t->child_watch);
        kill(t->pid, SIGKILL);
        waitpid(t->pid, NULL, 0);
    }
    if (t->tty_watch)
        g_source_remove(t->tty_watch);
    if (t->close_timer)
        g_source_remove(t->close_timer);
    close(t->tty);
    g_string_free(t->line, TRUE);
    g_free(t);
    if (!--transfers && quit_after)
        gtk_main_quit();
}

/* true if we have to stay after the terminal has closed */
bool rhino_transfer_busy(void)
{
    quit_after = transfers > 0;
    return quit_after;
}

static void transfer_window(Transfer *t)
{
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    GtkTextBuffer *buf;
    GtkTextIter end;

    t->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(t->window), "pscp");
    gtk_window_set_default_size(GTK_WINDOW(t->window), 700, 240);
    gtk_window_set_position(GTK_WINDOW(t->window), GTK_WIN_POS_CENTER);
    rhino_frame(t->window, true);

    t->view = gtk_text_view_new();
    g_object_set(t->view, "editable", FALSE, "cursor-visible", FALSE,
                 "monospace", TRUE, "left-margin", 8, "top-margin", 6,
                 "wrap-mode", GTK_WRAP_WORD_CHAR, NULL);
    buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(t->view));
    gtk_text_buffer_get_end_iter(buf, &end);
    t->mark = gtk_text_buffer_create_mark(buf, NULL, &end, TRUE);
    gtk_container_add(GTK_CONTAINER(scroll), t->view);
    gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);

    t->answer = gtk_entry_new();
    gtk_widget_set_no_show_all(t->answer, TRUE);
    g_signal_connect(t->answer, "activate", G_CALLBACK(answered), t);
    gtk_box_pack_start(GTK_BOX(box), t->answer, FALSE, FALSE, 0);

    t->button = rhino_button("Cancel", NULL);
    gtk_widget_set_halign(t->button, GTK_ALIGN_END);
    g_signal_connect_swapped(t->button, "clicked",
                             G_CALLBACK(gtk_widget_destroy), t->window);
    gtk_box_pack_start(GTK_BOX(box), t->button, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(outer), box, TRUE, TRUE, 0);
    gtk_container_set_border_width(GTK_CONTAINER(box), 10);
    gtk_container_add(GTK_CONTAINER(t->window), outer);
    g_signal_connect(t->window, "destroy", G_CALLBACK(transfer_closed), t);
    gtk_widget_show_all(t->window);
}

/* next to our own program, or anywhere in the path */
static char *find_pscp(void)
{
    char *self = g_file_read_link("/proc/self/exe", NULL);
    char *dir = g_path_get_dirname(self ? self : "");
    /* the second name is the one on the release page */
    const char *names[] = { PSCP, PSCP "-linux-amd64" };
    char *path = NULL;

    for (int i = 0; !path && i < lenof(names); i++) {
        path = g_build_filename(dir, names[i], NULL);
        if (!g_file_test(path, G_FILE_TEST_IS_EXECUTABLE))
            g_clear_pointer(&path, g_free);
    }
    g_free(self);
    g_free(dir);
    return path ? path : g_find_program_in_path(PSCP);
}

bool rhino_have_pscp(void)
{
    char *path = find_pscp();
    g_free(path);
    return path != NULL;
}

/* pscp gets the session, with its password, through a pipe */
static void run_pscp(GtkFrontend *inst)
{
    GPtrArray *args = inst->rhino.pscp_args;
    Conf *conf = conf_copy(inst->conf);
    strbuf *data = strbuf_new_nm();
    struct winsize size = { .ws_row = 24, .ws_col = 90 };
    char *path = find_pscp();
    size_t done = 0;
    ssize_t n = 1;
    Transfer *t;
    int pipefd[2];

    inst->rhino.pscp_args = NULL;
    conf_set_int(conf, CONF_logtype, LGTYP_NONE);
    conf_set_bool(conf, CONF_ssh_no_shell, false);
    if (*conf_get_str(conf, CONF_sftpconnect))    /* it's another server's */
        conf_set_str(conf, CONF_password, "");
    conf_serialise(BinarySink_UPCAST(data), conf);
    conf_free(conf);
    if (!path || pipe2(pipefd, O_CLOEXEC) < 0) {
        strbuf_free(data);
        g_ptr_array_free(args, TRUE);
        return;
    }
    g_ptr_array_insert(args, 0, path);
    g_ptr_array_insert(args, 1, g_strdup("-conf-fd"));
    g_ptr_array_insert(args, 2, g_strdup_printf("%d", pipefd[0]));
    g_ptr_array_add(args, NULL);

    t = g_new0(Transfer, 1);
    t->line = g_string_new(NULL);
    t->pid = forkpty(&t->tty, NULL, NULL, &size);
    if (!t->pid) {
        fcntl(pipefd[0], F_SETFD, 0);
        execv(path, (char **)args->pdata);
        _exit(127);
    }
    close(pipefd[0]);
    while (t->pid > 0 && done < data->len && n > 0)
        if ((n = write(pipefd[1], data->s + done, data->len - done)) > 0)
            done += n;
    close(pipefd[1]);
    strbuf_free(data);

    if (t->pid > 0) {
        transfers++;
        fcntl(t->tty, F_SETFD, FD_CLOEXEC);
        transfer_window(t);
        t->tty_watch = g_unix_fd_add(t->tty, G_IO_IN | G_IO_HUP, from_pscp,
                                     t);
        t->child_watch = g_child_watch_add(t->pid, pscp_exit, t);
    } else {
        g_string_free(t->line, TRUE);
        g_free(t);
    }
    g_ptr_array_free(args, TRUE);
}

static void start_pscp(GtkFrontend *inst, GPtrArray *args)
{
    if (inst->rhino.pscp_args)
        g_ptr_array_free(inst->rhino.pscp_args, TRUE);
    inst->rhino.pscp_args = args;
    if (!rhino_knock(inst, run_pscp))
        run_pscp(inst);
}

typedef struct {
    char *user, *host;
    int port;
} Address;

/* "SFTP connect" can say [user@]host[:port] if it's not the same server */
static Address address(GtkFrontend *inst)
{
    const char *other = conf_get_str(inst->conf, CONF_sftpconnect);
    const char *user = conf_get_str_ambi(inst->conf, CONF_username, NULL);
    Address a = { .port = conf_get_int(inst->conf, CONF_port) };
    char *p;

    if (*other) {
        a.user = g_strdup(other);
        p = strrchr(a.user, '@');
        a.host = g_strdup(p ? p + 1 : other);
        *(p ? p : a.user) = '\0';
        if ((p = host_strrchr(a.host, ':')) != NULL) {
            a.port = atoi(p + 1);
            *p = '\0';
        }
    } else {
        a.user = g_strdup(*user || !inst->rhino.login_name ? user :
                          inst->rhino.login_name);
        a.host = g_strdup(rhino_host(inst));
    }
    if (*a.host != '[' && strchr(a.host, ':')) {
        p = a.host;
        a.host = g_strdup_printf("[%s]", p);
        g_free(p);
    }
    return a;
}

/* the options, and the server's side of the copy */
static GPtrArray *pscp_args(GtkFrontend *inst, const char *path, char **remote)
{
    GPtrArray *args = g_ptr_array_new_with_free_func(g_free);
    Address a = address(inst);
    char **options = NULL;

    g_shell_parse_argv(conf_get_str(inst->conf, CONF_pscpoptions), NULL,
                       &options, NULL);
    for (int i = 0; options && options[i]; i++)
        g_ptr_array_add(args, options[i]);
    g_free(options);
    g_ptr_array_add(args, g_strdup(
                        conf_get_int(inst->conf, CONF_winscpprot) ?
                        "-sftp" : "-scp"));
    g_ptr_array_add(args, g_strdup("-P"));
    g_ptr_array_add(args, g_strdup_printf("%d", a.port));
    if (*a.user) {
        g_ptr_array_add(args, g_strdup("-l"));
        g_ptr_array_add(args, g_strdup(a.user));
    }
    *remote = g_strdup_printf("@%s:%s", a.host, path);
    g_free(a.user);
    g_free(a.host);
    return args;
}

static bool can_copy(GtkFrontend *inst)
{
    const char *problem = NULL;

    if (conf_get_int(inst->conf, CONF_protocol) != PROT_SSH)
        problem = "This function is only available with SSH connections.";
    else if (!rhino_have_pscp())
        problem = "This needs the program " PSCP ", next to rhinossh.";
    if (problem)
        rhino_msgbox(inst->window, problem, GTK_MESSAGE_ERROR,
                     GTK_BUTTONS_OK);
    return !problem;
}

static GSList *choose(GtkFrontend *inst, const char *title,
                      GtkFileChooserAction action, const char *button)
{
    GtkWidget *d = gtk_file_chooser_dialog_new(
        title, GTK_WINDOW(inst->window), action, "Cancel",
        GTK_RESPONSE_CANCEL, button, GTK_RESPONSE_OK, NULL);
    GSList *files = NULL;
    int r;

    gtk_file_chooser_set_select_multiple(
        GTK_FILE_CHOOSER(d), action == GTK_FILE_CHOOSER_ACTION_OPEN);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d),
                                        g_get_home_dir());
    r = rhino_run_dialog(d);
    if (r == GTK_RESPONSE_OK)
        files = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(d));
    if (r != GTK_RESPONSE_NONE)
        gtk_widget_destroy(d);
    return files;
}

/* takes over the list */
static void send_files(GtkFrontend *inst, GSList *files, const char *dir)
{
    GPtrArray *args;
    char *remote;

    if (!files)
        return;
    if (!dir)
        dir = conf_get_str(inst->conf, CONF_pscpremotedir);
    args = pscp_args(inst, *dir ? dir : ".", &remote);
    for (GSList *f = files; f; f = f->next)
        g_ptr_array_add(args, f->data);
    g_slist_free(files);
    g_ptr_array_add(args, remote);
    start_pscp(inst, args);
}

void rhino_send_files(GtkFrontend *inst)
{
    if (can_copy(inst))
        send_files(inst, choose(inst, "Send file...",
                                GTK_FILE_CHOOSER_ACTION_OPEN, "Send"), NULL);
}

/* with sftp, pscp takes [ ] in a name as a pattern */
static char *escape_name(const char *name)
{
    GString *s = g_string_new(NULL);

    for (; *name; name++) {
        if (strchr("\\[]", *name))
            g_string_append_c(s, '\\');
        g_string_append_c(s, *name);
    }
    return g_string_free(s, FALSE);
}

/* the file's name is what's selected in the terminal, or was copied */
void rhino_get_file(GtkFrontend *inst)
{
    char *name, *path, *remote;
    GPtrArray *args;
    GSList *dir;

    if (!can_copy(inst))
        return;
    name = gtk_clipboard_wait_for_text(gtk_clipboard_get(
        inst->term->selstate == SELECTED ? GDK_SELECTION_PRIMARY :
        GDK_SELECTION_CLIPBOARD));
    if (!name || !*g_strstrip(name) || strpbrk(name, "\r\n")) {
        rhino_msgbox(inst->window, "Select the name of a file on the server "
                     "first.", GTK_MESSAGE_INFO, GTK_BUTTONS_OK);
    } else if ((dir = choose(inst, "Get file to...",
                             GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
                             "Get")) != NULL) {
        path = conf_get_int(inst->conf, CONF_winscpprot) ? escape_name(name) :
            g_strdup(name);
        args = pscp_args(inst, path, &remote);
        g_free(path);
        g_ptr_array_add(args, remote);
        g_ptr_array_add(args, dir->data);
        g_slist_free(dir);
        start_pscp(inst, args);
    }
    g_free(name);
}

struct RhinoBrowse {
    GtkFrontend *inst;                 /* NULL if the window has gone */
    bool new_server, password_sent, cancelled;
};

static void open_uri(const char *uri)
{
    GError *err = NULL;

    if (!gtk_show_uri_on_window(NULL, uri, GDK_CURRENT_TIME, &err)) {
        rhino_msgbox(NULL, err->message, GTK_MESSAGE_ERROR, GTK_BUTTONS_OK);
        g_error_free(err);
    }
}

static void show_done(GObject *bus, GAsyncResult *res, gpointer data)
{
    char *uri = data;
    GVariant *ret = g_dbus_connection_call_finish(G_DBUS_CONNECTION(bus), res,
                                                  NULL);

    if (ret)
        g_variant_unref(ret);
    else
        open_uri(uri);
    g_free(uri);
}

/* ask for a file manager by name, as the default program for folders can
 * be something else, like a search tool */
static void show_folder(const char *uri)
{
    GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    const char *uris[] = { uri, NULL };

    if (bus) {
        g_dbus_connection_call(
            bus, "org.freedesktop.FileManager1",
            "/org/freedesktop/FileManager1", "org.freedesktop.FileManager1",
            "ShowFolders", g_variant_new("(^ass)", uris, ""), NULL,
            G_DBUS_CALL_FLAGS_NONE, -1, NULL, show_done, g_strdup(uri));
        g_object_unref(bus);
    } else {
        open_uri(uri);
    }
}

/* it asks this when ssh doesn't know the server's key yet, so there's no
 * telling who would get the password */
static void ask_question(GMountOperation *op, const char *message,
                         const char *const *choices, gpointer data)
{
    ((struct RhinoBrowse *)data)->new_server = true;
}

static void replied(GMountOperation *op, GMountOperationResult result,
                    gpointer data)
{
    if (result != G_MOUNT_OPERATION_HANDLED || g_mount_operation_get_choice(op))
        ((struct RhinoBrowse *)data)->cancelled = true;
}

/* log in with the session's password, if it has one, or let GTK ask */
static void ask_password(GMountOperation *op, const char *message,
                         const char *user, const char *domain,
                         GAskPasswordFlags flags, gpointer data)
{
    struct RhinoBrowse *b = data;
    const char *pw = b->inst ? conf_get_str(b->inst->conf, CONF_password) : "";

    if (b->new_server || b->password_sent || !*pw ||
        !(flags & G_ASK_PASSWORD_NEED_PASSWORD) ||
        *conf_get_str(b->inst->conf, CONF_sftpconnect))
        return;
    b->password_sent = true;
    g_mount_operation_set_password(op, pw);
    g_mount_operation_set_password_save(op, G_PASSWORD_SAVE_NEVER);
    g_mount_operation_reply(op, G_MOUNT_OPERATION_HANDLED);
    g_signal_stop_emission_by_name(op, "ask-password");
}

static void mounted(GObject *source, GAsyncResult *res, gpointer data)
{
    struct RhinoBrowse *b = data;
    GFile *file = G_FILE(source), *home = NULL;
    GMount *mount;
    GError *err = NULL;

    g_file_mount_enclosing_volume_finish(file, res, &err);
    if (!err || g_error_matches(err, G_IO_ERROR, G_IO_ERROR_ALREADY_MOUNTED)) {
        mount = g_file_find_enclosing_mount(file, NULL, NULL);
        if (mount) {
            home = g_mount_get_default_location(mount);
            g_object_unref(mount);
        }
        char *uri = g_file_get_uri(home ? home : file);
        show_folder(uri);
        g_free(uri);
        g_clear_object(&home);
    } else if (b->inst && !b->cancelled &&
               !g_error_matches(err, G_IO_ERROR, G_IO_ERROR_FAILED_HANDLED)) {
        rhino_msgbox(b->inst->window, g_error_matches(
                         err, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED) ?
                     "This needs the gvfs-backends package." : err->message,
                     GTK_MESSAGE_ERROR, GTK_BUTTONS_OK);
    }
    g_clear_error(&err);
    if (b->inst)
        b->inst->rhino.browse = NULL;
    g_free(b);
}

struct find_key {
    strbuf *blob;
    bool found;
};

static void compare_key(void *ctx, char **fingerprints, const char *comment,
                        uint32_t flags, struct pageant_pubkey *key)
{
    struct find_key *f = ctx;
    if (ptrlen_eq_ptrlen(ptrlen_from_strbuf(key->blob),
                         ptrlen_from_strbuf(f->blob)))
        f->found = true;
}

/* the file manager logs in with ssh, which can't read our key files but can
 * use a key that's in ssh-agent */
static void share_key(GtkFrontend *inst)
{
    Filename *file = conf_get_filename(inst->conf, CONF_keyfile);
    struct find_key f = { strbuf_new() };
    const char *error;
    char *err = NULL;

    agent_skip_ours = true;
    if (!filename_is_null(file) && agent_exists() &&
        ppk_loadpub_f(file, NULL, BinarySink_UPCAST(f.blob), NULL, &error)) {
        file = filename_copy(file);
        pageant_enum_keys(compare_key, &f, &err);
        if (!f.found && rhino_msgbox(
                inst->window, "The file manager can only log in with keys "
                "that are in ssh-agent. Load this session's key into it, "
                "until you log out?", GTK_MESSAGE_QUESTION,
                GTK_BUTTONS_YES_NO) == GTK_RESPONSE_YES) {
            rhino_agent_add(inst->window, file, false);
            pageant_forget_passphrases();
        }
        filename_free(file);
        sfree(err);
    }
    agent_skip_ours = false;
    strbuf_free(f.blob);
}

/* WinSCP's job on Windows */
void rhino_browse_files(GtkFrontend *inst)
{
    static const char *const schemes[] = {
        "sftp", "sftp", "ftp", "ftpis", "ftps", "dav", "davs"
    };
    int prot = CLAMP(conf_get_int(inst->conf, CONF_winscpprot), 0, 6);
    const char *other = conf_get_str(inst->conf, CONF_sftpconnect);
    bool port = prot < 2 || host_strrchr(other, ':');
    struct RhinoBrowse *b;
    Address a;
    char *user;
    GString *uri;
    GMountOperation *op;
    GFile *file;

    if (inst->rhino.browse)
        return;
    if (conf_get_int(inst->conf, CONF_proxy_type) != PROXY_NONE && !*other &&
        proxy_for_destination(NULL, rhino_host(inst),
                              conf_get_int(inst->conf, CONF_port),
                              inst->conf)) {
        rhino_msgbox(inst->window, "The file manager can't use this session's "
                     "proxy. Ctrl+F3 and Ctrl+F4 can.", GTK_MESSAGE_WARNING,
                     GTK_BUTTONS_OK);
        return;
    }
    b = inst->rhino.browse = g_new0(struct RhinoBrowse, 1);
    b->inst = inst;
    if (prot < 2)
        share_key(inst);
    if (!b->inst) {
        g_free(b);
        return;
    }

    a = address(inst);
    user = g_uri_escape_string(a.user, NULL, FALSE);
    uri = g_string_new(schemes[prot]);
    g_string_append_printf(uri, "://%s%s%s", user, *user ? "@" : "", a.host);
    if (port)
        g_string_append_printf(uri, ":%d", a.port);
    g_string_append_c(uri, '/');

    file = g_file_new_for_uri(uri->str);
    op = gtk_mount_operation_new(GTK_WINDOW(inst->window));
    g_signal_connect(op, "ask-question", G_CALLBACK(ask_question), b);
    g_signal_connect(op, "ask-password", G_CALLBACK(ask_password), b);
    g_signal_connect(op, "reply", G_CALLBACK(replied), b);
    g_file_mount_enclosing_volume(file, G_MOUNT_MOUNT_NONE, op, NULL, mounted,
                                  b);
    g_object_unref(file);
    g_object_unref(op);
    g_string_free(uri, TRUE);
    g_free(user);
    g_free(a.user);
    g_free(a.host);
}

static GSList *take_dropped(RhinoTerm *rt)
{
    GSList *files = rt->dropped;

    rt->dropped = NULL;
    rt->drop_source = 0;
    rt->want_dir = false;
    return files;
}

static gboolean no_dir(gpointer data)
{
    GtkFrontend *inst = data;

    g_slist_free_full(take_dropped(&inst->rhino), g_free);
    rhino_msgbox(inst->window, "The server didn't say which folder you're "
                 "in, so nothing was sent.", GTK_MESSAGE_WARNING,
                 GTK_BUTTONS_OK);
    return G_SOURCE_REMOVE;
}

/* returns true if the title was the answer to the command below */
bool rhino_remote_dir(TermWin *tw, const char *title)
{
    GtkFrontend *inst = container_of(tw, GtkFrontend, termwin);
    char *dir;

    if (!inst->rhino.want_dir || strncmp(title, "__pw:/", 6))
        return false;
    g_source_remove(inst->rhino.drop_source);
    /* scp gives the folder to the server's shell */
    dir = conf_get_int(inst->conf, CONF_winscpprot) ? g_strdup(title + 5) :
        g_shell_quote(title + 5);
    send_files(inst, take_dropped(&inst->rhino), dir);
    g_free(dir);
    return true;
}

static gboolean send_dropped(gpointer data)
{
    GtkFrontend *inst = data;
    RhinoTerm *rt = &inst->rhino;
    GSList *files = take_dropped(rt);

    if (!can_copy(inst)) {
        g_slist_free_full(files, g_free);
    } else if (conf_get_int(inst->conf, CONF_scp_auto_pwd) == 1) {
        rt->dropped = files;
        rt->want_dir = true;
        rt->drop_source = g_timeout_add_seconds(3, no_dir, inst);
        /* Ctrl+E and Ctrl+U clear what's already on the line */
        if (rt->running)
            rhino_type(inst, "\005\025printf \"\\033]0;__pw:%s\\007\" "
                       "\"`pwd`\"");
    } else {
        send_files(inst, files, NULL);
    }
    return G_SOURCE_REMOVE;
}

/* files that are dropped on the terminal go to the server */
static void dropped(GtkWidget *w, GdkDragContext *context, int x, int y,
                    GtkSelectionData *sel, guint info, guint time,
                    gpointer data)
{
    RhinoTerm *rt = &((GtkFrontend *)data)->rhino;
    char **uris = gtk_selection_data_get_uris(sel);

    for (char **u = uris; u && *u; u++) {
        char *path = g_filename_from_uri(*u, NULL, NULL);
        if (path)
            rt->dropped = g_slist_append(rt->dropped, path);
    }
    g_strfreev(uris);
    if (rt->dropped && !rt->drop_source)
        rt->drop_source = g_idle_add(send_dropped, data);
}

void rhino_transfer_start(GtkFrontend *inst)
{
    gtk_drag_dest_set(inst->area, GTK_DEST_DEFAULT_ALL, NULL, 0,
                      GDK_ACTION_COPY);
    gtk_drag_dest_add_uri_targets(inst->area);
    g_signal_connect(inst->area, "drag-data-received", G_CALLBACK(dropped),
                     inst);
}

void rhino_transfer_end(GtkFrontend *inst)
{
    RhinoTerm *rt = &inst->rhino;

    if (rt->browse)
        rt->browse->inst = NULL;
    if (rt->pscp_args)
        g_ptr_array_free(rt->pscp_args, TRUE);
    if (rt->drop_source)
        g_source_remove(rt->drop_source);
    g_slist_free_full(rt->dropped, g_free);
    sfree(rt->login_name);
}
