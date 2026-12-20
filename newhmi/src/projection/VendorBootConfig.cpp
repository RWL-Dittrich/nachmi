#include "VendorBootConfig.h"
#include "../common/DBus.h"
#include "../common/Log.h"
#include "../settings/SystemStore.h"
#include <QtCore/qhash.h>
#include <QtCore/quuid.h>
#include <QTimer>
#include <QtCore/qbytearray.h>
#include <QtCore/qfile.h>
#include <QtCore/qtimer.h>
#include <QtCore/qlist.h>
#include <QtCore/qstringlist.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusmetatype.h>
#include <cstdio>

// Values as the vendor apps sent them on this car (boot capture 2026-11-01, dbus.log.gz). Types from the vendor
// apps' QtDBus marshalling helpers (libAndroidAutoAppFramework.so, libCarPlayAppFwkService.so), the top-level
// arguments from the daemons' introspection.
// This car's own values (Bluetooth address, vehicle id) are read on the unit (ADR-0018).
// shortcut: the firmware version and model names are written in; recapture with bootstart/bootcap after a firmware
// update or a different unit.

bool bootMode()
{
    return qEnvironmentVariableIsSet("NACHMI_BOOT");
}

QString carBluetoothAddress()
{
    if (qEnvironmentVariableIsSet("NACHMI_BTADDR"))
        return QString(qgetenv("NACHMI_BTADDR"));
    QFile f("/sys/class/net/conti_pan/address");
    return f.open(QIODevice::ReadOnly) ? QString(f.readAll()).trimmed().toUpper() : QString();
}

void whenCarBluetoothKnown(QObject *context, std::function<void()> fn)
{
    if (!carBluetoothAddress().isEmpty()) {
        fn();
        return;
    }
    logLine("boot config", "conti_pan has no address yet: waiting for the car's Bluetooth address");
    QTimer *t = new QTimer(context);
    QObject::connect(t, &QTimer::timeout, [t, fn]() {
        if (carBluetoothAddress().isEmpty())
            return;
        t->stop();
        t->deleteLater();
        fn();
    });
    t->start(500);
}

// Made once, then read back from SystemStore::dir(); kept in memory too, so one run never sends two values.
static QString keptId(const char *name, const QString &fresh)
{
    static QHash<QString, QString> seen;
    QString &id = seen[name];
    if (!id.isEmpty())
        return id;
    QFile f(SystemStore::dir() + "/" + name);
    if (f.open(QIODevice::ReadOnly))
        id = QString(f.readAll()).trimmed();
    f.close();
    if (id.isEmpty()) {
        id = fresh;
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write(id.toLatin1());
        else
            logLine("boot config", QString("%1 not kept: %2").arg(name, f.errorString()));
    }
    return id;
}

QString carPlayDisplayUuid()
{
    return keptId("carplay-display-uuid", QUuid::createUuid().toString().mid(1, 36));
}

QString androidAutoVehicleId()
{
    return keptId("androidauto-vehicle-id", QString(QUuid::createUuid().toRfc4122().toHex().left(20)));
}

