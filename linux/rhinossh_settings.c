#include "rhinossh.h"

typedef enum {
    ST_TOGGLE, ST_CHOICE, ST_INT, ST_STR, ST_PASS, ST_FILE, ST_SAVE, ST_FONT,
    ST_COLOUR, ST_BUTTON
} SettingType;

#define MAX_OPTS       7
#define MAX_CARD_ITEMS 10
#define MAX_CARDS      8

typedef struct {
    const char *label;
    SettingType type;
    int conf_key;
    const char *desc;
    const char *opt_labels[MAX_OPTS];
    int opt_values[MAX_OPTS];
} SettingItem;

typedef struct {
    const char *title;
    SettingItem items[MAX_CARD_ITEMS + 1];
} SettingCard;

typedef struct {
    const char *title, *subtitle;
    SettingCard cards[MAX_CARDS];
} SettingsView;

static const SettingsView views[RHINO_SETTINGS_COUNT] = {
    {
        "Terminal", "Configure terminal emulation, cursor, font, and scrollback.",
        {
            { "FONT", {
                { "Terminal font", ST_FONT, CONF_font, "The font used in the terminal. Fixed-width only." },
                { "Rendering", ST_CHOICE, CONF_font_quality, "How text is smoothed. Subpixel looks best on LCD screens.",
                  {"Default","Antialiased","Non-AA","Subpixel"},
                  {FQ_DEFAULT,FQ_ANTIALIASED,FQ_NONANTIALIASED,FQ_CLEARTYPE} },
            }},
            { "SIZE", {
                { "Columns", ST_INT, CONF_width, "Width of the terminal in characters (default 100)" },
                { "Rows", ST_INT, CONF_height, "Height of the terminal in characters (default 22)" },
            }},
            { "SCROLLBACK", {
                { "Lines", ST_INT, CONF_savelines, "How many past lines to keep. More = more RAM used." },
                { "Scroll on keystroke", ST_TOGGLE, CONF_scroll_on_key, "Jump to the bottom when you press a key" },
                { "Scroll on output", ST_TOGGLE, CONF_scroll_on_disp, "Jump to the bottom when the server prints something" },
            }},
            { "CURSOR", {
                { "Type", ST_CHOICE, CONF_cursor_type, "Shape of the text cursor",
                  {"Block","Underline","Bar"},
                  {CURSOR_BLOCK,CURSOR_UNDERLINE,CURSOR_VERTICAL_LINE} },
                { "Blink", ST_TOGGLE, CONF_blink_cur, "Blink the cursor" },
            }},
            { "FEATURES", {
                { "Disable app cursor keys", ST_TOGGLE, CONF_no_applic_c, "Stop apps from hijacking the arrow keys" },
                { "Disable app keypad", ST_TOGGLE, CONF_no_applic_k, "Stop apps from hijacking the numpad" },
                { "Disable mouse reporting", ST_TOGGLE, CONF_no_mouse_rep, "Don't let remote apps track your mouse" },
                { "Disable remote resize", ST_TOGGLE, CONF_no_remote_resize, "Ignore apps that try to resize the window" },
                { "Disable alt screen", ST_TOGGLE, CONF_no_alt_screen, "Don't let apps clear the screen with their own view" },
            }},
        }
    },
    {
        "Window", "Appearance, close behavior, resize, and colour support.",
        {
            { "APPEARANCE", {
                { "Window title", ST_STR, CONF_wintitle, "Text shown in the titlebar" },
                { "Scrollbar", ST_TOGGLE, CONF_scrollbar, "Show the scrollbar on the side" },
                { "Always on top", ST_TOGGLE, CONF_alwaysontop, "Keep the window above other windows" },
                { "Warn on close", ST_TOGGLE, CONF_warn_on_close, "Ask before closing during an active connection" },
            }},
            { "CLOSE ON EXIT", {
                { "Action", ST_CHOICE, CONF_close_on_exit, "What happens when the remote shell exits",
                  {"Always","Never","Clean exit only"}, {FORCE_ON,FORCE_OFF,AUTO} },
            }},
            { "RESIZE MODE", {
                { "Mode", ST_CHOICE, CONF_resize_action, "What happens when you drag the window to resize",
                  {"Change terminal","Change font","Font when maximized","Forbid"},
                  {RESIZE_TERM,RESIZE_FONT,RESIZE_EITHER,RESIZE_DISABLED} },
            }},
            { "COLOURS", {
                { "ANSI colours", ST_TOGGLE, CONF_ansi_colour, "Let the server display coloured text" },
                { "xterm 256 colour", ST_TOGGLE, CONF_xterm_256_colour, "Let the server use 256 colours" },
                { "True colour", ST_TOGGLE, CONF_true_colour, "Let the server use millions of colours (best)" },
                { "Bold style", ST_CHOICE, CONF_bold_style, "How bold text is shown: thicker font, brighter colour, or both",
                  {"Font","Colour","Both"}, {1,2,3} },
            }},
        }
    },
    {
        "Connection", "Login credentials, SSH options, and keepalive.",
        {
            { "LOGIN", {
                { "Username", ST_STR, CONF_username, "Who to log in as (blank = ask every time)" },
                { "Password", ST_PASS, CONF_password, "Saved with the session and sent at login (blank = ask every time)" },
                { "Remote command", ST_STR, CONF_remote_cmd, "Run this command right after connecting" },
            }},
            { "SSH OPTIONS", {
                { "Compression", ST_TOGGLE, CONF_compression, "Compress data. Saves bandwidth, uses more CPU." },
                { "Agent forwarding", ST_TOGGLE, CONF_agentfwd, "Let the server use your local SSH keys (convenient but risky)" },
                { "Show banner", ST_TOGGLE, CONF_ssh_show_banner, "Show the message the server prints before login" },
            }},
            { "KEEPALIVE", {
                { "Interval (secs)", ST_INT, CONF_ping_interval, "Seconds between keepalive pings (0 = off)" },
                { "TCP no delay", ST_TOGGLE, CONF_tcp_nodelay, "Send packets faster (Nagle off). Less lag, more traffic." },
                { "TCP keepalives", ST_TOGGLE, CONF_tcp_keepalives, "Also use the OS's TCP-level keepalives" },
            }},
            { "ADDRESS FAMILY", {
                { "Prefer", ST_CHOICE, CONF_addressfamily, "Which IP version to prefer when the host has both",
                  {"Auto","IPv4","IPv6"},
                  {ADDRTYPE_UNSPEC,ADDRTYPE_IPV4,ADDRTYPE_IPV6} },
            }},
        }
    },
    {
        "SSH Auth", "Private key, agent, and authentication options.",
        {
            { "AUTHENTICATION", {
                { "Private key file", ST_FILE, CONF_keyfile, "Your .ppk file for passwordless login" },
                { "Try SSH agent", ST_TOGGLE, CONF_tryagent, "Use the key agent, or ssh-agent, if it's running" },
                { "Agent forwarding", ST_TOGGLE, CONF_agentfwd, "Let the server use your local keys (convenient but risky)" },
            }},
            { "AUTH OPTIONS", {
                { "No user auth", ST_TOGGLE, CONF_ssh_no_userauth, "Skip the login step entirely (for specific legacy setups)" },
                { "No trivial auth", ST_TOGGLE, CONF_ssh_no_trivial_userauth, "Reject servers that accept anyone without checking" },
                { "Show banner", ST_TOGGLE, CONF_ssh_show_banner, "Show the pre-login banner the server sends" },
                { "Keyboard-interactive", ST_TOGGLE, CONF_try_ki_auth, "Answer custom questions (like 2FA prompts) from the server" },
            }},
            { "SSH PROTOCOL", {
                { "Version", ST_CHOICE, CONF_sshprot, "Which SSH protocol version to use. Always use SSH-2 unless forced.",
                  {"SSH-1 only","SSH-2 only"}, {0,3} },
                { "Allow username change", ST_TOGGLE, CONF_change_username, "Let you re-enter the username if the first attempt fails" },
            }},
        }
    },
    {
        "Logging", "Session logging type, file, and privacy options.",
        {
            { "LOG TYPE", {
                { "Type", ST_CHOICE, CONF_logtype, "What to log. 'Printable' is usually enough.",
                  {"None","Printable","All traffic","SSH packets"},
                  {LGTYP_NONE,LGTYP_ASCII,LGTYP_DEBUG,LGTYP_PACKETS} },
            }},
            { "LOG FILE", {
                { "File path", ST_SAVE, CONF_logfilename, "Where to save the log" },
            }},
            { "OPTIONS", {
                { "Flush frequently", ST_TOGGLE, CONF_logflush, "Write to disk as you go (safer on crash, slower)" },
                { "Include header", ST_TOGGLE, CONF_logheader, "Add a timestamp banner at the top of each log" },
                { "Omit passwords", ST_TOGGLE, CONF_logomitpass, "Scrub anything that looks like a password (SSH packet logs)" },
                { "Omit session data", ST_TOGGLE, CONF_logomitdata, "Leave the terminal data out of SSH packet logs" },
            }},
            { "IF FILE EXISTS", {
                { "Action", ST_CHOICE, CONF_logxfovr, "What to do when the log file is already there",
                  {"Overwrite","Append","Ask"}, {LGXF_OVR,LGXF_APN,LGXF_ASK} },
            }},
        }
    },
    {
        "Colours", "Click any swatch to open the colour picker.",
        {
            { "DEFAULT TEXT", {
                { "Foreground", ST_COLOUR, CONF_COLOUR_fg },
                { "Bold foreground", ST_COLOUR, CONF_COLOUR_fg_bold },
                { "Background", ST_COLOUR, CONF_COLOUR_bg },
                { "Bold background", ST_COLOUR, CONF_COLOUR_bg_bold },
            }},
            { "CURSOR", {
                { "Cursor text", ST_COLOUR, CONF_COLOUR_cursor_fg },
                { "Cursor colour", ST_COLOUR, CONF_COLOUR_cursor_bg },
            }},
            { "ANSI NORMAL", {
                { "Black", ST_COLOUR, CONF_COLOUR_black },
                { "Red", ST_COLOUR, CONF_COLOUR_red },
                { "Green", ST_COLOUR, CONF_COLOUR_green },
                { "Yellow", ST_COLOUR, CONF_COLOUR_yellow },
                { "Blue", ST_COLOUR, CONF_COLOUR_blue },
                { "Magenta", ST_COLOUR, CONF_COLOUR_magenta },
                { "Cyan", ST_COLOUR, CONF_COLOUR_cyan },
                { "White", ST_COLOUR, CONF_COLOUR_white },
            }},
            { "ANSI BOLD", {
                { "Black (bold)", ST_COLOUR, CONF_COLOUR_black_bold },
                { "Red (bold)", ST_COLOUR, CONF_COLOUR_red_bold },
                { "Green (bold)", ST_COLOUR, CONF_COLOUR_green_bold },
                { "Yellow (bold)", ST_COLOUR, CONF_COLOUR_yellow_bold },
                { "Blue (bold)", ST_COLOUR, CONF_COLOUR_blue_bold },
                { "Magenta (bold)", ST_COLOUR, CONF_COLOUR_magenta_bold },
                { "Cyan (bold)", ST_COLOUR, CONF_COLOUR_cyan_bold },
                { "White (bold)", ST_COLOUR, CONF_COLOUR_white_bold },
            }},
        }
    },
    {
        "Proxy", "Route the connection through a SOCKS or HTTP proxy.",
        {
            { "PROXY TYPE", {
                { "Protocol", ST_CHOICE, CONF_proxy_type, "Which kind of proxy. SOCKS 5 is most common.",
                  {"None","SOCKS 4","SOCKS 5","HTTP"},
                  {PROXY_NONE,PROXY_SOCKS4,PROXY_SOCKS5,PROXY_HTTP} },
            }},
            { "PROXY SERVER", {
                { "Host", ST_STR, CONF_proxy_host, "Proxy address (IP or hostname)" },
                { "Port", ST_INT, CONF_proxy_port, "Proxy port number" },
            }},
            { "AUTHENTICATION", {
                { "Username", ST_STR, CONF_proxy_username, "Login for the proxy (leave blank if none)" },
                { "Password", ST_PASS, CONF_proxy_password, "Password for the proxy" },
            }},
            { "OPTIONS", {
                { "Exclude list", ST_STR, CONF_proxy_exclude_list, "Comma-separated hosts to connect to directly, skipping the proxy" },
                { "Resolve names", ST_CHOICE, CONF_proxy_dns, "Who looks up hostnames: your PC or the proxy",
                  {"Locally","Via proxy","Auto"}, {FORCE_OFF,FORCE_ON,AUTO} },
                { "Proxy localhost", ST_TOGGLE, CONF_even_proxy_localhost, "Use the proxy even for 127.0.0.1 / localhost" },
            }},
        }
    },
    {
        "Appearance", "Transparency, background image, and custom window icon.",
        {
            { "TRANSPARENCY", {
                { "Transparency (0-255)", ST_INT, CONF_transparencynumber, "0 = solid, 255 = invisible. Needs desktop compositing turned on." },
            }},
            { "BACKGROUND", {
                { "Type", ST_CHOICE, CONF_bg_type, "Where the background comes from",
                  {"Solid","Wallpaper","Image"}, {0,1,2} },
                { "Opacity (0-100)", ST_INT, CONF_bg_opacity, "How solid the background colour is over the picture (100 = no picture)" },
                { "Image file", ST_FILE, CONF_bg_image_filename, "Path to the background image" },
                { "Image style", ST_CHOICE, CONF_bg_image_style, "How the image fills the window",
                  {"Tile","Center","Stretch","Top left","Fill"}, {0,1,2,3,5} },
                { "Slideshow interval", ST_INT, CONF_bg_slideshow, "Seconds between images from the same folder (0 = no slideshow)" },
            }},
            { "ICON", {
                { "Use custom icon", ST_TOGGLE, CONF_icone, "Override the default window icon" },
                { "Icon file", ST_FILE, CONF_iconefile, "Your .png, .svg or .ico file" },
            }},
        }
    },
    {
        "Behaviour", "Window state, focus, scroll, and interaction.",
        {
            { "WINDOW STATE", {
                { "Start maximized", ST_TOGGLE, CONF_maximize, "Open the window at full size" },
                { "Start fullscreen", ST_TOGGLE, CONF_fullscreen, "Open the window without borders" },
                { "Fullscreen on Alt+Enter", ST_TOGGLE, CONF_fullscreenonaltenter, "Toggle fullscreen with Alt+Enter" },
                { "Send to tray on minimize", ST_TOGGLE, CONF_sendtotray, "Hide to system tray instead of the taskbar" },
                { "Save window position", ST_TOGGLE, CONF_save_windowpos, "Remember window position for next time" },
                { "Save session on exit", ST_TOGGLE, CONF_saveonexit, "Save any config changes when closing" },
            }},
            { "INTERACTION", {
                { "Foreground on bell", ST_TOGGLE, CONF_foreground_on_bell, "Bring the window forward when the server beeps" },
                { "Ctrl+Tab window switch", ST_CHOICE, CONF_ctrl_tab_switch, "Let Ctrl+Tab cycle between open RhinoSSH windows",
                  {"Off","On"}, {0,1} },
                { "Warn on OSC52 clipboard", ST_TOGGLE, CONF_osc52_warn, "Ask before the server copies text into your clipboard" },
                { "Scroll lines per wheel", ST_INT, CONF_scrolllines, "How many lines one wheel notch scrolls (-1 = half a screen)" },
                { "Print tunnel in title", ST_TOGGLE, CONF_ssh_tunnel_print_in_title, "Show active port forwards in the titlebar" },
                { "Disable AltGr", ST_TOGGLE, CONF_disablealtgr, "Treat AltGr as a regular right Alt" },
            }},
        }
    },
    {
        "URLs", "Clickable hyperlinks in terminal output.",
        {
            { "DETECTION", {
                { "Ctrl+Click opens URL", ST_CHOICE, CONF_url_ctrl_click, "Hold Ctrl and click a link to open it (off = a plain click opens it)",
                  {"Off","On"}, {0,1} },
                { "Underline URLs", ST_CHOICE, CONF_url_underline, "When to underline detected links",
                  {"Always","Hover","Never"}, {0,1,2} },
            }},
            { "BROWSER", {
                { "Use default browser", ST_CHOICE, CONF_url_defbrowser, "Open with your system's default browser",
                  {"Off","On"}, {0,1} },
                { "Custom browser", ST_FILE, CONF_url_browser, "Or pick a specific browser program" },
            }},
            { "REGEX", {
                { "Use default pattern", ST_CHOICE, CONF_url_defregex, "Use the built-in URL matcher",
                  {"Off","On"}, {0,1} },
                { "Custom pattern", ST_STR, CONF_url_regex, "Advanced: regex for detecting URLs" },
            }},
        }
    },
    {
        "Automation", "Commands, anti-idle, login script, and auto-reconnect.",
        {
            { "AUTO COMMANDS", {
                { "On connect", ST_STR, CONF_autocommand, "Run this right after login" },
                { "On disconnect", ST_STR, CONF_autocommandout, "Run this before closing the connection" },
                { "Anti-idle", ST_STR, CONF_antiidle, "Send this text every minute you don't type, to stop timeouts" },
            }},
            { "LOGIN SCRIPT", {
                { "Script file", ST_FILE, CONF_scriptfile, "Pairs of lines: text to wait for, then what to type" },
                { "Script content", ST_STR, CONF_scriptfilecontent, "Or type the script right here, with \\n between lines" },
            }},
            { "RECORDED SCRIPT (RUTTY)", {
                { "Script file", ST_SAVE, CONF_script_filename, "File to replay, or a new one to record into" },
                { "When connecting", ST_CHOICE, CONF_script_mode, "Record what you type and the server's answers, and replay it later",
                  {"Off","Replay","Record"}, {0,1,2} },
            }},
            { "REPLAYING A RECORDED SCRIPT", {
                { "Line delay (ms)", ST_INT, CONF_script_line_delay, "Pause before each line" },
                { "Character delay (ms)", ST_INT, CONF_script_char_delay, "Pause between characters (0 = send whole lines)" },
                { "Condition line", ST_STR, CONF_script_cond_line, "What a line starts with if it's text to wait for. Twice is a comment." },
                { "CR/LF translation", ST_CHOICE, CONF_script_crlf, "Use Rec for files that were recorded here",
                  {"Off","No LF","CR","Rec"}, {0,1,2,3} },
                { "Halt on", ST_STR, CONF_script_halton, "Stop when the server sends this" },
                { "Wait for response", ST_CHOICE, CONF_script_enable, "Wait for the server before each line",
                  {"Off","On"}, {0,1} },
                { "Except first line", ST_CHOICE, CONF_script_except, "Send the first line without waiting",
                  {"Off","On"}, {0,1} },
                { "Conditions from file", ST_CHOICE, CONF_script_cond_use, "Wait for the condition lines in the file",
                  {"Off","On"}, {0,1} },
                { "Timeout (secs)", ST_INT, CONF_script_timeout, "Give up if the server doesn't answer in time" },
                { "Wait for", ST_STR, CONF_script_waitfor, "Text that means the server is ready for the next line" },
            }},
            { "AUTO-RECONNECT", {
                { "On wakeup (secs)", ST_INT, CONF_wakeup_reconnect, "Seconds after PC wake-up to reconnect (0 = off)" },
                { "On failure (secs)", ST_INT, CONF_failure_reconnect, "Seconds to wait before retrying a dropped connection (0 = off)" },
            }},
            { "SESSION NAME", {
                { "Name for scripts", ST_STR, CONF_sessionname, "Label for this session (blank = its saved name)" },
            }},
        }
    },
    {
        "Advanced", "Session metadata, delays, port knocking, ZModem, printing.",
        {
            { "DEFAULTS", {
                { "Restore defaults...", ST_BUTTON, 0, "Reset settings on any page back to factory defaults" },
            }},
            { "SESSION METADATA", {
                { "Folder", ST_STR, CONF_folder, "Group this session under a folder in the saved sessions list" },
                { "Comment", ST_STR, CONF_comment, "Your personal notes about this session" },
                { "Host alias", ST_STR, CONF_host_alt, "Backup hostname to try if the main one fails" },
            }},
            { "TERMINAL HINTS", {
                { "Terminal type", ST_STR, CONF_termtype, "What the server thinks your terminal is (usually xterm)" },
                { "Terminal speed", ST_STR, CONF_termspeed, "Baud rate the server sees, e.g. 38400,38400 (cosmetic)" },
                { "Answerback", ST_STR, CONF_answerback, "What to send when the server asks 'who are you?' (Ctrl+E)" },
            }},
            { "DELAYS", {
                { "Back-channel (ms)", ST_INT, CONF_bcdelay, "Milliseconds between keys typed by automatic commands" },
                { "Initial (ms)", ST_INT, CONF_initdelay, "Pause before sending anything after connecting" },
            }},
            { "PORT KNOCKING", {
                { "Sequence", ST_STR, CONF_portknockingoptions, "Ports to knock before connecting, e.g. 7000,8000:udp,1:s (1:s waits a second)" },
            }},
            { "FILE TRANSFER", {
                { "Protocol", ST_CHOICE, CONF_winscpprot, "For the file manager. pscp uses scp if you pick it, or else sftp.",
                  {"scp","sftp","ftp","ftps","ftpes","http","https"}, {0,1,2,3,4,5,6} },
                { "Remote directory", ST_STR, CONF_pscpremotedir, "Where pscp puts files (blank = your home folder)" },
                { "Drop in current folder", ST_CHOICE, CONF_scp_auto_pwd, "Ask the shell where you are, and put files you drop on the window there",
                  {"Off","On"}, {0,1} },
                { "pscp options", ST_STR, CONF_pscpoptions, "Arguments passed to pscp" },
                { "SFTP connect", ST_STR, CONF_sftpconnect, "[user@]host[:port], if the files are somewhere else" },
            }},
            { "ZMODEM", {
                { "Receive command", ST_FILE, CONF_rzcommand, "Program that receives files (rz, from the lrzsz package)" },
                { "Receive options", ST_STR, CONF_rzoptions, "Arguments passed to rz" },
                { "Send command", ST_FILE, CONF_szcommand, "Program that sends files (sz, from the lrzsz package)" },
                { "Send options", ST_STR, CONF_szoptions, "Arguments passed to sz" },
                { "Download dir", ST_STR, CONF_zdownloaddir, "Where received files end up" },
            }},
            { "PRINTING", {
                { "Printer", ST_STR, CONF_printer, "Command that ANSI printing is piped to, e.g. lpr (blank = off)" },
            }},
        }
    },
};

