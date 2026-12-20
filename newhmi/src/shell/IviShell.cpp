// IVI code copied from tools-src/qmlrun/main.cpp (notes/qmlrun-build.md, "Window visibility").
#include "IviShell.h"
#include "../common/Log.h"
#include <QtGui/qguiapplication.h>
#include <QtGui/qregion.h>
#include <QtGui/qwindow.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifndef NACHMI_NO_IVI
#include <QtGui/qplatformnativeinterface.h>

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
extern const struct wl_interface wl_ivi_interface; // register_surface(o wl_surface, s id): tools-src/wl-ivi/wl-ivi-protocol.h
// the vendor IVI shell (what SurfaceManager uses to place windows; notes/projection.md "IVI shell")
extern const struct wl_interface wl_ivi_shell_interface;
extern const struct wl_interface wl_ivi_animation_group_interface;
int wl_display_dispatch_queue_pending(wl_display *display, wl_event_queue *queue);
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
#include "../../../tools-src/wl-ivi/wl-ivi-protocol.h"

static wl_proxy *s_ivi;
static wl_proxy *s_shell;
static wl_display *s_display;
static wl_event_queue *s_queue;

static void onShellSurfaceRegistered(void *shell, wl_proxy *, const char *name)
{
    static_cast<IviShell *>(shell)->onSurfaceRegistered(name);
}
static void onShellSurfaceDeregistered(void *shell, wl_proxy *, const char *name)
{
    static_cast<IviShell *>(shell)->onSurfaceDeregistered(name);
}

static void onGlobal(void *shell, wl_proxy *registry, uint32_t name, const char *iface, uint32_t version)
{
    fprintf(stderr, "IVI: global %s v%u\n", iface, version);
    if (!s_ivi && strcmp(iface, wl_ivi_interface.name) == 0)
        s_ivi = wl_proxy_marshal_constructor(registry, 0 /* bind */, &wl_ivi_interface,
                                             name, wl_ivi_interface.name, 1u, (void *)0);
    if (!s_shell && strcmp(iface, wl_ivi_shell_interface.name) == 0) {
        s_shell = wl_proxy_marshal_constructor(registry, 0 /* bind */, &wl_ivi_shell_interface,
                                               name, wl_ivi_shell_interface.name, 1u, (void *)0);
        static void (*shellListener[])(void) = { (void (*)(void))onShellSurfaceRegistered,
                                                 (void (*)(void))onShellSurfaceDeregistered };
        wl_proxy_add_listener(s_shell, shellListener, shell);
    }
}

static void onGlobalRemove(void *, wl_proxy *, uint32_t) {}

static void registerIvi(IviShell *shell, QWindow *window, const QByteArray &id)
{
    QPlatformNativeInterface *ni = QGuiApplication::platformNativeInterface();
    wl_display *display = ni ? static_cast<wl_display *>(ni->nativeResourceForIntegration("display")) : 0;
    wl_proxy *surface = (ni && window) ? static_cast<wl_proxy *>(ni->nativeResourceForWindow("surface", window)) : 0;
    if (!display || !surface) {
        fprintf(stderr, "IVI: no wayland display/surface (display=%p surface=%p)\n", (void *)display, (void *)surface);
        return;
    }
    static QList<wl_proxy *> registered;  // a window shown again keeps its surface: register only a new one
    if (registered.contains(surface))
        return;
    registered << surface;
    // Once: a private queue so Qt's own dispatching never sees our registry events; the shell's events stay on it
    // (dispatched by IviShell's timer). (Before 2026-11-06 a new queue per registration left the shell's events on
    // the first one, undispatched.)
    if (!s_queue) {
        wl_event_queue *queue = wl_display_create_queue(display);
        s_display = display;
        s_queue = queue;
        wl_proxy *registry = wl_proxy_marshal_constructor(reinterpret_cast<wl_proxy *>(display), 1 /* get_registry */,
                                                          &wl_registry_interface, (void *)0);
        wl_proxy_set_queue(registry, queue);
        static void (*listener[])(void) = { (void (*)(void))onGlobal, (void (*)(void))onGlobalRemove };
        wl_proxy_add_listener(registry, listener, shell);
        wl_display_roundtrip_queue(display, queue);
        wl_proxy_destroy(registry);
    }
    if (s_ivi) {
        wl_proxy_marshal(s_ivi, 0 /* register_surface */, surface, id.constData());
        wl_display_flush(display);
        fprintf(stderr, "IVI: registered surface as '%s'\n", id.constData());
    } else {
        fprintf(stderr, "IVI: compositor offers no %s global\n", wl_ivi_interface.name);
    }
}
#endif

