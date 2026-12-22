#include "VehicleSettings.h"
#include "SensorReader.h"
#include "../common/Log.h"
#include <QtCore/qtimer.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusmessage.h>
#include <QtDBus/qdbusmetatype.h>
#include <QtDBus/qdbuspendingcall.h>

static void log(const QString &s) { logLine("vehicle", s); }

enum Kind { Switch, Choice, Level, Colour };
struct Setting {
    const char *key, *category, *group, *title, *detail;  // category: a Car settings page (or Units), group: its card
    int write, read, presence;
    Kind kind;
    const char *options;  // Choice: labels for values first, first+1, ...
    int first, max;       // allowed values first..max
    bool with54;
    const char *parent;   // shown only while that switch is on
    bool inverted;        // the car's byte means the opposite of our switch (kept under kInverted + read id)
    bool push;            // a key, not a BSI setting: a tap is a press and a release of the write id (no 54)
};

// notes/car-settings.md tables (write, read, presence ids).
static const Setting kSettings[] = {
    { "autoLights", "Lighting", "Headlights", "Automatic headlights", "", 69, 594, 523, Switch, "", 0, 1, true, "" },
    { "daylight", "Lighting", "Headlights", "Daytime running lights", "", 62, 586, 524, Switch, "", 0, 1, true, "" },
    { "cornering", "Lighting", "Headlights", "Cornering lights", "", 61, 585, 520, Switch, "", 0, 1, true, "" },
    { "motorway", "Lighting", "Headlights", "Motorway lighting", "", 66, 591, 518, Switch, "", 0, 1, true, "" },
    { "followMe", "Lighting", "Leaving and arriving", "Follow-me-home", "Headlights stay on after you leave", 64, 589, 527, Switch, "", 0, 1, true, "" },
    { "followMeTime", "Lighting", "Leaving and arriving", "For", "", 65, 590, 527, Choice, "15 s|30 s|60 s", 0, 2, true, "followMe" },
    { "unlockLight", "Lighting", "Leaving and arriving", "Lights on unlocking", "", 67, 592, 519, Switch, "", 0, 1, true, "" },
    { "unlockLightTime", "Lighting", "Leaving and arriving", "For", "", 68, 593, 519, Choice, "15 s|30 s|60 s", 0, 2, true, "unlockLight" },
    { "welcome", "Lighting", "Leaving and arriving", "Driver welcome", "", 60, 584, 528, Switch, "", 0, 1, true, "" },
    { "ambient", "Lighting", "Interior", "Ambient lighting", "", 63, 587, 522, Switch, "", 0, 1, true, "" },
    { "ambientLevel", "Lighting", "Interior", "Brightness", "", 53, 577, 522, Level, "", 0, 6, true, "ambient" },
    // the polychromatic ambient pack (notes/car-settings.md 4a, 4b): 8 colours by index 0..7 (538 present), animations
    // 0 none, 1..15 (551). The firmware has no names or colours; these are what the owner saw on the car (2026-11-01):
    // green, green-blue, blue, blue-purple, yellow, orange, red, pink.
    { "ambientColour", "Lighting", "Interior", "Colour", "", 163, 665, 538, Colour,
      "#3fd17a|#22c3a6|#2a9dff|#7a6cff|#ffd23f|#ff9147|#ff4d5e|#ff6fc2", 0, 7, true, "" },
    { "ambientAnim", "Lighting", "Interior", "Animation", "0 = none", 162, 666, 551, Level, "", 0, 15, true, "" },
    { "rearLights", "Lighting", "Headlights", "Adaptive rear lights", "", 87, 611, 554, Switch, "", 0, 1, true, "" },
    // Automatic high beam (DriveApplication CSbmPushLedLogic, notes/car-settings.md "Smart beam"): the vendor's
    // function key, pressed and released like a physical key (120 ENT_PUSH_CAFR = 1, then 0); the car toggles it
    // and 626 SORTIE_PUSH_CAFR shows the state (0/1). The vendor shows it only by a coding we cannot read (param 25):
    // here it shows when 120 is writable or 626 has a state. shortcut: 1 = on is inferred; check it on the car.
    { "smartBeam", "Lighting", "Headlights", "Automatic high beam", "", 120, 626, 0, Switch, "", 0, 1, false, "", false, true },
    // the vendor labels it "do not fold the mirrors when locking" (owner, 2026-11-02): car 1 = no folding
    { "mirrors", "Locking", "When locking", "Fold mirrors when locking", "", 86, 610, 553, Switch, "", 0, 1, true, "", true },
    { "cabinUnlock", "Locking", "Unlocking", "Unlock driver's door only", "First press of the key", 58, 582, 532, Switch, "", 0, 1, true, "" },
    { "selectUnlock", "Locking", "Unlocking", "Selective unlocking", "", 57, 581, 531, Switch, "", 0, 1, true, "" },
    { "rearUnlock", "Locking", "Unlocking", "Unlock boot separately", "", 59, 583, 530, Switch, "", 0, 1, true, "" },
    { "keyless", "Locking", "Keys and boot", "Keyless entry", "", 88, 612, 557, Switch, "", 0, 1, true, "" },
    { "handsFree", "Locking", "Keys and boot", "Hands-free boot", "", 83, 609, 546, Switch, "", 0, 1, true, "" },
    { "handsFreeLock", "Locking", "Keys and boot", "Lock with hands-free boot", "", 84, 606, 547, Switch, "", 0, 1, true, "" },
    { "tailgate", "Locking", "Keys and boot", "Powered tailgate", "", 73, 598, 529, Switch, "", 0, 1, true, "" },
    { "childLock", "Locking", "When locking", "Electric child lock", "", 79, 605, 549, Switch, "", 0, 1, true, "" },
    { "rearWiper", "Parking", "Reversing", "Rear wiper in reverse", "", 72, 597, 526, Switch, "", 0, 1, true, "" },
    { "mirrorTilt", "Parking", "Reversing", "Mirror tilt in reverse", "", 78, 603, 536, Switch, "", 0, 1, true, "" },
    { "parkSensors", "Parking", "Parking", "Parking sensors", "", 70, 595, 525, Switch, "", 0, 1, true, "" },
    { "blindSpot", "Driving aids", "Awareness", "Blind-spot monitoring", "", 71, 596, 521, Switch, "", 0, 1, true, "" },
    { "autoBrake", "Parking", "Parking", "Automatic parking brake", "", 56, 580, 534, Switch, "", 0, 1, true, "" },
    { "collision", "Driving aids", "Collision", "Collision alert", "", 74, 599, 541, Switch, "", 0, 1, true, "" },
    { "collisionLevel", "Driving aids", "Collision", "Warns", "", 75, 600, 541, Choice, "Early|Normal|Late", 1, 3, true, "collision" },
    { "emergencyBrake", "Driving aids", "Collision", "Emergency braking", "Change only when stopped", 76, 601, 540, Switch, "", 0, 1, true, "" },
    { "attention", "Driving aids", "Awareness", "Driver attention alert", "", 85, 607, 548, Switch, "", 0, 1, true, "" },
    { "signs", "Speed & signs", "Signs", "Speed limit recognition", "", 82, 608, 545, Switch, "", 0, 1, true, "" },
    { "extSigns", "Speed & signs", "Signs", "More road signs", "", 80, 604, 537, Switch, "", 0, 1, true, "" },
    { "limitSound", "Speed & signs", "Sounds", "Sound when the limit changes", "", 168, 671, 561, Switch, "", 0, 1, false, "" },
    { "overspeedSound", "Speed & signs", "Sounds", "Sound when over the limit", "", 167, 670, 560, Switch, "", 0, 1, false, "" },
    // System settings > Language: units for the instrument panel (the vendor's UI framework wrote them; stopped under
    // our HMI). Read 0 = no read id: the last value we wrote shows (kNoRead + write id).
    { "distance", "Units", "Units", "Distance", "", 49, 573, 571, Choice, "km|miles", 0, 1, true, "" },
    { "consumption", "Units", "Units", "Consumption", "", 50, 574, 571, Choice, "kWh/100 km|km/kWh", 0, 1, true, "" },
    { "temperature", "Units", "Units", "Temperature", "", 52, 0, 571, Choice, "°C|°F", 0, 1, true, "" },
    // System settings > Privacy (design: SettingsPrivacy): what the telematics box may share; at 0 it refuses remote
    // commands. The vendor's PrivacyModeValue; 555 / 668 from libHMIMasterLib CSensorFwkProxy::onNewSensorSignals.
    { "privacy", "Privacy", "Privacy", "The car shares", "", 165, 668, 555, Choice, "Nothing|Data only|Data and location", 0, 2, true, "" },
};
static const int kParam = 54;           // DISPO_PARAM_ECRAN, sent with each write
static const int kUnshown[][2] = { { 164, 667 }, { 166, 669 } }; // {write, read} the vendor sends with 54 too; no control here
static const int kMenu[] = { 517, 578 }; // the menu is usable when both are 1
static const int kSpeed = 368;          // VITV: emergency braking changes only below 6
static const int kNoRead = 1000;        // read id 0: the value we wrote is kept under kNoRead + write id
static const int kInverted = 2000;      // an inverted setting's value as our switch shows it: kInverted + read id
static const int kLanguage = 572;       // the car's language (shown raw; its write id is not known)

