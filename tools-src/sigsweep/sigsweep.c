/* sigsweep - which Sensor Framework signals does this car serve, and how do they change while driving? Read-only.
 *
 * Owner, 2026-11-10: "check if the car sends more relevant data you haven't parsed yet". Our HMI polls a fixed list
 * of ids (newhmi/src/car/SensorReader.cpp); this finds all the others. It opens its own peer connection to the
 * Sensor Framework (getSockAddress on the system bus; each address takes one connection, sensorlog.cmd), then:
 *   1. finds every served id in 1..MAX_ID, one call per id: getSignals fails the whole call when one id is not
 *      served and does not say which (car 2026-11-01); halving blocks costs twice the calls when most ids are not
 *      served (emulator: 32574 calls for 16383 ids), so halving is only used to re-check the served list;
 *   2. polls all served ids once a second and prints a line per id whose bytes changed (the first poll: all).
 * Only getSockAddress and getSignals: no setSignals, no registrations.
 *
 * usage: sigsweep [seconds]       default 10800 (3 h); also stops after 20 MB of output (about 4 h of driving at ~5 MB/h)
 * output (stdout): "# ..." comments, then "<uptime s> <HH:MM:SS> <id> <hex bytes>" per change.
 * Built like tools-src/dbuslog (build.sh: unit and laptop). Run by scripts/unit/sweep.persistent.cmd. */
#include <dbus/dbus.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define MAX_ID 16383
#define MAX_BYTES 256
#define MAX_OUT (20L * 1024 * 1024)

static DBusConnection *peer;
static long calls, out_bytes;
static unsigned char *last[MAX_ID + 1];  /* previous bytes per id, [0] = length */

static double uptime(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

static int connect_peer(void)
{
    DBusError e;
    dbus_error_init(&e);
    DBusConnection *sys = dbus_bus_get(DBUS_BUS_SYSTEM, &e);
    if (!sys) {
        printf("# system bus: %s\n", e.message);
        dbus_error_free(&e);
        return 0;
    }
    DBusMessage *m = dbus_message_new_method_call("com.contiautomotive.sensor", "/com/contiautomotive/sensor",
                                                  "com.contiautomotive.sensor.ISensorConnection", "getSockAddress");
    DBusMessage *r = dbus_connection_send_with_reply_and_block(sys, m, 2000, &e);
    dbus_message_unref(m);
    const char *addr = NULL;
    if (!r || !dbus_message_get_args(r, &e, DBUS_TYPE_STRING, &addr, DBUS_TYPE_INVALID)) {
        printf("# getSockAddress: %s\n", e.message ? e.message : "no reply");
        dbus_error_free(&e);
        if (r)
            dbus_message_unref(r);
        return 0;
    }
    if (peer) {
        dbus_connection_close(peer);
        dbus_connection_unref(peer);
    }
    peer = dbus_connection_open_private(addr, &e);
    printf("# peer %s: %s\n", addr, peer ? "ok" : e.message);
    dbus_error_free(&e);
    dbus_message_unref(r);
    return peer != NULL;
}

/* getSignals(ids); the reply (caller unrefs) or NULL when the call failed */
static DBusMessage *get_signals(const int *ids, int n)
{
    DBusMessage *m = dbus_message_new_method_call(NULL, "/com/contiautomotive/sensorserver",
                                                  "com.contiautomotive.sensor.ISensorServer", "getSignals");
    DBusMessageIter it, arr;
    dbus_message_iter_init_append(m, &it);
    dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "i", &arr);
    for (int i = 0; i < n; i++)
        dbus_message_iter_append_basic(&arr, DBUS_TYPE_INT32, &ids[i]);
    dbus_message_iter_close_container(&it, &arr);
    DBusError e;
    dbus_error_init(&e);
    DBusMessage *r = dbus_connection_send_with_reply_and_block(peer, m, 2000, &e);
    dbus_message_unref(m);
    dbus_error_free(&e);
    calls++;
    if (r && strcmp(dbus_message_get_signature(r), "a(iiay)") != 0) {
        dbus_message_unref(r);
        r = NULL;
    }
    return r;
}

