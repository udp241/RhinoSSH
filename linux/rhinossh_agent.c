#include <signal.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <glib-unix.h>

#include "rhinossh.h"
#include "ssh.h"
#include "storage.h"
#include "pageant.h"

#define TITLE "RhinoAgent"

enum { COL_TYPE, COL_BITS, COL_HASH, COL_COMMENT, COL_STATE, COL_KEY, N_COLS };

static struct {
    GtkWidget *window, *view, *remove, *reencrypt;
    GtkListStore *keys;
} list;                                /* all NULL while it's closed */
static GtkStatusIcon *tray;
static FingerprintType fptype = SSH_FPTYPE_SHA256;

static void clear_list(void)
{
    GtkTreeModel *model = GTK_TREE_MODEL(list.keys);
    struct pageant_pubkey *key;
    GtkTreeIter it;

    while (gtk_tree_model_get_iter_first(model, &it)) {
        gtk_tree_model_get(model, &it, COL_KEY, &key, -1);
        pageant_pubkey_free(key);
        gtk_list_store_remove(list.keys, &it);
    }
}

static void add_row(void *ctx, char **fingerprints, const char *comment,
                    uint32_t flags, struct pageant_pubkey *key)
{
    /* "ssh-rsa 2048 SHA256:...", without the type for SSH-1 */
    char *fp = dupcat(key->ssh_version == 1 ? "ssh1 " : "", fingerprints[
                          ssh2_pick_fingerprint(fingerprints, fptype)]);
    char **part = g_strsplit(fp, " ", 3), *hash = strrchr(fp, ' ');
    bool sized = !strcmp(part[0], "ssh-rsa") || !strcmp(part[0], "ssh-dss") ||
        key->ssh_version == 1;
    bool encrypted = flags & LIST_EXTENDED_FLAG_HAS_NO_CLEARTEXT_KEY;
    bool again = !encrypted && (flags & LIST_EXTENDED_FLAG_HAS_ENCRYPTED_KEY_FILE);

    gtk_list_store_insert_with_values(
        list.keys, NULL, -1, COL_TYPE, part[0], COL_BITS, sized ? part[1] : "",
        COL_HASH, hash ? hash + 1 : fp, COL_COMMENT, comment, COL_STATE, encrypted ?
        "(encrypted)" : again ? "(re-encryptable)" : "", COL_KEY,
        pageant_pubkey_copy(key), -1);
    gtk_widget_set_sensitive(list.remove, TRUE);
    if (again)
        gtk_widget_set_sensitive(list.reencrypt, TRUE);
    g_strfreev(part);
    sfree(fp);
}

void keylist_update(void)
{
    char *err = NULL;

    if (!list.window)
        return;
    clear_list();
    gtk_widget_set_sensitive(list.remove, FALSE);
    gtk_widget_set_sensitive(list.reencrypt, FALSE);
    pageant_enum_keys(add_row, NULL, &err);
    sfree(err);
}

static GtkWidget *passphrase_dialog(GtkWidget *parent, const char *title,
                                    const char *text, const char *comment)
{
    GtkWidget *d = gtk_dialog_new(), *entry = gtk_entry_new();
    GtkWidget *outer = gtk_dialog_get_content_area(GTK_DIALOG(d));
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);

    gtk_window_set_title(GTK_WINDOW(d), title);
    gtk_window_set_resizable(GTK_WINDOW(d), FALSE);
    gtk_window_set_position(GTK_WINDOW(d), GTK_WIN_POS_CENTER);
    if (parent)
        gtk_window_set_transient_for(GTK_WINDOW(d), GTK_WINDOW(parent));
    gtk_box_pack_start(GTK_BOX(box), rhino_label(text, NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), rhino_label(comment, NULL), FALSE, FALSE,
                       0);
    gtk_entry_set_visibility(GTK_ENTRY(entry), FALSE);
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    gtk_box_pack_start(GTK_BOX(box), entry, FALSE, FALSE, 0);
    gtk_container_set_border_width(GTK_CONTAINER(box), 12);
    gtk_widget_set_size_request(box, 320, -1);
    gtk_container_add(GTK_CONTAINER(outer), box);
    gtk_dialog_add_button(GTK_DIALOG(d), "OK", GTK_RESPONSE_OK);
    gtk_dialog_add_button(GTK_DIALOG(d), "Cancel", GTK_RESPONSE_CANCEL);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
    g_object_set(gtk_widget_get_parent(gtk_dialog_get_widget_for_response(
                                           GTK_DIALOG(d), GTK_RESPONSE_OK)),
                 "margin", 12, NULL);
    g_object_set_data(G_OBJECT(d), "entry", entry);
    rhino_frame(d, true);
    gtk_widget_show_all(d);
    return d;
}

