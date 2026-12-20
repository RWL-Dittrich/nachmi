#include "ReverseCamera.h"
#include "../common/DBus.h"
#include "../common/Log.h"
#include "../shell/IviShell.h"
#include <QtCore/qcoreapplication.h>
#include <QtCore/qtimer.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusservicewatcher.h>

static const char kSurface[] = "v4lcapture";
static const char kPark[] = "com.contiautomotive.ParkAidService";
static const char kParkPath[] = "/ParkAidServer";
static const char kParkIface[] = "com.contiautomotive.ParkAidInterface";
static const int kOn = 483, kTrailer = 568, kDemand = 381, kZones[] = { 375, 376, 377, 378, 379, 380 };

static void log(const QString &s) { logLine("camera", s); }

ReverseCamera::ReverseCamera()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(kPark, kParkPath, kParkIface, "renderingStateChanged", this, SLOT(onRendering(bool)));
    bus.connect(kPark, kParkPath, kParkIface, "renderingViewChanged", this, SLOT(onView(uchar)));
    bus.connect(kPark, kParkPath, kParkIface, "autoViewModeChanged", this, SLOT(onAutoView(bool)));
    // parkaid sends these signals only after a client said clientConnected(pid != 0) (notes/reverse-camera.md §1);
    // the vendor DriveApplication did that, but under our boot start it does not run, so the left view never learnt
    // it was looking from above (owner 2026-12-20: no car there). Say it ourselves, now and after a parkaid restart:
    // it also resends the current view. A pid that is not DriveApplication's only turns the signals on.
    auto hello = [this] {
        callAsync("camera", kPark, kParkPath, kParkIface, "clientConnected",
                  QVariantList() << uint(QCoreApplication::applicationPid()), this);
    };
    auto *w = new QDBusServiceWatcher(kPark, bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(w, &QDBusServiceWatcher::serviceRegistered, this, hello);
    if (onBus(kPark))
        hello();
}

const QRect ReverseCamera::kBuffer(288, 72, 1344, 648);

QRect ReverseCamera::placement()
{
    QList<QByteArray> v = qgetenv("NACHMI_CAMERA_PLACE").split(',');
    if (v.size() == 4)
        return QRect(v[0].toInt(), v[1].toInt(), v[2].toInt(), v[3].toInt());
    return QRect(0, 10, 1680, 810);  // x1.25
}

// parkaid shows its surface through the vendor SurfaceManager's zone table (shared memory) when it finds one, and only
// sets opacity and z-order itself when it does not (FUN_0004ccd0 / FUN_0004bb74). nachmi.cmd stops SurfaceManager but
// its table stays, so parkaid's show request goes nowhere and the picture never appears (car, 2026-11-01 13:28-14:15,
// the boot logo instead). So we show it ourselves while the camera is on: placement(), opacity 1, z-order
// NACHMI_CAMERA_Z (default 1); hidden again when it goes off. Position and size are always set: they stay on the
// surface across our restarts (a 1920x720 from an older build stretched it, 14:30). Our own window goes to z 10 at its
// first frame (at its default it was under the camera at z 1, 14:25); AA/CarPlay at 100 stay above.
// NACHMI_CAMERA_SHOW=off leaves it all to parkaid.
void ReverseCamera::attach(IviShell &shell, const QByteArray &ourWindow)
{
    if (qgetenv("NACHMI_CAMERA_SHOW") == "off")
        return;
    QByteArray win = ourWindow;
    connect(&shell, &IviShell::firstFrame, this, [&shell, win]() { shell.raise(win.constData(), 10, true); });
    QRect r = placement();
    int z = qEnvironmentVariableIsSet("NACHMI_CAMERA_Z") ? qgetenv("NACHMI_CAMERA_Z").toInt() : 1;
    auto show = [&shell, r, z](bool on) {
        if (on)
            shell.place(kSurface, r.x(), r.y(), r.width(), r.height(), z, true);
        else
            shell.raise(kSurface, z, false);
    };
    // on each show and view change, and 300 ms later (parkaid's own show may come after ours); hidden at off
    connect(this, &ReverseCamera::changed, this, [this, show]() {
        if (shown() && (!placedShown || placedView != view_)) {
            show(true);
            QTimer::singleShot(300, this, [this, show]() { if (shown()) show(true); });
        } else if (!shown() && placedShown) {
            show(false);
        }
        placedShown = shown();
        placedView = view_;
    });
    // the vendor's SurfaceManager takes over again after the restore: parkaid's own place and size, hidden
    connect(qApp, &QCoreApplication::aboutToQuit, this, [&shell]() {
        const QRect &b = kBuffer;
        shell.place(kSurface, b.x(), b.y(), b.width(), b.height(), 1, true);
        shell.raise(kSurface, 1, false);
    });
}