static int readId(const Setting &s) { return s.inverted ? kInverted + s.read : s.read ? s.read : kNoRead + s.write; }
static int carByte(const Setting &s, int value) { return s.inverted ? 1 - value : value; }  // our value -> the car's

static const Setting *find(const QString &key)
{
    for (const Setting &s : kSettings)
        if (key == s.key)
            return &s;
    return 0;
}

// the Sensor Framework's record, D-Bus (iiay), as CarOrders sends it
struct VSignal {
    int id, status;
    QByteArray data;
};
Q_DECLARE_METATYPE(VSignal)
Q_DECLARE_METATYPE(QList<VSignal>)
static QDBusArgument &operator<<(QDBusArgument &a, const VSignal &s)
{
    a.beginStructure();
    a << s.id << s.status << s.data;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, VSignal &s)
{
    a.beginStructure();
    a >> s.id >> s.status >> s.data;
    a.endStructure();
    return a;
}

VehicleSettings::VehicleSettings(SensorReader &reader, const QByteArray &allowed) : reader(reader), allowed_(allowed)
{
    qDBusRegisterMetaType<VSignal>();
    qDBusRegisterMetaType<QList<VSignal> >();
    const QList<QByteArray> ids = allowed.split(',');
    auto ok = [&](int id) { return allowed == "all" || ids.contains(QByteArray::number(id)); };
    for (const Setting &s : kSettings)
        if (ok(s.write) && (!s.with54 || ok(kParam)))
            writable << s.key;
    chargeWritable_ = ok(kChargeTimeWrite) && ok(kChargeOnWrite);
    tyreWritable_ = ok(kTyreReset) && ok(kParam);
    shown = this->ids().toSet();
    shown.remove(kSpeed);  // only read by write()
    log(QString("settings writable: %1%2%3").arg(writable.isEmpty() ? "none" : QStringList(writable).join(","))
        .arg(chargeWritable_ ? ", delayed charging" : "").arg(tyreWritable_ || ok(kTyrePush) ? ", tyre reset" : ""));
}

