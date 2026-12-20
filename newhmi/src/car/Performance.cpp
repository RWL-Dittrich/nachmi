#include "Performance.h"
#include "SensorReader.h"
#include "../common/Log.h"
#include "../settings/SystemStore.h"
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qjsondocument.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusmessage.h>
#include <QtDBus/qdbuspendingcall.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <cstring>

static const int kPollMs = 50;
static const int kSpeedId = 368, kGyroId = 4097, kAccelId = 12289;
static const double kKmhPerStep = 0.01;  // shortcut: see Performance.h
static const double kYawSign = 1;        // + = turning left (GENIVI, assumed)
static const double kG = 9.80665, kRadPerDeg = 3.14159265358979 / 180;
static const char *const kNames[] = { "0–50", "0–100", "80–120", "¼ mile", "½ mile" };
static const char *const kKeys[] = { "0-50", "0-100", "80-120", "quarter", "half" };  // performance.json

static QString file() { return SystemStore::dir() + "/performance.json"; }

static float floatLE(const QByteArray &b, int at)
{
    quint32 u = quint8(b[at]) | quint8(b[at + 1]) << 8 | quint8(b[at + 2]) << 16 | quint32(quint8(b[at + 3])) << 24;
    float f;
    memcpy(&f, &u, 4);
    return f;
}

Performance::Performance()
{
    const double spec[][3] = { { 0, 50, 0 }, { 0, 100, 0 }, { 80, 120, 0 }, { 0, 0, 402.336 }, { 0, 0, 804.672 } };
    for (int i = 0; i < 5; ++i)
        runs << Run{ spec[i][0], spec[i][1], spec[i][2], -1, -1, -1, -1, false };
    load();
    connect(&timer, &QTimer::timeout, this, &Performance::poll);
    connect(&benchTimer, &QTimer::timeout, this, &Performance::benchStep);
}

void Performance::load()
{
    QFile f(file());
    QVariantMap best;
    if (f.open(QIODevice::ReadOnly))
        best = QJsonDocument::fromJson(f.readAll()).toVariant().toMap();
    pulls.clear();
    for (const QVariant &v : best.value("pulls").toList()) {
        const QVariantMap m = v.toMap();
        const QVariantList g = m.value("g").toList();
        Pull p = { QDateTime::fromString(m.value("at").toString(), Qt::ISODate), {} };
        for (int i = 0; i < kBins && i < g.size(); ++i)
            p.g[i] = qBound(0.0, g[i].toDouble(), 0.8);
        pulls << p;
    }
    const QVariantList old = best.value("gFull").toList();  // before 2026-11-06: the best per bin, as one pull "Earlier"
    if (!best.contains("pulls") && !old.isEmpty()) {
        Pull p = { QDateTime(), {} };
        bool any = false;
        for (int i = 0; i < kBins && i < old.size(); ++i)
            any = (p.g[i] = qBound(0.0, old[i].toDouble(), 0.8)) > 0 || any;
        if (any)
            pulls << p;
    }
    while (pulls.size() > kPulls)
        pulls.removeFirst();
    recompute();
    flamesOn = best.value("flames", true).toBool();
    colour = qBound(0, best.value("flameColour", 0).toInt(), 3);
    meterMode = qBound(0, best.value("meter", 0).toInt(), 2);
    for (int i = 0; i < runs.size(); ++i)
        runs[i].best = best.value(kKeys[i], -1).toDouble(), runs[i].newBest = false;
}

void Performance::setActive(bool a)
{
    if (a == on)
        return;
    if (!a && !benchPhase.isEmpty())
        stopBench();
    on = a;
    a ? timer.start(kPollMs) : timer.stop();
    logLine("perf", a ? "shown, polling every 50 ms" : "hidden");
    if (!a) {  // a run cannot go on unseen: the next sample after a gap starts from idle
        lastT = stillWall = -1;
        hist.clear();
        st = Idle;
        if (inPull)
            endPull();  // what the pull measured so far still counts
        sustained = 0;
    }
    publish();
}

