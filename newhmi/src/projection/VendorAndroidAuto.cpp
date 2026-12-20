#include "VendorAndroidAuto.h"
#include "../common/DBus.h"
#include "../common/Log.h"
#include "VendorBootConfig.h"
#include <QtCore/qtimer.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusmetatype.h>
#include <QtDBus/qdbusservicewatcher.h>
#include <QtDBus/qdbuspendingcall.h>
#include <QtCore/qsharedpointer.h>

static const char kUsb[] = "com.contiautomotive.USBService";
static const char kAap[] = "com.contiautomotive.AAPService";
static const char kAapPath[] = "/com/contiautomotive/AAPService";

static void log(const QString &s) { logLine("aa", s); }

// One AAPService video configuration, D-Bus (iuuiuuuu): resolution (1 480p, 2 720p), width margin, height margin
// (px of the stream the phone leaves empty), frame rate, DPI, index, real DPI, additional depth. Field names from
// CConfiguration::setVideoConfiguration's log strings; the vendor sends (2,80,0,1,240,0,200,0),(1,0,0,1,160,1,133,0).
struct AapVideoConfig {
    int resolution;
    uint widthMargin, heightMargin;
    int frameRate;
    uint dpi, index, realDpi, depth;
};
Q_DECLARE_METATYPE(AapVideoConfig)
Q_DECLARE_METATYPE(QList<AapVideoConfig>)
static QDBusArgument &operator<<(QDBusArgument &a, const AapVideoConfig &c)
{
    a.beginStructure();
    a << c.resolution << c.widthMargin << c.heightMargin << c.frameRate << c.dpi << c.index << c.realDpi << c.depth;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, AapVideoConfig &c)
{
    a.beginStructure();
    a >> c.resolution >> c.widthMargin >> c.heightMargin >> c.frameRate >> c.dpi >> c.index >> c.realDpi >> c.depth;
    a.endStructure();
    return a;
}

// A USB service property, without waiting; `done` gets it (invalid on an error).
static void usbProp(QObject *context, const QString &path, const char *iface, const char *name,
                    std::function<void(const QVariant &)> done)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kUsb, path, "org.freedesktop.DBus.Properties", "Get");
    m << QString(iface) << QString(name);
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 2000), context);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, context, [w, done]() {
        w->deleteLater();
        QDBusMessage r = w->reply();
        done(r.type() == QDBusMessage::ReplyMessage ? r.arguments().value(0).value<QDBusVariant>().variant() : QVariant());
    });
}

VendorAndroidAuto::VendorAndroidAuto(ProjectionScreen &screen, AapAudio &audio) : screen(screen), audio(audio)
{
    qDBusRegisterMetaType<AapVideoConfig>();
    qDBusRegisterMetaType<QList<AapVideoConfig> >();
}

void VendorAndroidAuto::start()
{
    // Subscribing never starts a service; signals arrive once it is there.
    QDBusConnection bus = QDBusConnection::systemBus();
    const char *rs = "com.contiautomotive.AAPService.ResourceSynchronization";
    bool ok = bus.connect(kUsb, "/com/contiautomotive/USB/MgrObject", "com.contiautomotive.USB.Manager", "DeviceAdded",
                          this, SLOT(onDeviceAdded(QDBusMessage)));
    ok &= bus.connect(kAap, kAapPath, "com.contiautomotive.AAPService.CEDevice", "newConnectionState",
                      this, SLOT(onConnectionState(QDBusMessage)));
    ok &= bus.connect(kAap, kAapPath, rs, "newVideoFocusReq", this, SLOT(onVideoFocusReq(QDBusMessage)));
    ok &= bus.connect(kAap, kAapPath, rs, "newAudioFocusReq", this, SLOT(onAudioFocusReq(QDBusMessage)));
    ok &= bus.connect(kAap, kAapPath, rs, "newAudioStatus", this, SLOT(onAudioStatus(QDBusMessage)));
    ok &= bus.connect(kAap, kAapPath, "com.contiautomotive.AAPService.ServiceControl", "newSvcActivationState",
                      this, SLOT(onActivationState(QDBusMessage)));
    log(QString("signals subscribed: %1").arg(ok ? "yes" : "NO"));
    if (onBus(kAap)) {
        daemonUp();
        return;
    }
    log("daemon not on the bus, waiting for it");
    watcher = new QDBusServiceWatcher(kAap, bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, &VendorAndroidAuto::daemonUp);
}