namespace {
// (i): the a(i) lists (Bluetooth pairing, key codes, sensors, fuel and connector types)
struct BootI {
    int v;
};
// (iii): CarPlay main/alt audio formats
struct BootIii {
    int a, b, c;
};
// (iuu): CarPlay audio latencies
struct BootIuu {
    int a;
    uint b, c;
};
// (suiii): an audio device (ALSA name, 0, audio type, stream type, direction), both daemons
struct BootAudioDevice {
    QString alsa;
    uint zero;
    int type, stream, direction;
};
// (ayyy), (uyyy): the Bluetooth reconnection list, a device (address, 3 for the most recent phone else 1, 5) and a
// profile (HFP or A2DP, as in the history, 1, 5); types from the service's introspection, values as recorded.
struct BootBtDevice {
    QByteArray addr;
    uchar order, b;
};
struct BootBtProfile {
    uint profile;
    uchar n, a, b;
};
}  // namespace
Q_DECLARE_METATYPE(BootBtDevice)
Q_DECLARE_METATYPE(QList<BootBtDevice>)
Q_DECLARE_METATYPE(BootBtProfile)
Q_DECLARE_METATYPE(QList<BootBtProfile>)
Q_DECLARE_METATYPE(BootI)
Q_DECLARE_METATYPE(QList<BootI>)
Q_DECLARE_METATYPE(BootIii)
Q_DECLARE_METATYPE(QList<BootIii>)
Q_DECLARE_METATYPE(BootIuu)
Q_DECLARE_METATYPE(QList<BootIuu>)
Q_DECLARE_METATYPE(BootAudioDevice)
Q_DECLARE_METATYPE(QList<BootAudioDevice>)

static QDBusArgument &operator<<(QDBusArgument &a, const BootI &x)
{
    a.beginStructure(); a << x.v; a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, BootI &x)
{
    a.beginStructure(); a >> x.v; a.endStructure();
    return a;
}
static QDBusArgument &operator<<(QDBusArgument &a, const BootIii &x)
{
    a.beginStructure(); a << x.a << x.b << x.c; a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, BootIii &x)
{
    a.beginStructure(); a >> x.a >> x.b >> x.c; a.endStructure();
    return a;
}
static QDBusArgument &operator<<(QDBusArgument &a, const BootIuu &x)
{
    a.beginStructure(); a << x.a << x.b << x.c; a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, BootIuu &x)
{
    a.beginStructure(); a >> x.a >> x.b >> x.c; a.endStructure();
    return a;
}
static QDBusArgument &operator<<(QDBusArgument &a, const BootAudioDevice &x)
{
    a.beginStructure(); a << x.alsa << x.zero << x.type << x.stream << x.direction; a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, BootAudioDevice &x)
{
    a.beginStructure(); a >> x.alsa >> x.zero >> x.type >> x.stream >> x.direction; a.endStructure();
    return a;
}

static QDBusArgument &operator<<(QDBusArgument &a, const BootBtDevice &x)
{
    a.beginStructure(); a << x.addr << x.order << x.b; a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, BootBtDevice &x)
{
    a.beginStructure(); a >> x.addr >> x.order >> x.b; a.endStructure();
    return a;
}
static QDBusArgument &operator<<(QDBusArgument &a, const BootBtProfile &x)
{
    a.beginStructure(); a << x.profile << x.n << x.a << x.b; a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, BootBtProfile &x)
{
    a.beginStructure(); a >> x.profile >> x.n >> x.a >> x.b; a.endStructure();
    return a;
}

static void registerTypes()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    qDBusRegisterMetaType<BootI>();
    qDBusRegisterMetaType<QList<BootI> >();
    qDBusRegisterMetaType<BootIii>();
    qDBusRegisterMetaType<QList<BootIii> >();
    qDBusRegisterMetaType<BootIuu>();
    qDBusRegisterMetaType<QList<BootIuu> >();
    qDBusRegisterMetaType<BootAudioDevice>();
    qDBusRegisterMetaType<QList<BootAudioDevice> >();
    qDBusRegisterMetaType<BootBtDevice>();
    qDBusRegisterMetaType<QList<BootBtDevice> >();
    qDBusRegisterMetaType<BootBtProfile>();
    qDBusRegisterMetaType<QList<BootBtProfile> >();
}

static QList<BootI> ints(std::initializer_list<int> l)
{
    QList<BootI> out;
    for (int v : l)
        out << BootI{ v };
    return out;
}
static QVariant q(int n) { return QVariant::fromValue(quint16(n)); }

// A struct of plain values, e.g. st() << "a" << 1u: QtDBus sends the QDBusArgument as it is.
namespace {
struct St {
    QDBusArgument a;
    St() { a.beginStructure(); }
    template <typename T> St &operator<<(const T &v) { a << v; return *this; }
    operator QVariant() { a.endStructure(); return QVariant::fromValue(a); }
};
}  // namespace