void Performance::poll()
{
    if (pending || probing || !QDBusConnection(kSensorPeer).isConnected())
        return;  // SensorReader (re)connects
    QList<int> ids;
    for (int id : { kSpeedId, kGyroId, kAccelId })
        if (!dropped.contains(id))
            ids << id;
    QDBusMessage call = QDBusMessage::createMethodCall(QString(), "/com/contiautomotive/sensorserver",
                                                       "com.contiautomotive.sensor.ISensorServer", "getSignals");
    call << QVariant::fromValue(ids);
    pending = true;
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection(kSensorPeer).asyncCall(call, 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, [this, ids](QDBusPendingCallWatcher *w) {
        pending = false;
        w->deleteLater();
        QDBusMessage reply = w->reply();
        if (reply.type() != QDBusMessage::ReplyMessage || reply.signature() != "a(iiay)") {
            if (probes >= 3)
                return;
            probing = findUnserved(reply, ids, this, [this](const QList<int> &bad) {  // SensorReader.h
                probing = false;
                ++probes;
                for (int id : bad) {
                    dropped << id;
                    logLine("perf", "leaving out " + QString::number(id) + " (not served)");
                }
                if (dropped.contains(kGyroId) && gyroOk) {
                    gyroOk = false;
                    publish();
                }
                if (bad.contains(kGyroId))
                    logLine("perf", "lateral none (no gyro)");
            });
            return;
        }
        const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
        qint64 t = -1;
        double kmh = -1;
        arg.beginArray();
        while (!arg.atEnd()) {
            int id, status;
            QByteArray b;
            arg.beginStructure();
            arg >> id >> status >> b;
            arg.endStructure();
            if (id == kSpeedId && b.size() == 2 && b != QByteArray(2, '\xff')) {
                t = status;
                kmh = (quint8(b[0]) << 8 | quint8(b[1])) * kKmhPerStep;
            } else if (id == kGyroId && b.size() >= 28) {
                const bool valid = quint8(b[24]) & 1;  // validityBits: yaw rate valid
                if (valid && !gyroOk)
                    logLine("perf", "lateral from gyro: " + QString(b.toHex()));
                gyroOk = valid;
                if (valid)
                    if (benchPhase.isEmpty())
                        feedYaw(floatLE(b, 8));
            } else if (id == kAccelId) {
                accel = b.toHex();  // only logged (trace below) until its axes are known
            }
        }
        arg.endArray();
        if (t >= 0 && benchPhase.isEmpty())  // a reply on its way when the bench started: not mixed in
            feed(t, kmh);
    });
}

void Performance::feedYaw(double degPerS)
{
    yaw = degPerS;
}

