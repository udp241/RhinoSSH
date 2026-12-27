#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

#include "putty.h"

#define ADB_MAX_BACKLOG 4096

typedef struct Adb {
    Socket *s;
    size_t bufsize;
    Seat *seat;
    LogContext *logctx;
    Ldisc *ldisc;
    Conf *conf;
    bool failed;
    int replies;                       /* OKAYs we have had so far */
    strbuf *in;

    Plug plug;
    Backend backend;
} Adb;

static void adb_log(Plug *plug, Socket *s, PlugLogType type, SockAddr *addr,
                    int port, const char *error_msg, int error_code)
{
    Adb *adb = container_of(plug, Adb, plug);
    backend_socket_log(adb->seat, adb->logctx, s, type, addr, port, error_msg,
                       error_code, adb->conf, adb->replies == 2);
    if (type == PLUGLOG_CONNECT_SUCCESS)
        seat_set_trust_status(adb->seat, false);
}

static void adb_close(Adb *adb)
{
    if (adb->s) {
        sk_close(adb->s);
        adb->s = NULL;
        seat_notify_remote_exit(adb->seat);
        seat_notify_remote_disconnect(adb->seat);
    }
}

static void adb_closing(Plug *plug, PlugCloseType type, const char *error_msg)
{
    Adb *adb = container_of(plug, Adb, plug);

    adb->failed = type != PLUGCLOSE_NORMAL;
    adb_close(adb);
    if (adb->failed) {
        logevent(adb->logctx, error_msg);
        if (type != PLUGCLOSE_USER_ABORT)
            seat_connection_fatal(adb->seat, "%s", error_msg);
    }
}

static void adb_command(Adb *adb, const char *command)
{
    char *msg = dupprintf("%04x%s", (unsigned)strlen(command), command);
    sk_write(adb->s, msg, strlen(msg));
    sfree(msg);
}

/* replies are OKAY, or FAIL followed by a length and a message */
static void adb_reply(Adb *adb)
{
    unsigned len;

    if (adb->in->len < 4)
        return;
    if (!strncmp(adb->in->s, "OKAY", 4)) {
        if (++adb->replies == 1) {
            adb_command(adb, "shell:");
        } else {
            seat_stdout(adb->seat, adb->in->s + 4, adb->in->len - 4);
            seat_notify_session_started(adb->seat);
            if (adb->ldisc)
                ldisc_check_sendok(adb->ldisc);
        }
        strbuf_clear(adb->in);
    } else if (strncmp(adb->in->s, "FAIL", 4)) {
        adb->failed = true;
        seat_connection_fatal(adb->seat, "Bad response from the adb server");
    } else if (adb->in->len >= 8 && sscanf(adb->in->s + 4, "%4x", &len) == 1 &&
               adb->in->len >= 8 + len) {
        adb->failed = true;
        seat_connection_fatal(adb->seat, "adb failure message: '%.*s'",
                              (int)len, adb->in->s + 8);
    }
}

static void adb_receive(Plug *plug, int urgent, const char *data, size_t len)
{
    Adb *adb = container_of(plug, Adb, plug);

    if (adb->replies == 2) {
        size_t backlog = seat_stdout(adb->seat, data, len);
        sk_set_frozen(adb->s, backlog > ADB_MAX_BACKLOG);
    } else if (!adb->failed) {
        put_data(adb->in, data, len);
        adb_reply(adb);
    }
}

static void adb_sent(Plug *plug, size_t bufsize)
{
    Adb *adb = container_of(plug, Adb, plug);
    adb->bufsize = bufsize;
    seat_sent(adb->seat, bufsize);
}

static const PlugVtable adb_plugvt = {
    .log = adb_log,
    .closing = adb_closing,
    .receive = adb_receive,
    .sent = adb_sent,
};

