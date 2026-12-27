#include "rhinossh.h"
#include "terminal.h"

#define DEFAULT_REGEX                                                   \
    "(?:https?|ftps?|ssh)://[^\\s<>\"'`{}|\\\\^]*[^\\s<>\"'`{}|\\\\^.,;:!?()\\[\\]]" \
    "|mailto:[\\w.+-]+@[\\w-]+(?:\\.[\\w-]+)+"

typedef struct {
    int start, end;                    /* cells, counted from the top left */
    char *url;
} Link;

static GArray *links;
static GRegex *regex;
static char *regex_src;
static int cols, hover = -1;

static void clear_link(gpointer p)
{
    g_free(((Link *)p)->url);
}

static void compile(Conf *conf)
{
    const char *src = conf_get_int(conf, CONF_url_defregex) ? DEFAULT_REGEX :
        conf_get_str(conf, CONF_url_regex);

    if (!g_strcmp0(src, regex_src))
        return;
    g_free(regex_src);
    regex_src = g_strdup(src);
    if (regex)
        g_regex_unref(regex);
    regex = *src ? g_regex_new(src, G_REGEX_OPTIMIZE, 0, NULL) : NULL;
}

/* one character per cell. Returns true if the line wraps on to the next. */
static bool line_text(Terminal *term, int y, wchar_t *out)
{
    termline *line = term_get_line(term, y + term->disptop);
    bool wrapped = line->lattr & LATTR_WRAPPED;

    for (int x = 0; x < term->cols; x++) {
        unsigned long uc = line->chars[x].chr;
        switch (uc & CSET_MASK) {
          case CSET_LINEDRW:
            uc = term->ucsdata->unitab_xterm[uc & 0xFF];
            break;
          case CSET_ASCII:
            uc = term->ucsdata->unitab_line[uc & 0xFF];
            break;
          case CSET_SCOACS:
            uc = term->ucsdata->unitab_scoacs[uc & 0xFF];
            break;
        }
        out[x] = uc == UCSWIDE || DIRECT_FONT(uc) ? 0 : uc;
    }
    term_release_line(line);
    return wrapped;
}

/* called with the text of a whole wrapped line */
static void match_line(const char *text, GArray *cell)
{
    GMatchInfo *m;

    g_regex_match(regex, text, 0, &m);
    while (g_match_info_matches(m)) {
        int s, e;
        if (g_match_info_fetch_pos(m, 0, &s, &e) && e > s) {
            Link l = { g_array_index(cell, int, s),
                       g_array_index(cell, int, e - 1) + 1,
                       g_strndup(text + s, e - s) };
            g_array_append_val(links, l);
        }
        if (!g_match_info_next(m, NULL))
            break;
    }
    g_match_info_free(m);
}

void rhino_find_urls(Terminal *term)
{
    wchar_t *row = snewn(term->cols, wchar_t);
    GString *text = g_string_new(NULL);
    GArray *cell = g_array_new(FALSE, FALSE, sizeof(int));

    if (!links) {
        links = g_array_new(FALSE, FALSE, sizeof(Link));
        g_array_set_clear_func(links, clear_link);
    }
    g_array_set_size(links, 0);
    cols = term->cols;
    compile(term->conf);

    for (int y = 0; regex && y < term->rows; y++) {
        bool wrapped = line_text(term, y, row);
        for (int x = 0; x < cols; x++) {
            char buf[6];
            int n = row[x] ? g_unichar_to_utf8(row[x], buf) : 0;
            int pos = y * cols + x;
            g_string_append_len(text, buf, n);
            while (n-- > 0)
                g_array_append_val(cell, pos);
        }
        if (!wrapped || y == term->rows - 1) {
            match_line(text->str, cell);
            g_string_truncate(text, 0);
            g_array_set_size(cell, 0);
        }
    }
    g_array_free(cell, TRUE);
    g_string_free(text, TRUE);
    sfree(row);
}

static Link *link_at(int pos)
{
    for (int i = 0; links && pos >= 0 && i < links->len; i++) {
        Link *l = &g_array_index(links, Link, i);
        if (pos >= l->start && pos < l->end)
            return l;
    }
    return NULL;
}

const char *rhino_url_at(Terminal *term, int x, int y)
{
    Link *l = x >= 0 && x < cols ? link_at(y * cols + x) : NULL;
    return l ? l->url : NULL;
}

bool rhino_url_underlined(Terminal *term, int x, int y)
{
    int mode = conf_get_int(term->conf, CONF_url_underline);
    Link *l = mode == 2 ? NULL : link_at(y * cols + x);

    return l && (mode == 0 || (hover >= l->start && hover < l->end));
}

/* returns true if the pointer is on a link */
bool rhino_url_hover(Terminal *term, int x, int y)
{
    int pos = x >= 0 && x < cols && y >= 0 ? y * cols + x : -1;
    Link *l = link_at(pos), *old = link_at(hover);

    hover = l ? pos : -1;
    if (l != old && conf_get_int(term->conf, CONF_url_underline) == 1)
        term_update(term);
    return l != NULL;
}

static bool open_ssh(const char *url)
{
    char *spec = g_uri_unescape_string(url + 6, NULL), *port, *host;
    bool ok = false;

    if (spec) {
        spec[strcspn(spec, "/")] = '\0';
        port = strrchr(spec, ':');
        if (port && port[strspn(port + 1, "0123456789") + 1])
            port = NULL;
        if (port)
            *port++ = '\0';
        host = strrchr(spec, '@');
        host = host ? host + 1 : spec;
        /* nothing from the screen may turn into a command line option */
        ok = *spec && *spec != '-' && *host && *host != '-';
        if (ok)
            fork_and_exec_self(-1, "-ssh", spec, port && *port ? "-P" : NULL,
                               port, NULL);
    }
    g_free(spec);
    return ok;
}

void rhino_open_url(GtkWidget *window, Conf *conf, const char *url)
{
    const char *browser = filename_to_str(
        conf_get_filename(conf, CONF_url_browser));
    GError *err = NULL;

    if (!strncmp(url, "ssh://", 6)) {
        open_ssh(url);
    } else if (!conf_get_int(conf, CONF_url_defbrowser) && *browser) {
        char *argv[] = { (char *)browser, (char *)url, NULL };
        if (*url != '-')
            g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL,
                          NULL, &err);
    } else {
        gtk_show_uri_on_window(GTK_WINDOW(window), url, GDK_CURRENT_TIME,
                               &err);
    }
    if (err) {
        rhino_msgbox(window, err->message, GTK_MESSAGE_ERROR, GTK_BUTTONS_OK);
        g_error_free(err);
    }
}
