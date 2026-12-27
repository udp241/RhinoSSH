#include "rhinossh.h"

#define MAX_ENTRIES  20
#define MAX_TEXTLEN  4096
#define PREVIEW_LEN  80

static GQueue ring = G_QUEUE_INIT;     /* newest first */

void rhino_clip_add(const wchar_t *data, int len)
{
    GString *s = g_string_new(NULL);
    char *text;

    if (len > 0 && !data[len - 1])
        len--;
    for (int i = 0; i < len && i < MAX_TEXTLEN; i++)
        g_string_append_unichar(s, data[i]);
    text = g_string_free(s, FALSE);
    if (!text[strspn(text, " \t\r\n")] ||
        (ring.head && !strcmp(ring.head->data, text))) {
        g_free(text);
        return;
    }
    g_queue_push_head(&ring, text);
    if (ring.length > MAX_ENTRIES)
        g_free(g_queue_pop_tail(&ring));
}

static GtkWidget *entry_row(int n, const char *text)
{
    char *flat = g_strdup(text), *s;
    GtkWidget *w;

    g_strstrip(g_strdelimit(flat, "\r\n\t", ' '));
    s = dupprintf("%2d. %s", n, flat);
    w = rhino_label(s, NULL);
    gtk_label_set_ellipsize(GTK_LABEL(w), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(w), PREVIEW_LEN);
    sfree(s);
    g_free(flat);
    return w;
}

static void picked(GtkListBox *list, GtkListBoxRow *row, gpointer dialog)
{
    gtk_dialog_response(dialog, GTK_RESPONSE_OK);
}

const char *rhino_clip_pick(GtkWidget *parent)
{
    GtkWidget *d, *list, *scroll, *ok;
    GtkListBoxRow *row;
    const char *ret = NULL;
    int n = 1, r;

    if (!ring.head) {
        rhino_msgbox(parent, "Clipboard history is empty.", GTK_MESSAGE_INFO,
                     GTK_BUTTONS_OK);
        return NULL;
    }

    d = gtk_dialog_new_with_buttons("RhinoSSH - Clipboard History",
                                    GTK_WINDOW(parent), GTK_DIALOG_MODAL,
                                    "Paste", GTK_RESPONSE_OK,
                                    "Cancel", GTK_RESPONSE_CANCEL, NULL);
    gtk_window_set_default_size(GTK_WINDOW(d), 595, 490);
    ok = gtk_dialog_get_widget_for_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
    g_object_set(gtk_widget_get_parent(ok), "margin", 10, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);

    list = gtk_list_box_new();
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(list), FALSE);
    for (GList *l = ring.head; l; l = l->next)
        gtk_container_add(GTK_CONTAINER(list), entry_row(n++, l->data));
    gtk_list_box_select_row(GTK_LIST_BOX(list),
                            gtk_list_box_get_row_at_index(
                                GTK_LIST_BOX(list), 0));
    g_signal_connect(list, "row-activated", G_CALLBACK(picked), d);
    scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroll),
                                        GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(scroll), list);
    g_object_set(scroll, "margin", 10, "margin-bottom", 0, NULL);
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(d))),
                       scroll, TRUE, TRUE, 0);

    rhino_frame(d, true);
    gtk_widget_show_all(d);
    r = rhino_run_dialog(d);
    if (r == GTK_RESPONSE_OK &&
        (row = gtk_list_box_get_selected_row(GTK_LIST_BOX(list))) != NULL)
        ret = g_queue_peek_nth(&ring, gtk_list_box_row_get_index(row));
    if (r != GTK_RESPONSE_NONE)
        gtk_widget_destroy(d);
    return ret;
}