const char *rhino_settings_title(int view)
{
    return view == RHINO_SESSIONS ? "Sessions" : views[view].title;
}

static const SettingItem *item_of(gpointer w)
{
    return g_object_get_data(w, "item");
}

static void toggled(GtkToggleButton *w, gpointer conf)
{
    bool on = gtk_toggle_button_get_active(w);
    conf_set_bool(conf, item_of(w)->conf_key, on);
    gtk_button_set_label(GTK_BUTTON(w), on ? "ON" : "OFF");
}

static void chosen(GtkToggleButton *w, gpointer conf)
{
    if (gtk_toggle_button_get_active(w))
        conf_set_int(conf, item_of(w)->conf_key, GPOINTER_TO_INT(
                         g_object_get_data(G_OBJECT(w), "value")));
}

static void edited(GtkEditable *w, gpointer conf)
{
    const SettingItem *si = item_of(w);
    const char *text = gtk_entry_get_text(GTK_ENTRY(w));

    if (si->type == ST_INT) {
        conf_set_int(conf, si->conf_key, atoi(text));
    } else if (si->type == ST_FILE || si->type == ST_SAVE) {
        Filename *fn = filename_from_str(text);
        conf_set_filename(conf, si->conf_key, fn);
        filename_free(fn);
    } else if (!conf_try_set_utf8(conf, si->conf_key, text)) {
        conf_set_str(conf, si->conf_key, text);
    }
}