IviShell::IviShell()
{
#ifndef NACHMI_NO_IVI
    connect(&dispatchTimer, &QTimer::timeout, []() {
        if (s_display && s_queue)
            wl_display_dispatch_queue_pending(s_display, s_queue);
    });
    dispatchTimer.start(100);
#endif
}

bool IviShell::available() const
{
    if (qEnvironmentVariableIsSet("NACHMI_OPAQUE"))
        return false;  // no alpha: a window over ours would hide it
#ifdef NACHMI_NO_IVI
    return qEnvironmentVariableIsSet("NACHMI_FX_WINDOWS");  // laptop: open them as plain windows, to try them
#else
    return QGuiApplication::platformName() == "wayland";
#endif
}

void IviShell::showWindow(QWindow *window, const QByteArray &id)
{
    windows.prepend(Placed{ id, 0, 0, window->width(), window->height(), 10 });
    // QQuickWindow's signal, by name (no Qt Quick headers: they need GL headers the car build lacks); it comes from
    // the render thread, so queued
    connect(window, SIGNAL(frameSwapped()), this, SLOT(onFrameSwapped()), Qt::QueuedConnection);
#ifdef NACHMI_NO_IVI
    Q_UNUSED(id);
    // fixed at the panel size (main.qml), like the car's screen
    window->setMinimumSize(window->size());
    window->setMaximumSize(window->size());
    window->show();
#else
    window->showFullScreen();
    if (QGuiApplication::platformName() == "wayland")
        registerIvi(this, window, id);
#endif
}

// One animation group with immediate (time 0) steps, as the vendor's ZoneManagement does (setPosition/setSize:
// animate_cubicbezier2d property 0 / 6, a straight curve to (x, y); setZOrder/setOpacity: animate_scalar property
// 1 / 2). Values are wl_fixed (24.8).
void IviShell::place(const char *name, int x, int y, int w, int h, int z, bool visible)
{
    animate(name, x, y, w, h, z, visible ? 1 : 0);
}

void IviShell::raise(const char *name, int z, bool visible)
{
    animate(name, 0, 0, 0, 0, z, visible ? 1 : 0, false);
}

// shown: 1 position, size, z-order, opacity 1; 0 opacity 0; -1 position and size only. geometry false: no position
// and size (the surface keeps its own).
void IviShell::animate(const char *name, int x, int y, int w, int h, int z, int shown, bool geometry)
{
    bool visible = shown != 0;
#ifdef NACHMI_NO_IVI
    Q_UNUSED(name); Q_UNUSED(x); Q_UNUSED(y); Q_UNUSED(w); Q_UNUSED(h); Q_UNUSED(z); Q_UNUSED(visible);
    Q_UNUSED(geometry);
#else
    if (!s_shell) {
        fprintf(stderr, "IVI: no wl_ivi_shell, cannot place %s\n", name);
        return;
    }
    static wl_proxy *group = 0;  // the previous group lives until the next placement
    if (group) {
        wl_proxy_marshal(group, 3 /* destroy */);
        wl_proxy_destroy(group);
    }
    group = wl_proxy_marshal_constructor(s_shell, 0 /* create_animation_group */, &wl_ivi_animation_group_interface, (void *)0);
    wl_proxy_set_queue(group, s_queue);
    auto bezier = [&](uint32_t prop, int a, int b) {
        int fa = a * 256, fb = b * 256;
        wl_proxy_marshal(group, 6 /* animate_cubicbezier2d */, name, prop, 0u, 0u,
                         fa / 3, fb / 3, 2 * (fa / 3), 2 * (fb / 3), fa, fb, 0u, 0u);
    };
    if (visible) {
        if (geometry) {
            bezier(0 /* position */, x, y);
            bezier(6 /* size */, w, h);
        }
        if (shown > 0)
            wl_proxy_marshal(group, 5 /* animate_scalar */, name, 1u /* z-order */, 0u, 0u, z * 256, 0u, 0u);
    }
    if (shown >= 0)
        wl_proxy_marshal(group, 5 /* animate_scalar */, name, 2u /* opacity */, 0u, 0u, visible ? 256 : 0, 0u, 0u);
    wl_proxy_marshal(group, 0 /* start */);
    wl_display_flush(s_display);
    if (geometry)
        fprintf(stderr, "IVI: %s at %d,%d %dx%d z %d %s\n", name, x, y, w, h, z,
                shown > 0 ? "shown" : shown == 0 ? "hidden" : "moved");
    else
        fprintf(stderr, "IVI: %s z %d %s\n", name, z, visible ? "shown" : "hidden");
#endif
}

