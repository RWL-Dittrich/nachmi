#include "PhoneCalls.h"
#include "../common/AudioSource.h"
#include "../common/DBus.h"
#include "../common/Log.h"
#include <QtCore/qcoreapplication.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qregexp.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qtimer.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbuspendingcall.h>

static const char kTs[] = "com.contiautomotive.TelephonyService";
static const char kTsPath[] = "/com/contiautomotive/TelephonyService/TSObject";
static const char kBasic[] = "com.contiautomotive.TelephonyService.BasicCall";
static const char kPlugins[] = "com.contiautomotive.TelephonyService.PluginManager";
static const char kPhoneIf[] = "com.contiautomotive.TelephonyService.Phone";
static const char kBt[] = "com.contiautomotive.PhonePlugin_BT";  // the phone id TelephonyService uses for Bluetooth
static const char kSoundGen[] = "com.ovip.Audio.SoundGeneratorInterface";  // service and interface, path "/"
// AudioManager ids (notes/bluetooth-calls.md "Audio"): sources 10 SRC_BT_PHONE_CALL, 11 SRC_BT_PHONE_CALL_MIC,
// 92 SRC_DEVICE_RINGTONE; sinks 3 SINK_DIRANA_PHONE, 21 SINK_BT_PHONE_CALL_MIC; system property 7 mutes the car mic.
enum { kCallSrc = 10, kMicSrc = 11, kRingSrc = 92, kPhoneSink = 3, kMicSink = 21, kMicMute = 7 };

static void log(const QString &s) { logLine("calls", s); }

static const char *const kStates[] = { "active", "held", "dialing", "alerting", "incoming", "waiting" };

QString PhoneCalls::callState(int f2, int f3)
{
    // vendor client: f2 = state 0..5; wrapper: f2 = 0/1 (direction), f3 = state. A state of 2..5 in f3 with 0/1 in f2
    // can only be the wrapper's order; with both 0/1 it is active or held either way (the same audio).
    if ((f2 == 0 || f2 == 1) && f3 >= 2 && f3 <= 5)
        return kStates[f3];
    if (f2 >= 0 && f2 <= 5)
        return f2 == 1 && f3 != 1 ? "active" : kStates[f2];
    return QString();
}

PhoneCalls::PhoneCalls()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(kTs, kTsPath, kBasic, "CallsChanged", this, SLOT(onCalls(QDBusMessage)));
    bus.connect(kTs, kTsPath, kBasic, "RingStateChanged", this, SLOT(onRing(QDBusMessage)));
    bus.connect(kTs, kTsPath, kPlugins, "PhoneDeviceListChanged", this, SLOT(onDevices(QDBusMessage)));
    bus.connect(kTs, kTsPath, kPhoneIf, "NetworkInfoChanged", this, SLOT(onNetwork(QDBusMessage)));
    bus.connect(kTs, kTsPath, kPhoneIf, "BatteryChanged", this, SLOT(onBattery(QDBusMessage)));
}

PhoneCalls::~PhoneCalls()
{
    wantCall = wantRing = false;  // best effort at quit: the vendor phone app takes over again after us
    routes();
    if (carTone) {
        QDBusMessage m = QDBusMessage::createMethodCall(kSoundGen, "/", kSoundGen, "StopRingtone");
        m << uint(QCoreApplication::applicationPid());
        QDBusConnection::systemBus().asyncCall(m, 2000);
    }
    if (muted_)
        setAudioSystemProperty(kMicMute, 0);
}

void PhoneCalls::start()
{
    callAsync("calls", kTs, kTsPath, kBasic, "GetCalls", { QString(kBt) }, this, [this](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ReplyMessage && r.arguments().size() >= 2)
            setCalls(r.arguments().at(1));
    });
    callAsync("calls", kTs, kTsPath, kBasic, "GetRingState", { QString(kBt) }, this, [this](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty())
            setRing(r.arguments().first().toInt());
    });
    callAsync("calls", kTs, kTsPath, kPhoneIf, "GetNetworkInfo", { QString(kBt) }, this, [this](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty())
            setNetwork(r.arguments().first());
    });
    callAsync("calls", kTs, kTsPath, kPhoneIf, "GetBattery", { QString(kBt) }, this, [this](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty())
            onBattery(r);
    });
    callAsync("calls", kTs, kTsPath, kPlugins, "GetPhoneName", { QString(kBt) }, this, [this](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()) {
            phoneName_ = r.arguments().first().toString();
            emit changed();
        }
    });
}