static void digits_only(GtkEditable *w, const char *text, int len, int *pos,
                        gpointer data)
{
    for (int i = 0; i < (len < 0 ? strlen(text) : len); i++) {
        if (!g_ascii_isdigit(text[i]) && !(text[i] == '-' && !*pos)) {
            g_signal_stop_emission_by_name(w, "insert-text");
            return;
        }
    }
}

static void browse(GtkButton *w, gpointer entry)
{
    const SettingItem *si = item_of(entry);
    const char *path = gtk_entry_get_text(entry);
    GtkWidget *d = gtk_file_chooser_dialog_new(
        si->label, GTK_WINDOW(gtk_widget_get_toplevel(entry)),
        si->type == ST_SAVE ? GTK_FILE_CHOOSER_ACTION_SAVE :
        GTK_FILE_CHOOSER_ACTION_OPEN,
        "Cancel", GTK_RESPONSE_CANCEL, "Select", GTK_RESPONSE_OK, NULL);
    int r;

    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d),
                                        g_get_home_dir());
    if (g_path_is_absolute(path))
        gtk_file_chooser_set_filename(GTK_FILE_CHOOSER(d), path);
    else if (si->type == ST_SAVE)
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(d), path);
    if (si->conf_key == CONF_keyfile) {
        GtkFileFilter *ppk = gtk_file_filter_new();
        GtkFileFilter *all = gtk_file_filter_new();
        gtk_file_filter_set_name(ppk, "PuTTY private key (*.ppk)");
        gtk_file_filter_add_pattern(ppk, "*.ppk");
        gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), ppk);
        gtk_file_filter_set_name(all, "All files");
        gtk_file_filter_add_pattern(all, "*");
        gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), all);
    }
    r = rhino_run_dialog(d);
    if (r == GTK_RESPONSE_OK) {
        char *file = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
        if (file)
            gtk_entry_set_text(entry, file);
        g_free(file);
    }
    if (r != GTK_RESPONSE_NONE)
        gtk_widget_destroy(d);
}