/* closes the dialog. Returns NULL if it was cancelled. */
static char *passphrase_result(GtkWidget *d, int response)
{
    char *pw = response == GTK_RESPONSE_OK ? dupstr(gtk_entry_get_text(
                                                        g_object_get_data(
                                                            G_OBJECT(d),
                                                            "entry"))) : NULL;

    if (response != GTK_RESPONSE_NONE)
        gtk_widget_destroy(d);
    return pw;
}

/* also works on an agent in another process */
bool rhino_agent_add(GtkWidget *parent, Filename *file, bool encrypted)
{
    char *err = NULL, *pw;
    int ret = pageant_add_keyfile(file, NULL, &err, encrypted);

    while (ret == PAGEANT_ACTION_NEED_PP) {
        GtkWidget *d = passphrase_dialog(
            parent, TITLE ": Loading Encrypted Key",
            "Enter passphrase to load key", err);
        pw = passphrase_result(d, rhino_run_dialog(d));
        if (!pw)
            break;
        sfree(err);
        err = NULL;
        ret = pageant_add_keyfile(file, pw, &err, false);
        burnstr(pw);
    }
    if (ret == PAGEANT_ACTION_FAILURE || ret == PAGEANT_ACTION_WARNING)
        rhino_msgbox(parent, err, ret == PAGEANT_ACTION_FAILURE ?
                     GTK_MESSAGE_ERROR : GTK_MESSAGE_WARNING, GTK_BUTTONS_OK);
    sfree(err);
    return ret == PAGEANT_ACTION_OK || ret == PAGEANT_ACTION_WARNING;
}

static void add_keys(GtkWidget *w, gpointer encrypted)
{
    GtkWidget *d = gtk_file_chooser_dialog_new(
        "Select Private Key File", (GtkWindow *)list.window,
        GTK_FILE_CHOOSER_ACTION_OPEN, "Cancel", GTK_RESPONSE_CANCEL, "Open",
        GTK_RESPONSE_OK, NULL);
    GtkFileFilter *ppk = gtk_file_filter_new();
    GSList *files = NULL;
    int r;

    gtk_file_filter_set_name(ppk, "PuTTY private key (*.ppk)");
    gtk_file_filter_add_pattern(ppk, "*.ppk");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), ppk);
    gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(d), TRUE);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d),
                                        g_get_home_dir());
    r = rhino_run_dialog(d);
    if (r == GTK_RESPONSE_OK)
        files = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(d));
    if (r != GTK_RESPONSE_NONE)
        gtk_widget_destroy(d);
    for (GSList *f = files; f; f = f->next) {
        Filename *file = filename_from_str(f->data);
        rhino_agent_add(list.window, file, encrypted != NULL);
        filename_free(file);
    }
    g_slist_free_full(files, g_free);
    pageant_forget_passphrases();
    keylist_update();
}

