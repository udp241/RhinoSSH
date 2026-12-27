#include <errno.h>
#include <unistd.h>

#include "rhinossh.h"
#include "storage.h"
#include "../rhinossh_logins.h"

static char *ask_passphrase(void)
{
    GtkWidget *d = gtk_dialog_new_with_buttons(
        "Import logins", NULL, GTK_DIALOG_MODAL, "OK", GTK_RESPONSE_OK,
        "Cancel", GTK_RESPONSE_CANCEL, NULL);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *entry = gtk_entry_new(), *ok;
    char *pass = NULL;

    gtk_entry_set_visibility(GTK_ENTRY(entry), FALSE);
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    gtk_entry_set_width_chars(GTK_ENTRY(entry), 40);
    gtk_box_pack_start(GTK_BOX(box), rhino_label(
        "Passphrase of the login file", NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), entry, FALSE, FALSE, 0);
    g_object_set(box, "margin", 14, "margin-bottom", 0, NULL);
    gtk_container_add(GTK_CONTAINER(
        gtk_dialog_get_content_area(GTK_DIALOG(d))), box);

    ok = gtk_dialog_get_widget_for_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
    g_object_set(gtk_widget_get_parent(ok), "margin", 14, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
    gtk_window_set_resizable(GTK_WINDOW(d), FALSE);
    gtk_window_set_position(GTK_WINDOW(d), GTK_WIN_POS_CENTER);
    rhino_frame(d, true);
    gtk_widget_show_all(d);
    if (rhino_run_dialog(d) == GTK_RESPONSE_OK)
        pass = dupstr(gtk_entry_get_text(GTK_ENTRY(entry)));
    gtk_widget_destroy(d);
    return pass;
}

/* a session here that points at another host doesn't get the password */
static bool add_login(const char *name, const char *host, const char *user,
                      const char *pass)
{
    Conf *conf = conf_new();
    bool ok = load_settings(name, conf) &&
        !strcmp(conf_get_str(conf, CONF_host), host);

    if (ok) {
        char *err;
        if (*user)
            conf_set_utf8(conf, CONF_username, user);
        conf_set_str(conf, CONF_password, pass);
        if ((err = save_settings(name, conf)) != NULL) {
            sfree(err);
            ok = false;
        }
    }
    conf_free(conf);
    return ok;
}

void rhino_import_logins(const char *path)
{
    strbuf *logins = NULL;
    BinarySource src[1];
    GError *err = NULL;
    int added = 0, skipped = 0;
    char *file, *pass, *name, *host, *user, *more = NULL, *msg;
    gsize len;

    if (!g_file_get_contents(path, &file, &len, &err)) {
        rhino_msgbox(NULL, err->message, GTK_MESSAGE_ERROR, GTK_BUTTONS_OK);
        return;
    }
    while (!logins) {
        if ((pass = ask_passphrase()) == NULL)
            return;
        logins = rhino_logins_open(make_ptrlen(file, len), pass);
        burnstr(pass);
        if (!logins)
            rhino_msgbox(NULL, "Wrong passphrase, or this is not a RhinoSSH "
                         "login file.", GTK_MESSAGE_WARNING, GTK_BUTTONS_OK);
    }

    BinarySource_BARE_INIT(src, logins->u, logins->len);
    while (*(name = mkstr(get_string(src)))) {
        host = mkstr(get_string(src));
        user = mkstr(get_string(src));
        pass = mkstr(get_string(src));
        if (add_login(name, host, user, pass))
            added++;
        else
            skipped++;
        sfree(name);
        sfree(host);
        sfree(user);
        burnstr(pass);
    }
    sfree(name);
    strbuf_free(logins);
    g_free(file);

    if (skipped)
        more = dupprintf("%d skipped, because there is no session here with "
                         "the same name and host.\n", skipped);
    msg = dupprintf("%d login%s added.\n%s\nDelete the login file now?", added,
                    added == 1 ? "" : "s", more ? more : "");
    if (rhino_msgbox(NULL, msg, GTK_MESSAGE_QUESTION,
                     GTK_BUTTONS_YES_NO) == GTK_RESPONSE_YES &&
        unlink(path) < 0)
        rhino_msgbox(NULL, strerror(errno), GTK_MESSAGE_ERROR, GTK_BUTTONS_OK);
    sfree(msg);
    sfree(more);
}
