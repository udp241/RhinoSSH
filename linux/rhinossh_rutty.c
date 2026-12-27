#define _GNU_SOURCE
#include "window.h"

/* RuTTY's code only knows about one window, but each of ours is its own
 * process anyway */
static GtkFrontend *front;
static char *failure;
static guint fail_source;

static gboolean show_failure(gpointer data)
{
    char *text = failure;

    failure = NULL;
    fail_source = 0;
    rhino_msgbox(front->window, text, GTK_MESSAGE_WARNING, GTK_BUTTONS_OK);
    g_free(text);
    return G_SOURCE_REMOVE;
}

/* the terminal is still busy here, so the message has to wait */
static void script_fail(const char *text)
{
    g_free(failure);
    failure = g_strdup(text);
    if (!fail_source)
        fail_source = g_idle_add(show_failure, NULL);
}

static void script_send(const char *data, int len)
{
    if (front->ldisc)
        ldisc_send(front->ldisc, data, len, false);
}

#define BOOL                              gboolean
#define script_menu(script)               ((void)0)
#define logevent(ctx, text)               logevent(front->logctx, text)
#define ldisc_send(ldisc, data, len, i)   script_send(data, len)
/* AutoHotkey only exists on Windows */
#define ruttyAHK                          0
#define ruttyAHK_prompt_c                 0
#define ruttyAHK_prompt_s                 NULL
#define script_ahk_out(mode, data, len)   ((void)0)

#include "../rutty/script.h"
#include "../rutty/script.c"

static ScriptData script;

void rhino_rutty_start(GtkFrontend *inst)
{
    Filename *file = conf_get_filename(inst->conf, CONF_script_filename);
    int mode = conf_get_int(inst->conf, CONF_script_mode);

    front = inst;
    script_close(&script);
    script_init(&script, inst->conf);
    if (mode == SCRIPT_PLAY && !filename_is_null(file))
        script_sendfile(&script, file);
    else if (mode == SCRIPT_RECORD && !filename_is_null(file) &&
             !script.scriptrecord && !script_record(&script, file))
        script.scriptrecord = NULL;    /* it can be left closed, not NULL */
}

void rhino_rutty_send(GtkFrontend *inst, const char *path)
{
    Filename *file = filename_from_str(path);

    script_init(&script, inst->conf);
    script_sendfile(&script, file);
    filename_free(file);
}

void rhino_rutty_stop(void)
{
    script_close(&script);
    logevent(NULL, "script stopped");
}

bool rhino_rutty_running(void)
{
    return script.runs;
}

void rhino_rutty_output(const void *data, size_t len)
{
    if (front)
        script_remote(&script, data, len);
}

/* like "bob@compass:~$ ", with only spaces and escape codes after it */
#define SHELL_PROMPT "(?<!\\e)[$#%>](\\s|\\e([=>]|\\[[0-?]*[ -/]*[@-~]|" \
                     "\\][^\\a\\e]*(\\a|\\e\\\\)))*$"

/* is the server asking for a password on this line? */
static bool password_prompt(void)
{
    static const char *const words[] = {
        "pass", "pin ", "pin:", "contrase", "senha", "wachtwoord"
    };
    char *s = g_strndup(script.remotedata + script_cond_size,
                        MAX(script.remotedata_c - script_cond_size, 0));
    const char *p;
    bool ret = false;

    for (int i = 0; !ret && i < G_N_ELEMENTS(words); i++)
        ret = (p = strcasestr(s, words[i])) && strchr(p, ':');
    if (ret)
        ret = !g_regex_match_simple(SHELL_PROMPT, s, G_REGEX_RAW, 0);
    g_free(s);
    return ret;
}

/* passwords stay out of the recording. It's decided at the first key of a
 * line, as the server can show stars or draw over the prompt after that */
void rhino_rutty_typed(const void *data, int len)
{
    static bool secret;

    if (!front || !(front->rhino.running ||
                    (front->backend && backend_sendok(front->backend))))
        return;
    if (!secret && !script.localdata_c)
        secret = password_prompt();
    if (!secret)
        script_local(&script, data, len);
    for (int i = 0; i < len; i++)      /* Enter, or given up */
        if (memchr("\r\n\003\004", ((const char *)data)[i], 4))
            secret = false;
}

void rhino_rutty_end(void)
{
    if (fail_source)
        g_source_remove(fail_source);
    if (front) {
        script_close(&script);
        script_record_stop(&script);
    }
    front = NULL;
}
