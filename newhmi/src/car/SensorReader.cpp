#include "SensorReader.h"
#include "ClimateDecode.h"
#include "../common/Log.h"
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qhash.h>
#include <QtCore/qsharedpointer.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusmessage.h>
#include <QtDBus/qdbuspendingcall.h>
#include <QtQml/qqmlpropertymap.h>
#include <cstring>

const char kSensorPeer[] = "nachmi-sensor";
static const int kPollMs = 200;
// Climate ids (the vendor climate app's own list, the ones decoded below), then outside temperature 405, battery
// level 744, range 755, day/night 473, range (ZEV) 346, low-battery warning 447, gyro 4097 (yaw rate for Android
// Auto), speed 368, odometer 404, parking brake 444, and the car's 5-minute consumption history 898-903 (Energy).
// An id the car does not serve is left out after the first failed poll.
static const int kSignalIds[] = { 634, 641, 643, 645, 646, 647, 649, 650, 651, 654, 655, 656,
                                  405, 744, 755, 473, 346, 447, 4097, 368, 404, 444, 898, 899, 900, 901, 902, 903 };
// Ids nothing reads: only logged (`sig` lines) until a car run shows their values, so asked once a second instead of
// with every poll. The rest of the climate app's list; reverse 406, gear 439, lights 431/433/434/436/437, trip
// 807/810, boot 821, range valid 753 (notes/projection-vehicle-data.md §2.2, car test 17); the car's trip computer:
// consumption 752/754/808, average speed 806/809. Charging candidates until a run with the car plugged in shows which
// says "charging" (notes/car-data-wanted.md): 409 ETAT_GMP (powertrain state), 464 BAT_CHARG, 630 and 710 (the vendor
// drive app's energy reserve / autonomy, ElectricalBusinessAppImpl::notify). The vendor's
// ConsumptionStatisticsBusinessAppImpl (libdriveapi) also registers 745-749 and 907-912 (energy recovered per bar?).
// 12295 RECHARGE is not here: this car does not serve it, and asking cost a one-by-one search of every id at each start.
static const int kLoggedIds[] = { 407, 482, 637, 639, 642, 644, 648, 653, 659, 685, 718, 719, 720,
                                  406, 439, 431, 433, 434, 436, 437, 807, 810, 821, 753, 752, 754, 806, 808, 809,
                                  409, 464, 630, 710, 745, 746, 747, 748, 749, 907, 908, 909, 910, 911, 912 };
static const int kLoggedEvery = 1000 / kPollMs;  // polls

bool findUnserved(const QDBusMessage &error, const QList<int> &ids, QObject *context,
                  std::function<void(const QList<int> &)> unserved)
{
    const QString e = error.errorMessage();
    if (!e.contains("not supported for reception"))
        return false;
    const int at = e.indexOf("not supported for reception: [");
    if (at >= 0) {  // named
        QList<int> bad;
        for (const QString &n : e.mid(at + 30).section(']', 0, 0).split(',', QString::SkipEmptyParts))
            bad << n.trimmed().toInt();
        QTimer::singleShot(0, context, [unserved, bad]() { unserved(bad); });
        return true;
    }
    struct Probe { int left; QList<int> bad; };
    QSharedPointer<Probe> p(new Probe{ ids.size(), QList<int>() });  // not std::shared_ptr: needs glibc 2.32
    fprintf(stderr, "%s sensor: the car does not say which id it refuses: asking %d ids one by one\n", qPrintable(stamp()),
            ids.size());
    for (int id : ids) {
        QDBusMessage one = QDBusMessage::createMethodCall(QString(), "/com/contiautomotive/sensorserver",
                                                          "com.contiautomotive.sensor.ISensorServer", "getSignals");
        one << QVariant::fromValue(QList<int>() << id);
        QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection(kSensorPeer).asyncCall(one, 2000), context);
        QObject::connect(w, &QDBusPendingCallWatcher::finished, context, [w, p, id, unserved]() {
            w->deleteLater();
            if (w->reply().errorMessage().contains("not supported for reception"))
                p->bad << id;
            if (--p->left == 0)
                unserved(p->bad);
        });
    }
    return !ids.isEmpty();
}

SensorReader::SensorReader(QQmlPropertyMap *car) : car(car)
{
    car->insert("online", false);
    connect(&timer, &QTimer::timeout, this, &SensorReader::poll);
    timer.start(kPollMs);
}