void PhoneCalls::onCalls(const QDBusMessage &m)
{
    if (m.arguments().size() >= 3 && m.arguments().first().toString() == kBt)
        setCalls(m.arguments().at(2));
}

void PhoneCalls::onRing(const QDBusMessage &m)
{
    if (m.arguments().size() >= 2 && m.arguments().first().toString() == kBt)
        setRing(m.arguments().at(1).toInt());
}

void PhoneCalls::onDevices(const QDBusMessage &m)
{
    // (q count, a(sis) (phone id, ?, name))
    if (m.arguments().size() < 2)
        return;
    const QDBusArgument a = m.arguments().at(1).value<QDBusArgument>();
    QString name;
    a.beginArray();
    while (!a.atEnd()) {
        QString id, n;
        int x;
        a.beginStructure();
        a >> id >> x >> n;
        a.endStructure();
        if (id == kBt)
            name = n;
    }
    a.endArray();
    if (name != phoneName_) {
        phoneName_ = name;
        emit changed();
    }
}

void PhoneCalls::onNetwork(const QDBusMessage &m)
{
    if (m.arguments().size() >= 2 && m.arguments().first().toString() == kBt)
        setNetwork(m.arguments().at(1));
}

void PhoneCalls::onBattery(const QDBusMessage &m)
{
    // signal (s phoneId, i level) or the reply of GetBattery (i level)
    const QVariant v = m.arguments().size() >= 2 ? m.arguments().at(1) : m.arguments().value(0);
    const int b = v.toInt();
    battery_ = b >= 0 && b <= 5 ? b : -1;  // bars 0-5; 255 = unknown (no phone)
    emit changed();
}

// (iiisq) = (service 0/1, signal 0-5, roaming 0/1, operator, q probably the country) [D vendor client]; 255 = unknown;
// before the phone is ready the car once sent garbage (747836,512,...): anything out of range counts as unknown.
void PhoneCalls::setNetwork(const QVariant &info)
{
    const QDBusArgument a = info.value<QDBusArgument>();
    int reg = 0, sig = 0, roam = 0;
    QString op;
    ushort tech = 0;
    a.beginStructure();
    a >> reg >> sig >> roam >> op >> tech;
    a.endStructure();
    log(QString("network (%1, %2, %3, \"%4\", %5)").arg(reg).arg(sig).arg(roam).arg(op).arg(tech));
    const bool valid = reg >= 0 && reg <= 1 && sig >= 0 && sig <= 5;
    bars_ = valid ? sig : 0;
    operator_ = valid ? op : QString();
    emit changed();
}

void PhoneCalls::setCalls(const QVariant &list)
{
    // a(qiii(si)b): (callId, state?, direction?, mode?, (number, numberType), multiparty)
    const QDBusArgument a = list.value<QDBusArgument>();
    QStringList raw;
    QString best, number;
    static const QStringList order = { "incoming", "active", "dialing", "alerting", "held", "waiting" };  // what shows
    bool call = false;
    a.beginArray();
    while (!a.atEnd()) {
        ushort id;
        int f2, f3, f4, type;
        QString n;
        bool multi;
        a.beginStructure();
        a >> id >> f2 >> f3 >> f4;
        a.beginStructure();
        a >> n >> type;
        a.endStructure();
        a >> multi;
        a.endStructure();
        const QString s = callState(f2, f3);
        raw << QString("(%1, %2 %3 %4, \"%5\" %6, %7) %8").arg(id).arg(f2).arg(f3).arg(f4).arg(n).arg(type).arg(multi).arg(s);
        call |= s == "active" || s == "held" || s == "dialing" || s == "alerting";
        if (!s.isEmpty() && (best.isEmpty() || order.indexOf(s) < order.indexOf(best))) {
            best = s;
            number = n;
        }
    }
    a.endArray();
    log(QString("%1 call(s) %2").arg(raw.size()).arg(raw.join(", ")));
    if (best == "active" && state_ != "active" && activeSince_ == 0)
        activeSince_ = QDateTime::currentMSecsSinceEpoch();
    if (best.isEmpty()) {
        activeSince_ = 0;
        if (muted_)
            setMuted(false);
        privacy_ = false;
        refused = 0;
    }
    state_ = best;
    number_ = number;
    wantCall = call;
    if (call)
        wantRing = false;  // answered: the ringing stops even if RingStateChanged 0 comes later
    routes();
    emit changed();
}