static void change_selected(GtkButton *button, gpointer data)
{
    int (*change)(struct pageant_pubkey *, char **) = data;
    GtkTreeModel *model;
    GList *rows = gtk_tree_selection_get_selected_rows(
        gtk_tree_view_get_selection(GTK_TREE_VIEW(list.view)), &model);
    GPtrArray *keys = g_ptr_array_new();
    struct pageant_pubkey *key;
    GtkTreeIter it;

    /* the list gets filled again after each change */
    for (GList *r = rows; r; r = r->next) {
        gtk_tree_model_get_iter(model, &it, r->data);
        gtk_tree_model_get(model, &it, COL_KEY, &key, -1);
        g_ptr_array_add(keys, pageant_pubkey_copy(key));
    }
    for (int i = 0; i < keys->len; i++) {
        char *err = NULL;
        change(keys->pdata[i], &err);
        sfree(err);
        pageant_pubkey_free(keys->pdata[i]);
    }
    g_ptr_array_free(keys, TRUE);
    g_list_free_full(rows, (GDestroyNotify)gtk_tree_path_free);
    keylist_update();
}

static void fptype_chosen(GtkComboBox *combo, gpointer data)
{
    fptype = gtk_combo_box_get_active(combo) ? SSH_FPTYPE_MD5 :
        SSH_FPTYPE_SHA256;
    keylist_update();
}

static void list_closed(GtkWidget *w, gpointer data)
{
    clear_list();
    g_object_unref(list.keys);
    memset(&list, 0, sizeof(list));
    if (!tray)                         /* there's no other way back to it */
        gtk_main_quit();
}

static GtkWidget *list_button(GtkWidget *box, const char *text, bool end,
                              GCallback clicked, gpointer data)
{
    GtkWidget *w = rhino_button(text, NULL);

    g_signal_connect(w, "clicked", clicked, data);
    if (end)
        gtk_box_pack_end(GTK_BOX(box), w, FALSE, FALSE, 0);
    else
        gtk_box_pack_start(GTK_BOX(box), w, FALSE, FALSE, 0);
    return w;
}

static void show_list(void)
{
    GtkWidget *outer, *box, *scroll, *row, *w;

    if (list.window) {
        gtk_window_present(GTK_WINDOW(list.window));
        return;
    }
    outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    scroll = gtk_scrolled_window_new(NULL, NULL);
    list.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(list.window), TITLE " Key List");
    gtk_window_set_default_size(GTK_WINDOW(list.window), 820, 380);
    gtk_window_set_position(GTK_WINDOW(list.window), GTK_WIN_POS_CENTER);
    rhino_frame(list.window, true);

    list.keys = gtk_list_store_new(
        N_COLS, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING,
        G_TYPE_STRING, G_TYPE_POINTER);
    list.view = gtk_tree_view_new_with_model(GTK_TREE_MODEL(list.keys));
    gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(list.view), FALSE);
    gtk_tree_selection_set_mode(
        gtk_tree_view_get_selection(GTK_TREE_VIEW(list.view)),
        GTK_SELECTION_MULTIPLE);
    for (int i = 0; i < COL_KEY; i++)
        gtk_tree_view_append_column(
            GTK_TREE_VIEW(list.view), gtk_tree_view_column_new_with_attributes(
                NULL, gtk_cell_renderer_text_new(), "text", i, NULL));
    gtk_container_add(GTK_CONTAINER(scroll), list.view);
    gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);

    row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(row), rhino_label("Fingerprint type:", NULL),
                       FALSE, FALSE, 0);
    w = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(w), "SHA256");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(w), "MD5");
    gtk_combo_box_set_active(GTK_COMBO_BOX(w), fptype == SSH_FPTYPE_MD5);
    g_signal_connect(w, "changed", G_CALLBACK(fptype_chosen), NULL);
    gtk_box_pack_start(GTK_BOX(row), w, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);

    row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    list_button(row, "Add Key", false, G_CALLBACK(add_keys), NULL);
    list_button(row, "Add Key (encrypted)", false, G_CALLBACK(add_keys),
                GINT_TO_POINTER(1));
    list.remove = list_button(row, "Remove", true, G_CALLBACK(change_selected),
                              pageant_delete_key);
    list.reencrypt = list_button(row, "Re-encrypt", true,
                                 G_CALLBACK(change_selected),
                                 pageant_reencrypt_key);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);

    w = rhino_button(tray ? "Close" : "Exit", NULL);
    gtk_widget_set_halign(w, GTK_ALIGN_END);
    g_signal_connect_swapped(w, "clicked", G_CALLBACK(gtk_widget_destroy),
                             list.window);
    gtk_box_pack_start(GTK_BOX(box), w, FALSE, FALSE, 0);

    gtk_container_set_border_width(GTK_CONTAINER(box), 12);
    gtk_box_pack_start(GTK_BOX(outer), box, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(list.window), outer);
    g_signal_connect(list.window, "destroy", G_CALLBACK(list_closed), NULL);
    keylist_update();
    gtk_widget_show_all(list.window);
}