void Performance::feed(qint64 t, double kmh)
{
    if (!clock.isValid())
        clock.start();
    const qint64 now = clock.elapsed();
    if (lastT >= 0 && t == lastT) {
        // No new sample: the car sends one only when the speed changes, so none come while standing (car run
        // carplay-novideo, 2026-11-01: 2.4 s at 0 without one, and the run never armed). Standing counts by our clock.
        if (st != Running && st != Ready && lastV == 0 && stillWall >= 0 && now - stillWall >= 1000) {
            arm();
            publish();
        }
        return;
    }
    // a gap while moving (replies lost, car asleep) or the car's clock restarted: start over. A gap while standing is
    // normal (no samples then), and the start is worked out from the first moving samples anyway.
    if (lastT >= 0 && (t < lastT || (t - lastT > 1000 && lastV > 0))) {
        lastT = stillWall = -1;
        hist.clear();
        st = Idle;
        if (inPull)
            endPull();  // what the pull measured so far still counts
        sustained = 0;
    }
    v = kmh;
    hist.append(qMakePair(t, kmh));
    while (hist.size() > 2 && t - hist[1].first >= 200)
        hist.removeFirst();
    const double dt = (t - hist.first().first) / 1000.0;
    gl = dt > 0 ? (kmh - hist.first().second) / 3.6 / dt / kG : 0;
    // a = v x yaw rate; left turn (yaw > 0) = acceleration to the left = negative gLat
    gt = gyroOk ? -kYawSign * kmh / 3.6 * yaw * kRadPerDeg / kG : 0;
    // the calibration: a pull lasts while the ~1 s average is at 0.15 g or more and ends under 0.1 g; it is kept when
    // it reached 80 % of the line somewhere (a hard pull, not a brisk start)
    if (lastT >= 0)
        sustained += (qMin(gl, 0.8) - sustained) * qMin(1.0, (t - lastT) / 1000.0);  // an e-208 cannot pull 0.8 g
    if (kmh > 0 && sustained >= 0.15) {
        if (!inPull)
            cur = Pull{ QDateTime::currentDateTime(), {} }, inPull = true, hard = false;
        const int b = qBound(0, int(kmh / 10), kBins - 1);
        cur.g[b] = qMax(cur.g[b], sustained);
        hard = hard || sustained >= 0.8 * curve[b];
    } else if (inPull && sustained < 0.1) {
        endPull();
    }
    if (kmh > 0) {
        pk[0] = qMax(pk[0], gl);
        pk[1] = qMax(pk[1], -gl);
        pk[2] = qMax(pk[2], -gt);
        pk[3] = qMax(pk[3], gt);
    }

    if (st != Running) {
        stillSince = kmh > 0 ? -1 : stillSince < 0 ? t : stillSince;
        stillWall = kmh > 0 ? -1 : stillWall < 0 ? now : stillWall;
        if (st != Ready && stillSince >= 0 && (t - stillSince >= 1000 || now - stillWall >= 1000)) {
            arm();
        } else if (st == Ready && kmh > 0 && lastT >= 0) {
            st = Running;
            // for now; refined from the next sample (a poll can miss the car's last standing sample). The car sends
            // no samples while standing, so that one can be minutes old: the start is at most 1 s before this one.
            t0 = lastT = qMax(lastT, t - 1000);
            firstT = t;
            firstV = kmh;
            if (on)
                logLine("perf", "running");
        } else if (st == Ready && kmh > 0) {
            st = Idle;
        }
    }
    if (st == Running && lastT >= 0 && firstT >= 0 && t > firstT) {
        // the start, extrapolated back from the first two moving samples, not before the last standing one
        const double slope = (kmh - firstV) / (t - firstT);  // km/h per ms
        if (slope > 0) {
            const qint64 start = qMax(t0, qint64(firstT - firstV / slope + 0.5));
            dist -= firstV / 2 / 3.6 * (start - t0) / 1000;
            for (Run &r : runs)
                if (r.from == 0 && r.metres == 0 && r.start == t0)
                    r.start = start;
            t0 = start;
        }
        firstT = -1;
    }
    if (st == Running && lastT >= 0) {
        const double d0 = dist, span = t - lastT;
        dist += (lastV + kmh) / 2 / 3.6 * span / 1000;
        topSpeed = qMax(topSpeed, kmh);
        el = (t - t0) / 1000.0;
        for (Run &r : runs) {
            if (r.time >= 0)
                continue;  // reached (a live time is worked out in times())
            if (r.metres > 0) {
                if (r.time < 0 && d0 < r.metres && dist >= r.metres) {
                    const double f = (r.metres - d0) / (dist - d0);
                    r.time = (lastT + f * span - t0) / 1000;
                    r.trap = lastV + f * (kmh - lastV);
                    r.start = t0;
                }
                continue;
            }
            auto cross = [&](double s) { return lastT + (s - lastV) / (kmh - lastV) * span; };
            if (r.start < 0 && r.from == 0)
                r.start = t0;
            else if (r.start < 0 && lastV < r.from && kmh >= r.from)
                r.start = qint64(cross(r.from));
            if (r.start >= 0 && r.time < 0 && lastV < r.to && kmh >= r.to) {
                r.time = (cross(r.to) - r.start) / 1000;
            }
        }
        if (kmh < topSpeed - 10 || kmh == 0 || runs.last().time >= 0)
            finish();
    }
    if (on && kmh > 0 && t - lastLog >= 1000) {  // calibration trace, once a second while moving
        lastLog = t;
        logLine("perf", QString("t=%1 v=%2 gLong=%3 yaw=%4 gLat=%5").arg(t).arg(kmh, 0, 'f', 2).arg(gl, 0, 'f', 2)
                            .arg(yaw, 0, 'f', 2).arg(gt, 0, 'f', 2)
                            + (accel.isEmpty() ? QString() : " acc=" + accel));
    }
    lastT = t;
    lastV = kmh;
    emit sampled();
    if (slowPublish && (++samples & 1) && st == shownState)
        return;  // every second sample only (a state change goes out at once)
    publish();
}

