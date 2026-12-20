#include "VendorCarPlay.h"
#include "../common/AudioSource.h"
#include "../common/DBus.h"
#include "../common/Log.h"
#include "VendorBootConfig.h"
#include <QtCore/qprocess.h>
#include <QtCore/qstringlist.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusmetatype.h>
#include <QtDBus/qdbuspendingcall.h>
#include <QtDBus/qdbusservicewatcher.h>
#include <QtCore/qtimer.h>
#include <QtCore/qurl.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

static const char kCp[] = "com.contiautomotive.cedc";
static const char kCpPath[] = "/com/contiautomotive/cedc";

static void log(const QString &s) { logLine("carplay", s); }

// One entry of changeModesRequest's resources, D-Bus (iiiiii): resource, transfer type, priority, take / borrow /
// unborrow constraint.
struct CpResource {
    int id, transfer, priority, take, borrow, unborrow;
};
Q_DECLARE_METATYPE(CpResource)
Q_DECLARE_METATYPE(QList<CpResource>)
// changeModesRequest's app states, D-Bus a(i) (the vendor's QList<CE_RES_AppState>; aarecon: [(1),(4),(6)]).
struct CpAppState {
    int state;
};
Q_DECLARE_METATYPE(CpAppState)
Q_DECLARE_METATYPE(QList<CpAppState>)
static QDBusArgument &operator<<(QDBusArgument &a, const CpAppState &s)
{
    a.beginStructure();
    a << s.state;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, CpAppState &s)
{
    a.beginStructure();
    a >> s.state;
    a.endStructure();
    return a;
}
// setAudioActivationState's devices, D-Bus a(suiii): ALSA device, 0, audio type, stream type, direction.
struct CpAudioDevice {
    QString alsa;
    uint zero;
    int type, streamType, direction;
};
Q_DECLARE_METATYPE(CpAudioDevice)
Q_DECLARE_METATYPE(QList<CpAudioDevice>)
static QDBusArgument &operator<<(QDBusArgument &a, const CpAudioDevice &d)
{
    a.beginStructure();
    a << d.alsa << d.zero << d.type << d.streamType << d.direction;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, CpAudioDevice &d)
{
    a.beginStructure();
    a >> d.alsa >> d.zero >> d.type >> d.streamType >> d.direction;
    a.endStructure();
    return a;
}
static QDBusArgument &operator<<(QDBusArgument &a, const CpResource &r)
{
    a.beginStructure();
    a << r.id << r.transfer << r.priority << r.take << r.borrow << r.unborrow;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, CpResource &r)
{
    a.beginStructure();
    a >> r.id >> r.transfer >> r.priority >> r.take >> r.borrow >> r.unborrow;
    a.endStructure();
    return a;
}

// a(ii) pairs: setGPSDataTypeAvailability's (type, 1 available / 2 not) and newLocationUpdateState's (type,
// 1 requested / 2 not). Types: 1 GPGGA, 2 GPRMC, 5 PASCD (cedc FUN_0004b720).
struct CpPair {
    int a, b;
};
Q_DECLARE_METATYPE(CpPair)
Q_DECLARE_METATYPE(QList<CpPair>)
static QDBusArgument &operator<<(QDBusArgument &a, const CpPair &p)
{
    a.beginStructure();
    a << p.a << p.b;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, CpPair &p)
{
    a.beginStructure();
    a >> p.a >> p.b;
    a.endStructure();
    return a;
}
// setGPSLocationData's (iayu): type, sentence, length (bytes, inferred).
struct CpGps {
    int type;
    QByteArray nmea;
    uint length;
};
Q_DECLARE_METATYPE(CpGps)
static QDBusArgument &operator<<(QDBusArgument &a, const CpGps &g)
{
    a.beginStructure();
    a << g.type << g.nmea << g.length;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, CpGps &g)
{
    a.beginStructure();
    a >> g.type >> g.nmea >> g.length;
    a.endStructure();
    return a;
}
// mms SetVehicleInfo's a(sv): ("Outside Temp", int °C), ("Range", int km), ("Range Warning", bool) (aarecon).
struct CpInfo {
    QString key;
    QDBusVariant value;
};
Q_DECLARE_METATYPE(CpInfo)
Q_DECLARE_METATYPE(QList<CpInfo>)
static QDBusArgument &operator<<(QDBusArgument &a, const CpInfo &i)
{
    a.beginStructure();
    a << i.key << i.value;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, CpInfo &i)
{
    a.beginStructure();
    a >> i.key >> i.value;
    a.endStructure();
    return a;
}

// Configuration.setClientProperties / getClientProperties, D-Bus (a(iii)assa(iuuuuus)ta(suayuuss)a(i)bssa(a(i)a(iiiiii)s)
// sbsssssassss) (cedc CE_CONF_Properties; the car's reply, run sensorfix-run 2026-11-01: the two int lists are a(i), not
// ai as the introspection suggested; a(i) = QList<CpAppState>). We only change the display entry a(iuuuuus): features, max fps, height,
// width (pixels), height, width (mm), uuid; the order is the daemon's (setPropertiesToCarPlayClient @ 0x31f8c builds
// CINEMO_CARPLAY_DISPLAYS from it at offsets 8..0x1c). Everything else goes back as the vendor app left it.
struct CpIii {
    int a, b, c;
};
struct CpDisplay {
    int features;
    uint fps, height, width, heightMm, widthMm;
    QString uuid;
};
struct CpIcon {
    QString a;
    uint b;
    QByteArray c;
    uint d, e;
    QString f, g;
};
struct CpHid {
    QList<CpAppState> a;  // a(i)
    QList<CpResource> b;  // (iiiiii)
    QString c;
};
struct CpProps {
    QList<CpIii> audio;
    QStringList s1;
    QString s2;
    QList<CpDisplay> displays;
    qulonglong t;
    QList<CpIcon> icons;
    QList<CpAppState> limited;  // a(i)
    bool b1;
    QString s3, s4;
    QList<CpHid> hid;
    QString s5;
    bool b2;
    QString s6, s7, s8, s9, s10;
    QStringList s11;
    QString s12, s13, s14;
};
Q_DECLARE_METATYPE(CpIii)
Q_DECLARE_METATYPE(QList<CpIii>)
Q_DECLARE_METATYPE(CpDisplay)
Q_DECLARE_METATYPE(QList<CpDisplay>)
Q_DECLARE_METATYPE(CpIcon)
Q_DECLARE_METATYPE(QList<CpIcon>)
Q_DECLARE_METATYPE(CpHid)
Q_DECLARE_METATYPE(QList<CpHid>)
Q_DECLARE_METATYPE(CpProps)
static QDBusArgument &operator<<(QDBusArgument &a, const CpIii &x)
{
    a.beginStructure();
    a << x.a << x.b << x.c;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, CpIii &x)
{
    a.beginStructure();
    a >> x.a >> x.b >> x.c;
    a.endStructure();
    return a;
}
static QDBusArgument &operator<<(QDBusArgument &a, const CpDisplay &x)
{
    a.beginStructure();
    a << x.features << x.fps << x.height << x.width << x.heightMm << x.widthMm << x.uuid;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, CpDisplay &x)
{
    a.beginStructure();
    a >> x.features >> x.fps >> x.height >> x.width >> x.heightMm >> x.widthMm >> x.uuid;
    a.endStructure();
    return a;
}
static QDBusArgument &operator<<(QDBusArgument &a, const CpIcon &x)
{
    a.beginStructure();
    a << x.a << x.b << x.c << x.d << x.e << x.f << x.g;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, CpIcon &x)
{
    a.beginStructure();
    a >> x.a >> x.b >> x.c >> x.d >> x.e >> x.f >> x.g;
    a.endStructure();
    return a;
}
static QDBusArgument &operator<<(QDBusArgument &a, const CpHid &x)
{
    a.beginStructure();
    a << x.a << x.b << x.c;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, CpHid &x)
{
    a.beginStructure();
    a >> x.a >> x.b >> x.c;
    a.endStructure();
    return a;
}
static QDBusArgument &operator<<(QDBusArgument &a, const CpProps &x)
{
    a.beginStructure();
    a << x.audio << x.s1 << x.s2 << x.displays << x.t << x.icons << x.limited << x.b1 << x.s3 << x.s4 << x.hid
      << x.s5 << x.b2 << x.s6 << x.s7 << x.s8 << x.s9 << x.s10 << x.s11 << x.s12 << x.s13 << x.s14;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, CpProps &x)
{
    a.beginStructure();
    a >> x.audio >> x.s1 >> x.s2 >> x.displays >> x.t >> x.icons >> x.limited >> x.b1 >> x.s3 >> x.s4 >> x.hid
      >> x.s5 >> x.b2 >> x.s6 >> x.s7 >> x.s8 >> x.s9 >> x.s10 >> x.s11 >> x.s12 >> x.s13 >> x.s14;
    a.endStructure();
    return a;
}

