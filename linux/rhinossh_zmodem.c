#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <glib-unix.h>

#include "window.h"

#define MAX_BACKLOG 65536

struct RhinoZmodem {
    GtkFrontend *inst;
    GPid pid;
    int tty, err;                      /* rz and sz want to be on a tty */
    guint in_watch, out_watch, err_watch, child_watch;
    guint abort_timer;
    int quiet;
    GByteArray *pending;               /* from the server, not yet read */
};

static void say(GtkFrontend *inst, const char *text)
{
    char *s = dupprintf("\r\n%s\r\n", text);
    term_data(inst->term, s, strlen(s));
    sfree(s);
}

static void drop_watch(guint *id)
{
    if (*id)
        g_source_remove(*id);
    *id = 0;
}

static void finish(RhinoZmodem *z)
{
    GtkFrontend *inst = z->inst;

    drop_watch(&z->in_watch);
    drop_watch(&z->out_watch);
    drop_watch(&z->err_watch);
    drop_watch(&z->abort_timer);
    close(z->tty);
    close(z->err);
    g_spawn_close_pid(z->pid);
    g_byte_array_free(z->pending, TRUE);
    g_free(z);
    inst->rhino.zmodem = NULL;
    if (inst->backend)
        backend_unthrottle(inst->backend, 0);
}

static gboolean feed(gint fd, GIOCondition cond, gpointer data)
{
    RhinoZmodem *z = data;
    ssize_t n = write(z->tty, z->pending->data, z->pending->len);

    if (n > 0)
        g_byte_array_remove_range(z->pending, 0, n);
    else if (n < 0 && errno != EAGAIN)
        g_byte_array_set_size(z->pending, 0);
    if (z->inst->backend)
        backend_unthrottle(z->inst->backend, z->pending->len);
    if (z->pending->len)
        return G_SOURCE_CONTINUE;
    z->in_watch = 0;
    return G_SOURCE_REMOVE;
}

size_t rhino_zmodem_data(GtkFrontend *inst, const void *data, size_t len)
{
    RhinoZmodem *z = inst->rhino.zmodem;

    if (z->abort_timer) {
        z->quiet = 0;
        return 0;
    }
    g_byte_array_append(z->pending, data, len);
    if (!z->in_watch)
        z->in_watch = g_unix_fd_add(z->tty, G_IO_OUT, feed, z);
    return z->pending->len;
}

static gboolean from_program(gint fd, GIOCondition cond, gpointer data);

static gboolean resume(gpointer data)
{
    RhinoZmodem *z = data;
    z->out_watch = g_unix_fd_add(z->tty, G_IO_IN | G_IO_HUP, from_program, z);
    return G_SOURCE_REMOVE;
}

static bool send_output(RhinoZmodem *z)
{
    char buf[4096];
    ssize_t n = read(z->tty, buf, sizeof(buf));

    if (n > 0 && z->inst->backend)
        backend_send(z->inst->backend, buf, n);
    return n > 0;
}

static gboolean from_program(gint fd, GIOCondition cond, gpointer data)
{
    RhinoZmodem *z = data;

    if (z->inst->backend &&
        backend_sendbuffer(z->inst->backend) > MAX_BACKLOG) {
        z->out_watch = g_timeout_add(20, resume, z);
        return G_SOURCE_REMOVE;
    }
    if (send_output(z) || !(cond & G_IO_HUP))
        return G_SOURCE_CONTINUE;
    z->out_watch = 0;
    return G_SOURCE_REMOVE;
}

static bool show_messages(RhinoZmodem *z)
{
    char buf[1024];
    ssize_t n = read(z->err, buf, sizeof(buf));

    for (ssize_t i = 0; i < n; i++)
        term_data(z->inst->term, buf[i] == '\n' ? "\r\n" : buf + i,
                  buf[i] == '\n' ? 2 : 1);
    return n > 0;
}

static gboolean messages(gint fd, GIOCondition cond, gpointer data)
{
    RhinoZmodem *z = data;

    if (show_messages(z) || !(cond & G_IO_HUP))
        return G_SOURCE_CONTINUE;
    z->err_watch = 0;
    return G_SOURCE_REMOVE;
}

static void program_exit(GPid pid, gint status, gpointer data)
{
    RhinoZmodem *z = data;
    GtkFrontend *inst = z->inst;

    z->child_watch = 0;
    if (z->abort_timer)
        return;
    while (show_messages(z));
    while (send_output(z));
    finish(z);
    say(inst, status ? "[ZModem transfer failed]" :
        "[ZModem transfer finished]");
}

/* the rest of the file is still arriving, so skip it until it goes quiet */
static gboolean skip_rest(gpointer data)
{
    RhinoZmodem *z = data;
    GtkFrontend *inst = z->inst;

    if (++z->quiet < 5 || z->child_watch)
        return G_SOURCE_CONTINUE;
    z->abort_timer = 0;
    finish(z);
    say(inst, "[ZModem transfer aborted]");
    return G_SOURCE_REMOVE;
}