void IviShell::addWindow(QObject *object, const QString &name, int x, int y, int z)
{
    QWindow *window = qobject_cast<QWindow *>(object);
    if (!window)
        return;
    const QByteArray id = name.toLatin1();
    windows << Placed{ id, x, y, window->width(), window->height(), z };
    // Gone before the main window and the QML engine: left to the engine's teardown, Qt Quick's threaded render loop
    // hung at quit on the laptop (offscreen platform), and "Restore factory HMI" needs us to exit.
    if (added.isEmpty())
        connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() {
            for (const QPointer<QWindow> &w : added)
                if (w) {
                    w->hide();
                    delete w.data();
                }
        });
    added << window;
    window->setTransientParent(nullptr);  // QML makes a Window inside ours its transient: a top-level of its own here
#ifdef NACHMI_NO_IVI
    window->setPosition(x, y);
    window->show();
#else
    window->setFlags(window->flags() | Qt::FramelessWindowHint | Qt::WindowTransparentForInput);
    window->setPosition(4000 + 1000 * (windows.size() - 1), 0);  // out of every touch point in Qt's coordinates
    window->setMask(QRegion(0, 0, 1, 1));
    window->show();
    if (QGuiApplication::platformName() == "wayland")
        registerIvi(this, window, id);
    animate(id.constData(), 0, 0, 0, 0, z, 0, false);  // hidden until show()
#endif
}

void IviShell::show(const QString &name, bool visible)
{
    for (const Placed &p : windows)
        if (p.id == name.toLatin1()) {
            if (visible)
                place(p.id.constData(), p.x, p.y, p.w, p.h, p.z, true);
            else
                raise(p.id.constData(), p.z, false);
        }
}

void IviShell::offset(int dx, int dy)
{
#ifdef NACHMI_NO_IVI
    Q_UNUSED(dx); Q_UNUSED(dy);
#else
    if (!s_shell || windows.isEmpty())
        return;
    static wl_proxy *group = 0;  // as in animate(): the previous group lives until the next step
    if (group) {
        wl_proxy_marshal(group, 3 /* destroy */);
        wl_proxy_destroy(group);
    }
    group = wl_proxy_marshal_constructor(s_shell, 0 /* create_animation_group */, &wl_ivi_animation_group_interface, (void *)0);
    wl_proxy_set_queue(group, s_queue);
    for (const Placed &p : windows) {
        const int fa = (p.x + dx) * 256, fb = (p.y + dy) * 256;
        wl_proxy_marshal(group, 6 /* animate_cubicbezier2d */, p.id.constData(), 0u /* position */, 0u, 0u,
                         fa / 3, fb / 3, 2 * (fa / 3), 2 * (fb / 3), fa, fb, 0u, 0u);
    }
    wl_proxy_marshal(group, 0 /* start */);
    wl_display_flush(s_display);
#endif
}

void IviShell::onFrameSwapped()
{
    if (framed)
        return;
    framed = true;
    fprintf(stderr, "%s first frame\n", qPrintable(stamp()));
    emit firstFrame();
}

void IviShell::onSurfaceRegistered(const char *name)
{
    fprintf(stderr, "IVI: surface registered: %s\n", name);
    emit surfaceRegistered(QString::fromLatin1(name));
}

void IviShell::onSurfaceDeregistered(const char *name)
{
    fprintf(stderr, "IVI: surface deregistered: %s\n", name);
    emit surfaceDeregistered(QString::fromLatin1(name));
}