struct BootCall {
    const char *iface, *method, *sig;  // sig: the vendor's types, checked by bootConfigSelfTest
    QVariantList args;
};

static QList<BootCall> aapCalls()
{
    registerTypes();
    const QList<BootAudioDevice> audio = QList<BootAudioDevice>()
        << BootAudioDevice{ "hw:imxspdif,0", 16000, 7, 2, 1 } << BootAudioDevice{ "hw:imxesai,1", 48000, 3, 2, 1 }
        << BootAudioDevice{ "voice", 16000, 5, 1, 1 };
    const QString certs = "/Data/mnt-wt/public/efs/androidauto/0/";
    return QList<BootCall>()
        << BootCall{ "Configuration", "setBluetoothConfiguration", "(sa(i))",
                     QVariantList() << (St() << carBluetoothAddress() << ints({ 2 })) }
        << BootCall{ "Configuration", "setSystemAudioConfiguration", "a(suiii)q",
                     QVariantList() << QVariant::fromValue(audio) << q(3) }
        << BootCall{ "Configuration", "setScreenConfiguration", "(iuu)", QVariantList() << (St() << 3 << 1280u << 720u) }
        << BootCall{ "Configuration", "setNavigationConfiguration", "(uuuui)",
                     QVariantList() << (St() << 1000u << 0u << 0u << 0u << 2) }
        << BootCall{ "Configuration", "setKeyConfiguration", "qa(i)",
                     QVariantList() << q(6) << QVariant::fromValue(ints({ 87, 88, 230, 126, 127, 227 })) }
        << BootCall{ "Configuration", "setAapIconPath", "s", QVariantList() << QString("/tmp/androidauto/") }
        << BootCall{ "Configuration", "setVehicleConfiguration", "(ssssi)",
                     QVariantList() << (St() << QString("Peugeot") << QString("Peugeot Carline 26") << QString("multi")
                                             << androidAutoVehicleId() << 1) }
        << BootCall{ "Configuration", "setCertificateConfiguration", "(sss)",
                     QVariantList() << (St() << certs + "rcc.crt" << certs + "ccc.crt" << certs + "cpk.crt") }
        << BootCall{ "Configuration", "setSensorConfiguration", "qa(i)s",
                     QVariantList() << q(7) << QVariant::fromValue(ints({ 10, 13, 7, 1, 21, 20, 3 }))
                                    << QString("/tmp/AndroidAutoPipe") }
        << BootCall{ "Configuration", "setHeadUnitConfiguration", "(sssss)",
                     QVariantList() << (St() << QString("Continental") << QString("NAC WAVE 4.4  10\"  HW2019")
                                             << QString("multi") << QString("44.07.33.32_NAC-r0") << QString("Peugeot")) }
        // (bbbbbuu): the introspection says (bbbbbu), the vendor app marshals two uints (3000, 950)
        << BootCall{ "Configuration", "setSessionConfiguration", "(bbbbbuu)",
                     QVariantList() << (St() << false << false << false << false << false << 3000u << 950u) }
        << BootCall{ "Configuration", "setSensorLocationCharacterization", "(bbbbbbbbb)",
                     QVariantList() << (St() << false << false << false << false << false << false << true << false << false) }
        << BootCall{ "Configuration", "setFuelType", "qa(i)", QVariantList() << q(1) << QVariant::fromValue(ints({ 10 })) }
        << BootCall{ "Configuration", "setEvConnectorType", "qa(i)",
                     QVariantList() << q(1) << QVariant::fromValue(ints({ 5 })) };
}