static void on_demand_answer(GtkWidget *d, int response, gpointer id)
{
    char *pw = passphrase_result(d, response);

    if (pw)
        pageant_passphrase_request_success(id, ptrlen_from_asciz(pw));
    else
        pageant_passphrase_request_refused(id);
    burnstr(pw);
}

static bool ask_on_demand(PageantListenerClient *plc,
                          PageantClientDialogId *id, const char *comment)
{
    GtkWidget *d = passphrase_dialog(
        NULL, TITLE ": Decrypting Stored Key",
        "A program wants to use the following encrypted key.\nIf you "
        "intended this, enter the passphrase to decrypt the key.", comment);

    g_signal_connect(d, "response", G_CALLBACK(on_demand_answer), id);
    gtk_window_present(GTK_WINDOW(d));
    return true;
}

static void confirmed(GtkWidget *d, int response, gpointer data)
{
    gtk_widget_destroy(d);
    pageant_confirmed(response == GTK_RESPONSE_YES);
}

void rhino_confirm_key(const char *question)
{
    GtkWidget *d = rhino_msgbox_new(NULL, question, GTK_MESSAGE_QUESTION,
                                    GTK_BUTTONS_YES_NO);

    rhino_msgbox_start_on_no(d);
    gtk_window_set_title(GTK_WINDOW(d), "Confirm SSH Key usage");
    g_signal_connect(d, "response", G_CALLBACK(confirmed), NULL);
    gtk_window_present(GTK_WINDOW(d));
}

static void remove_all(void)
{
    pageant_delete_all();
    keylist_update();
}

static void reencrypt_all(void)
{
    pageant_reencrypt_all();
    keylist_update();
}

static void about(void)
{
    about_box(NULL);
}

static void open_saved(GtkMenuItem *item, gpointer data)
{
    launch_saved_session(gtk_menu_item_get_label(item));
}

static GtkWidget *add_item(GtkWidget *menu, const char *text,
                           GCallback activated, gpointer data)
{
    GtkWidget *w = text ? gtk_menu_item_new_with_label(text) :
        gtk_separator_menu_item_new();

    if (activated)
        g_signal_connect(w, "activate", activated, data);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), w);
    return w;
}

static void tray_menu(GtkStatusIcon *icon, guint button, guint time,
                      gpointer data)
{
    static GtkWidget *menu;
    GtkWidget *sub = gtk_menu_new(), *w;
    struct sesslist sessions;

    if (menu)
        gtk_widget_destroy(menu);
    menu = gtk_menu_new();
    add_item(menu, "New Session", G_CALLBACK(launch_new_session), NULL);
    w = add_item(menu, "Saved Sessions", NULL, NULL);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(w), sub);
    get_sesslist(&sessions, true);
    for (int i = 1; i < sessions.nsessions; i++)
        add_item(sub, sessions.sessions[i], G_CALLBACK(open_saved), NULL);
    if (sessions.nsessions <= 1)
        gtk_widget_set_sensitive(add_item(sub, "(No sessions)", NULL, NULL),
                                 FALSE);
    get_sesslist(&sessions, false);
    add_item(menu, NULL, NULL, NULL);
    w = add_item(menu, "View Keys", G_CALLBACK(show_list), NULL);
    gtk_label_set_markup(GTK_LABEL(gtk_bin_get_child(GTK_BIN(w))),
                         "<b>View Keys</b>");
    add_item(menu, "Add Key", G_CALLBACK(add_keys), NULL);
    add_item(menu, "Add key (encrypted)", G_CALLBACK(add_keys),
             GINT_TO_POINTER(1));
    add_item(menu, NULL, NULL, NULL);
    add_item(menu, "Remove All Keys", G_CALLBACK(remove_all), NULL);
    add_item(menu, "Re-encrypt All Keys", G_CALLBACK(reencrypt_all), NULL);
    add_item(menu, NULL, NULL, NULL);
    add_item(menu, "About", G_CALLBACK(about), NULL);
    add_item(menu, NULL, NULL, NULL);
    add_item(menu, "Exit", G_CALLBACK(gtk_main_quit), NULL);
    gtk_widget_show_all(menu);
    gtk_menu_popup(GTK_MENU(menu), NULL, NULL, gtk_status_icon_position_menu,
                   icon, button, time);
}