void rhino_zmodem_abort(GtkFrontend *inst)
{
    static const char cancel[] =
        "\030\030\030\030\030\030\030\030\b\b\b\b\b\b\b\b";
    RhinoZmodem *z = inst->rhino.zmodem;

    if (!z || z->abort_timer)
        return;
    kill(z->pid, SIGKILL);
    drop_watch(&z->in_watch);
    g_byte_array_set_size(z->pending, 0);
    z->quiet = 0;
    z->abort_timer = g_timeout_add(100, skip_rest, z);
    if (inst->backend) {
        backend_send(inst->backend, cancel, sizeof(cancel) - 1);
        backend_unthrottle(inst->backend, 0);
    }
}

/* the connection or the window is going away */
void rhino_zmodem_stop(GtkFrontend *inst)
{
    RhinoZmodem *z = inst->rhino.zmodem;

    if (!z)
        return;
    if (z->child_watch) {
        drop_watch(&z->child_watch);
        kill(z->pid, SIGKILL);
        waitpid(z->pid, NULL, 0);
    }
    finish(z);
}

static int open_tty(int *slave)
{
    int fd = posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC);
    struct termios t;

    if (fd < 0 || grantpt(fd) || unlockpt(fd) ||
        (*slave = open(ptsname(fd), O_RDWR | O_NOCTTY | O_CLOEXEC)) < 0)
        return -1;
    tcgetattr(*slave, &t);
    cfmakeraw(&t);
    tcsetattr(*slave, TCSANOW, &t);
    return fd;
}

static void run(GtkFrontend *inst, int cmd_key, int opt_key, GSList *files)
{
    const char *cmd = filename_to_str(conf_get_filename(inst->conf, cmd_key));
    const char *dir = conf_get_str(inst->conf, CONF_zdownloaddir);
    char *path = g_find_program_in_path(cmd), *msg;
    GPtrArray *args = g_ptr_array_new();
    char **opts = NULL;
    RhinoZmodem *z = g_new0(RhinoZmodem, 1);
    GError *err = NULL;
    int slave = -1, errpipe[2] = { -1, -1 };

    g_ptr_array_add(args, path);
    if (g_shell_parse_argv(conf_get_str(inst->conf, opt_key), NULL, &opts,
                           NULL))
        for (char **o = opts; *o; o++)
            g_ptr_array_add(args, *o);
    for (; files; files = files->next)
        g_ptr_array_add(args, files->data);
    g_ptr_array_add(args, NULL);

    if (!path) {
        msg = dupprintf("Unable to find the ZModem program \"%s\".\n"
                        "It comes with the lrzsz package.", cmd);
        rhino_msgbox(inst->window, msg, GTK_MESSAGE_ERROR, GTK_BUTTONS_OK);
        sfree(msg);
        g_free(z);
    } else if ((z->tty = open_tty(&slave)) < 0 ||
               !g_unix_open_pipe(errpipe, FD_CLOEXEC, &err) ||
               !g_spawn_async_with_fds(
                   *dir ? dir : NULL, (char **)args->pdata, NULL,
                   G_SPAWN_DO_NOT_REAP_CHILD, NULL, NULL, &z->pid,
                   slave, slave, errpipe[1], &err)) {
        rhino_msgbox(inst->window, err ? err->message :
                     "Unable to start the transfer.", GTK_MESSAGE_ERROR,
                     GTK_BUTTONS_OK);
        g_clear_error(&err);
        if (z->tty >= 0)
            close(z->tty);
        if (errpipe[0] >= 0)
            close(errpipe[0]);
        g_free(z);
    } else {
        z->inst = inst;
        z->pending = g_byte_array_new();
        z->err = errpipe[0];
        g_unix_set_fd_nonblocking(z->tty, TRUE, NULL);
        g_unix_set_fd_nonblocking(z->err, TRUE, NULL);
        z->out_watch = g_unix_fd_add(z->tty, G_IO_IN | G_IO_HUP, from_program,
                                     z);
        z->err_watch = g_unix_fd_add(z->err, G_IO_IN | G_IO_HUP, messages, z);
        z->child_watch = g_child_watch_add(z->pid, program_exit, z);
        inst->rhino.zmodem = z;
    }
    if (slave >= 0)
        close(slave);
    if (errpipe[1] >= 0)
        close(errpipe[1]);
    g_ptr_array_free(args, TRUE);
    g_strfreev(opts);
    g_free(path);
}

void rhino_zmodem_receive(GtkFrontend *inst)
{
    if (!inst->rhino.zmodem && inst->backend)
        run(inst, CONF_rzcommand, CONF_rzoptions, NULL);
}

void rhino_zmodem_send(GtkFrontend *inst)
{
    GtkWidget *d;
    GSList *files = NULL;
    int r;

    if (inst->rhino.zmodem || !inst->backend)
        return;
    d = gtk_file_chooser_dialog_new("Select files to upload",
                                    GTK_WINDOW(inst->window),
                                    GTK_FILE_CHOOSER_ACTION_OPEN,
                                    "Cancel", GTK_RESPONSE_CANCEL,
                                    "Send", GTK_RESPONSE_OK, NULL);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d),
                                        g_get_home_dir());
    gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(d), TRUE);
    r = rhino_run_dialog(d);
    if (r == GTK_RESPONSE_OK)
        files = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(d));
    if (r != GTK_RESPONSE_NONE)
        gtk_widget_destroy(d);
    if (files && inst->backend)
        run(inst, CONF_szcommand, CONF_szoptions, files);
    g_slist_free_full(files, g_free);
}