static QList<BootCall> cedcCalls()
{
    registerTypes();
    const QList<BootIii> formats = QList<BootIii>() << BootIii{ 8, 34900, 34900 } << BootIii{ 2, 34816, 34816 }
        << BootIii{ 1, 34896, 34896 } << BootIii{ 3, 34816, 34816 } << BootIii{ 4, 84, 84 } << BootIii{ 5, 64, 64 };
    const QList<BootIuu> latencies = QList<BootIuu>() << BootIuu{ 3, 129000, 0 } << BootIuu{ 1, 104000, 75000 }
        << BootIuu{ 2, 129000, 0 } << BootIuu{ 5, 98000, 48000 } << BootIuu{ 7, 89000, 55000 }
        << BootIuu{ 4, 89000, 55000 } << BootIuu{ 8, 89000, 55000 };
    const QList<BootAudioDevice> audio = QList<BootAudioDevice>()
        << BootAudioDevice{ "cpalt", 0, 2, 2, 2 } << BootAudioDevice{ "hw:imxesai,1", 0, 3, 1, 2 }
        << BootAudioDevice{ "synchroloop-0-tx", 0, 4, 1, 3 } << BootAudioDevice{ "synchroloop-0-tx", 0, 5, 1, 3 }
        << BootAudioDevice{ "synchroloop-0-tx", 0, 7, 1, 3 };
    return QList<BootCall>()
        << BootCall{ "Configuration", "setAudioFormats", "a(iii)a(iii)",
                     QVariantList() << QVariant::fromValue(formats) << QVariant::fromValue(formats) }
        << BootCall{ "Configuration", "setAudioLatencies", "a(iuu)", QVariantList() << QVariant::fromValue(latencies) }
        << BootCall{ "Configuration", "setAudioBuffer", "u", QVariantList() << 80u }
        << BootCall{ "Configuration", "setAvailableKeys", "u", QVariantList() << 557u }
        << BootCall{ "Configuration", "setAudioConfiguration", "a(suiii)q", QVariantList() << QVariant::fromValue(audio) << q(5) }
        << BootCall{ "Configuration", "setVideoConfiguration", "asq",
                     QVariantList() << QStringList{ "?ivi-name=CARPLAY_MAIN_ZONE&opaque=1",
                                                    "?ivi-name=CARPLAY_LOW_NOTIFICATION_ZONE&opaque=1" } << q(2) };
}

// The one sound setting only the vendor audio app restores at boot: AVC (sink 1 sound property 26) on, as on this car.
// Speed-dependent volume (33), user profile (1) and the volume come back without it (core audio adapter, AudioManager).
static QList<BootCall> audioCalls()
{
    return QList<BootCall>()
        << BootCall{ "", "SetMainSinkSoundProperty", "q(nn)",
                     QVariantList() << QVariant::fromValue(quint16(1)) << (St() << qint16(26) << qint16(1)) };
}

void sendAudioBootConfig(QObject *context)
{
    for (const BootCall &c : audioCalls())
        callAsync("sound", "com.contiautomotive.Multimedia.AudioManager", "/com/contiautomotive/Multimedia/AudioManager",
                  "org.genivi.audiomanager.CommandInterface", c.method, c.args, context);
}

