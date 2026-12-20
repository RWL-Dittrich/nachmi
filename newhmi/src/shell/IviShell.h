// The vendor compositor's IVI protocols (notes/qmlrun-build.md "Window visibility", notes/projection.md "IVI shell"):
// wl_ivi registers our window under an id (the compositor only manages windows registered this way), wl_ivi_shell
// places other programs' surfaces by name (what the vendor SurfaceManager does). Without NACHMI_NO_IVI only; on the
// laptop build every call just logs nothing and the window opens normally.
#pragma once
#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>

class QWindow;

class IviShell : public QObject {
    Q_OBJECT
    // QML `ivi`: whether the compositor's shell is there (the car), so separate windows can be placed
    Q_PROPERTY(bool available READ available CONSTANT)
public:
    IviShell();
    bool available() const;

    // Our root window: fullscreen and registered under `id` on the car, fixed at the panel size on the laptop.
    // Emits firstFrame once its first frame is on the screen.
    void showWindow(QWindow *window, const QByteArray &id);

    // Places a foreign surface by its IVI name: position, size, z-order, and opacity 1 (visible) or 0.
    void place(const char *name, int x, int y, int w, int h, int z, bool visible);
    // Only z-order and opacity 1 (visible) or 0, leaving position and size as the surface's owner set them.
    void raise(const char *name, int z, bool visible);

    // A further window of ours (QML Window), e.g. the launch effect's (main.qml): shown, registered under `id`, kept out
    // of touch (Qt sends a touch to the top window whose geometry holds it, and on Wayland Qt does not know where the
    // compositor put a window: so it is moved far off in Qt's coordinates, with a 1 px input mask) and placed at x, y,
    // z by the compositor, hidden (opacity 0) until show().
    Q_INVOKABLE void addWindow(QObject *window, const QString &id, int x, int y, int z);
    // shows or hides (opacity 0) a window added with addWindow
    Q_INVOKABLE void show(const QString &id, bool visible);
    // Moves our main window and every added one by dx, dy from where they belong, in one compositor step: the launch
    // shake without redrawing anything.
    Q_INVOKABLE void offset(int dx, int dy);

    // called by the Wayland listener (C callbacks)
    void onSurfaceRegistered(const char *name);
    void onSurfaceDeregistered(const char *name);

signals:
    void surfaceRegistered(const QString &name);  // a program created a surface (e.g. Android Auto's video)
    void surfaceDeregistered(const QString &name);  // ... and destroyed it (e.g. nachmi-aa at the end of a session)
    void firstFrame();

private slots:
    void onFrameSwapped();

private:
    void animate(const char *name, int x, int y, int w, int h, int z, int shown, bool geometry = true);
    struct Placed { QByteArray id; int x, y, w, h, z; };
    QList<Placed> windows;  // ours: the main one first (0, 0), then the added ones
    QList<QPointer<QWindow>> added;  // closed first when we quit
    QTimer dispatchTimer;  // the shell's events arrive on our private Wayland queue
    bool framed = false;
};