static const char kMms[] = "com.contiautomotive.Multimedia";
static const char kPlayback[] = "com.contiautomotive.Multimedia.Playback";

VendorCarPlay::VendorCarPlay(ProjectionScreen &screen) : screen(screen)
{
    qDBusRegisterMetaType<CpResource>();
    qDBusRegisterMetaType<QList<CpResource> >();
    qDBusRegisterMetaType<CpAppState>();
    qDBusRegisterMetaType<QList<CpAppState> >();
    qDBusRegisterMetaType<CpAudioDevice>();
    qDBusRegisterMetaType<QList<CpAudioDevice> >();
    qDBusRegisterMetaType<CpPair>();
    qDBusRegisterMetaType<QList<CpPair> >();
    qDBusRegisterMetaType<CpGps>();
    qDBusRegisterMetaType<CpInfo>();
    qDBusRegisterMetaType<QList<CpInfo> >();
    qDBusRegisterMetaType<CpIii>();
    qDBusRegisterMetaType<QList<CpIii> >();
    qDBusRegisterMetaType<CpDisplay>();
    qDBusRegisterMetaType<QList<CpDisplay> >();
    qDBusRegisterMetaType<CpIcon>();
    qDBusRegisterMetaType<QList<CpIcon> >();
    qDBusRegisterMetaType<CpHid>();
    qDBusRegisterMetaType<QList<CpHid> >();
    qDBusRegisterMetaType<CpProps>();
    audioSource.onState = [this](const QString &name, int state) { sourceState(name, state); };
}

void VendorCarPlay::start()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(kCp, kCpPath, "com.contiautomotive.cedc.ServiceControl", "newDeviceAvailabilityState",
                this, SLOT(onAvailability(QDBusMessage)));
    bus.connect(kCp, kCpPath, "com.contiautomotive.cedc.CEDevice", "newConnectionState",
                this, SLOT(onConnectionState(QDBusMessage)));
    bus.connect(kCp, kCpPath, "com.contiautomotive.cedc.CEDevice", "newBTPermissionState",
                this, SLOT(onBtPermission(QDBusMessage)));
    bus.connect(kCp, kCpPath, "com.contiautomotive.cedc.ResourceSynchronization", "modesChanged",
                this, SLOT(onModesChanged(QDBusMessage)));
    bus.connect(kCp, kCpPath, "com.contiautomotive.cedc.ResourceSynchronization", "newVideoStatus",
                this, SLOT(onVideoStatus(QDBusMessage)));
    bus.connect(kCp, kCpPath, "com.contiautomotive.cedc.ServiceControl", "newSvcActivationState",
                this, SLOT(onActivationState(QDBusMessage)));
    bus.connect(kCp, kCpPath, "com.contiautomotive.cedc.ResourceSynchronization", "newAudioStatus",
                this, SLOT(onAudioStatus(QDBusMessage)));
    // hfc asks the Bluetooth manager for its audio clock at every call and refuses the call when this says no
    // (hfc "SelectAudioSampleRateStatus is NOK ... sending NACK to CP"): logged as it comes, for a refused call
    bus.connect("com.contiautomotive.Bluetooth.MgrService", "/com/contiautomotive/Bluetooth/BtObject",
                "com.contiautomotive.Bluetooth.Manager", "SelectAudioSampleRateStatus", this, SLOT(onBtClock(QDBusMessage)));
    bus.connect(kCp, kCpPath, "com.contiautomotive.cedc.ResourceSynchronization", "newAudioFadeOutRequest",
                this, SLOT(onFade(QDBusMessage)));
    bus.connect(kCp, kCpPath, "com.contiautomotive.cedc.ResourceSynchronization", "newAudioFadeInRequest",
                this, SLOT(onFade(QDBusMessage)));
    bus.connect(kCp, kCpPath, "com.contiautomotive.cedc.System", "newLocationUpdateState",
                this, SLOT(onLocationState(QDBusMessage)));
    bus.connect(kMms, "/com/contiautomotive/Multimedia", "com.contiautomotive.Multimedia.Resourceshare",
                "VehicleUpdatesStatusChange", this, SLOT(onVehicleUpdates(QDBusMessage)));
    bus.connect(kMms, "/com/contiautomotive/Multimedia", kPlayback, "TrackChange", this, SLOT(onTrack(QDBusMessage)));
    bus.connect(kMms, "/com/contiautomotive/Multimedia", kPlayback, "PlaybackStatusChange", this, SLOT(onPlayStatus(QDBusMessage)));
    bus.connect(kMms, "/com/contiautomotive/Multimedia", kPlayback, "PlaybackPosition", this, SLOT(onPlayPosition(QDBusMessage)));
    if (onBus(kCp)) {
        daemonUp();
        return;
    }
    log("daemon not on the bus, waiting for it");
    watcher = new QDBusServiceWatcher(kCp, bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, &VendorCarPlay::daemonUp);
}

// same handshake as Android Auto's daemon (its vendor app is stopped too); shortcut: assumed, not recorded
void VendorCarPlay::daemonUp()
{
    if (up)
        return;
    up = true;
    // early start (ADR-0017): the vendor app never ran, so its audio and video set-up comes from us, before activation
    if (bootMode())
        sendCedcBootConfig([this](const char *iface, const char *method, const QVariantList &args) { cp(iface, method, args); });
    // the rest after the answer, in the same order as before (calls on one connection keep their order)
    cp("ServiceControl", "getSvcActivationState", QVariantList(), [this](const QDBusMessage &st) {
        log(QString("daemon activation state %1").arg(st.type() == QDBusMessage::ReplyMessage ? st.arguments().value(1).toString() : "-"));
        if (st.type() == QDBusMessage::ReplyMessage && st.arguments().value(1).toInt() == 2)
            cp("ServiceControl", "setSvcActivationState", QVariantList() << 1);
        if (night >= 0)
            setNight(night == 1);
        // What we can send, as the vendor app declared it (createAccessoryAvailableGPSTypesList): GPGGA and GPRMC, no
        // PASCD (vehicle speed).
        cp("System", "setGPSDataTypeAvailability", QVariantList()
           << QVariant::fromValue(QList<CpPair>() << CpPair{ 1, 1 } << CpPair{ 2, 1 } << CpPair{ 5, 2 }) << 3u);
        wideScreen();
    });
}

// The whole area of the chosen size for the iPhone, like nachmi-aa: read the vendor app's client properties, set
// the display to `wide` x 720 (physical width scaled to match) and send them back. The daemon hands them to the phone at
// the next connect (setPropertiesToCarPlayClient). NACHMI_CP_1280 (stick: nachmi/cp-1280) keeps the vendor's size.
// shortcut: whether an iPhone takes 1632x720 (or 1344 / 1920) is not known yet; if not, put nachmi/cp-1280 on the stick.
static const char kPropsSig[] = "(a(iii)assa(iuuuuus)ta(suayuuss)a(i)bssa(a(i)a(iiiiii)s)sbsssssassss)";