// The socket address without waiting (at most 5 times per run); connectToPeer itself is a local socket. The first
// poll follows the connect.
void SensorReader::connectSensor()
{
    if (attempts >= 5 || connecting)
        return;
    ++attempts;
    connecting = true;
    QDBusConnection::disconnectFromPeer(kSensorPeer);
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(
        QDBusMessage::createMethodCall("com.contiautomotive.sensor", "/com/contiautomotive/sensor",
                                       "com.contiautomotive.sensor.ISensorConnection", "getSockAddress"), 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w]() {
        w->deleteLater();
        connecting = false;
        QDBusMessage reply = w->reply();
        QString addr = reply.type() == QDBusMessage::ReplyMessage ? reply.arguments().value(0).toString() : QString();
        bool ok = !addr.isEmpty() && QDBusConnection::connectToPeer(addr, kSensorPeer).isConnected();
        fprintf(stderr, "%s sensor: connect %d to '%s': %s\n", qPrintable(stamp()), attempts, qPrintable(addr),
                ok ? "ok" : qPrintable(reply.errorMessage()));
        if (ok)
            pollNow();
    });
}

void SensorReader::pollNow()
{
    allUntil.start();
    poll();
}

void SensorReader::poll()
{
    QQmlPropertyMap *carData = car;
    auto set = [carData](const char *key, const QVariant &v) { if (carData->value(key) != v) carData->insert(key, v); };
    if (pending || probing)
        return;
    if (!QDBusConnection(kSensorPeer).isConnected()) {
        set("online", false);
        if (idle++ % (10000 / kPollMs) == 0)  // retry every 10 s
            connectSensor();
        return;
    }
    QList<int> ids;
    for (int id : kSignalIds)
        if (!dropped.contains(id))
            ids << id;
    for (int id : extra)
        if (!dropped.contains(id) && !ids.contains(id))
            ids << id;
    // the first poll too, so an unserved one is found at once
    if (polls++ % kLoggedEvery == 0 || (allUntil.isValid() && allUntil.elapsed() < 3000)) {
        for (int id : slow)
            if (!dropped.contains(id) && !ids.contains(id))
                ids << id;
        for (int id : kLoggedIds)
            if (!dropped.contains(id) && !ids.contains(id))
                ids << id;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(QString(), "/com/contiautomotive/sensorserver",
                                                       "com.contiautomotive.sensor.ISensorServer", "getSignals");
    call << QVariant::fromValue(ids);
    pending = true;
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection(kSensorPeer).asyncCall(call, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, [this, set, ids](QDBusPendingCallWatcher *w) {
        static QHash<int, QByteArray> last;
        static QElapsedTimer speedLogged;
        static QString lastError;  // a refusal that keeps coming is logged once, with a count when it ends
        static int repeats = 0;
        pending = false;
        w->deleteLater();
        QDBusMessage reply = w->reply();
        bool ok = reply.type() == QDBusMessage::ReplyMessage && reply.signature() == "a(iiay)";
        set("online", ok);
        if (ok && !lastError.isEmpty()) {
            fprintf(stderr, "%s sensor: getSignals ok again (%d more failures)\n", qPrintable(stamp()), repeats);
            lastError.clear();
        }
        const QString error = ok ? QString() : reply.errorMessage().isEmpty() ? "reply " + reply.signature() : reply.errorMessage();
        if (!ok && error == lastError) {
            ++repeats;
        } else if (!ok) {
            lastError = error;
            repeats = 0;
            fprintf(stderr, "%s sensor: getSignals failed: %s\n", qPrintable(stamp()), qPrintable(error));
        }
        if (!ok) {
            // One id the car does not serve fails the whole call: leave those out from now on, so the others keep coming.
            if (probes < 3) {
                probing = findUnserved(reply, ids, this, [this](const QList<int> &bad) {
                    probing = false;
                    ++probes;
                    for (int id : bad) {
                        dropped << id;
                        fprintf(stderr, "%s sensor: leaving out %d (not served)\n", qPrintable(stamp()), id);
                    }
                    pollNow();
                });
            }
            return;
        }
        const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
        QHash<int, int> v;  // first payload byte per id; every climate id is one byte
        QHash<int, QByteArray> raw;
        arg.beginArray();
        while (!arg.atEnd()) {
            int id, status;
            QByteArray bytes;
            arg.beginStructure();
            arg >> id >> status >> bytes;
            arg.endStructure();
            // the gyro changes every sample: only its first record is logged (Performance traces it); the speed changes
            // on nearly every poll while driving (65% of a drive's log, run carplay-novideo): at most once a second
            const bool speedSoon = id == 368 && speedLogged.isValid() && speedLogged.elapsed() < 1000;
            if (!last.contains(id) || (last.value(id) != bytes && id != 4097 && !speedSoon)) {
                last[id] = bytes;
                if (id == 368)
                    speedLogged.start();
                fprintf(stderr, "%s sig %d status=%d bytes=%s\n", qPrintable(stamp()), id, status, bytes.toHex().constData());
            }
            raw[id] = bytes;
            if (!bytes.isEmpty())
                v[id] = quint8(bytes[0]);
        }
        // Decoded as the vendor climate app does (car-controls/climate-endpoints.md §2.1), into status-line codes.
        int fan = v.value(650, -1), dist = v.value(651, -1);
        if (fan >= 0 && fan < 10)
            set("fanLevel", QString::number(fan));  // 0 AUTO, 1..9 = speed 0..8; 1 = blower off
        if (fan >= 0)
            set("active", fan != 1);
        bool blowerOff = fan == 1;  // the vendor then blanks both set temperatures
        set("tempLeft", blowerOff ? QString("-1") : tempFromLevel(v.value(645, -1), v.value(634, -1)));
        set("tempRight", blowerOff ? QString("-1") : tempFromLevel(v.value(647, -1), v.value(634, -1)));
        if (dist >= 0 && dist <= 8)
            set("direction", QString::number(dist < 2 ? 9 : dist));  // 0/1 = automatic distribution
        set("auto", fan == 0 && dist >= 0 && dist < 2 ? "1" : "0");
        if (v.value(641, 9) < 3)
            set("ac", QString::number(v[641]));  // 0/1 on, 2 off
        if (v.value(643, 9) < 2)
            set("acMax", QString::number(v[643]));
        if (v.contains(649))
            set("recycling", v[649] == 3 ? "1" : "0");
        const int seats[][2] = { { 655, 0 }, { 654, 1 }, { 646, 2 }, { 656, 3 } };
        static const char *const seatKeys[] = { "seatHeatLeft", "seatHeatRight", "seatAirLeft", "seatAirRight" };
        for (const auto &sk : seats)
            if (v.value(sk[0], 9) <= 3)
                set(seatKeys[sk[1]], QString::number(v[sk[0]]));
        // Outside temperature, battery, range: decoded as the vendor top bar (libHMIMasterLib CExtTemperature) and
        // drive app (CVehicleInfoLogic::processBatteryLevel / processAutonomyNotifications) do; undefined = n/a.
        int t = v.value(405, 255);
        set("outsideTemp", t <= 250 ? QVariant(t / 2.0 - 40) : QVariant());  // 0.5 °C steps
        int soc = v.value(744, 255);
        set("soc", soc <= 100 ? QVariant(soc) : QVariant());  // %
        // Range: 755 reads ffff on this car (no value). On a BEV the vendor nav (CEnergyAlertsBEV::calculateAutonomy) reads
        // 346 AUTONOMIE_ZEV, 2 bytes big-endian in 2 km steps (nav: x2000 m; car: 117 = cluster 234 km), valid while 753
        // reads 0 (isAutonomyValid); 753 is only logged for now.
        auto km = [&raw](int id) {
            const QByteArray r = raw.value(id);
            return r.size() == 2 ? quint8(r[0]) << 8 | quint8(r[1]) : 0xffff;  // big-endian, km
        };
        // 346 reads 01ff below 16 km, where the cluster shows "---" (car 2026-12-04 13:12:33, after 0008; 753 stayed 0)
        const int zev = km(346) == 0x1ff ? 0xffff : km(346);
        int range = km(755) != 0xffff ? km(755) : zev != 0xffff ? zev * 2 : 0xffff;
        set("range", range != 0xffff ? QVariant(range) : QVariant());
        // 447 MINC, the vendor's "Range Warning" (sltLowFuelWarning): 0/1 assumed.
        int low = v.value(447, -1);
        set("lowBattery", low == 0 || low == 1 ? QVariant(low == 1) : QVariant());
        // 444 FRPK parking brake: car logs read 01 parked and 00 while driving (2026-11-01); 1 = applied.
        int brake = v.value(444, -1);
        set("parkingBrake", brake == 0 || brake == 1 ? QVariant(brake == 1) : QVariant());
        // 4097 gyro, GENIVI TGyroscopeData as Performance reads it: yaw rate (deg/s, float) at byte 8, valid while
        // bit 0 of byte 24 is set. shortcut: memcpy assumes a little-endian host (ARM unit and x86 laptop both are).
        const QByteArray gyro = raw.value(4097);
        float yaw = 0;
        const bool yawOk = gyro.size() >= 28 && (quint8(gyro[24]) & 1);
        if (yawOk)
            memcpy(&yaw, gyro.constData() + 8, 4);
        set("yawRate", yawOk ? QVariant(double(yaw)) : QVariant());
        // 404 odometer: 3 bytes big-endian, 0.1 km (e.g. 01e240 = 12345.6 km; cluster check pending); ffffff = none (assumed).
        const QByteArray odo = raw.value(404);
        const int odo10 = odo.size() == 3 ? quint8(odo[0]) << 16 | quint8(odo[1]) << 8 | quint8(odo[2]) : 0xffffff;
        set("odometer", odo10 != 0xffffff ? QVariant(odo10 / 10.0) : QVariant());  // km
        // Day/night (notes/projection-night-mode.md): 0 day, 1 night; anything else keeps the last state.
        int jn = v.value(473, -1);
        if ((jn == 0 || jn == 1) && jn != night) {
            night = jn;
            set("night", jn == 1);
            emit nightChanged(jn == 1);
        }
        emit values(v);
        emit rawValues(raw);
        arg.endArray();
    });
}