QList<int> VehicleSettings::ids() const
{
    QList<int> l;
    for (int id : kMenu)
        l << id;
    l << kSpeed << kLanguage << kChargeTime << kChargeState << kTyreResetPresent << kTyresPresent << kTyreAnswer << kTyresGeneral
      << 660 << 661 << 662 << 663;  // wheels: front left, front right, rear left, rear right
    for (int id = kPersoFirst; id <= kPersoLast; ++id)
        l << id;
    for (const auto &u : kUnshown)
        l << u[1];
    for (const Setting &s : kSettings) {
        if (s.read && !l.contains(s.read))
            l << s.read;
        if (s.presence && !l.contains(s.presence))
            l << s.presence;
    }
    return l;
}

QVariantList VehicleSettings::items() const
{
    QVariantList l;
    for (const Setting &s : kSettings) {
        QVariantMap m;
        m["key"] = s.key;
        m["category"] = s.category;
        m["group"] = s.group;
        m["title"] = s.title;
        m["detail"] = s.detail;
        m["kind"] = s.kind == Switch ? "switch" : s.kind == Choice ? "choice" : s.kind == Level ? "level" : "color";
        m["options"] = QString(s.options).split('|', QString::SkipEmptyParts);
        m["first"] = s.first;
        m["max"] = s.max;
        m["parent"] = s.parent;
        m["read"] = readId(s);
        m["presence"] = s.presence;
        m["push"] = s.push;
        l << m;
    }
    return l;
}