// The vendor CarPlay app's client properties as it sent them at boot (boot capture 2026-11-01): for the early start,
// where the vendor app never runs (ADR-0017). This car's own values are read on the unit (ADR-0018); callers wait for
// the Bluetooth address with whenCarBluetoothKnown.
static CpProps bootClientProperties()
{
    CpProps p;
    p.audio << CpIii{ 1, 20, 34836 };
    p.s1 << carBluetoothAddress();
    p.s2 = carBluetoothAddress();
    p.displays << CpDisplay{ 4, 30, 720, 1200, 91, 153, carPlayDisplayUuid() };
    p.t = 4362076800ULL;
    p.icons << CpIcon{ "UUID15", 13, QByteArray(), 1, 1, "", "" };
    p.b1 = false;
    p.s3 = QString("PEUGEOT").leftJustified(32, ' ');
    p.s4 = "Peugeot P21 Elec";
    CpHid hid;
    hid.a << CpAppState{ 1 } << CpAppState{ 4 } << CpAppState{ 6 };
    hid.b << CpResource{ 2, 2, 1, 2, 0, 0 } << CpResource{ 3, 3, 2, 0, 1, 0 };
    p.hid << hid;
    p.s5 = "BT_PEUGEOT";
    p.b2 = false;
    p.s7 = "Back to Car";
    p.s8 = "0";
    p.s9 = "Darwin 13.0.0 ARM";
    p.s10 = "1.0";
    p.s11 << "Qualifier 1" << "Qualifier 2";
    p.s12 = "0";
    p.s14 = "CarPlay 10.0";
    return p;
}

void VendorCarPlay::wideScreen()
{
    // Widens the display entry (not with NACHMI_CP_1280) and sends the properties back: from the stick only when
    // widened, at boot always (nobody else gives the daemon any). full: send them even unwidened, then activate again.
    auto apply = [this](CpProps p, bool full) {
        for (const CpDisplay &d : p.displays)
            log(QString("vendor display: features %1, %2 fps, %3x%4 px, %5x%6 mm, %7").arg(d.features).arg(d.fps)
                .arg(d.width).arg(d.height).arg(d.widthMm).arg(d.heightMm).arg(d.uuid));
        bool widen = !qEnvironmentVariableIsSet("NACHMI_CP_1280") && !p.displays.isEmpty();
        if (widen) {
            CpDisplay &d = p.displays[0];
            // only a landscape picture of a plausible height, so a wrong field order changes nothing
            // the size already ours (an earlier run, or the same size again) is left as it is; the physical width
            // scales with the pixels, so going from one of our sizes to another keeps the vendor's pixel pitch
            if (d.height < 480 || d.height > 1080 || d.width < d.height || (d.width == wide && d.height == 720)) {
                log("display left as it is");
                widen = false;
                if (d.width == wide && d.height == 720)
                    screen.setCarPlayWidth(wide);
            } else {
                d.widthMm = d.widthMm * wide / d.width;
                d.width = wide;
                d.height = 720;
            }
        }
        if (!widen && !full)
            return;
        cp("Configuration", "setClientProperties", QVariantList() << QVariant::fromValue(p), [this, widen](const QDBusMessage &s) {
            const bool ok = s.type() == QDBusMessage::ReplyMessage && s.arguments().value(0).toInt() == 0;
            log(QString("setClientProperties(%1) -> %2").arg(widen ? QString("%1x720").arg(wide) : QString("vendor size"))
                .arg(s.type() == QDBusMessage::ReplyMessage ? s.arguments().value(0).toString() : s.errorMessage()));
            if (ok && widen)
                screen.setCarPlayWidth(wide);
        });
        if (bootMode() && !bootPropsSent)  // once: a second setVideoConfiguration leaves the first windows behind
            sendCedcVideoConfig([this](const char *iface, const char *method, const QVariantList &args) { cp(iface, method, args); });
        if (full)  // the vendor app activates once more after its properties (boot capture)
            cp("ServiceControl", "setSvcActivationState", QVariantList() << 1);
    };
    if (bootMode() && !bootPropsSent) {
        whenCarBluetoothKnown(this, [this, apply]() {
            if (bootPropsSent)  // a second wideScreen() while waiting
                return;
            apply(bootClientProperties(), true);
            bootPropsSent = true;
        });
        return;
    }
    cp("Configuration", "getClientProperties", QVariantList(), [this, apply](const QDBusMessage &r) {
        if (r.type() != QDBusMessage::ReplyMessage || r.signature() != kPropsSig) {
            log("getClientProperties failed: " + r.errorMessage() + " " + r.signature());
            return;
        }
        CpProps p;
        r.arguments().value(0).value<QDBusArgument>() >> p;
        // The vendor app deactivates the daemon when nachmi.cmd stops it (2, then 3) and its display entry is gone:
        // the iPhone then sends no picture and the video window is refused (car run carplay-novideo, 2026-11-01).
        if (p.displays.isEmpty()) {
            log("no display in the daemon's client properties: sending the vendor's from the boot capture");
            whenCarBluetoothKnown(this, [apply]() { apply(bootClientProperties(), true); });
            return;
        }
        apply(p, false);
    });
}

// newLocationUpdateState(deviceID, a(ii) type -> 1 requested / 2 not, error)
void VendorCarPlay::onLocationState(const QDBusMessage &m)
{
    sendGga = sendRmc = false;
    const QVariantList types = plainDBus(m.arguments().value(1)).toList();
    for (const QVariant &t : types) {
        const QVariantList p = t.toList();
        if (p.value(1).toInt() == 1) {
            sendGga |= p.value(0).toInt() == 1;
            sendRmc |= p.value(0).toInt() == 2;
        }
    }
    log(QString("location requested: GPGGA %1, GPRMC %2").arg(sendGga).arg(sendRmc));
}

// Fire and forget: once a second; only the first reply is logged.
void VendorCarPlay::setLocation(const QByteArray &gga, const QByteArray &rmc)
{
    static int logged = 0;
    for (int type = 1; type <= 2; ++type) {
        const QByteArray &s = type == 1 ? gga : rmc;
        if (!(type == 1 ? sendGga : sendRmc))
            continue;
        QDBusMessage m = QDBusMessage::createMethodCall(kCp, kCpPath, "com.contiautomotive.cedc.System",
                                                        "setGPSLocationData");
        m << QVariant::fromValue(CpGps{ type, s, uint(s.size()) });
        QDBusPendingCall call = QDBusConnection::systemBus().asyncCall(m, 1000);
        if (logged++ < 2) {  // the reply logged when it comes
            QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(call, this);
            const QString what = QString("setGPSLocationData(%1, %2)").arg(type).arg(QString(s.trimmed()));
            connect(w, &QDBusPendingCallWatcher::finished, this, [w, what]() {
                w->deleteLater();
                log(what + " -> " + w->reply().arguments().value(0).toString());
            });
        }
    }
}

// mms VehicleUpdatesStatusChange(device, started, mask): the iPhone wants the vehicle status (mask 7 = range,
// temperature, warning).
void VendorCarPlay::onVehicleUpdates(const QDBusMessage &m)
{
    const QVariantList a = m.arguments();
    vehicleDevice = a.value(1).toBool() ? a.value(0).toString() : QString();
    lastInfo.clear();
    log(QString("vehicle status %1 for %2 (mask %3)").arg(a.value(1).toBool() ? "requested" : "stopped")
        .arg(a.value(0).toString()).arg(a.value(2).toUInt()));
}

