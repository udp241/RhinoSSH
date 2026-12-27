#include "rhinossh.h"
#include "storage.h"

#define MAX_RECENT 10
#define LAUNCHER   "applications/rhinossh.desktop"

static bool exists(const char *name)
{
    settings_r *r = open_settings_r(name);

    if (r)
        close_settings_r(r);
    return r != NULL;
}

static char *load_command(const char *exec, const char *name)
{
    GString *s = g_string_new(exec);

    g_string_append(s, " -load \"");
    for (; *name; name++) {
        if (strchr("\"`$\\", *name))
            g_string_append_c(s, '\\');
        if (*name == '%')
            g_string_append_c(s, '%');
        g_string_append_c(s, *name);
    }
    g_string_append_c(s, '"');
    return g_string_free(s, FALSE);
}

/* Windows puts these in the taskbar's right-click menu, desktops here have
 * them in the right-click menu of the app's icon */
static void update_launcher(char **names, int n)
{
    GKeyFile *kf = g_key_file_new();
    GString *actions = g_string_new(NULL);
    char *exec, *path, *text, *old = NULL;

    g_key_file_load_from_data_dirs(kf, LAUNCHER, NULL,
                                   G_KEY_FILE_KEEP_COMMENTS |
                                   G_KEY_FILE_KEEP_TRANSLATIONS, NULL);
    exec = g_key_file_get_string(kf, "Desktop Entry", "Exec", NULL);
    if (!exec)                         /* it isn't in the applications menu */
        goto out;

    for (int i = 0; i < MAX_RECENT; i++) {
        char *group = g_strdup_printf("Desktop Action recent%d", i);
        g_key_file_remove_group(kf, group, NULL);
        if (i < n) {
            char *cmd = load_command(exec, names[i]);
            g_key_file_set_string(kf, group, "Name", names[i]);
            g_key_file_set_string(kf, group, "Exec", cmd);
            g_string_append_printf(actions, "recent%d;", i);
            g_free(cmd);
        }
        g_free(group);
    }
    text = g_strconcat(exec, " -runagent", NULL);
    g_key_file_set_string(kf, "Desktop Action agent", "Name", "Run Key Agent");
    g_key_file_set_string(kf, "Desktop Action agent", "Exec", text);
    g_string_append(actions, "agent;");
    g_free(text);
    g_key_file_set_string(kf, "Desktop Entry", "Actions", actions->str);

    path = g_build_filename(g_get_user_data_dir(), LAUNCHER, NULL);
    text = g_key_file_to_data(kf, NULL, NULL);
    g_file_get_contents(path, &old, NULL, NULL);
    if (g_strcmp0(text, old)) {
        char *dir = g_path_get_dirname(path);
        g_mkdir_with_parents(dir, 0755);
        g_file_set_contents(path, text, -1, NULL);
        g_free(dir);
    }
    g_free(old);
    g_free(text);
    g_free(path);
    g_free(exec);
  out:
    g_string_free(actions, TRUE);
    g_key_file_free(kf);
}

/* opened is the session to put first, or NULL if one was deleted */
void rhino_recent(const char *opened)
{
    char *dir = config_dir(), *file = g_build_filename(dir, "recent", NULL);
    char *text = NULL, **old;
    char *names[MAX_RECENT + 1] = { NULL };
    int n = 0;

    g_file_get_contents(file, &text, NULL, NULL);
    if (text || opened) {
        old = g_strsplit(text ? text : "", "\n", -1);
        if (opened)
            names[n++] = (char *)opened;
        for (char **l = old; *l && n < MAX_RECENT; l++)
            if (**l && g_strcmp0(*l, opened) && exists(*l))
                names[n++] = *l;
        g_free(text);
        text = g_strjoinv("\n", names);
        g_file_set_contents_full(file, text, -1, G_FILE_SET_CONTENTS_CONSISTENT,
                                 0600, NULL);
        update_launcher(names, n);
        g_strfreev(old);
    }
    g_free(text);
    g_free(file);
    sfree(dir);
}
