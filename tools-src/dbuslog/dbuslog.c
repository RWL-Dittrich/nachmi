/* dbuslog - minimal dbus-monitor for the unit (it has none): eavesdrops on the system bus and prints one line
 * per message: time, type, sender -> destination, path, interface.member, serials, arguments.
 * The vendor bus policy allows eavesdropping (/etc/dbus-1/system.d.open/punch.conf). Read-only: it never sends
 * anything but AddMatch, and claims every message so libdbus sends no error replies for calls not meant for us.
 *
 * usage: dbuslog [--session] [match rule ...]     default: everything ("eavesdrop=true" per message type)
 * notes/projection.md, scripts/unit/aarecon.cmd */
#include <dbus/dbus.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

static void print_iter(DBusMessageIter *it, int depth)
{
    int first = 1;
    do {
        int t = dbus_message_iter_get_arg_type(it);
        if (t == DBUS_TYPE_INVALID)
            break;
        if (!first)
            fputc(',', stdout);
        first = 0;
        switch (t) {
        case DBUS_TYPE_STRING: case DBUS_TYPE_OBJECT_PATH: case DBUS_TYPE_SIGNATURE: {
            const char *s;
            dbus_message_iter_get_basic(it, &s);
            printf("\"%s\"", s);
            break;
        }
        case DBUS_TYPE_BOOLEAN: { dbus_bool_t v; dbus_message_iter_get_basic(it, &v); printf(v ? "true" : "false"); break; }
        case DBUS_TYPE_BYTE: { unsigned char v; dbus_message_iter_get_basic(it, &v); printf("%u", v); break; }
        case DBUS_TYPE_INT16: { int16_t v; dbus_message_iter_get_basic(it, &v); printf("%d", v); break; }
        case DBUS_TYPE_UINT16: { uint16_t v; dbus_message_iter_get_basic(it, &v); printf("%u", v); break; }
        case DBUS_TYPE_INT32: { int32_t v; dbus_message_iter_get_basic(it, &v); printf("%d", v); break; }
        case DBUS_TYPE_UINT32: { uint32_t v; dbus_message_iter_get_basic(it, &v); printf("%u", v); break; }
        /* own 64-bit types: the host's dbus-arch-deps.h would make dbus_int64_t a 32-bit long on ARM */
        case DBUS_TYPE_INT64: { int64_t v; dbus_message_iter_get_basic(it, &v); printf("%lld", (long long)v); break; }
        case DBUS_TYPE_UINT64: { uint64_t v; dbus_message_iter_get_basic(it, &v); printf("%llu", (unsigned long long)v); break; }
        case DBUS_TYPE_DOUBLE: { double v; dbus_message_iter_get_basic(it, &v); printf("%g", v); break; }
        case DBUS_TYPE_UNIX_FD: printf("fd"); break;
        case DBUS_TYPE_ARRAY: {
            DBusMessageIter sub;
            dbus_message_iter_recurse(it, &sub);
            if (dbus_message_iter_get_element_type(it) == DBUS_TYPE_BYTE) {  /* byte arrays as hex */
                const unsigned char *b;
                int n;
                dbus_message_iter_get_fixed_array(&sub, &b, &n);
                printf("0x");
                for (int i = 0; i < n && i < 256; ++i)
                    printf("%02x", b[i]);
                if (n > 256)
                    printf("...(%d)", n);
                break;
            }
            fputc('[', stdout);
            if (depth < 16)
                print_iter(&sub, depth + 1);
            fputc(']', stdout);
            break;
        }
        case DBUS_TYPE_STRUCT: case DBUS_TYPE_DICT_ENTRY: case DBUS_TYPE_VARIANT: {
            DBusMessageIter sub;
            dbus_message_iter_recurse(it, &sub);
            fputs(t == DBUS_TYPE_STRUCT ? "(" : t == DBUS_TYPE_VARIANT ? "<" : "{", stdout);
            if (depth < 16)
                print_iter(&sub, depth + 1);
            fputs(t == DBUS_TYPE_STRUCT ? ")" : t == DBUS_TYPE_VARIANT ? ">" : "}", stdout);
            break;
        }
        default: printf("?%c", t);
        }
    } while (dbus_message_iter_next(it));
}

static DBusHandlerResult on_message(DBusConnection *c, DBusMessage *m, void *data)
{
    (void)c; (void)data;
    static const char *types[] = { "?", "call", "return", "error", "signal" };
    struct timeval tv;
    gettimeofday(&tv, 0);
    struct tm tm;
    localtime_r(&tv.tv_sec, &tm);
    int t = dbus_message_get_type(m);
    const char *s = dbus_message_get_sender(m), *d = dbus_message_get_destination(m);
    const char *p = dbus_message_get_path(m), *i = dbus_message_get_interface(m), *mem = dbus_message_get_member(m);
    const char *e = dbus_message_get_error_name(m);
    printf("%02d:%02d:%02d.%03d %s %s>%s %s %s.%s #%u", tm.tm_hour, tm.tm_min, tm.tm_sec, (int)(tv.tv_usec / 1000),
           types[t >= 1 && t <= 4 ? t : 0], s ? s : "-", d ? d : "-", p ? p : "-", i ? i : "-", mem ? mem : (e ? e : "-"),
           dbus_message_get_serial(m));
    if (dbus_message_get_reply_serial(m))
        printf(" re#%u", dbus_message_get_reply_serial(m));
    DBusMessageIter it;
    if (dbus_message_iter_init(m, &it)) {
        fputc(' ', stdout);
        print_iter(&it, 0);
    }
    fputc('\n', stdout);
    if (t == DBUS_MESSAGE_TYPE_SIGNAL && i && !strcmp(i, DBUS_INTERFACE_LOCAL) && mem && !strcmp(mem, "Disconnected"))
        return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    return DBUS_HANDLER_RESULT_HANDLED;
}

int main(int argc, char **argv)
{
    DBusError err;
    dbus_error_init(&err);
    int a = 1, session = argc > 1 && !strcmp(argv[1], "--session");
    a += session;
    DBusConnection *c = dbus_bus_get(session ? DBUS_BUS_SESSION : DBUS_BUS_SYSTEM, &err);
    if (!c) {
        fprintf(stderr, "dbuslog: %s\n", err.message);
        return 1;
    }
    setvbuf(stdout, 0, _IOLBF, 0);
    static const char *all[] = { "eavesdrop=true,type='method_call'", "eavesdrop=true,type='method_return'",
                                 "eavesdrop=true,type='error'", "eavesdrop=true,type='signal'" };
    int n = argc > a ? argc - a : 4;
    for (int k = 0; k < n; ++k) {
        const char *rule = argc > a ? argv[a + k] : all[k];
        dbus_bus_add_match(c, rule, &err);
        if (dbus_error_is_set(&err)) {
            fprintf(stderr, "dbuslog: match '%s': %s\n", rule, err.message);
            return 1;
        }
        fprintf(stderr, "dbuslog: watching %s\n", rule);
    }
    dbus_connection_add_filter(c, on_message, 0, 0);
    dbus_connection_set_exit_on_disconnect(c, TRUE);
    while (dbus_connection_read_write_dispatch(c, -1))
        ;
    return 0;
}