static const char *font_name(Conf *conf, int key)
{
    const char *name = conf_get_fontspec(conf, key)->name;
    return strncmp(name, "client:", 7) ? name : name + 7;
}

static gboolean monospace(const PangoFontFamily *family,
                          const PangoFontFace *face, gpointer data)
{
    return pango_font_family_is_monospace((PangoFontFamily *)family);
}

static void choose_font(GtkButton *w, gpointer conf)
{
    const SettingItem *si = item_of(w);
    GtkWidget *entry = g_object_get_data(G_OBJECT(w), "entry");
    GtkWidget *d = gtk_font_chooser_dialog_new(
        si->label, GTK_WINDOW(gtk_widget_get_toplevel(entry)));
    int r;

    gtk_font_chooser_set_filter_func(GTK_FONT_CHOOSER(d), monospace, NULL,
                                     NULL);
    gtk_font_chooser_set_font(GTK_FONT_CHOOSER(d),
                              font_name(conf, si->conf_key));
    r = rhino_run_dialog(d);
    if (r == GTK_RESPONSE_OK) {
        char *font = gtk_font_chooser_get_font(GTK_FONT_CHOOSER(d));
        char *name = dupcat("client:", font);
        FontSpec *fs = fontspec_new(name);
        conf_set_fontspec(conf, si->conf_key, fs);
        fontspec_free(fs);
        gtk_entry_set_text(GTK_ENTRY(entry), font);
        sfree(name);
        g_free(font);
    }
    if (r != GTK_RESPONSE_NONE)
        gtk_widget_destroy(d);
}