void VehicleSettings::onValues(const QHash<int, int> &v)
{
    bool diff = false;
    for (auto it = v.constBegin(); it != v.constEnd(); ++it)
        if (values.value(it.key(), -1) != it.value()) {
            values[it.key()] = it.value();
            diff |= shown.contains(it.key());  // speed and the climate ids change all the time; no rebinding for them
        }
    for (const Setting &s : kSettings)
        if (s.inverted && v.contains(s.read))
            values[kInverted + s.read] = v.value(s.read) == 0 || v.value(s.read) == 1 ? 1 - v.value(s.read) : -1;
    for (auto it = pendingValue.begin(); it != pendingValue.end();) {
        const Setting *st = find(it.key());
        if (st && values.value(readId(*st), -1) == it.value()) {
            it = pendingValue.erase(it);
            diff = true;
        } else {
            ++it;
        }
    }
    if (tyreReset_ == 1 && tyreAnswer() != tyreBefore) {  // 664 can already be 4 before the reset, so only a change counts
        log(QString("tyre reset: the car answered (602 = %1, 664 = %2)").arg(raw(kTyreAnswer)).arg(raw(kTyresGeneral)));
        tyreReset_ = 0;
        diff = true;
    }
    if (diff) {
        ++rev;
        emit valuesChanged();
    }
}

bool VehicleSettings::idAllowed(int id) const
{
    return allowed_ == "all" || allowed_.split(',').contains(QByteArray::number(id));
}

void VehicleSettings::sendSignals(const QList<QPair<int, int> > &records, const QString &what)
{
    QList<VSignal> list;
    QStringList sent;
    for (const QPair<int, int> &r : records)
        if (idAllowed(r.first)) {
            list << VSignal{ r.first, 0, QByteArray(1, char(r.second)) };
            sent << QString("%1=%2").arg(r.first).arg(r.second);
        }
    if (list.isEmpty()) {
        log(QString("%1: not sent (ids not in writes)").arg(what));
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(QString(), "/com/contiautomotive/sensorserver",
                                                       "com.contiautomotive.sensor.ISensorServer", "setSignals");
    call << QVariant::fromValue(list);
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection(kSensorPeer).asyncCall(call, 1000), this);
    const QString text = QString("%1 (%2)").arg(what).arg(sent.join(", "));
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, text]() {
        w->deleteLater();
        log(QString("%1 %2").arg(text).arg(w->isError() ? "failed: " + w->error().message() : "sent"));
    });
}

QList<QPair<int, int> > VehicleSettings::others(int except) const
{
    QList<QPair<int, int> > l;
    for (const Setting &s : kSettings) {
        if (!s.with54 || !s.read || s.write == except || !qstrcmp(s.category, "Units"))  // units: the vendor sends them apart
            continue;
        // a tap the car has not answered yet counts, else a quick second tap would undo it
        const int v = pendingValue.contains(s.key) ? carByte(s, pendingValue.value(s.key)) : raw(s.read);
        if (v >= 0)
            l << qMakePair(s.write, v);
    }
    for (const auto &u : kUnshown)
        if (raw(u[1]) >= 0)
            l << qMakePair(u[0], raw(u[1]));
    return l;
}

