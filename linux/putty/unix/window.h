/*
 * window.h: the state of one terminal window, shared between window.c
 * and the RhinoSSH code that adds to it.
 */

#ifndef PUTTY_UNIX_WINDOW_H
#define PUTTY_UNIX_WINDOW_H

#include "rhinossh.h"
#include "terminal.h"
#include "gtkcompat.h"
#include "unifont.h"
#include "gtkmisc.h"

#ifndef NOT_X_WINDOWS
#include <gdk/gdkx.h>
#endif

#ifdef JUST_USE_GTK_CLIPBOARD_UTF8
/*
 * Because calling gtk_clipboard_set_with_data triggers a call to the
 * clipboard_clear function from the last time, we need to arrange a
 * way to distinguish a real call to clipboard_clear for the _new_
 * instance of the clipboard data from the leftover call for the
 * outgoing one. We do this by setting the user data field in our
 * gtk_clipboard_set_with_data() call, instead of the obvious pointer
 * to 'inst', to one of these.
 */
struct clipboard_data_instance {
    char *pasteout_data_utf8;
    int pasteout_data_utf8_len;
    struct clipboard_state *state;
    struct clipboard_data_instance *next, *prev;
};
#endif

struct clipboard_state {
    GtkFrontend *inst;
    int clipboard;
    GdkAtom atom;
#ifdef JUST_USE_GTK_CLIPBOARD_UTF8
    GtkClipboard *gtkclipboard;
    struct clipboard_data_instance *current_cdi;
#else
    char *pasteout_data, *pasteout_data_ctext, *pasteout_data_utf8;
    int pasteout_data_len, pasteout_data_ctext_len, pasteout_data_utf8_len;
#endif
};

typedef struct XpmHolder XpmHolder;    /* only used for GTK 1 */

struct GtkFrontend {
    GtkWidget *window, *area, *sbar;
    gboolean sbar_visible;
    gboolean drawing_area_got_size, drawing_area_realised;
    gboolean drawing_area_setup_needed;
    bool drawing_area_setup_called;
    GtkBox *hbox;
    GtkAdjustment *sbar_adjust;
    GtkWidget *menu, *specialsmenu, *specialsitem1, *specialsitem2,
        *restartitem;
    GtkWidget *sessionsmenu;
#ifndef NOT_X_WINDOWS
    Display *disp;
#endif
#ifndef NO_BACKING_PIXMAPS
    /*
     * Server-side pixmap which we use to cache the terminal window's
     * contents. When we draw text in the terminal, we draw it to this
     * pixmap first, and then blit from there to the actual window;
     * this way, X expose events can be handled with an absolute
     * minimum of network traffic, by just sending a command to
     * re-blit an appropriate rectangle from this pixmap.
     */
    GdkPixmap *pixmap;
#else
    /*
     * If we're avoiding GdkPixmaps, we cache the same image in a
     * Cairo surface.  Under X11, that surface will probably be a
     * server-side pixmap.
     */
    cairo_surface_t *surface;
#endif
    int backing_w, backing_h;
#if GTK_CHECK_VERSION(2,0,0)
    GtkIMContext *imc;
#endif
    unifont *fonts[4];                 /* normal, bold, wide, widebold */
    int xpos, ypos, gravity;
    bool gotpos;
    GdkCursor *rawcursor, *textcursor, *blankcursor, *waitcursor, *currcursor,
        *linkcursor;
    GdkColor cols[OSC4_NCOLOURS];        /* indexed by xterm colour indices */
#if !GTK_CHECK_VERSION(3,0,0)
    GdkColormap *colmap;
#endif
    bool direct_to_font;
    struct clipboard_state clipstates[N_CLIPBOARDS];
#ifdef JUST_USE_GTK_CLIPBOARD_UTF8
    /* Remember all clipboard_data_instance structures currently
     * associated with this GtkFrontend, in case they're still around
     * when it gets destroyed */
    struct clipboard_data_instance cdi_headtail;
#endif
    int clipboard_ctrlshiftins, clipboard_ctrlshiftcv;
    int font_width, font_height;
    int width, height, scale;
    bool ignore_sbar;
    bool mouseptr_visible;
    BusyStatus busy_status;
    int alt_keycode;
    int alt_digits;
    char *wintitle;
    char *icontitle;
    int master_fd, master_func_id;
    Ldisc *ldisc;
    Backend *backend;
    Terminal *term;
    cmdline_get_passwd_input_state cmdline_get_passwd_state;
    LogContext *logctx;
    bool exited;
    struct unicode_data ucsdata;
    Conf *conf;
    eventlog_stuff *eventlogstuff;
    guint32 input_event_time; /* Timestamp of the most recent input event. */
    GtkWidget *dialogs[DIALOG_SLOT_LIMIT];
#if GTK_CHECK_VERSION(3,4,0)
    gdouble cumulative_hscroll, cumulative_vscroll;
#endif
    /* Cached things out of conf that we refer to a lot */
    int bold_style;
    int window_border;
    int cursor_type;
    int drawtype;
    int meta_mod_mask;
#ifdef OSX_META_KEY_CONFIG
    int system_mod_mask;
#endif
    bool send_raw_mouse;
    bool pointer_indicates_raw_mouse;
    unifont_drawctx uctx;
#if GTK_CHECK_VERSION(2,0,0)
    GdkPixbuf *trust_sigil_pb;
#else
    GdkPixmap *trust_sigil_pm;
#endif
    int trust_sigil_w, trust_sigil_h;

    /*
     * Not every GDK backend can be relied on 100% to reply to a
     * resize request in a timely manner. (In X11 it's all
     * asynchronous and goes via the window manager, and if your
     * window manager is seriously unwell, you'd rather not have
     * terminal windows start becoming unusable as a knock-on effect,
     * since those are just the thing you might need to use for
     * emergency WM maintenance!)
     *
     * So when we ask GTK to resize our terminal window, we also set a
     * 5-second timer, after which we'll regretfully conclude that a
     * resize (or ConfigureNotify telling us no resize took place) is
     * probably not going to happen after all.
     */
    bool win_resize_pending, term_resize_notification_required;
    long win_resize_timeout;
    #define WIN_RESIZE_TIMEOUT (TICKSPERSEC*5)

    Seat seat;
    TermWin termwin;
    LogPolicy logpolicy;

    FontSpec *normal_font;             /* while maximised with a bigger one */
    RhinoTerm rhino;
};

void change_font_size(GtkFrontend *inst, int increment);
void restart_session_menuitem(GtkMenuItem *item, gpointer data);

#endif
