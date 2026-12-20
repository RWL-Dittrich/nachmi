// qmlrun - minimal QML launcher for the unit (the firmware ships no qmlscene).
// Usage: qmlrun [-platform wayland] file.qml   (last argument is the QML file)
// QMLRUN_SWAP_INTERVAL=0 turns off vsync, so frame rates show render cost instead of the display cap.
// QMLRUN_IVI_ID=<id> registers the root window with the compositor's wl_ivi protocol under that id;
// the vendor compositor (ivi plugin) only manages windows registered this way.
#include <QtGui/qguiapplication.h>
#include <QtGui/qsurfaceformat.h>
#include <QtGui/qwindow.h>
#include <QtGui/qplatformnativeinterface.h>
#include <QtQml/qqmlapplicationengine.h>
#include <QtCore/qurl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// libwayland-client 1.x C API, declared here because the host's headers are newer than the unit's library.
extern "C" {
struct wl_display;
struct wl_proxy;
struct wl_event_queue;
struct wl_interface {
    const char *name;
    int version;
    int method_count;
    const void *methods;
    int event_count;
    const void *events;
};
extern const struct wl_interface wl_registry_interface;
extern const struct wl_interface wl_ivi_interface; // register_surface(o wl_surface, s id): wl-ivi-protocol.h
wl_event_queue *wl_display_create_queue(wl_display *display);
int wl_display_roundtrip_queue(wl_display *display, wl_event_queue *queue);
int wl_display_flush(wl_display *display);
void wl_event_queue_destroy(wl_event_queue *queue);
wl_proxy *wl_proxy_marshal_constructor(wl_proxy *proxy, uint32_t opcode, const wl_interface *iface, ...);
void wl_proxy_marshal(wl_proxy *proxy, uint32_t opcode, ...);
int wl_proxy_add_listener(wl_proxy *proxy, void (**implementation)(void), void *data);
void wl_proxy_set_queue(wl_proxy *proxy, wl_event_queue *queue);
void wl_proxy_destroy(wl_proxy *proxy);
}
#include "../wl-ivi/wl-ivi-protocol.h"

static wl_proxy *s_ivi;

static void onGlobal(void *, wl_proxy *registry, uint32_t name, const char *iface, uint32_t version)
{
    fprintf(stderr, "IVI: global %s v%u\n", iface, version);
    if (!s_ivi && strcmp(iface, wl_ivi_interface.name) == 0)
        s_ivi = wl_proxy_marshal_constructor(registry, 0 /* bind */, &wl_ivi_interface,
                                             name, wl_ivi_interface.name, 1u, (void *)0);
}

static void onGlobalRemove(void *, wl_proxy *, uint32_t) {}

static void registerIvi(QWindow *window, const QByteArray &id)
{
    QPlatformNativeInterface *ni = QGuiApplication::platformNativeInterface();
    wl_display *display = ni ? static_cast<wl_display *>(ni->nativeResourceForIntegration("display")) : 0;
    wl_proxy *surface = (ni && window) ? static_cast<wl_proxy *>(ni->nativeResourceForWindow("surface", window)) : 0;
    if (!display || !surface) {
        fprintf(stderr, "IVI: no wayland display/surface (display=%p surface=%p)\n", (void *)display, (void *)surface);
        return;
    }
    // Private queue so Qt's own dispatching never sees our registry events.
    wl_event_queue *queue = wl_display_create_queue(display);
    wl_proxy *registry = wl_proxy_marshal_constructor(reinterpret_cast<wl_proxy *>(display), 1 /* get_registry */,
                                                      &wl_registry_interface, (void *)0);
    wl_proxy_set_queue(registry, queue);
    static void (*listener[])(void) = { (void (*)(void))onGlobal, (void (*)(void))onGlobalRemove };
    wl_proxy_add_listener(registry, listener, 0);
    wl_display_roundtrip_queue(display, queue);
    if (s_ivi) {
        wl_proxy_marshal(s_ivi, 0 /* register_surface */, surface, id.constData());
        wl_display_flush(display);
        fprintf(stderr, "IVI: registered surface as '%s'\n", id.constData());
    } else {
        fprintf(stderr, "IVI: compositor offers no %s global\n", wl_ivi_interface.name);
    }
    wl_proxy_destroy(registry);
}

int main(int argc, char **argv)
{
    if (qEnvironmentVariableIsSet("QMLRUN_SWAP_INTERVAL")) {
        QSurfaceFormat fmt = QSurfaceFormat::defaultFormat();
        fmt.setSwapInterval(qgetenv("QMLRUN_SWAP_INTERVAL").toInt());
        QSurfaceFormat::setDefaultFormat(fmt);
    }
    QGuiApplication app(argc, argv);
    if (argc < 2)
        return 2;
    QQmlApplicationEngine engine(QUrl::fromLocalFile(QString::fromLocal8Bit(argv[argc - 1])));
    if (engine.rootObjects().isEmpty())
        return 1;
    if (qEnvironmentVariableIsSet("QMLRUN_IVI_ID"))
        registerIvi(qobject_cast<QWindow *>(engine.rootObjects().first()), qgetenv("QMLRUN_IVI_ID"));
    return app.exec();
}