// The reconnection list the vendor ConnectivityApplication writes from GetConnectionHistory (plain values, as
// plainDBus gives them). Rule read from two recordings (one phone: boot capture 2026-11-01; two phones: aarecon
// 2026-10-30): each history device keeps its address and last field, its middle field becomes 3 for the most recent
// phone (the first in the history) and 1 for the others; HFP comes before A2DP, each keeps its count, then 1, 5.
// shortcut: inferred from two recordings, not from the vendor code; decode libBluetoothAL if reconnecting misbehaves.
struct BtSequencer {
    QList<BootBtDevice> devices;
    QList<BootBtProfile> profiles;
};
static QByteArray bytesOf(const QVariant &v)
{
    if (v.type() == QVariant::ByteArray)
        return v.toByteArray();
    QByteArray b;
    for (const QVariant &x : v.toList())
        b.append(char(x.toInt()));
    return b;
}
static BtSequencer btSequencer(const QVariant &historyDevices, const QVariant &historyProfiles)
{
    BtSequencer out;
    QByteArray latest;
    for (const QVariant &d : historyDevices.toList()) {
        const QVariantList f = d.toList();
        if (f.size() < 3)
            continue;
        const QByteArray a = bytesOf(f[0]);
        if (latest.isEmpty())
            latest = a;
        out.devices << BootBtDevice{ a, uchar(a == latest ? 3 : 1), uchar(f[2].toUInt()) };
    }
    for (uint want : { 4383u, 4362u })  // HFP, then A2DP
        for (const QVariant &p : historyProfiles.toList()) {
            const QVariantList f = p.toList();
            if (f.size() >= 2 && f[0].toUInt() == want)
                out.profiles << BootBtProfile{ want, uchar(f[1].toUInt()), 1, 5 };
        }
    return out;
}
static QVariantList btSequencerArgs(const BtSequencer &q)
{
    registerTypes();
    return QVariantList() << QVariant::fromValue(q.devices) << QVariant::fromValue(q.profiles)
                          << (St() << uchar(5) << uchar(30) << uchar(100) << uchar(5));
}

// Each car off (sendBluetoothOff) ends a set-up that is still waiting for the chip.
static int btGeneration = 0;

static void bluetoothSetUp(QObject *context, std::function<void()> done, int generation, int attempt)
{
    const QString s = "com.contiautomotive.Bluetooth.MgrService", p = "/com/contiautomotive/Bluetooth/BtObject",
                  i = "com.contiautomotive.Bluetooth.Manager";
    // Enable wakes the chip: everything before it is refused ("chip is in sleep mode")
    callAsync("bluetooth", s, p, i, "Enable", QVariantList(), context, [=](const QDBusMessage &) {
        callAsync("bluetooth", s, p, i, "SetHostName", QVariantList() << QString("BT_PEUGEOT"), context, [=](const QDBusMessage &h) {
            // Enable answers before the chip is awake when it comes right after a Disable (car off and on within 3 s,
            // car 2026-11-11 23:19: every call 10-40 ms later was refused, awake 5 s later, and no phone came back):
            // the whole set-up again a second later, until it is taken or the car goes off.
            if (h.type() == QDBusMessage::ErrorMessage && h.errorMessage().contains("sleep mode") && attempt < 15) {
                QTimer::singleShot(1000, context, [=]() {
                    if (generation == btGeneration)
                        bluetoothSetUp(context, done, generation, attempt + 1);
                });
                return;
            }
            callAsync("bluetooth", s, p, i, "EnterPairableMode", QVariantList() << QVariant::fromValue(0u), context);
            callAsync("bluetooth", s, p, i, "GetConnectionHistory", QVariantList(), context, [=](const QDBusMessage &r) {
                const BtSequencer q = r.type() == QDBusMessage::ReplyMessage
                    ? btSequencer(plainDBus(r.arguments().value(0)), plainDBus(r.arguments().value(1))) : BtSequencer();
                if (!q.devices.isEmpty())
                    callAsync("bluetooth", s, p, i, "WriteReconnectionSequencer", btSequencerArgs(q), context);
                callAsync("bluetooth", s, p, i, "AutoReconnect", QVariantList() << true, context, [=](const QDBusMessage &) {
                    if (done)
                        done();
                });
            });
        });
    }, 10000);
}

void sendBluetoothBootConfig(QObject *context, std::function<void()> done)
{
    bluetoothSetUp(context, done, btGeneration, 0);
}

void sendBluetoothOff(QObject *context)
{
    ++btGeneration;
    callAsync("bluetooth", "com.contiautomotive.Bluetooth.MgrService", "/com/contiautomotive/Bluetooth/BtObject",
              "com.contiautomotive.Bluetooth.Manager", "Disable", QVariantList(), context);
}