static void show_swatch(GtkWidget *w, Conf *conf)
{
    int slot = item_of(w)->conf_key * 3, c[3];
    GtkCssProvider *css = g_object_get_data(G_OBJECT(w), "css");
    char *s;

    for (int i = 0; i < 3; i++)
        c[i] = conf_get_int_int(conf, CONF_colours, slot + i);
    s = dupprintf("#%02X%02X%02X", c[0], c[1], c[2]);
    gtk_button_set_label(GTK_BUTTON(w), s);
    sfree(s);

    if (!css) {
        css = gtk_css_provider_new();
        g_object_set_data_full(G_OBJECT(w), "css", css, g_object_unref);
        gtk_style_context_add_provider(gtk_widget_get_style_context(w),
                                       GTK_STYLE_PROVIDER(css),
                                       GTK_STYLE_PROVIDER_PRIORITY_USER + 1);
    }
    s = dupprintf("button { background-color: rgb(%d,%d,%d); color: %s; }",
                  c[0], c[1], c[2],
                  c[0] * 299 + c[1] * 587 + c[2] * 114 > 128000 ?
                  "black" : "white");
    gtk_css_provider_load_from_data(css, s, -1, NULL);
    sfree(s);
}

static void choose_colour(GtkButton *w, gpointer conf)
{
    const SettingItem *si = item_of(w);
    GtkWidget *d = gtk_color_chooser_dialog_new(
        si->label, GTK_WINDOW(gtk_widget_get_toplevel(GTK_WIDGET(w))));
    int slot = si->conf_key * 3, r;
    GdkRGBA c = {
        conf_get_int_int(conf, CONF_colours, slot) / 255.0,
        conf_get_int_int(conf, CONF_colours, slot + 1) / 255.0,
        conf_get_int_int(conf, CONF_colours, slot + 2) / 255.0, 1
    };

    gtk_color_chooser_set_use_alpha(GTK_COLOR_CHOOSER(d), FALSE);
    gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(d), &c);
    g_object_set(d, "show-editor", TRUE, NULL);
    r = rhino_run_dialog(d);
    if (r == GTK_RESPONSE_OK) {
        gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(d), &c);
        conf_set_int_int(conf, CONF_colours, slot, c.red * 255 + 0.5);
        conf_set_int_int(conf, CONF_colours, slot + 1, c.green * 255 + 0.5);
        conf_set_int_int(conf, CONF_colours, slot + 2, c.blue * 255 + 0.5);
        show_swatch(GTK_WIDGET(w), conf);
    }
    if (r != GTK_RESPONSE_NONE)
        gtk_widget_destroy(d);
}