void Performance::arm()
{
    st = Ready;
    el = dist = topSpeed = 0;
    for (Run &r : runs)
        r.start = -1, r.time = r.trap = -1, r.newBest = false;
    if (on)
        logLine("perf", "ready");
}

void Performance::finish()
{
    st = Done;
    QStringList line;
    bool better = false;
    for (int i = 0; i < runs.size(); ++i) {
        Run &r = runs[i];
        if (r.time < 0)
            continue;  // not reached
        if (r.best < 0 || r.time < r.best) {
            r.best = r.time;
            r.newBest = better = true;
        }
        line << QString("%1 %2 s").arg(kKeys[i]).arg(r.time, 0, 'f', 2)
                    + (r.metres > 0 ? QString(" @ %1").arg(r.trap, 0, 'f', 1) : QString());
    }
    logLine("perf", "done: " + (line.isEmpty() ? QString("nothing reached") : line.join(", "))
                        + QString(", %1 m, top %2").arg(dist, 0, 'f', 1).arg(topSpeed, 0, 'f', 1));
    if (better && store)  // not from the benchmark or the self-check
        save();
}

void Performance::save()
{
    QVariantMap m;
    for (int i = 0; i < runs.size(); ++i)
        if (runs[i].best >= 0)
            m[kKeys[i]] = runs[i].best;
    QVariantList kept;
    for (const Pull &p : pulls) {
        QVariantList g;
        for (double x : p.g)
            g << x;
        QVariantMap one;
        one["at"] = p.at.toString(Qt::ISODate);
        one["g"] = g;
        kept << one;
    }
    m["pulls"] = kept;
    m["flames"] = flamesOn;
    m["flameColour"] = colour;
    m["meter"] = meterMode;
    QDir().mkpath(SystemStore::dir());
    QFile f(file());
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(QJsonDocument::fromVariant(m).toJson());
    else
        logLine("perf", "cannot write " + file());
}

void Performance::resetCalibration()
{
    pulls.clear();
    inPull = false;
    recompute();
    logLine("perf", "calibration reset");
    save();
    emit calibrationChanged();
    publish();
}

void Performance::resetTimes()
{
    for (Run &r : runs)
        r.best = r.time = r.trap = -1, r.newBest = false;
    for (double &p : pk)
        p = 0;
    logLine("perf", "times and peaks reset");
    save();
    publish();
}

// Before any pull: 0.45 g (logged pulls from a stop 0.42-0.53 g), less above ~45 km/h where an e-208's power limits
// it (~80 kW at the wheels, ~1600 kg: 5.1 / (m/s) g, 0.17 g at 105 km/h).
double Performance::prior(int bin)
{
    return qMin(0.45, 5.1 / ((bin * 10 + 5) / 3.6));
}

double Performance::fullAt(double kmh) const
{
    return curve[qBound(0, int(kmh / 10), kBins - 1)];
}