/* ids of `ids[0..n)` that getSignals takes, appended to served[*count] (halving a failing block) */
static void probe(const int *ids, int n, int *served, int *count)
{
    DBusMessage *r = get_signals(ids, n);
    if (r) {
        dbus_message_unref(r);
        memcpy(served + *count, ids, n * sizeof(int));
        *count += n;
    } else if (n > 1) {
        probe(ids, n / 2, served, count);
        probe(ids + n / 2, n - n / 2, served, count);
    }
}

static void stamp(char *buf, size_t size)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    struct tm tm;
    localtime_r(&tv.tv_sec, &tm);
    snprintf(buf, size, "%.1f %02d:%02d:%02d", uptime(), tm.tm_hour, tm.tm_min, tm.tm_sec);
}

/* one poll: print every id whose bytes differ from the last poll; 0 if the call failed */
static int poll_once(const int *served, int n)
{
    DBusMessage *r = get_signals(served, n);
    if (!r)
        return 0;
    char ts[48];
    stamp(ts, sizeof ts);
    DBusMessageIter it, arr, st, bytes;
    dbus_message_iter_init(r, &it);
    dbus_message_iter_recurse(&it, &arr);
    while (dbus_message_iter_get_arg_type(&arr) == DBUS_TYPE_STRUCT) {
        int id, status;
        const unsigned char *b = NULL;
        int len = 0;
        dbus_message_iter_recurse(&arr, &st);
        dbus_message_iter_get_basic(&st, &id);
        dbus_message_iter_next(&st);
        dbus_message_iter_get_basic(&st, &status);  /* a time stamp on the car, not a value: ignored */
        dbus_message_iter_next(&st);
        dbus_message_iter_recurse(&st, &bytes);
        dbus_message_iter_get_fixed_array(&bytes, &b, &len);
        if (len > MAX_BYTES - 1)
            len = MAX_BYTES - 1;
        if (id >= 0 && id <= MAX_ID) {
            if (!last[id])
                last[id] = calloc(MAX_BYTES, 1), last[id][0] = 255;  /* 255: never seen (a real length is <= 255) */
            if (last[id][0] != len || memcmp(last[id] + 1, b, len) != 0) {
                last[id][0] = len;
                memcpy(last[id] + 1, b, len);
                int w = printf("%s %d ", ts, id);
                for (int i = 0; i < len; i++)
                    w += printf("%02x", b[i]);
                w += printf("\n");
                out_bytes += w;
            }
        }
        dbus_message_iter_next(&arr);
    }
    dbus_message_unref(r);
    fflush(stdout);
    return 1;
}

int main(int argc, char **argv)
{
    long seconds = argc > 1 ? atol(argv[1]) : 10800;
    setvbuf(stdout, NULL, _IOLBF, 0);
    printf("# sigsweep: up to %ld s, ids 1..%d\n", seconds, MAX_ID);
    double start = uptime();
    while (!connect_peer()) {  /* early in the boot the Sensor Framework may not be up yet */
        if (uptime() - start > 300)
            return 1;
        sleep(5);
    }
    static int all[MAX_ID], served[MAX_ID];
    int n = 0, count = 0;
    for (int id = 1; id <= MAX_ID; id++)
        all[n++] = id;
    double t0 = uptime();
    for (int i = 0; i < n; i++)
        probe(all + i, 1, served, &count);
    printf("# served: %d ids, found with %ld calls in %.1f s:", count, calls, uptime() - t0);
    for (int i = 0; i < count; i++)
        printf(" %d", served[i]);
    printf("\n");
    if (count == 0)
        return 1;
    int fails = 0;
    while (uptime() - start < seconds && out_bytes < MAX_OUT) {
        double next = uptime() + 1;
        if (poll_once(served, count)) {
            fails = 0;
        } else if (++fails >= 3) {  /* an id stopped being served, or the connection went: find them again */
            printf("# poll failed 3 times: reconnecting and checking the %d ids again\n", count);
            if (!connect_peer()) {
                sleep(5);
                continue;
            }
            int again = count;
            count = 0;
            memcpy(all, served, again * sizeof(int));
            probe(all, again, served, &count);
            printf("# served now: %d ids\n", count);
            fails = 0;
        }
        double wait = next - uptime();
        if (wait > 0)
            usleep((useconds_t)(wait * 1e6));
    }
    printf("# done after %.0f s, %ld bytes, %ld calls\n", uptime() - start, out_bytes, calls);
    return 0;
}