void VendorCarPlay::setVehicleInfo(const QVariant &outsideTemp, const QVariant &range, const QVariant &rangeWarning)
{
    if (vehicleDevice.isEmpty())
        return;
    QList<CpInfo> info;
    if (outsideTemp.isValid())
        info << CpInfo{ "Outside Temp", QDBusVariant(int(qRound(outsideTemp.toDouble()))) };
    if (range.isValid())
        info << CpInfo{ "Range", QDBusVariant(range.toInt()) };
    if (rangeWarning.isValid())
        info << CpInfo{ "Range Warning", QDBusVariant(rangeWarning.toBool()) };
    QString now;
    for (const CpInfo &i : info)
        now += i.key + "=" + i.value.variant().toString() + " ";
    if (info.isEmpty() || now == lastInfo)
        return;
    lastInfo = now;
    callAsync("carplay", kMms, "/com/contiautomotive/Multimedia", "com.contiautomotive.Multimedia.Resourceshare",
              "SetVehicleInfo", QVariantList() << vehicleDevice << QVariant::fromValue(info), this, nullptr, 1000);
}

// The daemon acts only on a change (a repeat answers 3); the vendor app sends it at start (aatest3-6).
void VendorCarPlay::setNight(bool on)
{
    night = on ? 1 : 0;
    if (up)
        cp("System", "setDayNightState", QVariantList() << (on ? 2 : 1));
}

void VendorCarPlay::show()
{
    if (!connected())
        return;
    screenRequest(2, "nachmi tile");
    // Giving the screen up does not make the iPhone take it (car 2026-11-11: owner stayed 2 on every tap): ask for its
    // UI as the vendor library does (CCarPlayDeviceControlManager::requestUI). No URL = the iPhone's last screen
    // (Apple's protocol; the vendor's own value for this was never recorded).
    cp("CEDevice", "requestUI", QVariantList() << QString());
}

void VendorCarPlay::hide()
{
    if (screen.shownSurface() != ProjectionScreen::kCpSurface && screen.waitingSurface() != ProjectionScreen::kCpSurface)
        return;
    screenRequest(1, "nachmi home");
    window(false);  // at once; the iPhone's video stops by itself and gets its refuse then (onVideoStatus)
}

// The daemon, as decompiled and seen in its own trace (notes/projection.md "CarPlay: what the daemon's connect and
// disconnect really do", car 2026-11-24):
// - a session comes up by itself when the iPhone is there, car on or off; CEDevice.connect only names the device as
//   the daemon's current one, and the daemon takes our video answers for that device alone;
// - CEDevice.disconnect ends nothing: the daemon forgets the device (states 3 and 4, error 6) and the session goes on;
// - a video status that gets no answer, or a refuse it does not take, and it asks for no video again in that boot.
// So: the announced iPhone is named at once and its session is ours whatever the car does, every video status is
// answered, and no disconnect is ever sent. Until 2026-11-24 a session was ignored while the car was off (run 1003: no
// picture for the whole boot), car off sent disconnect before the video's refuse (run 1004: no picture in 11
// sessions), and a connect on a session that was still up counted as dead after 8 s (three times, then given up).
// Car off: the music's route goes (the router then turns our source off, sourceState) and is taken again at car on.
void VendorCarPlay::setCarOn(bool on)
{
    carOn = on;
    if (!on && stated) {
        resumeMedia = media.playing && media.connection > 0;  // routed; the router may have paused it already
        if (media.connection > 0)
            audioDisconnect("carplay", media.connection);
        media.connection = 0;
    }
    if (on) {
        registerDevice();
        if (stated) {
            log("car on: the iPhone's session is up, showing it");
            resumeRoute();
            // streams that started while the car was off: their routes were refused (routeFailed)
            for (Stream *s : streams) {
                if (!s->playing)
                    continue;
                log(QString("car on: %1 plays, %2: routing it").arg(s->name).arg(streamState(*s)));
                if (!s->connection)
                    route(*s, false);
                if (s->micSource && !s->micConnection)
                    route(*s, true);
            }
            show();  // its screen went back to the car at car off (main.qml goes Home)
        }
    }
    btCheck();
}

void VendorCarPlay::onActivationState(const QDBusMessage &m)
{
    log(QString("daemon activation state %1").arg(m.arguments().value(0).toInt()));
    if (m.arguments().value(0).toInt() == 2)
        cp("ServiceControl", "setSvcActivationState", QVariantList() << 1);
}

// (deviceID, connType, availabilityState 1 = available, errorCode). Also between two sessions: the daemon takes the
// iPhone away (2) and announces it again (1) about 2 s later.
void VendorCarPlay::onAvailability(const QDBusMessage &m)
{
    QVariantList a = m.arguments();
    const QString id = a.value(0).toString();
    log(QString("device %1 availability %2 (type %3, error %4)").arg(id)
        .arg(a.value(2).toInt()).arg(a.value(1).toInt()).arg(a.value(3).toInt()));
    if (a.value(2).toInt() == 1 && a.value(3).toInt() == 0) {
        availableDev = id;
        availableType = a.value(1).toInt();
        registerDevice();
    } else if (id == availableDev) {
        availableDev.clear();
        resumeMedia = false;  // unplugged
        if (device == id)
            sessionEnd();
    }
    btCheck();
}

// CEDevice.connect for the announced iPhone: at its announcement, after a session's end and at car on (nothing if
// the daemon has it already).
void VendorCarPlay::registerDevice()
{
    if (availableDev.isEmpty() || connecting || device == availableDev)
        return;
    const QString dev = availableDev;
    connecting = true;  // without waiting; a second availability meanwhile is not a second connect
    btCheck();
    cp("CEDevice", "connect", QVariantList() << dev << availableType, [this, dev](const QDBusMessage &r) {
        connecting = false;
        if (r.type() == QDBusMessage::ReplyMessage && r.arguments().value(0).toInt() == 0 && dev == availableDev) {
            device = dev;
            screen.setCarPlay(true);
            readTrack();
        } else if (!stated) {
            window(false);  // its signals may have come before this answer
            owner = videoStatus = 0;
        }
        btCheck();
    });
}

// (deviceID, connType, connState, errorCode): 2 the session is up, 4 it ended (error 0; with an empty device id once
// more after it). The announced iPhone's states are ours also before connect has answered.
void VendorCarPlay::onConnectionState(const QDBusMessage &m)
{
    QVariantList a = m.arguments();
    const QString id = a.value(0).toString();
    if (!ours(id)) {
        log(QString("connection state %1 (error %2) of '%3': not the announced iPhone").arg(a.value(2).toInt())
            .arg(a.value(3).toInt()).arg(id));
        return;
    }
    log(QString("connection state %1 (error %2)%3").arg(a.value(2).toInt()).arg(a.value(3).toInt()).arg(carOn ? "" : ", car off"));
    if (a.value(2).toInt() == 2)
        sessionUp("connected");
    if (a.value(2).toInt() != 4)
        return;
    if (stated) {  // what was going on (car 2026-12-01 07:15, 2026-12-04 13:08: sessions ended with the car on)
        QStringList playing;
        for (Stream *s : streams)
            if (s->playing)
                playing << s->name;
        log(QString("session %1 after %2 s, screen owner %3, playing: %4")
            .arg(carOn ? "lost with the car on" : "ended with the car off")
            .arg(sessionSince.elapsed() / 1000.0, 0, 'f', 1).arg(owner).arg(playing.isEmpty() ? "nothing" : playing.join(" ")));
    }
    sessionEnd();
    registerDevice();  // still announced: named again for its next session
    btCheck();
}

// The session is up: our audio source and sink, and the music that played at car off. Once per session; also when
// only its picture comes (modesChanged owner 1, newVideoStatus 1) and no "connected" (car 2026-11-11 23:19 and
// 2026-11-13 07:52: the picture showed, our audio session was never set up, the call went over Bluetooth alone).
void VendorCarPlay::sessionUp(const char *why)
{
    if (stated)
        return;
    stated = true;
    sessionSince.start();
    if (strcmp(why, "connected"))
        log(QString("%1 without a connection state: taken as connected").arg(why));
    audioSession(true);
    if (carOn)
        resumeRoute();
}