QList<int> ReverseCamera::ids()
{
    QList<int> l;
    l << kOn << kTrailer << 381 << 386 << 387;
    for (int id : kZones)
        l << id;
    return l;
}

// notes/reverse-camera.md §3 (COdsModel::fillMapForOds*Values): corners 3 levels, middles 4
int ReverseCamera::level(int sensor, int raw)
{
    switch (sensor) {
    case 0: case 2:  // rear left / right
        return raw >= 0 && raw <= 2 ? raw : -1;
    case 1: case 4:  // rear / front middle
        return raw == 0 ? 0 : raw == 1 ? 1 : raw >= 2 && raw <= 4 ? 2 : raw == 5 || raw == 6 ? 3 : -1;
    case 3:          // front left
        return raw == 0 ? 0 : raw == 1 || raw == 2 ? 1 : raw == 3 ? 2 : -1;
    case 5:          // front right
        return raw == 0 ? 0 : raw >= 1 && raw <= 2 ? 1 : raw >= 3 && raw <= 4 ? 2 : -1;
    }
    return -1;
}

void ReverseCamera::onValues(const QHash<int, int> &v)
{
    bool was = shown();
    QVariantList z;
    for (int i = 0; i < 6; ++i)
        z << level(i, v.value(kZones[i], -1));
    bool on = v.value(kOn, 0) != 0, tr = v.value(kTrailer, 0) == 1, demand = v.value(kDemand, 0) != 0;
    if (on == signalOn && z == zones_ && tr == trailer_ && demand == demand_)
        return;
    if (demand != demand_)
        log(demand ? "park display asked" : "park display done");
    demand_ = demand;
    signalOn = on;
    zones_ = z;
    trailer_ = tr;
    update(was);
}

void ReverseCamera::onRendering(bool on)
{
    bool was = shown();
    renderingOn = on;
    update(was);
}

void ReverseCamera::onView(uchar v)
{
    log(QString("view %1").arg(v));  // 3 zoom = the main view from above (ReverseCamera.qml topDown)
    view_ = v;
    emit changed();
}

// parkaid's auto view switching: only VisioPark has it, so once seen this car has VisioPark. A manual view (Rear, 180°,
// Zoom) turns auto off; the view choice must stay (owner 2026-12-20: after 180° the bar was gone).
void ReverseCamera::onAutoView(bool on)
{
    autoView = autoView || on;
    emit changed();
}

void ReverseCamera::update(bool was)
{
    if (!signalOn && !renderingOn)
        closed = false;  // the next reverse shows it again
    if (shown() != was)
        log(shown() ? "on" : "off");
    emit changed();
}

void ReverseCamera::close()
{
    bool was = shown();
    closed = true;
    callAsync("camera", kPark, kParkPath, kParkIface, "setRenderingState", QVariantList() << false, this, nullptr, 1000);
    update(was);
}

void ReverseCamera::setView(int v)
{
    if (v < 1 || v > 4)
        return;
    callAsync("camera", kPark, kParkPath, kParkIface, "setRenderingView", QVariantList() << QVariant::fromValue(uchar(v)), this,
              nullptr, 1000);
}