// The line (owner, 2026-11-06: runs average each other out): per bin the average of the kTop strongest kept pulls
// there, so one downhill pull counts for a third. A bin takes at least what the car pulled at higher speeds (it can
// always pull that much when slower). Bins no pull reached: the prior, above the fastest measured bin scaled to meet
// the line there.
void Performance::recompute()
{
    double avg[kBins];
    int top = -1;
    for (int b = 0; b < kBins; ++b) {
        QList<double> v;
        for (const Pull &p : pulls)
            if (p.g[b] > 0)
                v << p.g[b];
        std::sort(v.begin(), v.end(), std::greater<double>());
        double sum = 0;
        for (int i = 0; i < v.size() && i < kTop; ++i)
            sum += v[i];
        avg[b] = v.isEmpty() ? -1 : sum / qMin(int(v.size()), int(kTop));
        if (avg[b] > 0)
            top = b;
    }
    const double scale = top >= 0 ? avg[top] / prior(top) : 1;
    double above = 0;
    for (int b = kBins - 1; b >= 0; --b) {
        const double own = avg[b] > 0 ? avg[b] : prior(b) * (b > top ? scale : 1);
        curve[b] = qMax(own, above);
        if (avg[b] > 0)
            above = qMax(above, avg[b]);
    }
}

void Performance::endPull()
{
    inPull = false;
    if (!hard)
        return;
    pulls << cur;
    while (pulls.size() > kPulls)
        pulls.removeFirst();
    recompute();
    emit calibrationChanged();
    if (!store)
        return;  // the self-check: nothing logged or saved
    QStringList p, c;
    for (int i = 0; i < kBins; ++i) {
        if (cur.g[i] > 0)
            p << QString("%1:%2").arg(i * 10).arg(cur.g[i], 0, 'f', 3);
        c << QString::number(curve[i], 'f', 3);
    }
    logLine("perf", "pull kept (km/h:g) " + p.join(' '));
    logLine("perf", QString("calibration from %1 pulls (per 10 km/h): %2").arg(pulls.size()).arg(c.join(' ')));
    save();
}

QVariantMap Performance::calibration() const
{
    QVariantList list, c, pr;
    const QDate today = QDate::currentDate();
    for (int i = pulls.size() - 1; i >= 0; --i) {
        const Pull &p = pulls[i];
        QVariantList g;
        int best = -1, from = -1, to = -1;
        for (int b = 0; b < kBins; ++b) {
            g << p.g[b];
            if (p.g[b] <= 0)
                continue;
            if (from < 0)
                from = b;
            to = b;
            if (best < 0 || p.g[b] > p.g[best])
                best = b;
        }
        QVariantMap m;
        const QDate d = p.at.date();
        m["label"] = !p.at.isValid() ? QString("Earlier")
                     : (d == today ? QString("Today ") : d == today.addDays(-1) ? QString("Yesterday ")
                                                                                : p.at.toString("d MMM "))
                       + p.at.toString("HH:mm");
        m["best"] = best >= 0 ? p.g[best] : 0;
        m["bestKmh"] = best * 10 + 5;
        m["from"] = from * 10;
        m["to"] = to * 10 + 10;
        m["g"] = g;
        list << m;
    }
    for (int b = 0; b < kBins; ++b)
        c << curve[b], pr << prior(b);
    QVariantMap m;
    m["pulls"] = list;
    m["curve"] = c;
    m["prior"] = pr;
    return m;
}

void Performance::publish()
{
    emit changed();
    const QVariantList t = times();
    if (t != shownTimes) {
        shownTimes = t;
        emit timesChanged();
    }
    const QVariantMap p = peaks();
    if (p != shownPeaks) {
        shownPeaks = p;
        emit peaksChanged();
    }
    if (st != shownState) {
        shownState = st;
        emit stateChanged();
    }
}

QVariantMap Performance::peaks() const
{
    QVariantMap m;
    m["accel"] = pk[0];
    m["brake"] = pk[1];
    m["left"] = pk[2];
    m["right"] = pk[3];
    return m;
}

QString Performance::state() const
{
    static const char *const n[] = { "idle", "ready", "running", "done" };
    return n[st];
}