// The music that played at car off: the car made radio its source at car on and the iPhone stays paused. Taking the
// route again asks the iPhone for main audio and presses play (sourceState).
void VendorCarPlay::resumeRoute()
{
    if (resumeMedia && !media.connection) {
        log("music was playing at car off: routing it again");
        setAudioSystemProperty(4, 0);
        route(media, false);
    }
    resumeMedia = false;
}

void VendorCarPlay::sessionEnd()
{
    stated = false;
    layerStale = layerStale || layerApproved;  // the next session starts with the video off; the daemon may hold our approve
    audioSession(false);
    window(false);
    device.clear();
    owner = videoStatus = 0;
    screen.setCarPlay(false);
    np = NowPlaying();
    screen.setNowPlaying(np);
}

void VendorCarPlay::btCheck()
{
    if (bluetoothAllowed() == btAllowed)
        return;
    btAllowed = !btAllowed;
    log(btAllowed ? "no session: Bluetooth allowed again" : "session: Bluetooth off for it");
    emit bluetoothAllowedChanged();
}

// Design SettingsDisplay: the iPhone takes the display size when its session starts.
// shortcut: a running session keeps its size until the iPhone is plugged in again: nothing we can call ends a
// session (CEDevice.disconnect does not, notes/projection.md); find what does when the size matters.
void VendorCarPlay::setWidth(int w)
{
    if (uint(w) == wide)
        return;
    wide = uint(w);
    if (!up)
        return;  // daemonUp sends the properties
    wideScreen();
    if (stated)
        log(QString("size %1: for the iPhone's next session (plug it in again)").arg(w));
}

// ------------------------------------------------------------------------------------------------ now playing (mms)
// GetMetadata(uuid, 256 audio, 4 current, <u 0>, all fields) as MediaPlayer::readTrack, then the cover.
void VendorCarPlay::readTrack()
{
    QDBusMessage m = QDBusMessage::createMethodCall(kMms, "/com/contiautomotive/Multimedia", kPlayback, "GetMetadata");
    m << device << 256 << 4 << QVariant::fromValue(QDBusVariant(0u)) << QVariant::fromValue(Q_UINT64_C(0xffffffffffffffff));
    QDBusConnection::systemBus().callWithCallback(m, this, SLOT(onTrack(QDBusMessage)));
}

// a(sv): Title, Artist, Album, Track Duration (ms); then GetArtwork(uuid, 256, 0, 4, <u 0>) -> (s path, u, i)
void VendorCarPlay::setMeta(const QVariant &list)
{
    QVariantMap mm;
    for (const QVariant &f : plainDBus(list).toList())
        mm.insert(f.toList().value(0).toString(), f.toList().value(1));
    if (mm.isEmpty())
        return;
    np.title = mm.value("Title").toString();
    np.artist = mm.value("Artist").toString();
    np.album = mm.value("Album").toString();
    np.duration = mm.value("Track Duration").toInt();
    np.position = 0;
    np.cover.clear();
    screen.setNowPlaying(np);
    QDBusMessage a = QDBusMessage::createMethodCall(kMms, "/com/contiautomotive/Multimedia", kPlayback, "GetArtwork");
    a << device << 256 << 0 << 4 << QVariant::fromValue(QDBusVariant(0u));
    const QString title = np.title;
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(a), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, title]() {
        w->deleteLater();
        const QDBusMessage r = w->reply();
        const QString path = r.type() == QDBusMessage::ReplyMessage ? plainDBus(r.arguments().value(0)).toList().value(0).toString()
                                                                    : QString();
        if (path.isEmpty() || title != np.title || device.isEmpty())
            return;  // no cover (logged by nobody: phones often have none), or a newer track meanwhile
        np.cover = QUrl::fromLocalFile(path).toString();
        screen.setNowPlaying(np);
    });
}

// TrackChange (uuid, ct, a(sv)) or GetMetadata's reply (a(sv))
void VendorCarPlay::onTrack(const QDBusMessage &m)
{
    if (m.type() == QDBusMessage::ReplyMessage) {
        if (!device.isEmpty())
            setMeta(m.arguments().value(0));
    } else if (m.type() == QDBusMessage::SignalMessage) {
        if (!device.isEmpty() && m.arguments().value(0).toString() == device)
            setMeta(m.arguments().value(2));
    }
}

// PlaybackStatusChange (uuid, ct, (state 1 playing, random, repeat, ...))
void VendorCarPlay::onPlayStatus(const QDBusMessage &m)
{
    if (device.isEmpty() || m.arguments().value(0).toString() != device)
        return;
    np.playing = plainDBus(m.arguments().value(2)).toList().value(0).toInt() == 1;
    screen.setNowPlaying(np);
}

// PlaybackPosition (uuid, u ms)
void VendorCarPlay::onPlayPosition(const QDBusMessage &m)
{
    if (device.isEmpty() || m.arguments().value(0).toString() != device)
        return;
    np.position = int(m.arguments().value(1).toUInt());
    screen.setNowPlaying(np);
}

// (deviceID, appStates a(ii), resources a(ii) (resource, owner))
void VendorCarPlay::onModesChanged(const QDBusMessage &m)
{
    if (!ours(m.arguments().value(0).toString()))
        return;
    const int was = owner;
    owner = 0;
    // (id, value) pairs: app states, then resources (1 main screen, 2 main audio; 1 phone, 2 car). The app state ids
    // are logged as they come (car 2026-12-04: 4 went to 1 for the length of a call).
    QString full;
    for (int i : { 1, 2 }) {
        const QDBusArgument a = m.arguments().value(i).value<QDBusArgument>();
        QStringList pairs;
        a.beginArray();
        while (!a.atEnd()) {
            int id = 0, v = 0;
            a.beginStructure();
            a >> id >> v;
            a.endStructure();
            pairs << QString("%1=%2").arg(id).arg(v);
            if (i == 2 && id == 1)
                owner = v;
        }
        a.endArray();
        full += (i == 1 ? "app states " : "; resources ") + pairs.join(" ");
    }
    if (full != lastModes) {
        lastModes = full;
        log(QString("modes changed: main screen owner %1 (%2)").arg(owner).arg(full));
    } else {
        log(QString("modes changed: main screen owner %1").arg(owner));
    }
    // The screen back with the car while we did not ask for it (car 2026-12-04 10:00-10:02: 3 s after every tap on our
    // tile during a CarPlay call). The iPhone's own car icon also shows here.
    if (was == 1 && owner == 2) {
        const bool asked = screenAskedFor == 1 && screenAsked.isValid() && screenAsked.elapsed() < 3000;
        if (!asked)
            log(QString("screen back to the car without our request, %1 s after it went to the phone (%2)")
                .arg(phoneScreen.isValid() ? phoneScreen.elapsed() / 1000.0 : -1, 0, 'f', 1).arg(full));
    }
    if (owner == 1 && was != 1)
        phoneScreen.start();
    if (owner == 1)
        sessionUp("the iPhone taking the screen");
    if (owner == 1)
        window(true);
    else if (owner == 2)
        window(false);
}

// newVideoStatus(deviceID, i): the iPhone's video starts (1) or stopped (2). The daemon then waits 5 s for our
// setVideoActivationState and lets the video fail without it (its OnSessionVideoPrepare / waitConditionForVideoPrepare,
// notes/projection.md "The daemon's video approve, decoded"). So every status is answered at once, as the vendor app
// does (CCarPlayResourceManager::sltNewVideoStatus): 1 approve, 2 refuse, whatever our window does (hidden, waiting
// for the reverse camera, the car has the screen). Before 2026-11-12 the approve went only once and only for a
// shown window, or 1 s after the iPhone took the screen: a status after that got no answer and the window stayed
// empty (car 2026-11-12, morning drive).
void VendorCarPlay::onVideoStatus(const QDBusMessage &m)
{
    const QString id = m.arguments().value(0).toString();
    if (!ours(id))
        return;
    videoStatus = m.arguments().value(1).toInt();
    log(QString("video status %1").arg(videoStatus));
    if (videoStatus == 1) {
        sessionUp("the video");
        if (layerStale)  // else the daemon takes the approve for the one it still holds and does nothing
            videoAnswer(id, false);
        videoAnswer(id, true);
    } else if (videoStatus == 2) {
        videoAnswer(id, false);
    }
}