static void copy_item(Conf *to, Conf *from, const SettingItem *si)
{
    switch (si->type) {
      case ST_TOGGLE:
        conf_set_bool(to, si->conf_key, conf_get_bool(from, si->conf_key));
        break;
      case ST_CHOICE:
      case ST_INT:
        conf_set_int(to, si->conf_key, conf_get_int(from, si->conf_key));
        break;
      case ST_STR:
      case ST_PASS:
        conf_set_str(to, si->conf_key,
                     conf_get_str_ambi(from, si->conf_key, NULL));
        break;
      case ST_FILE:
      case ST_SAVE:
        conf_set_filename(to, si->conf_key,
                          conf_get_filename(from, si->conf_key));
        break;
      case ST_FONT:
        conf_set_fontspec(to, si->conf_key,
                          conf_get_fontspec(from, si->conf_key));
        break;
      case ST_COLOUR:
        for (int i = 0; i < 3; i++)
            conf_set_int_int(to, CONF_colours, si->conf_key * 3 + i,
                             conf_get_int_int(from, CONF_colours,
                                              si->conf_key * 3 + i));
        break;
      case ST_BUTTON:
        break;
    }
}

static void restore_view(GtkMenuItem *w, gpointer data)
{
    RhinoConfig *rc = data;
    int view = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "view"));
    Conf *def = conf_new();

    load_open_settings(NULL, def);
    for (int v = 0; v < RHINO_SETTINGS_COUNT; v++) {
        if (view >= 0 && v != view)
            continue;
        for (const SettingCard *c = views[v].cards;
             c < views[v].cards + MAX_CARDS && c->title; c++)
            for (const SettingItem *si = c->items; si->label; si++)
                copy_item(rc->conf, def, si);
    }
    conf_free(def);
    rhino_config_show(rc, RHINO_SETTINGS_ADVANCED);
}