void VendorAndroidAuto::daemonUp()
{
    if (up)
        return;
    up = true;
    // what the first car run could not tell (aatest1): daemon up and active. The adapters are looked at after the
    // answer: connect is refused until the daemon is activated (calls on one connection keep their order).
    aap("ServiceControl", "getSvcActivationState", QVariantList(), [this](const QDBusMessage &st) {
        log(QString("daemon activation state %1")
            .arg(st.type() == QDBusMessage::ReplyMessage ? st.arguments().value(1).toString() : "-"));
        if (st.type() == QDBusMessage::ReplyMessage && st.arguments().value(1).toInt() == 2)
            activate();
        // an adapter plugged in before we started (the vendor app may have left it waiting for a tap)
        if (!onBus(kUsb)) {
            log("USB service not on the bus");
            return;
        }
        usbProp(this, "/com/contiautomotive/USB/MgrObject", "com.contiautomotive.USB.Manager", "Devices", [this](const QVariant &v) {
            const QStringList devices = pathsOf(v);
            log(QString("%1 USB device(s) present").arg(devices.size()));
            for (const QString &d : devices)
                tryConnect(d);
        });
    });
}

void VendorAndroidAuto::show()
{
    if (device.isEmpty() || screen.shown())
        return;
    // shortcut: (focus 1 = projected, action 2) copies the vendor's answer to Android Auto's request; the action
    // for a tap on our tile was never recorded. Record one if Android Auto ignores the tile.
    aap("ResourceSynchronization", "setVideoFocus", QVariantList() << device << 1 << 2);
    screen.place(ProjectionScreen::kAaSurface, true);
}

void VendorAndroidAuto::hide()
{
    if (screen.shownSurface() != ProjectionScreen::kAaSurface)
        return;
    if (!device.isEmpty())  // shortcut: 2 = native (Android Auto's own enum); never seen in a vendor recording
        aap("ResourceSynchronization", "setVideoFocus", QVariantList() << device << 2 << 2);
    screen.place(ProjectionScreen::kAaSurface, false);
}

// Car off: CEDevice.disconnect(deviceID), what the vendor AndroidAutoApp calls when it stops
// (CAAPCEDeviceConnectionManager::sltDisconnect; recorded at every takeover, aatest3/4/5b/6 NACHMI-dbus.log:
// disconnect "" -> 6 with no phone). The daemon then reports connection state 4, which ends ours.
// A phone that re-enumerates while the car is off is not connected (tryConnect); car on: replug or next DeviceAdded.
void VendorAndroidAuto::setCarOn(bool on)
{
    carOn = on;
    if (!on && connected())
        aap("CEDevice", "disconnect", QVariantList() << device);
}

void VendorAndroidAuto::onDeviceAdded(const QDBusMessage &m)
{
    if (up)
        tryConnect(pathOf(m.arguments().value(0)));
}

// (activationState): 2 = waiting for its controller (the vendor app then sends its configuration and activates)
void VendorAndroidAuto::onActivationState(const QDBusMessage &m)
{
    log(QString("daemon activation state %1").arg(m.arguments().value(0).toInt()));
    if (m.arguments().value(0).toInt() == 2)
        activate();
}