void VehicleSettings::write(const QString &key, int value)
{
    const Setting *s = find(key);
    if (!s || !writable.contains(key) || value < s->first || value > s->max) {
        log(QString("%1=%2 not sent (unknown, writes off or out of range)").arg(key).arg(value));
        return;
    }
    if (key == "emergencyBrake" && raw(kSpeed) != 0 && !(raw(kSpeed) > 0 && raw(kSpeed) < 6)) {
        log("emergency braking changes only below 6 km/h");
        return;
    }
    if (s->with54 && raw(kMenu[1]) < 0) {  // without the others' values this would reset them
        log(QString("%1=%2 not sent (the car's settings are not read yet)").arg(key).arg(value));
        return;
    }
    pendingValue[key] = value;  // shown greyed out until the car's read id follows
    ++rev;
    emit valuesChanged();
    QList<VSignal> records;
    // a key: the press (the release follows when the press is through); a tap that asks for the state the car
    // already has still presses, as the vendor's key would: the car's answer decides
    records << VSignal{ s->write, 0, QByteArray(1, char(s->push ? 1 : carByte(*s, value))) };
    if (s->with54) {
        records << VSignal{ kParam, 0, QByteArray(1, char(1)) };
        for (const QPair<int, int> &o : others(s->write))
            records << VSignal{ o.first, 0, QByteArray(1, char(o.second)) };
    }
    QDBusMessage call = QDBusMessage::createMethodCall(QString(), "/com/contiautomotive/sensorserver",
                                                       "com.contiautomotive.sensor.ISensorServer", "setSignals");
    call << QVariant::fromValue(records);
    // without waiting: the tap's grey look draws now, the Sensor Framework's reply comes when it comes
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection(kSensorPeer).asyncCall(call, 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, s, key, value]() {
        w->deleteLater();
        log(QString("%1=%2 (write %3%4) %5").arg(key).arg(value).arg(s->write).arg(s->with54 ? " + 54" : s->push ? " pressed" : "")
            .arg(w->isError() ? "failed: " + w->error().message() : "sent"));
        if (s->push)  // released 150 ms after the press, a short finger tap (also after a failed press: never left held)
            QTimer::singleShot(150, this, [this, s]() { sendSignals({ qMakePair(s->write, 0) }, QString("%1: released").arg(s->key)); });
        reader.pollNow();
        if (w->isError() || !s->read) {
            pendingValue.remove(key);
            if (!w->isError())  // no read id: what we sent is what shows
                values[readId(*s)] = value;
            ++rev;
            emit valuesChanged();
        }
    });
    if (!s->read)
        return;
    // the vendor waits for the read id to follow (ERG_OVIP_TMAX_REPONSE_BSI s); we only log a missing answer
    int read = s->read;
    lastSent[key] = value;
    QTimer::singleShot(5000, this, [this, key, read, value]() {
        if (lastSent.value(key) != value)  // a newer tap is checked on its own
            return;
        if (pendingValue.value(key, -1) == value) {  // no answer: the control goes back to the car's value
            pendingValue.remove(key);
            ++rev;
            emit valuesChanged();
        }
        if (raw(read) != carByte(*find(key), value))
            log(QString("%1: the car did not confirm (read %2 = %3)").arg(key).arg(read).arg(raw(read)));
    });
}

void VehicleSettings::onRawValues(const QHash<int, QByteArray> &raw)
{
    const QByteArray t = raw.value(kChargeTime);
    int start = t.size() == 2 ? quint8(t[0]) << 8 | quint8(t[1]) : -1;
    if (!raw.contains(kChargeTime))  // a poll without the once-a-second ids (SensorReader::addSlowIds)
        start = chargeStart_;
    if (start > 1439)
        start = -1;  // 2047: no time set
    const bool still = raw.value(kSpeed) == QByteArray(2, 0);  // unknown speed counts as moving
    if (start != chargeStart_ || still != stopped_) {
        chargeStart_ = start;
        stopped_ = still;
        ++rev;
        emit valuesChanged();
    }
}