static char *adb_init(const BackendVtable *vt, Seat *seat,
                      Backend **backend_handle, LogContext *logctx,
                      Conf *conf, const char *host, int port, char **realhost,
                      bool nodelay, bool keepalive)
{
    SockAddr *addr;
    const char *err;
    char *canon, *command;
    Adb *adb = snew(Adb);

    memset(adb, 0, sizeof(Adb));
    adb->plug.vt = &adb_plugvt;
    adb->backend.vt = vt;
    adb->conf = conf_copy(conf);
    adb->in = strbuf_new();
    adb->seat = seat;
    adb->logctx = logctx;
    *backend_handle = &adb->backend;
    *realhost = dupstr(host);

    addr = name_lookup("localhost", port, &canon, conf,
                       conf_get_int(conf, CONF_addressfamily), logctx,
                       "adb server");
    if ((err = sk_addr_error(addr)) != NULL) {
        sk_addr_free(addr);
        return dupstr(err);
    }
    adb->s = new_connection(addr, canon, port < 0 ? 5037 : port, false, true,
                            nodelay, keepalive, &adb->plug, conf, NULL);
    sfree(canon);
    if ((err = sk_socket_error(adb->s)) != NULL)
        return dupstr(err);

    if (!strncmp(host, "transport-", 10))
        command = dupcat("host:", host);
    else if (!strcmp(host, "-a"))
        command = dupstr("host:transport-any");
    else if (!strcmp(host, "-d"))
        command = dupstr("host:transport-usb");
    else if (!strcmp(host, "-e"))
        command = dupstr("host:transport-local");
    else
        command = dupcat("host:transport:", host);
    adb_command(adb, command);
    sfree(command);
    return NULL;
}

static void adb_free(Backend *be)
{
    Adb *adb = container_of(be, Adb, backend);

    if (adb->s)
        sk_close(adb->s);
    conf_free(adb->conf);
    strbuf_free(adb->in);
    sfree(adb);
}

static void adb_reconfig(Backend *be, Conf *conf)
{
}

static void adb_send(Backend *be, const char *buf, size_t len)
{
    Adb *adb = container_of(be, Adb, backend);
    if (adb->s)
        adb->bufsize = sk_write(adb->s, buf, len);
}

static size_t adb_sendbuffer(Backend *be)
{
    return container_of(be, Adb, backend)->bufsize;
}

static void adb_size(Backend *be, int width, int height)
{
}

static void adb_special(Backend *be, SessionSpecialCode code, int arg)
{
}

static const SessionSpecial *adb_get_specials(Backend *be)
{
    return NULL;
}

static bool adb_connected(Backend *be)
{
    return container_of(be, Adb, backend)->s != NULL;
}

static bool adb_sendok(Backend *be)
{
    return container_of(be, Adb, backend)->replies == 2;
}

static void adb_unthrottle(Backend *be, size_t backlog)
{
    Adb *adb = container_of(be, Adb, backend);
    if (adb->s)
        sk_set_frozen(adb->s, backlog > ADB_MAX_BACKLOG);
}

static bool adb_ldisc(Backend *be, int option)
{
    return false;                      /* the device does its own echo */
}

static void adb_provide_ldisc(Backend *be, Ldisc *ldisc)
{
    container_of(be, Adb, backend)->ldisc = ldisc;
}

static int adb_exitcode(Backend *be)
{
    Adb *adb = container_of(be, Adb, backend);
    return adb->s ? -1 : adb->failed ? INT_MAX : 0;
}

static int adb_cfg_info(Backend *be)
{
    return 0;
}

const BackendVtable adb_backend = {
    .init = adb_init,
    .free = adb_free,
    .reconfig = adb_reconfig,
    .send = adb_send,
    .sendbuffer = adb_sendbuffer,
    .size = adb_size,
    .special = adb_special,
    .get_specials = adb_get_specials,
    .connected = adb_connected,
    .exitcode = adb_exitcode,
    .sendok = adb_sendok,
    .ldisc_option_state = adb_ldisc,
    .provide_ldisc = adb_provide_ldisc,
    .unthrottle = adb_unthrottle,
    .cfg_info = adb_cfg_info,
    .id = "adb",
    .displayname_tc = "ADB",
    .displayname_lc = "ADB",
    .protocol = PROT_ADB,
    .default_port = 5037,
};