// The window as the vendor names it (aarecon 2026-10-30, answered 0; also our video configuration). The bare surface
// name was refused with 3 on the car (2026-11-01 and 2026-11-08: no picture).
static const char kCpLayer[] = "?ivi-name=CARPLAY_MAIN_ZONE&opaque=1";

void VendorCarPlay::videoAnswer(const QString &dev, bool approve, bool again)
{
    layerApproved = approve;
    if (!approve)
        layerStale = false;
    cp("ResourceSynchronization", "setVideoActivationState", QVariantList() << dev << (approve ? 1 : 2) << QString(kCpLayer),
       [this, dev, approve, again](const QDBusMessage &r) {
           // 3: not the daemon's current device (or Cinemo refused the window), so it kept what it held and still
           // waits for an answer. Name the device again and answer once more (an answer it does not get costs the
           // picture for the whole boot).
           if (r.type() != QDBusMessage::ReplyMessage || r.arguments().value(0).toInt() != 3)
               return;
           if (!approve)
               layerStale = true;
           log(QString("video %1 not taken (3)%2").arg(approve ? "approve" : "refuse")
               .arg(again ? "" : ": naming our iPhone to the daemon and answering again"));
           if (!again)
               cp("CEDevice", "connect", QVariantList() << dev << availableType,
                  [this, dev, approve](const QDBusMessage &) { videoAnswer(dev, approve, true); });
       });
}

// Our window follows the screen's owner only (modesChanged, Home, the session's end); ProjectionScreen keeps it
// back while the reverse camera shows.
void VendorCarPlay::window(bool on)
{
    const bool mine = screen.shownSurface() == ProjectionScreen::kCpSurface
                      || screen.waitingSurface() == ProjectionScreen::kCpSurface;
    if (on != mine)
        screen.place(ProjectionScreen::kCpSurface, on);
}

// changeModesRequest for the main screen (resource 1): transfer 1 the car takes it (Home), 2 gives it to the phone (our
// tile). Values as the vendor's tables (Cinemo's small enums, notes/carplay-audio.md: take user-initiated
// (1,1,1,2,1,1), the vendor's initial screen take (1,1,0,1,1,1)). shortcut: the untake values (1,2,0,0,0,0) follow
// the vendor's unborrow row; check the reply on the car.
void VendorCarPlay::screenRequest(int transfer, const char *reason)
{
    screenAsked.start();
    screenAskedFor = transfer;
    modes(transfer == 1 ? QList<int>() << 1 << 1 << 1 << 2 << 1 << 1 : QList<int>() << 1 << 2 << 0 << 0 << 0 << 0, reason);
}

// changeModesRequest(deviceID, appStates a(i), resources a(iiiiii) (resource, transfer, priority, take / borrow /
// unborrow constraint), reason)
void VendorCarPlay::modes(const QList<int> &r, const char *reason)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kCp, kCpPath, "com.contiautomotive.cedc.ResourceSynchronization",
                                                    "changeModesRequest");
    m << device << QVariant::fromValue(QList<CpAppState>())
      << QVariant::fromValue(QList<CpResource>() << CpResource{ r[0], r[1], r[2], r[3], r[4], r[5] }) << QString(reason);
    // without waiting (a Home tap must not hold the screen); the answer is logged when it comes
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 3000), this);
    const QString what = QString("changeModesRequest(resource %1 transfer %2, %3)").arg(r[0]).arg(r[1]).arg(reason);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, what]() {
        w->deleteLater();
        QDBusMessage reply = w->reply();
        log(what + " -> " + (reply.type() == QDBusMessage::ReplyMessage ? QString::number(reply.arguments().value(0).toInt())
                                                                         : reply.errorMessage()));
    });
}

// Sources and sinks available while a session runs (the vendor app, aarecon); at the end every stream stops and
// our routes go.
void VendorCarPlay::audioSession(bool up)
{
    if (!up) {
        for (Stream *s : streams) {
            if (s->active)
                activate(*s, false);
            for (int *c : { &s->connection, &s->micConnection }) {
                if (*c > 0)
                    audioDisconnect("carplay", *c);
                *c = 0;  // also while connecting or waiting to try again: the reply then disconnects
            }
            s->playing = s->routerOn = false;
        }
    }
    audioSource.setAvailable(up);
    audioSink.setAvailable(up);
}

QString VendorCarPlay::streamState(const Stream &s) const
{
    return QString("route %1, router %2, daemon told %3").arg(s.connection > 0 ? QString::number(s.connection)
                                                                : s.connection == -1 ? QString("being made") : QString("none"))
        .arg(s.routerOn ? "on" : "off").arg(s.active ? "on" : "off");
}

// newAudioStatus(deviceID, audioType, streamID, direction, connState 1 start / 2 stop, sampleRate). Types (daemon):
// 1 default, 2 alert, 3 media, 4 telephony, 5 Siri, 7 FaceTime; stream 1 main, 2 alt (navigation prompts).
void VendorCarPlay::onAudioStatus(const QDBusMessage &m)
{
    QVariantList a = m.arguments();
    if (a.value(0).toString() != device)
        return;
    int type = a.value(1).toInt(), stream = a.value(2).toInt(), state = a.value(4).toInt();
    log(QString("audio type %1 stream %2 %3 (direction %4, %5 Hz)").arg(type).arg(stream)
        .arg(state == 1 ? "starts" : "stops").arg(a.value(3).toInt()).arg(a.value(5).toUInt()));
    // as the vendor's getAudioSourceIDFromAudioType (notes/carplay-audio.md)
    Stream *s = stream == 2 ? &alt : (type == 0 || type == 3 || type == 6) ? &media : type == 2 ? &ringtone
              : type == 4 ? &phone : type == 7 ? &facetime : type == 5 ? &siriAudio : 0;
    if (!s) {
        log("  not handled (default audio)");
        return;
    }
    if (state == 1) {
        s->playing = true;
        s->rate = a.value(5).toUInt();
        s->since.start();
        if (!s->connection) {
            if (s == &media)
                setAudioSystemProperty(4, 0);  // shortcut: the vendor first reads property 4 and sets it only if not 0
            route(*s, false);  // the router turns the source on (sourceState)
            if (s->micSource)
                route(*s, true);  // SINK_DIPO, our usb_phone (vendor: after the route)
        }
        if (s->routerOn && !s->active)
            activate(*s, true);
    } else if (state == 2) {
        // how long the iPhone played it and what it had (car 2026-12-04 07:37:56: music stopped after 2.4 s, cause unknown)
        log(QString("  %1 ran %2 s; %3%4").arg(s->name).arg(s->since.isValid() ? s->since.elapsed() / 1000.0 : -1, 0, 'f', 1)
            .arg(streamState(*s)).arg(carOn ? "" : ", car off"));
        if (s->active)
            activate(*s, false);
        s->playing = false;
        if (s != &media) {  // media keeps its route (vendor)
            for (int *c : { &s->connection, &s->micConnection }) {
                if (*c > 0)
                    audioDisconnect("carplay", *c);
                *c = 0;
            }
            s->routerOn = false;
        }
    }
}

// AudioManager Connect for a stream's route (mic: its microphone's route to 44); the id is -1 while connecting and
// while a refused route waits to be tried again, and the route goes again if the stream or session ended meanwhile.
void VendorCarPlay::route(Stream &s, bool mic, int attempt)
{
    (mic ? s.micConnection : s.connection) = -1;
    audioConnect("carplay", mic ? s.micSource : s.source, mic ? 44 : s.sink, this, [this, &s, mic, attempt](int id) {
        int &c = mic ? s.micConnection : s.connection;
        if (c != -1) {
            if (id)
                audioDisconnect("carplay", id);
            return;
        }
        if (id)
            c = id;
        else
            routeFailed(s, mic, attempt);
    });
}