static void restore_menu(GtkButton *button, gpointer rc)
{
    GtkWidget *menu = gtk_menu_new();

    for (int i = -1; i < RHINO_SETTINGS_COUNT; i++) {
        GtkWidget *w = gtk_menu_item_new_with_label(
            i < 0 ? "All pages" : views[i].title);
        g_object_set_data(G_OBJECT(w), "view", GINT_TO_POINTER(i));
        g_signal_connect(w, "activate", G_CALLBACK(restore_view), rc);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), w);
        if (i < 0)
            gtk_menu_shell_append(GTK_MENU_SHELL(menu),
                                  gtk_separator_menu_item_new());
    }
    gtk_widget_show_all(menu);
    gtk_menu_attach_to_widget(GTK_MENU(menu), GTK_WIDGET(button), NULL);
    gtk_menu_popup_at_widget(GTK_MENU(menu), GTK_WIDGET(button),
                             GDK_GRAVITY_SOUTH_WEST, GDK_GRAVITY_NORTH_WEST,
                             NULL);
}

static GtkWidget *control(RhinoConfig *rc, const SettingItem *si,
                          GtkWidget *w, const char *signal, GCallback cb)
{
    g_object_set_data(G_OBJECT(w), "item", (gpointer)si);
    gtk_widget_set_valign(w, GTK_ALIGN_CENTER);
    if (signal)
        g_signal_connect(w, signal, cb, rc->conf);
    return w;
}

static GtkWidget *text_entry(RhinoConfig *rc, const SettingItem *si,
                             const char *text, int width)
{
    GtkWidget *w = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(w), text);
    gtk_entry_set_width_chars(GTK_ENTRY(w), 5);
    gtk_widget_set_size_request(w, width, -1);
    return control(rc, si, w, "changed", G_CALLBACK(edited));
}

