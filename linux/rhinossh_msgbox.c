#include "rhinossh.h"

static gboolean draw_icon(GtkWidget *w, cairo_t *cr, gpointer type)
{
    const char *colour = RHINO_ACCENT, *sym = "i";
    cairo_text_extents_t ext;

    switch (GPOINTER_TO_INT(type)) {
      case GTK_MESSAGE_WARNING:
        colour = RHINO_WARNING;
        sym = "!";
        break;
      case GTK_MESSAGE_ERROR:
        colour = RHINO_ERROR;
        sym = "X";
        break;
      case GTK_MESSAGE_QUESTION:
        sym = "?";
        break;
    }

    rhino_set_colour(cr, colour);
    if (*sym == '!') {
        cairo_move_to(cr, 14, 0);
        cairo_line_to(cr, 0, 26);
        cairo_line_to(cr, 28, 26);
    } else {
        cairo_arc(cr, 14, 14, 14, 0, 2 * G_PI);
    }
    cairo_fill(cr);

    rhino_set_colour(cr, RHINO_BG_DEEP);
    cairo_select_font_face(cr, "sans-serif", CAIRO_FONT_SLANT_NORMAL,
                           CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 18);
    cairo_text_extents(cr, sym, &ext);
    cairo_move_to(cr, 14 - ext.width / 2 - ext.x_bearing,
                  (*sym == '!' ? 16 : 14) - ext.height / 2 - ext.y_bearing);
    cairo_show_text(cr, sym);
    return FALSE;
}

GtkWidget *rhino_msg_icon(GtkMessageType type)
{
    GtkWidget *w = gtk_drawing_area_new();

    gtk_widget_set_size_request(w, 28, 28);
    g_object_set(w, "valign", GTK_ALIGN_START, "margin", 14,
                 "margin-end", 4, NULL);
    g_signal_connect(w, "draw", G_CALLBACK(draw_icon), GINT_TO_POINTER(type));
    gtk_widget_show(w);
    return w;
}

/* returns GTK_RESPONSE_NONE if the parent window went away meanwhile, and
 * then the dialog and everything else that belonged to it is gone too */
int rhino_run_dialog(GtkWidget *dialog)
{
    gtk_window_set_destroy_with_parent(GTK_WINDOW(dialog), TRUE);
    return gtk_dialog_run(GTK_DIALOG(dialog));
}

GtkWidget *rhino_msgbox_new(GtkWidget *parent, const char *text,
                            GtkMessageType type, GtkButtonsType buttons)
{
    GtkWidget *dialog = gtk_dialog_new();
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    GtkWidget *label = rhino_label(text, NULL);
    GtkDialog *d = GTK_DIALOG(dialog);
    int first = GTK_RESPONSE_OK;

    gtk_window_set_title(GTK_WINDOW(dialog), appname);
    gtk_window_set_resizable(GTK_WINDOW(dialog), FALSE);
    if (parent)
        gtk_window_set_transient_for(GTK_WINDOW(dialog), GTK_WINDOW(parent));
    gtk_window_set_position(GTK_WINDOW(dialog), parent ?
                            GTK_WIN_POS_CENTER_ON_PARENT : GTK_WIN_POS_CENTER);

    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 52);
    gtk_label_set_selectable(GTK_LABEL(label), type == GTK_MESSAGE_ERROR);
    gtk_box_pack_start(GTK_BOX(box), rhino_msg_icon(type), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), label, TRUE, TRUE, 0);
    g_object_set(box, "margin", 10, "margin-end", 24, NULL);
    gtk_widget_set_size_request(box, 330, -1);
    gtk_container_add(GTK_CONTAINER(gtk_dialog_get_content_area(d)), box);

    if (buttons == GTK_BUTTONS_YES_NO) {
        first = GTK_RESPONSE_YES;
        gtk_dialog_add_button(d, "Yes", GTK_RESPONSE_YES);
        gtk_dialog_add_button(d, "No", GTK_RESPONSE_NO);
    } else {
        gtk_dialog_add_button(d, "OK", GTK_RESPONSE_OK);
    }
    gtk_dialog_set_default_response(d, first);
    gtk_widget_grab_focus(gtk_dialog_get_widget_for_response(d, first));
    g_object_set(gtk_widget_get_parent(
                     gtk_dialog_get_widget_for_response(d, first)),
                 "margin", 14, NULL);

    rhino_frame(dialog, true);
    gtk_widget_show_all(dialog);
    return dialog;
}

/* for questions that can come up while you're typing */
void rhino_msgbox_start_on_no(GtkWidget *dialog)
{
    GtkDialog *d = GTK_DIALOG(dialog);

    gtk_dialog_set_default_response(d, GTK_RESPONSE_NO);
    gtk_widget_grab_focus(gtk_dialog_get_widget_for_response(
                              d, GTK_RESPONSE_NO));
}

int rhino_msgbox(GtkWidget *parent, const char *text, GtkMessageType type,
                 GtkButtonsType buttons)
{
    GtkWidget *dialog = rhino_msgbox_new(parent, text, type, buttons);
    int result = rhino_run_dialog(dialog);

    if (result != GTK_RESPONSE_NONE)
        gtk_widget_destroy(dialog);
    return result;
}