// A route the router did not make. The car refuses every route (7, not possible) while it is off (2026-11-30 16:57,
// 2026-12-04 09:59), and at car on it refused ours and made the same route itself 95 ms later (2026-12-04 07:37:44,
// connection 11 for 35->1; our later tries got 5, already there, and the route stayed unknown to us). So: a route
// that is there (GetListMainConnections) is taken as ours; with the car on one is tried again every second, 3 times;
// with the car off again at car on (setCarOn). The daemon ends a stream it gets no setAudioActivationState for within
// 5 s and the session 5 s after that (both times the same, 2026-11-30 and 2026-12-04): once no try is due it is told
// to play all the same (answerWithoutRoute; silent until the route comes, the session stays).
// shortcut: a refuse instead may let the iPhone keep the audio itself; untried, so the answer known to keep the session.
void VendorCarPlay::routeFailed(Stream &s, bool mic, int attempt)
{
    const int source = mic ? s.micSource : s.source, sink = mic ? 44 : s.sink;
    QDBusMessage m = QDBusMessage::createMethodCall(kAudioManager, kAudioManagerPath, kAudioCommand, "GetListMainConnections");
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, &s, mic, attempt, source, sink]() {
        w->deleteLater();
        int &c = mic ? s.micConnection : s.connection;
        if (c != -1)  // the stream or session ended meanwhile
            return;
        int found = 0;
        // (result n, a(qqqnn)): connection id, source, sink, delay, state (AudioRoute::onConnections)
        for (const QVariant &v : plainDBus(w->reply().arguments().value(1)).toList()) {
            QVariantList f = v.toList();
            if (f.size() >= 5 && f[1].toInt() == source && f[2].toInt() == sink)
                found = f[0].toInt();
        }
        if (found) {
            c = found;
            log(QString("audio route %1->%2 is there already as connection %3: taken as ours").arg(source).arg(sink).arg(found));
            return;
        }
        const bool again = carOn && attempt < 3;
        log(QString("audio route %1->%2 not made (try %3%4): %5").arg(source).arg(sink).arg(attempt).arg(carOn ? "" : ", car off")
            .arg(again ? "trying again in 1 s" : carOn ? "given up" : "trying again at car on"));
        if (again) {
            QTimer::singleShot(1000, this, [this, &s, mic, attempt]() {
                if ((mic ? s.micConnection : s.connection) == -1)
                    route(s, mic, attempt + 1);
            });
            return;
        }
        c = 0;
        if (!mic)
            answerWithoutRoute(s);
    });
}

void VendorCarPlay::answerWithoutRoute(Stream &s)
{
    if (!s.playing || s.active)
        return;
    log(QString("%1: answering the daemon without a route, %2 s after its start (it ends a stream with no answer in 5 s)")
        .arg(s.name).arg(s.since.isValid() ? s.since.elapsed() / 1000.0 : -1, 0, 'f', 1));
    activate(s, true);
}

// The router (AsyncSetSourceState, before our ack): 1 on, 2 off (another source took over), 3 paused.
void VendorCarPlay::sourceState(const QString &name, int state)
{
    Stream *s = 0;
    for (Stream *x : streams)
        if (name == x->name)
            s = x;
    if (!s || device.isEmpty())
        return;
    bool was = s->routerOn;
    s->routerOn = state == 1;
    if (s->playing && s->routerOn != was) {
        if (s->active != s->routerOn)  // a stream told to play without a route is not told again when its route comes
            activate(*s, s->routerOn);
    } else if (s == &media && state == 1 && !s->playing) {
        // CarPlay picked as the car's source while the phone is quiet: ask for main audio and press play (vendor)
        modes(QList<int>() << 2 << 1 << 1 << 2 << 1 << 1, "ChangeModesReq for main audio");
        cp("CEDevice", "sendKeyEvent", QVariantList() << device << 0 << 1u);  // (s deviceID, i keyID, u status)
        cp("CEDevice", "sendKeyEvent", QVariantList() << device << 0 << 0u);
    }
}

// setAudioActivationState(deviceID, 1 activate / 2 deactivate, devices): the daemon plays on that ALSA device (calls:
// microphone device first, then the speaker one, as the vendor). Calls tell hfc first, on and off, and a call's
// audio starts only once hfc answered (hfcWait), as with the vendor app (notes/carplay-audio.md "Calls: what the
// vendor does around hfc"): until 2026-11-23 the daemon was told 12 ms after hfc, both then opened the two ends of
// the synchroloop ports at the same time, and hfc refused 4 of 6 calls (ack 0, silent call).
void VendorCarPlay::activate(Stream &s, bool on)
{
    s.active = on;
    if (s.hfcType) {
        hfcRequest++;
        if (hfc(s, on) && on)
            return;  // sendActivation when hfc answered
    }
    sendActivation(s, on);
}

void VendorCarPlay::sendActivation(const Stream &s, bool on, bool fallback)
{
    QList<CpAudioDevice> d;
    if (fallback) {  // the vendor's createAudioDeviceProperties(0): asound.conf's "default" is PulseAudio
        d << CpAudioDevice{ "default", 0, 1, 1, 1 } << CpAudioDevice{ "default", 0, 1, 1, 2 };
    } else {
        if (s.upAlsa)
            d << CpAudioDevice{ s.upAlsa, 0, s.type, s.streamType, 1 };
        d << CpAudioDevice{ s.alsa, 0, s.type, s.streamType, s.direction };
    }
    if (s.hfcType)
        log(QString("call audio %1 on %2%3").arg(on ? "start" : "stop").arg(fallback ? "default + default" : QString("%1 + %2").arg(s.upAlsa).arg(s.alsa))
            .arg(hfcAsked.isValid() ? QString(", %1 ms after hfc was asked").arg(hfcAsked.elapsed()) : QString()));
    cp("ResourceSynchronization", "setAudioActivationState", QVariantList() << device << (on ? 1 : 2) << QVariant::fromValue(d));
}

// hfc's CarPlay request (vendor write_pipe, notes/carplay-audio.md "hfc pipes"): 20 bytes into /tmp/HFCWritePipe, hfc
// echoes them into /tmp/HFCReadPipe (byte 16: 1 ack, 0 refused). hfc then opens its echo-cancelling synchroloop ports.
// Returns whether the request went out (false without hfc, on the laptop: logged, the call goes on without its path).
// Nothing here blocks the GUI thread. Everything is logged with its bytes and times (owner, 2026-11-23: "lots of
// logging so we can figure out what goes wrong next time").
bool VendorCarPlay::hfc(const Stream &s, bool on, int attempt)
{
    struct {
        quint32 rate, state;
        qint16 volume;
        quint16 zero;
        quint32 type;
        quint8 ack, pad[3];
    } req = { s.rate, on ? 1u : 2u, qint16(on ? 0 : -3000), 0, quint32(s.hfcType), 1, { 0, 0, 0 } };
    static_assert(sizeof req == 20, "hfc's record");
    const QByteArray dir = qEnvironmentVariableIsSet("NACHMI_HFC_DIR") ? qgetenv("NACHMI_HFC_DIR") : QByteArray("/tmp");  // hfc-check.sh
    int in = ::open((dir + "/HFCReadPipe").constData(), O_RDONLY | O_NONBLOCK);
    const int inErr = errno;
    char junk[64];
    ssize_t old = 0, n;
    while (in >= 0 && (n = ::read(in, junk, sizeof junk)) > 0)  // an old answer is not this one's ack
        old += n;
    int out = ::open((dir + "/HFCWritePipe").constData(), O_WRONLY | O_NONBLOCK);  // fails (ENXIO) at once if hfc does not read it
    bool sent = out >= 0 && ::write(out, &req, sizeof req) == sizeof req;
    int err = errno;
    if (out >= 0)
        ::close(out);
    QString streamsNow;
    for (const Stream *x : streams)
        if (x->playing || x->routerOn || x->connection || x->micConnection)
            streamsNow += QString(" %1:%2%3/%4/%5").arg(x->name).arg(x->playing ? "p" : "-").arg(x->routerOn ? "r" : "-")
                          .arg(x->connection).arg(x->micConnection);
    log(QString("hfc %1 (type %2, %3 Hz): %4, try %5, bytes %6, read pipe %7, %8 old bytes flushed, last off %9 ago, streams%10")
        .arg(on ? "on" : "off").arg(s.hfcType).arg(s.rate)
        .arg(sent ? "sent" : QString("not sent (%1)").arg(strerror(err))).arg(attempt + 1)
        .arg(QString(QByteArray(reinterpret_cast<const char *>(&req), sizeof req).toHex()))
        .arg(in >= 0 ? QString("open") : QString("not open (%1)").arg(strerror(inErr))).arg(old)
        .arg(hfcOff.isValid() ? QString("%1 ms").arg(hfcOff.elapsed()) : QString("never"))
        .arg(streamsNow.isEmpty() ? QString(" none") : streamsNow));
    hfcAsked.start();
    if (!on)
        hfcOff.start();
    if (in < 0 || !sent) {
        if (in >= 0)
            ::close(in);
        return false;
    }
    if (on) {
        hfcWait(in, &s, attempt, hfcRequest, 0, false);
        return true;
    }
    QTimer::singleShot(1000, this, [this, in]() {  // off: the answer is only logged
        hfcAnswer(in);
        ::close(in);
    });
    return true;
}