static void add_controls(RhinoConfig *rc, const SettingItem *si,
                         GtkWidget *box)
{
    GtkWidget *w, *first = NULL;
    char *text;

    switch (si->type) {
      case ST_TOGGLE:
        w = gtk_toggle_button_new_with_label("OFF");
        gtk_style_context_add_class(gtk_widget_get_style_context(w), "pill");
        gtk_style_context_add_class(gtk_widget_get_style_context(w),
                                    "toggle");
        control(rc, si, w, "toggled", G_CALLBACK(toggled));
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w), conf_get_bool(
                                         rc->conf, si->conf_key));
        gtk_box_pack_end(GTK_BOX(box), w, FALSE, FALSE, 0);
        break;
      case ST_CHOICE:
        for (int i = 0; i < MAX_OPTS && si->opt_labels[i]; i++) {
            w = gtk_radio_button_new_with_label_from_widget(
                (GtkRadioButton *)first, si->opt_labels[i]);
            if (!first) {
                /* an extra hidden button, so nothing looks selected if the
                 * saved value isn't one of ours */
                first = w;
                w = gtk_radio_button_new_with_label_from_widget(
                    GTK_RADIO_BUTTON(first), si->opt_labels[i]);
                g_object_set_data_full(G_OBJECT(box), "none",
                                       g_object_ref_sink(first),
                                       g_object_unref);
            }
            gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(w), FALSE);
            gtk_style_context_add_class(gtk_widget_get_style_context(w),
                                        "pill");
            g_object_set_data(G_OBJECT(w), "value",
                              GINT_TO_POINTER(si->opt_values[i]));
            if (conf_get_int(rc->conf, si->conf_key) == si->opt_values[i])
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w), TRUE);
            control(rc, si, w, "toggled", G_CALLBACK(chosen));
            gtk_box_pack_start(GTK_BOX(box), w, FALSE, FALSE, 0);
        }
        break;
      case ST_INT:
        text = dupprintf("%d", conf_get_int(rc->conf, si->conf_key));
        w = text_entry(rc, si, text, 80);
        sfree(text);
        g_signal_connect(w, "insert-text", G_CALLBACK(digits_only), NULL);
        gtk_box_pack_end(GTK_BOX(box), w, FALSE, FALSE, 0);
        break;
      case ST_STR:
      case ST_PASS:
        w = text_entry(rc, si, conf_get_str_ambi(
                           rc->conf, si->conf_key, NULL), 260);
        if (si->type == ST_PASS) {
            gtk_entry_set_visibility(GTK_ENTRY(w), FALSE);
            gtk_entry_set_input_purpose(GTK_ENTRY(w),
                                        GTK_INPUT_PURPOSE_PASSWORD);
        }
        gtk_box_pack_start(GTK_BOX(box), w, FALSE, FALSE, 0);
        break;
      case ST_FILE:
      case ST_SAVE:
        w = text_entry(rc, si, filename_to_str(
                           conf_get_filename(rc->conf, si->conf_key)), 222);
        gtk_box_pack_start(GTK_BOX(box), w, FALSE, FALSE, 0);
        first = rhino_button("...", "browse");
        gtk_widget_set_valign(first, GTK_ALIGN_CENTER);
        g_signal_connect(first, "clicked", G_CALLBACK(browse), w);
        gtk_box_pack_start(GTK_BOX(box), first, FALSE, FALSE, 0);
        break;
      case ST_FONT:
        w = text_entry(rc, si, font_name(rc->conf, si->conf_key), 198);
        g_signal_handlers_disconnect_by_func(w, edited, rc->conf);
        gtk_editable_set_editable(GTK_EDITABLE(w), FALSE);
        gtk_box_pack_start(GTK_BOX(box), w, FALSE, FALSE, 0);
        first = rhino_button("Choose...", "browse");
        g_object_set_data(G_OBJECT(first), "entry", w);
        control(rc, si, first, "clicked", G_CALLBACK(choose_font));
        gtk_box_pack_start(GTK_BOX(box), first, FALSE, FALSE, 0);
        break;
      case ST_COLOUR:
        w = control(rc, si, rhino_button("", "swatch"), "clicked",
                    G_CALLBACK(choose_colour));
        show_swatch(w, rc->conf);
        gtk_box_pack_end(GTK_BOX(box), w, FALSE, FALSE, 0);
        break;
      case ST_BUTTON:
        w = control(rc, si, rhino_button(si->label, "dim"), NULL, NULL);
        gtk_widget_set_size_request(w, 160, -1);
        g_signal_connect(w, "clicked", G_CALLBACK(restore_menu), rc);
        gtk_box_pack_end(GTK_BOX(box), w, FALSE, FALSE, 0);
        break;
    }
}

GtkWidget *rhino_settings_new(RhinoConfig *rc, int view)
{
    const SettingsView *v = &views[view];
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *cards = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *w;

    gtk_style_context_add_class(gtk_widget_get_style_context(page),
                                "settings");
    w = rhino_label(v->title, "title");
    g_object_set(w, "margin-start", 28, "margin-top", 22, NULL);
    gtk_box_pack_start(GTK_BOX(page), w, FALSE, FALSE, 0);
    w = rhino_label(v->subtitle, "small");
    g_object_set(w, "margin-start", 28, "margin-top", 6, "margin-bottom", 9,
                 NULL);
    gtk_box_pack_start(GTK_BOX(page), w, FALSE, FALSE, 0);

    g_object_set(cards, "margin-start", 24, "margin-end", 24,
                 "margin-bottom", 12, NULL);
    gtk_container_add(GTK_CONTAINER(scroll), cards);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(scroll),
                                              FALSE);
    gtk_box_pack_start(GTK_BOX(page), scroll, TRUE, TRUE, 0);

    for (const SettingCard *c = v->cards;
         c < v->cards + MAX_CARDS && c->title; c++) {
        GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_style_context_add_class(gtk_widget_get_style_context(card),
                                    "card");
        w = rhino_label(c->title, "caption");
        gtk_widget_set_margin_bottom(w, 6);
        gtk_box_pack_start(GTK_BOX(card), w, FALSE, FALSE, 0);
        for (const SettingItem *si = c->items; si->label; si++) {
            GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
            gtk_widget_set_size_request(row, -1, 32);
            w = rhino_label(si->type == ST_BUTTON ? "" : si->label, NULL);
            gtk_widget_set_size_request(w, 158, -1);
            gtk_box_pack_start(GTK_BOX(row), w, FALSE, FALSE, 0);
            add_controls(rc, si, row);
            gtk_box_pack_start(GTK_BOX(card), row, FALSE, FALSE, 0);
            if (si->desc)
                gtk_box_pack_start(GTK_BOX(card),
                                   rhino_label(si->desc, "small"),
                                   FALSE, FALSE, 0);
        }
        gtk_box_pack_start(GTK_BOX(cards), card, FALSE, FALSE, 0);
    }

    w = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(w), "footer");
    gtk_widget_set_size_request(w, -1, 24);
    scroll = rhino_label(rc->midsession ? "Click APPLY to use the changes" :
                         "Changes apply on next connect", NULL);
    gtk_widget_set_margin_start(scroll, 16);
    gtk_box_pack_start(GTK_BOX(w), scroll, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(page), w, FALSE, FALSE, 0);
    return page;
}