void PhoneCalls::setRing(int type)
{
    log(QString("ring state %1").arg(type));  // 0 stop, 1 the phone's own tone, 2 the car's tone
    wantRing = type == 1 && !wantCall;
    const bool tone = type == 2;
    if (tone != carTone) {
        carTone = tone;
        const uint pid = QCoreApplication::applicationPid();
        if (tone)
            callAsync("calls", kSoundGen, "/", kSoundGen, "PlayRingtone", { pid, QVariant::fromValue(ushort(0)) }, this);
        else
            callAsync("calls", kSoundGen, "/", kSoundGen, "StopRingtone", { pid }, this);
    }
    routes();
}

// one route per flag: made when wanted, removed when not; a route still connecting is removed when its id arrives.
// A refused route is tried again every second while still wanted: the AudioManager refused both call routes right
// after the phone connected to a booting unit with a call already on (2026-11-04 16:34, `result 7`; silent call).
void PhoneCalls::route(bool want, int &conn, int source, int sink, const bool &stillWanted)
{
    if (want && conn == 0) {
        conn = -1;
        audioConnect("calls", source, sink, this, [this, &conn, &stillWanted](int id) {
            if (!stillWanted && id > 0)
                audioDisconnect("calls", id);
            conn = stillWanted ? id : 0;
            if (id > 0)
                refused = 0;
            else if (stillWanted && ++refused <= 60)  // shortcut: about 30 s with two routes refused, then until the next call event
                QTimer::singleShot(1000, this, [this]() { routes(); });
        });
    } else if (!want && conn > 0) {
        audioDisconnect("calls", conn);
        conn = 0;
    }
}

void PhoneCalls::routes()
{
    route(wantCall, callConn, kCallSrc, kPhoneSink, wantCall);
    route(wantCall, micConn, kMicSrc, kMicSink, wantCall);
    route(wantRing, ringConn, kRingSrc, kPhoneSink, wantRing);
}

void PhoneCalls::answer()
{
    callAsync("calls", kTs, kTsPath, kBasic, "AnswerIncomingCall", { QString(kBt), true }, this);
}

void PhoneCalls::decline()
{
    callAsync("calls", kTs, kTsPath, kBasic, "AnswerIncomingCall", { QString(kBt), false }, this);
}

void PhoneCalls::hangUp()
{
    callAsync("calls", kTs, kTsPath, kBasic, "ReleaseActiveCall", { QString(kBt) }, this);
}

void PhoneCalls::setMuted(bool on)
{
    setAudioSystemProperty(kMicMute, on ? 1 : 0);
    log(QString("microphone %1").arg(on ? "muted" : "on"));
    muted_ = on;
    emit changed();
}

void PhoneCalls::dtmf(const QString &key)
{
    callAsync("calls", kTs, kTsPath, kBasic, "SendDtmf", { QString(kBt), key }, this);
}

void PhoneCalls::dial(const QString &number)
{
    QString n = number;
    n.remove(QRegExp("[^0-9+*#]"));  // the phone gets digits only ("06 11 11 11 11" as shown)
    if (n.isEmpty())
        return;
    callAsync("calls", kTs, kTsPath, kBasic, "Dial", { QString(kBt), n }, this);
}

void PhoneCalls::setPrivacy(bool on)
{
    // shortcut: 1 = the audio on the phone is inferred from the name (Phone.SetPrivacyMode(s, i)); check on the car
    callAsync("calls", kTs, kTsPath, kPhoneIf, "SetPrivacyMode", { QString(kBt), on ? 1 : 0 }, this);
    privacy_ = on;
    emit changed();
}

bool PhoneCalls::wheelKey(const QString &kind)
{
    if (state_ == "incoming") {
        kind == "long" ? decline() : answer();
        return true;
    }
    if (!state_.isEmpty() && state_ != "waiting") {  // short too (owner, 2026-11-08; the vendor: long only)
        hangUp();
        return true;
    }
    return false;
}