// One read of hfc's answer: 1 ack, 0 refused, -1 nothing (yet). Logged with its bytes and how long hfc took.
int VendorCarPlay::hfcAnswer(int in)
{
    quint8 ack[20];
    const ssize_t n = ::read(in, ack, sizeof ack);
    if (n == sizeof ack) {
        log(QString("hfc ack %1 after %2 ms, bytes %3").arg(ack[16]).arg(hfcAsked.elapsed())
            .arg(QString(QByteArray(reinterpret_cast<const char *>(ack), sizeof ack).toHex())));
        return ack[16] ? 1 : 0;
    }
    if (n > 0)
        log(QString("hfc: answer of %1 bytes, not 20: %2").arg(n).arg(QString(QByteArray(reinterpret_cast<const char *>(ack), int(n)).toHex())));
    return -1;
}

// The answer to an "on", looked for every 50 ms for 1 s (the vendor: 4 reads of 250 ms, on until byte 16 is 1). As
// the vendor's sltSourceState was written (notes/carplay-audio.md; owner, 2026-11-23: "act the same as the vendor,
// with the fallback"): ack 1 -> the call's audio on the synchroloop ports. None in that second -> asked a second
// time. None again -> the audio on the "default" devices, and then on the synchroloop ports all the same.
// In the vendor's build the second try and the fallback never ran (its write_pipe always returns true, disassembly
// 37d6c658), so both are untried on any car: what the daemon does with two activations is to be seen there.
// A call that ended or a newer one drops this.
void VendorCarPlay::hfcWait(int in, const Stream *s, int attempt, int request, int tries, bool refused)
{
    QTimer::singleShot(50, this, [this, in, s, attempt, request, tries, refused]() {
        if (request != hfcRequest) {
            log(QString("hfc: try %1 dropped after %2 ms (the call ended or a new one began)").arg(attempt + 1).arg(hfcAsked.elapsed()));
            ::close(in);
            return;
        }
        const int answer = hfcAnswer(in);
        if (answer == 0 && !refused)
            hfcSnapshot();  // the moment hfc said no
        if (answer != 1 && tries + 1 < 20) {
            hfcWait(in, s, attempt, request, tries + 1, refused || answer == 0);
            return;
        }
        ::close(in);
        if (answer == 1) {
            sendActivation(*s, true);
            return;
        }
        log(QString("hfc: try %1 got %2 in %3 ms").arg(attempt + 1).arg(refused || answer == 0 ? "a refusal" : "no answer").arg(hfcAsked.elapsed()));
        if (attempt == 0 && hfc(*s, true, 1))
            return;  // asked again; that wait starts the audio
        log("hfc refused the call twice: its audio on the default devices, then on the synchroloop ports");
        sendActivation(*s, true, true);
        sendActivation(*s, true);
    });
}

// What the unit looks like when hfc refuses: who runs, the shared memory and semaphores of the synchroloop ports, the
// pipes, the sound cards. Into our log, from a shell of its own (nothing waits for it).
void VendorCarPlay::hfcSnapshot()
{
    QProcess *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::ForwardedChannels);
    connect(p, SIGNAL(finished(int)), p, SLOT(deleteLater()));
    p->start("/bin/sh", QStringList() << "-c" <<
             "exec 2>&1; echo 'carplay: hfc snapshot:'; ps | grep -E 'hfc|conn_Digital|btsvc|PhonePlugin|AudioManager' | grep -v grep;"
             " ls -la /dev/shm /tmp/HFCReadPipe /tmp/HFCWritePipe; ipcs -s; ipcs -m; cat /proc/asound/pcm; cat /proc/loadavg;"
             " echo 'carplay: hfc snapshot end'");
}

// Bluetooth.Manager.SelectAudioSampleRateStatus: the answer to hfc's request for the Bluetooth audio clock.
void VendorCarPlay::onBtClock(const QDBusMessage &m)
{
    QStringList v;
    for (const QVariant &a : m.arguments()) {
        if (a.userType() == qMetaTypeId<QDBusArgument>() && m.signature() == "(uub)") {
            const QDBusArgument s = a.value<QDBusArgument>();
            uint x = 0, y = 0;
            bool ok = false;
            s.beginStructure();
            s >> x >> y >> ok;
            s.endStructure();
            v << QString("%1 %2 %3").arg(x).arg(y).arg(ok ? "true" : "false");
        } else {
            v << a.toString();
        }
    }
    log(QString("Bluetooth clock status (%1): %2%3").arg(m.signature()).arg(v.join(" "))
        .arg(hfcAsked.isValid() ? QString(", %1 ms after hfc was asked").arg(hfcAsked.elapsed()) : QString()));
}

// newBTPermissionState(iPhone's Bluetooth address, allowed): the vendor app switched the car's whole Bluetooth off for
// the session (Manager.Disable) and on at the end (Enable), which drops every paired phone (aarecon). We do the same
// from the session itself (bluetoothAllowed, btCheck): the signal also comes with the car off, before any connect
// (car 2026-11-13 07:51), and its address is not the paired device's, so one phone cannot be picked by it.
// shortcut: every paired phone drops for the session; pick the iPhone alone once its two addresses can be matched.
void VendorCarPlay::onBtPermission(const QDBusMessage &m)
{
    log(QString("Bluetooth permission %1 %2").arg(m.arguments().value(0).toString())
        .arg(m.arguments().value(1).toBool()));
}

// newAudioFadeOutRequest(deviceID, ms, volume) / newAudioFadeInRequest(deviceID, ms): the vendor's system properties.
void VendorCarPlay::onFade(const QDBusMessage &m)
{
    bool out = m.member() == "newAudioFadeOutRequest";
    log(QString("audio fade %1").arg(out ? "out" : "in"));
    setAudioSystemProperty(17, out ? 1 : 0);
    setAudioSystemProperty(43, out ? 1 : 0);
}

void VendorCarPlay::cp(const char *iface, const char *method, const QVariantList &args,
                       std::function<void(const QDBusMessage &)> done)
{
    callAsync("carplay", kCp, kCpPath, QString("com.contiautomotive.cedc.") + iface, method, args, this, done);
}

void VendorCarPlay::siri()
{
    if (!connected())
        return;
    cp("CEDevice", "requestSiri", QVariantList() << 2);
    cp("CEDevice", "requestSiri", QVariantList() << 3);
}