QVariantList Performance::times() const
{
    QVariantList l;
    for (int i = 0; i < runs.size(); ++i) {
        const Run &r = runs[i];
        const bool live = st == Running && r.time < 0 && r.start >= 0 && r.metres == 0;
        QVariantMap m;
        m["name"] = QString::fromUtf8(kNames[i]);
        m["time"] = live ? (lastT - r.start) / 1000.0 : r.time;
        m["live"] = live;
        m["trap"] = r.metres > 0 ? r.trap : -1;
        m["metres"] = r.metres;
        m["best"] = r.best;
        m["newBest"] = r.newBest;
        l << m;
    }
    return l;
}

// The benchmark's drive: per pull 1.2 s standing (Ready), 7 s at an e-208's full throttle (0.45 g, then ~80 kW at the
// wheels: 5.1 / (m/s) g; ~95 km/h after 7 s) with a little sideways wobble, braking at 0.7 g to a stop (the brake
// shake); then a turn: up to 60 km/h, 4 s at 0.4 g lateral, braking to a stop. About 60 s.
namespace {
struct BenchSeg { const char *phase; char kind; double secs; };  // s stand, a accelerate, u up to 60 km/h, c turn, b brake to 0
const BenchSeg kBench[] = {
    { "pull1", 's', 1.2 }, { "pull1", 'a', 7 }, { "pull1", 'b', 0 },
    { "pull2", 's', 1.2 }, { "pull2", 'a', 7 }, { "pull2", 'b', 0 },
    { "pull3", 's', 1.2 }, { "pull3", 'a', 7 }, { "pull3", 'b', 0 },
    { "pull4", 's', 1.2 }, { "pull4", 'a', 7 }, { "pull4", 'b', 0 },
    { "turn", 's', 1.2 }, { "turn", 'u', 0 }, { "turn", 'c', 4 }, { "turn", 'b', 0 }, { "turn", 's', 0.5 },
};
}

void Performance::startBench()
{
    if (!benchPhase.isEmpty() || v > 0)
        return;
    benchGyro = gyroOk;
    gyroOk = true;  // the turn needs lateral G
    std::copy(pk, pk + 4, benchPk);
    benchStore = store;
    store = false;
    timer.stop();
    lastT = stillWall = stillSince = -1;
    hist.clear();
    st = Idle;
    benchSeg = 0;
    benchSegT = benchT = benchV = 0;
    benchMs = 0;
    benchPhase = kBench[0].phase;
    benchTimer.start(kPollMs);
    logLine("perf", "bench started");
    emit benchChanged();
}

void Performance::stopBench()
{
    if (benchPhase.isEmpty())
        return;
    benchTimer.stop();
    benchPhase.clear();
    // as before it: the saved bests and pulls, the peaks, no run, the car's samples again
    gyroOk = benchGyro;
    std::copy(benchPk, benchPk + 4, pk);
    inPull = false;
    load();
    for (Run &r : runs)
        r.start = -1, r.time = r.trap = -1;
    st = Idle;
    el = dist = topSpeed = 0;
    lastT = stillWall = stillSince = -1;
    hist.clear();
    sustained = gl = gt = yaw = 0;
    v = -1;
    store = benchStore;
    if (on)
        timer.start(kPollMs);
    logLine("perf", "bench done");
    emit benchChanged();
    emit calibrationChanged();
    publish();
}