// (deviceID, connType, connState 1 connecting / 2 connected / 3 disconnecting / 4 disconnected, errorCode)
void VendorAndroidAuto::onConnectionState(const QDBusMessage &m)
{
    QVariantList a = m.arguments();
    if (a.value(0).toString() != device)
        return;
    int state = a.value(2).toInt();
    log(QString("connection state %1 (error %2)").arg(state).arg(a.value(3).toInt()));
    if (state == 2) {
        screen.setAndroidAuto("connected");
        audio.sessionStarted();
    }
    if (state != 4)
        return;
    aap("ResourceSynchronization", "setAudioActivationState", QVariantList() << QString() << 0 << 2 << 3);
    audio.sessionEnded();
    hide();
    device.clear();
    screen.setAndroidAuto(QString());
}

// (deviceID, videoFocus 1 projected / 2 native): Android Auto asks to be shown, or to go back to us
void VendorAndroidAuto::onVideoFocusReq(const QDBusMessage &m)
{
    if (m.arguments().value(0).toString() != device)
        return;
    int focus = m.arguments().value(1).toInt();
    log(QString("video focus request %1").arg(focus));
    if (focus == 1)
        show();
    else
        hide();
}

// (deviceID, request 1 gain / 2 transient / 3 transient may duck / 4 release); answered with the state as the
// vendor app did: gain -> 1, release -> 3 (loss). Gain first routes Android Auto's media source (39) to the main
// sink (1) in the AudioManager, as the vendor app did.
void VendorAndroidAuto::onAudioFocusReq(const QDBusMessage &m)
{
    if (m.arguments().value(0).toString() != device)
        return;
    int req = m.arguments().value(1).toInt();
    int state = req == 4 ? 3 : req == 1 ? 1 : 2;  // shortcut: 2/3 -> transient gain (2), not seen in a recording
    log(QString("audio focus request %1 -> %2").arg(req).arg(state));
    if (state != 3)
        audio.routeMedia();
    aap("ResourceSynchronization", "setAudioFocus", QVariantList() << device << state << 2);
}

// (deviceID, streamType, direction, activationState) -> setAudioActivationState(deviceID, request, direction, streamType)
void VendorAndroidAuto::onAudioStatus(const QDBusMessage &m)
{
    QVariantList a = m.arguments();
    if (a.value(0).toString() != device)
        return;
    aap("ResourceSynchronization", "setAudioActivationState",
        QVariantList() << device << a.value(3).toInt() << a.value(2).toInt() << a.value(1).toInt());
}

// Our video setup, sent before activating (activate): a 1280x720 stream, height margin 156 -> a 1280x564 picture
// (2.27:1, as the 1632x720 right of our column), scaled up by 1.275 (ProjectionScreen::place). DPI 188 = the
// vendor's 240 / 1.275, so text keeps the vendor's size (240 looked zoomed in, aatest5b).
// 1080p (3) is not usable: the daemon showed a small zoomed-in corner of the phone's picture (aatest6).
static const AapVideoConfig kVideoConfig = { 2, 0, 156, 1, 188, 0, 200, 0 };

// The vendor app answers state 2 with its platform configuration (all set*Configuration calls) and then
// setSvcActivationState(1) (CAAPAppLogicMain::sltNewSvcActivationState). With the vendor app stopped nobody did,
// and connect was refused (6). The daemon keeps the rest of the configuration the vendor app sent at boot; only the
// video setup is ours (kVideoConfig; the vendor's, 720p with width margin 80, is a 1200x720 picture). Restore
// restarts the vendor app, which sends its own again.
void VendorAndroidAuto::activate()
{
    // early start (ADR-0017): the vendor app never ran, so the rest of its configuration comes from us too
    // It holds the car's Bluetooth address, so in boot mode everything here waits for that (ADR-0018).
    auto send = [this]() {
        if (bootMode())
            sendAapBootConfig([this](const char *iface, const char *method, const QVariantList &args) { aap(iface, method, args); });
        aap("Configuration", "setMultipleVideoConfigurations", QVariantList() << QVariant::fromValue(quint16(1))
            << QVariant::fromValue(QList<AapVideoConfig>() << kVideoConfig));
        aap("ServiceControl", "setSvcActivationState", QVariantList() << 1);
    };
    if (bootMode())
        whenCarBluetoothKnown(this, send);
    else
        send();
}