void startHeartbeat(QObject *context)
{
    const QString path = QString::fromLocal8Bit(qgetenv("NACHMI_HEARTBEAT"));
    if (path.isEmpty())
        return;
    QTimer *t = new QTimer(context);
    QObject::connect(t, &QTimer::timeout, [path]() {
        static int beat = 0;
        QFile f(path);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write(QByteArray::number(++beat));
    });
    t->start(5000);
}

void sendAapBootConfig(const DaemonCall &call)
{
    for (const BootCall &c : aapCalls())
        call(c.iface, c.method, c.args);
}

void sendCedcBootConfig(const DaemonCall &call)
{
    QList<BootCall> calls = cedcCalls();
    calls.removeLast();  // setVideoConfiguration: sendCedcVideoConfig, after the client properties
    for (const BootCall &c : calls)
        call(c.iface, c.method, c.args);
}

void sendCedcVideoConfig(const DaemonCall &call)
{
    const BootCall c = cedcCalls().last();
    call(c.iface, c.method, c.args);
}

static QString signatureOf(const QVariantList &args)
{
    QString sig;
    for (const QVariant &v : args) {
        if (v.userType() == qMetaTypeId<QDBusArgument>())
            sig += v.value<QDBusArgument>().currentSignature();
        else
            sig += QString::fromLatin1(QDBusMetaType::typeToSignature(v.userType()));
    }
    return sig;
}

int bootConfigSelfTest()
{
    int n = 0;
    for (const BootCall &c : aapCalls() + cedcCalls() + audioCalls()) {
        const QString sig = signatureOf(c.args);
        if (sig != QLatin1String(c.sig)) {
            fprintf(stderr, "boot config selftest: %s sends %s, the vendor %s\n", c.method, qPrintable(sig), c.sig);
            return 1;
        }
        ++n;
    }
    if (n != 21) {
        fprintf(stderr, "boot config selftest: %d calls, expected 21 (14 Android Auto, 6 CarPlay, 1 sound)\n", n);
        return 1;
    }
    // Bluetooth: the two recorded histories give the two recorded reconnection lists
    auto dev = [](const char *hex, int b) { return QVariant(QVariantList() << QByteArray::fromHex(hex) << 0 << b); };
    auto prof = [](uint svc, int n) { return QVariant(QVariantList() << svc << n << 0 << 0); };
    const BtSequencer two = btSequencer(QVariantList() << dev("112233445566", 5) << dev("aabbccddeeff", 5)
                                                       << dev("112233445566", 5) << dev("aabbccddeeff", 5),
                                        QVariantList() << prof(4362, 2) << prof(4383, 2));
    QStringList got;
    for (const BootBtDevice &d : two.devices)
        got << QString("(%1,%2,%3)").arg(QString(d.addr.toHex())).arg(d.order).arg(d.b);
    for (const BootBtProfile &f : two.profiles)
        got << QString("(%1,%2,%3,%4)").arg(f.profile).arg(f.n).arg(f.a).arg(f.b);
    const QString want = "(112233445566,3,5) (aabbccddeeff,1,5) (112233445566,3,5) (aabbccddeeff,1,5) (4383,2,1,5) (4362,2,1,5)";
    if (got.join(' ') != want) {
        fprintf(stderr, "boot config selftest: Bluetooth reconnection list %s, the vendor %s\n", qPrintable(got.join(' ')),
                qPrintable(want));
        return 1;
    }
    const QString btSig = signatureOf(btSequencerArgs(two));
    if (btSig != "a(ayyy)a(uyyy)(yyyy)") {
        fprintf(stderr, "boot config selftest: WriteReconnectionSequencer sends %s, the vendor a(ayyy)a(uyyy)(yyyy)\n",
                qPrintable(btSig));
        return 1;
    }
    fprintf(stderr, "boot config selftest: ok\n");
    return 0;
}