void Performance::benchStep()
{
    const double dt = kPollMs / 1000.0;
    const int n = sizeof(kBench) / sizeof(kBench[0]);
    const BenchSeg &s = kBench[benchSeg];
    double yawDeg = 0;
    if (s.kind == 's')
        benchV = 0;
    else if (s.kind == 'a' || s.kind == 'u') {
        benchV += qMin(0.45 * kG, 5.1 * kG / qMax(1.0, benchV)) * dt;
        yawDeg = 1.5 * std::sin(benchT * 1.3);
    } else if (s.kind == 'b')
        benchV = qMax(0.0, benchV - 0.7 * kG * dt);
    else if (s.kind == 'c')
        yawDeg = 0.4 * kG / qMax(1.0, benchV) / kRadPerDeg;
    benchSegT += dt;
    benchT += dt;
    benchMs += kPollMs;
    feedYaw(yawDeg);
    feed(benchMs, benchV * 3.6);
    const bool next = (s.kind == 'u') ? benchV >= 60 / 3.6 : (s.kind == 'b') ? benchV <= 0 : benchSegT >= s.secs;
    if (!next)
        return;
    benchSegT = 0;
    if (++benchSeg >= n) {
        stopBench();
        return;
    }
    if (benchPhase != kBench[benchSeg].phase) {
        benchPhase = kBench[benchSeg].phase;
        emit benchChanged();
    }
}

// Constant 3.4722 m/s^2 from a stop after 1.5 s: 0-50 4.00 s, 0-100 8.00 s, 80-120 3.20 s, quarter mile 15.22 s.
bool Performance::selfCheck()
{
    Performance p;
    p.store = false;
    p.pulls.clear();
    p.recompute();
    for (Run &r : p.runs)
        r.best = -1;
    const double a = 100 / 3.6 / 8;
    for (int k = 0; k <= 360; ++k) {  // to 16.5 s of driving
        const double s = k * 0.05 - 1.5;
        p.feed(1000 + k * 50, s > 0 ? a * s * 3.6 : 0);
    }
    const QList<Run> &r = p.runs;
    auto near = [](double x, double want) { return std::fabs(x - want) < 0.02; };
    bool ok = near(r[0].time, 4.0) && near(r[1].time, 8.0) && near(r[2].time, 3.2) && near(r[3].time, 15.22)
                    && p.st == Running && near(p.gl, a / kG) && near(p.pk[0], a / kG) 
                    && std::fabs(p.dist - a * 16.5 * 16.5 / 2) < 0.5;
    // a speed glitch (one sample 15 km/h off) does not count; a held 0.6 g pull does
    Performance q;
    q.store = false;
    q.pulls.clear();
    q.recompute();
    ok = ok && q.fullAt(35) == 0.45 && std::fabs(q.fullAt(100) - 0.175) < 0.005;  // the prior
    double kmh = 30;
    for (int k = 0; k < 160; ++k) {  // 8 s at 30 km/h with the glitch at 1 s, from 2 s 3 s at 0.6 g, then 3 s steady
        kmh += (k >= 40 && k < 100 ? 0.6 : 0) * kG * 3.6 * 0.05;
        q.feed(1000 + k * 50, k == 20 ? kmh + 15 : kmh);
        if (k == 39 && q.fullAt(35) != 0.45)
            ok = false;
    }
    // one pull kept, measured up to ~93 km/h, so also below; above it the prior scaled up to meet it
    ok = ok && q.pulls.size() == 1 && q.fullAt(35) > 0.55 && q.fullAt(35) <= 0.6 && q.fullAt(150) > prior(15)
         && q.fullAt(150) < q.fullAt(90);
    // the three strongest of the kept pulls average out: 0.70 (downhill), 0.42, 0.40 at 50-60 km/h, not 0.30
    Performance r2;
    r2.store = false;
    r2.pulls.clear();
    for (double g : { 0.30, 0.40, 0.70, 0.42 }) {
        Pull one = { QDateTime(), {} };
        one.g[5] = g;
        r2.pulls << one;
    }
    r2.recompute();
    const double mean = (0.70 + 0.42 + 0.40) / 3;
    ok = ok && near(r2.fullAt(55), mean) && near(r2.fullAt(25), mean) && near(r2.fullAt(105), prior(10) * mean / prior(5));
    if (!ok)
        logLine("perf", QString("self-check FAILED: %1 %2 %3 %4 state %5 peak %6").arg(r[0].time).arg(r[1].time)
                            .arg(r[2].time).arg(r[3].time).arg(p.state()).arg(p.pk[0]));
    else
        logLine("perf", "self-check ok");
    return ok;
}
