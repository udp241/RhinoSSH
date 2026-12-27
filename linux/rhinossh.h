#ifndef RHINOSSH_H
#define RHINOSSH_H

#include <gtk/gtk.h>

#ifndef MAY_REFER_TO_GTK_IN_HEADERS
#define MAY_REFER_TO_GTK_IN_HEADERS
#endif
#include "putty.h"

#define RGB(r, g, b) "rgb(" #r "," #g "," #b ")"
#include "../rhinossh_theme.h"

#define RHINO_VERSION "0.83"
#define RHINO_HOME    "https://github.com/udp241/RhinoSSH"

enum {
    RHINO_SESSIONS = -1,
    RHINO_SETTINGS_TERMINAL,
    RHINO_SETTINGS_WINDOW,
    RHINO_SETTINGS_CONNECTION,
    RHINO_SETTINGS_SSH_AUTH,
    RHINO_SETTINGS_LOGGING,
    RHINO_SETTINGS_COLOURS,
    RHINO_SETTINGS_PROXY,
    RHINO_SETTINGS_APPEARANCE,
    RHINO_SETTINGS_BEHAVIOUR,
    RHINO_SETTINGS_URLS,
    RHINO_SETTINGS_AUTOMATION,
    RHINO_SETTINGS_ADVANCED,
    RHINO_SETTINGS_COUNT,
    RHINO_ABOUT = RHINO_SETTINGS_COUNT
};

typedef struct RhinoConfig {
    GtkWidget *window, *body, *sessions, *page;
    GtkWidget *nav[RHINO_SETTINGS_COUNT + 2];
    Conf *conf;
    bool midsession;
    char *loaded;
    int result;
    post_dialog_fn_t after;
    void *afterctx;
} RhinoConfig;

typedef struct RhinoZmodem RhinoZmodem;

typedef struct RhinoTerm {
    bool alive;
    bool running;
    bool connected;
    bool answered, password_sent, use_alias, protect, black_on_white;
    GQueue typing;
    char **script;
    int script_pos;
    GString *seen;
    RhinoZmodem *zmodem;
    struct RhinoKnock *knock;
    GtkStatusIcon *tray;
    cairo_surface_t *background;
    GdkPixbuf *picture;
    char *picture_file, *raw_title, *server_clip, *run_file;
    int run_fd, x, y, press_x, press_y, old_colours[12];
    gint64 last_key, woke;
    double suspended;
    guint typing_timer, reconnect_timer, idle_timer, wake_timer, tray_timer,
        slide_timer, close_timer, raise_source, clip_source;
    GtkWidget *ontop_item, *protect_item, *log_item, *zreceive_item,
        *zsend_item, *zabort_item;
} RhinoTerm;

void rhino_theme_init(void);
void rhino_set_colour(cairo_t *cr, const char *colour);
void rhino_set_icon(GtkWidget *window, const char *file);
void rhino_frame(GtkWidget *window, bool dialog);
GtkWidget *rhino_label(const char *text, const char *style);
GtkWidget *rhino_button(const char *text, const char *style);

GtkWidget *rhino_msg_icon(GtkMessageType type);
int rhino_run_dialog(GtkWidget *dialog);
int rhino_msgbox(GtkWidget *parent, const char *text, GtkMessageType type,
                 GtkButtonsType buttons);

GtkWidget *rhino_config_box(Conf *conf, bool midsession,
                            post_dialog_fn_t after, void *afterctx);
void rhino_config_show(RhinoConfig *rc, int view);
void rhino_config_finish(RhinoConfig *rc, int result);

GtkWidget *rhino_content_new(RhinoConfig *rc);
void rhino_content_connect(RhinoConfig *rc);
void rhino_content_autosave(RhinoConfig *rc);

const char *rhino_settings_title(int view);
GtkWidget *rhino_settings_new(RhinoConfig *rc, int view);

void rhino_import_logins(const char *path);

int rhino_running_sessions(void);
const char *rhino_host(GtkFrontend *inst);
void rhino_font_rendering(Conf *conf);
void rhino_saved_position(GtkFrontend *inst);
void rhino_start(GtkFrontend *inst);
void rhino_end(GtkFrontend *inst);
void rhino_apply(GtkFrontend *inst);
void rhino_history_item(GtkFrontend *inst);
void rhino_menu(GtkFrontend *inst);
void rhino_before_connect(GtkFrontend *inst);
bool rhino_knock(GtkFrontend *inst, void (*then)(GtkFrontend *));
bool rhino_autologin(GtkFrontend *inst, prompts_t *p);
void rhino_session_started(GtkFrontend *inst);
bool rhino_lost_connection(GtkFrontend *inst, const char *msg);
bool rhino_output(GtkFrontend *inst, const void *data, size_t len,
                  size_t *backlog);
bool rhino_key(GtkFrontend *inst, GdkEventKey *event);
bool rhino_click(GtkFrontend *inst, GdkEventButton *event, int x, int y);
void rhino_window_state(GtkFrontend *inst, GdkEventWindowState *event);
void rhino_moved(GtkFrontend *inst);
void rhino_background(GtkFrontend *inst);
char *rhino_title(GtkFrontend *inst, const char *title);
int rhino_scroll_lines(GtkFrontend *inst);
void rhino_bell(GtkFrontend *inst);
void rhino_from_tray(GtkFrontend *inst);
bool rhino_protected(GtkFrontend *inst);
bool rhino_closing(GtkFrontend *inst);

void rhino_clip_add(const wchar_t *data, int len);
const char *rhino_clip_pick(GtkWidget *parent);

const char *rhino_url_at(Terminal *term, int x, int y);
bool rhino_url_hover(Terminal *term, int x, int y);
void rhino_open_url(GtkWidget *window, Conf *conf, const char *url);

void rhino_zmodem_receive(GtkFrontend *inst);
void rhino_zmodem_send(GtkFrontend *inst);
void rhino_zmodem_abort(GtkFrontend *inst);
void rhino_zmodem_stop(GtkFrontend *inst);
size_t rhino_zmodem_data(GtkFrontend *inst, const void *data, size_t len);

void fork_and_exec_self(int fd_to_close, ...);

#endif