// 77 is sent only here, never by others(): the vendor's group write copies 602 into 77 and could repeat a reset.
void VehicleSettings::resetTyres()
{
    const bool push = raw(kTyreResetPresent) != 1;  // no settings item on this car: the vendor's push instead
    if (!tyreWritable() || !stopped_ || tyreReset_ == 1) {
        log(QString("tyre reset not sent (writes %1, present %2, stopped %3, waiting %4)").arg(tyreWritable())
            .arg(raw(kTyreResetPresent)).arg(stopped_).arg(tyreReset_ == 1));
        return;
    }
    tyreBefore = tyreAnswer();
    tyreReset_ = 1;
    ++rev;
    emit valuesChanged();
    QTimer::singleShot(5000, this, [this]() {
        if (tyreReset_ != 1)
            return;
        log(QString("tyre reset: the car did not answer (602 = %1, 664 = %2)").arg(raw(kTyreAnswer)).arg(raw(kTyresGeneral)));
        tyreReset_ = 2;
        ++rev;
        emit valuesChanged();
    });
    if (push) {  // as the vendor: pressed and released at once, never left held
        sendSignals({ qMakePair(int(kTyrePush), 1) }, "tyre reset: push pressed");
        sendSignals({ qMakePair(int(kTyrePush), 0) }, "tyre reset: push released");
        return;
    }
    QList<VSignal> records;
    records << VSignal{ kTyreReset, 0, QByteArray(1, char(1)) } << VSignal{ kParam, 0, QByteArray(1, char(1)) };
    for (const QPair<int, int> &o : others(kTyreReset))
        records << VSignal{ o.first, 0, QByteArray(1, char(o.second)) };
    QDBusMessage call = QDBusMessage::createMethodCall(QString(), "/com/contiautomotive/sensorserver",
                                                       "com.contiautomotive.sensor.ISensorServer", "setSignals");
    call << QVariant::fromValue(records);
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection(kSensorPeer).asyncCall(call, 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w]() {
        w->deleteLater();
        log(QString("tyre reset (write 77 + 54, 602 = %1, 664 = %2) %3").arg(tyreBefore.value(0)).arg(raw(kTyresGeneral))
            .arg(w->isError() ? "failed: " + w->error().message() : "sent"));
        reader.pollNow();
    });
}

QList<int> VehicleSettings::tyreAnswer() const
{
    return QList<int>() << raw(kTyreAnswer) << raw(660) << raw(661) << raw(662) << raw(663) << raw(kTyresGeneral);
}

void VehicleSettings::setCharging(bool delayed, int minutes)
{
    if (!chargeWritable_ || minutes < 0 || minutes > 1439) {
        log(QString("delayed charging %1 %2 not sent (writes off or out of range)").arg(delayed).arg(minutes));
        return;
    }
    QList<VSignal> records;
    records << VSignal{ kChargeTimeWrite, 0, QByteArray() + char(minutes >> 8) + char(minutes & 0xff) }
            << VSignal{ kChargeOnWrite, 0, QByteArray(1, char(delayed ? 1 : 0)) };
    QDBusMessage call = QDBusMessage::createMethodCall(QString(), "/com/contiautomotive/sensorserver",
                                                       "com.contiautomotive.sensor.ISensorServer", "setSignals");
    call << QVariant::fromValue(records);
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection(kSensorPeer).asyncCall(call, 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, delayed, minutes]() {
        w->deleteLater();
        log(QString("delayed charging %1, start %2:%3 (write 216 + 215) %4").arg(delayed ? "on" : "off").arg(minutes / 60)
            .arg(minutes % 60, 2, 10, QChar('0')).arg(w->isError() ? "failed: " + w->error().message() : "sent"));
        reader.pollNow();
    });
}