// The adapter enumerates as an Android phone. Connect it if it can do Android accessory mode (AOA) and is not
// already in it (the daemon switches it, it re-enumerates as 18d1:2d00 and comes through here once more).
// Read without waiting: one device at a time (`trying`), the others queue; the next when one gives up.
void VendorAndroidAuto::tryConnect(const QString &dev)
{
    if (!device.isEmpty() || dev.isEmpty() || !carOn)
        return;
    if (dev != trying && !queued.contains(dev))
        queued << dev;
    tryNext();
}

void VendorAndroidAuto::tryNext()
{
    if (!trying.isEmpty() || queued.isEmpty())
        return;
    if (!device.isEmpty() || !carOn) {
        queued.clear();
        return;
    }
    const QString dev = trying = queued.takeFirst();
    auto giveUp = [this]() {
        trying.clear();
        tryNext();
    };
    static const char kDev[] = "com.contiautomotive.USB.Device";
    struct Info { QVariantMap props; uint pid = 0; QString maker, cfg; int left = 4; };
    QSharedPointer<Info> info(new Info);  // not std::shared_ptr: it needs glibc 2.32 (__libc_single_threaded), the unit has 2.18
    auto read = [this, dev, info, giveUp]() {  // after all four device properties
        if (--info->left)
            return;
        log(QString("USB device %1: product %2, %3, AOA %4").arg(dev.section('/', -1)).arg(info->pid, 4, 16, QChar('0'))
            .arg(info->maker).arg(info->props.contains("AOA_protocol") ? info->props.value("AOA_protocol").toString() : "no"));
        if (info->props.value("AOA_protocol").toInt() < 1 || (info->pid >= 0x2d00 && info->pid <= 0x2d05))
            return giveUp();
        usbProp(this, info->cfg, "com.contiautomotive.USB.Configuration", "Interfaces", [this, dev, giveUp](const QVariant &ifs) {
            usbProp(this, pathsOf(ifs).value(0), "com.contiautomotive.USB.Interface", "NodePath",
                    [this, dev, giveUp](const QVariant &n) {
                const QString node = n.toString();
                if (node.isEmpty()) {
                    log("adapter " + dev + ": no device node");
                    return giveUp();
                }
                if (!carOn || !device.isEmpty())  // the car went off (or another phone came) while reading
                    return giveUp();
                aap("CEDevice", "connect", QVariantList() << "usb://" + node << 1, [this, giveUp](const QDBusMessage &r) {
                    if (r.type() == QDBusMessage::ReplyMessage && r.arguments().value(0).toInt() == 0) {
                        device = r.arguments().value(1).toString();
                        screen.setAndroidAuto("connecting");
                        trying.clear();
                        queued.clear();
                        return;
                    }
                    giveUp();
                });
            });
        });
    };
    usbProp(this, dev, kDev, "Properties", [info, read](const QVariant &v) { info->props = mapOf(v); read(); });
    usbProp(this, dev, kDev, "ProductId", [info, read](const QVariant &v) { info->pid = v.toUInt(); read(); });
    usbProp(this, dev, kDev, "Manufacturer", [info, read](const QVariant &v) { info->maker = v.toString(); read(); });
    usbProp(this, dev, kDev, "ActiveConfiguration", [info, read](const QVariant &v) { info->cfg = pathOf(v); read(); });
}

void VendorAndroidAuto::aap(const char *iface, const char *method, const QVariantList &args,
                            std::function<void(const QDBusMessage &)> done)
{
    callAsync("aa", kAap, kAapPath, QString("com.contiautomotive.AAPService.") + iface, method, args, this, done);
}