static gboolean check_tray(gpointer data)
{
    if (!gtk_status_icon_is_embedded(tray)) {
        g_clear_object(&tray);
        show_list();
    }
    return G_SOURCE_REMOVE;
}

static gboolean quit(gpointer data)
{
    gtk_main_quit();
    return G_SOURCE_REMOVE;
}

int rhino_agent_main(int argc, char **argv)
{
    static const PageantListenerClientVtable vt = {
        .ask_passphrase = ask_on_demand,
    };
    static PageantListenerClient client = { &vt, true };
    bool running = agent_ours_running(), encrypted = false, show = false;
    bool added = false;
    char *path = agent_ours_path();
    struct pageant_listen_state *pl;
    Plug *plug;
    Socket *sock;
    mode_t mask;
    GdkPixbuf *icon;

    prctl(PR_SET_DUMPABLE, 0);         /* keep others out of our memory */
    if (!running)
        pageant_init();
    for (int i = 0; i < argc; i++) {
        const char *p = argv[i] + (argv[i][0] == '-' && argv[i][1] == '-');
        if (!strcmp(p, "-encrypted") || !strcmp(p, "-no-decrypt")) {
            encrypted = true;
        } else if (!strcmp(p, "-keylist")) {
            show = true;
        } else {
            Filename *file = filename_from_str(argv[i]);
            rhino_agent_add(NULL, file, encrypted);
            filename_free(file);
            added = true;
        }
    }
    pageant_forget_passphrases();
    if (running) {
        if (!added)
            rhino_msgbox(NULL, "The key agent is already running.",
                         GTK_MESSAGE_INFO, GTK_BUTTONS_OK);
        return 0;
    }

    unlink(path);
    pl = pageant_listener_new(&plug, &client);
    mask = umask(077);
    sock = new_unix_listener(unix_sock_addr(path), plug);
    umask(mask);
    if (sk_socket_error(sock)) {
        rhino_msgbox(NULL, sk_socket_error(sock), GTK_MESSAGE_ERROR,
                     GTK_BUTTONS_OK);
        return 1;
    }
    pageant_listener_got_socket(pl, sock);

    if (rhino_has_tray()) {
        icon = gdk_pixbuf_new_from_resource("/rhinossh/icon.png", NULL);
        tray = gtk_status_icon_new_from_pixbuf(icon);
        g_object_unref(icon);
        gtk_status_icon_set_tooltip_text(
            tray, TITLE " (RhinoSSH authentication agent)");
        g_signal_connect(tray, "activate", G_CALLBACK(show_list), NULL);
        g_signal_connect(tray, "popup-menu", G_CALLBACK(tray_menu), NULL);
        g_timeout_add(500, check_tray, NULL);
    }
    if (show || !tray)
        show_list();
    g_unix_signal_add(SIGTERM, quit, NULL);
    g_unix_signal_add(SIGINT, quit, NULL);
    g_unix_signal_add(SIGHUP, quit, NULL);
    gtk_main();

    unlink(path);
    sfree(path);
    return 0;
}
