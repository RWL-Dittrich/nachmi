#include "Energy.h"
#include "../projection/EvModel.h"
#include "../common/Log.h"
#include "../settings/SystemStore.h"
#include <QtCore/qdatetime.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qjsondocument.h>
#include <cmath>

const double Energy::kDefaultCapacityKwh = 43.7;
const double Energy::kLearnKm = 1000, Energy::kMinLearnKm = 100, Energy::kMinLearnPct = 20;
const double Energy::kDefaultLossShare = 0.124, Energy::kDefaultAuxPerK = 381, Energy::kMinFitKm = 200;
static const char *const kFitKeys[6] = { "km", "ww", "wc", "cc", "yw", "yc" };
static const int kKeepTrips = 10, kMaxTrend = 400;

static QString file() { return SystemStore::dir() + "/energy.json"; }

Energy::Energy(bool persist) : persist(persist)
{
    if (!persist)
        return;
    QFile f(file());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QVariantMap m = QJsonDocument::fromJson(f.readAll()).toVariant().toMap();
    f.close();
    done = m.value("trips").toList();
    const QVariantMap last = m.value("current").toMap();
    if (last.value("km").toDouble() >= 1)  // the trip of the run before this one is finished now
        done << last;
    while (done.size() > kKeepTrips)
        done.removeFirst();
    legs = m.value("legs").toList();
    if (m.value("currentLeg").toMap().value("km").toDouble() >= 1)
        legs << m.value("currentLeg");
    double sum = 0;  // keep only what kLearnKm needs
    for (int i = legs.size() - 1; i >= 0; --i)
        if ((sum += legs.at(i).toMap().value("km").toDouble()) > kLearnKm + 300) {
            legs = legs.mid(i);
            break;
        }
    fits = m.value("fits").toList();
    if (m.value("currentFit").toMap().value("km").toDouble() >= 1)
        fits << m.value("currentFit");
    sum = 0;
    for (int i = fits.size() - 1; i >= 0; --i)
        if ((sum += fits.at(i).toMap().value("km").toDouble()) > kLearnKm + 300) {
            fits = fits.mid(i);
            break;
        }
    if (m.contains("current"))
        save();
}

QVariantMap Energy::fitLeg() const
{
    QVariantMap m;
    if (fit[0] > 0)
        for (int i = 0; i < 6; ++i)
            m[kFitKeys[i]] = fit[i];
    return m;
}

// One 5-minute bar of the car (wh over km) against the model's parts over the same time.
double Energy::fitRow(qint64 since, double barKm, double wh)
{
    Cum a = cums.isEmpty() ? cum : cums.first();
    for (const Cum &c : cums)
        if (c.ms <= since)
            a = c;
    if (cum.gapH - a.gapH > 5 / 3600.0 || cum.ms - a.ms < 60000)  // speed or temperature missing, or no trace
        return -1;
    const double w = cum.wheel - a.wheel, c = cum.cold - a.cold, y = wh - (cum.base - a.base);
    double share, perK;
    lossFit(share, perK);
    const double model = cum.base - a.base + share * w + perK * c;
    const double add[6] = { barKm, w * w, w * c, c * c, y * w, y * c };
    for (int i = 0; i < 6; ++i)
        fit[i] += add[i];
    return model;
}

void Energy::lossFit(double &share, double &perK, double *kmOut) const
{
    share = kDefaultLossShare;
    perK = kDefaultAuxPerK;
    double s[6] = { 0, 0, 0, 0, 0, 0 };
    QVariantList all = fits;
    if (!fitLeg().isEmpty())
        all << fitLeg();
    for (int i = all.size() - 1; i >= 0 && s[0] < kLearnKm; --i)  // newest first, as the capacity
        for (int k = 0; k < 6; ++k)
            s[k] += all.at(i).toMap().value(kFitKeys[k]).toDouble();
    const double km = s[0], ww = s[1], wc = s[2], cc = s[3], yw = s[4], yc = s[5];
    if (kmOut)
        *kmOut = km >= kMinFitKm && ww > 0 ? km : 0;
    if (km < kMinFitKm || ww <= 0)
        return;
    const double det = ww * cc - wc * wc;
    if (det > 1e-3 * ww * cc) {  // cold driving in the window: both numbers
        const double a = (yw * cc - yc * wc) / det, b = (ww * yc - wc * yw) / det;
        if (a >= 0.05 && a <= 0.30 && b >= 100 && b <= 700) {
            share = a;
            perK = b;
            return;
        }
    }
    share = qBound(0.05, (yw - perK * wc) / ww, 0.30);  // the loss share alone
}

Energy::~Energy()
{
    if (started)
        save();
}

double Energy::levelAt(double at) const
{
    double k0 = 0, l0 = soc0;
    for (const auto &s : steps) {
        if (at <= s.first)
            return s.first > k0 ? l0 + (s.second - l0) * (at - k0) / (s.first - k0) : s.second;
        k0 = s.first;
        l0 = s.second;
    }
    return l0;
}

double Energy::batteryPer100() const
{
    if (steps.isEmpty() || steps.last().first < 2)  // too short to say
        return -1;
    return (soc0 - steps.last().second) * capacityKwh() / steps.last().first;  // % x kWh / 100 / km x 100
}

QVariantMap Energy::leg() const
{
    // over the bars' km, but only as far as the battery line is known (its last step)
    if (bars.isEmpty() || chargedThisTrip || resetThisTrip || steps.isEmpty())
        return QVariantMap();
    const double to = qMin(bars.last().to, steps.last().first), from = bars.first().from;
    double kwh = 0;
    for (const Bar &b : bars)
        kwh += qMax(0.0, qMin(b.to, to) - b.from) * b.per100 / 100;
    if (to - from < 1)
        return QVariantMap();
    QVariantMap l;
    l["km"] = to - from;
    l["kwh"] = kwh;
    l["pct"] = levelAt(from) - levelAt(to);
    return l;
}

void Energy::learnSums(double &km, double &kwh, double &pct, int *trips) const
{
    km = kwh = pct = 0;
    if (trips)
        *trips = 0;
    QVariantList all = legs;
    const QVariantMap now = leg();
    if (!now.isEmpty())
        all << now;
    for (int i = all.size() - 1; i >= 0 && km < kLearnKm; --i) {  // newest first: a rolling window of kLearnKm
        const QVariantMap l = all.at(i).toMap();
        km += l.value("km").toDouble();
        kwh += l.value("kwh").toDouble();
        pct += l.value("pct").toDouble();
        if (trips)
            ++*trips;
    }
}

void Energy::resetCapacity()
{
    legs.clear();
    resetThisTrip = true;
    if (persist)
        logLine("energy", QString("capacity reset: %1 kWh (default) until %2 km are learned").arg(kDefaultCapacityKwh).arg(kMinLearnKm));
    save();
    emit changed();
}

QVariantMap Energy::stats() const
{
    QVariantMap m;
    double km, kwh, pct;
    int trips;
    learnSums(km, kwh, pct, &trips);
    m["capacity"] = capacityKwh();
    m["learnedKm"] = learnedKm();
    m["defaultKwh"] = kDefaultCapacityKwh;
    m["minKm"] = kMinLearnKm;
    m["learnKm"] = kLearnKm;
    m["windowKm"] = km;
    m["windowKwh"] = kwh;
    m["windowPct"] = pct;
    m["windowTrips"] = trips;
    QVariantList caps, all = legs;
    if (!leg().isEmpty())
        all << leg();
    for (const QVariant &v : all.mid(qMax(0, all.size() - 10))) {
        const QVariantMap l = v.toMap();
        caps << (l.value("pct").toDouble() > 0 ? l.value("kwh").toDouble() / l.value("pct").toDouble() * 100 : 0.0);
    }
    m["legCaps"] = caps;
    double barKm = 0;
    QVariantList values;
    for (const Bar &b : bars) {
        barKm += b.to - b.from;
        values << b.per100;
    }
    m["carPer100"] = barKm >= 1 ? carKwh() / barKm * 100 : -1.0;
    m["batteryPer100"] = batteryPer100();
    m["barValues"] = values;
    return m;
}

double Energy::capacityKwh() const
{
    double km, kwh, pct;
    learnSums(km, kwh, pct);
    if (km < kMinLearnKm || pct < kMinLearnPct)
        return kDefaultCapacityKwh;
    return qBound(30.0, kwh / pct * 100, 50.0);  // a 50 kWh pack: anything outside is a bad leg, not the battery
}

double Energy::learnedKm() const
{
    double km, kwh, pct;
    learnSums(km, kwh, pct);
    return km < kMinLearnKm || pct < kMinLearnPct ? 0 : km;
}

double Energy::carKwh() const
{
    double kwh = 0;
    for (const Bar &b : bars)
        kwh += (b.to - b.from) * b.per100 / 100;
    return kwh;
}

double Energy::per100() const
{
    double barKm = 0;
    for (const Bar &b : bars)
        barKm += b.to - b.from;
    if (barKm < 1)  // no bar yet (or standing): the battery line
        return batteryPer100();
    return carKwh() / barKm * 100;
}

QVariantMap Energy::trip() const
{
    if (!started)
        return QVariantMap();
    QVariantMap m;
    m["km"] = km;
    const double p = per100();
    m["kwh"] = !bars.isEmpty() && p >= 0 ? p * km / 100 : (soc0 - soc) * capacityKwh() / 100;
    m["per100"] = p;
    m["kmh"] = movingMs >= 60000 ? km / (movingMs / 3600000.0) : -1;
    m["socStart"] = soc0;
    m["soc"] = soc;
    m["rangeStart"] = range0;
    m["range"] = range;
    m["start"] = startMs;
    return m;
}

QVariantList Energy::bins() const
{
    QVariantList l;
    if (!bars.isEmpty()) {  // each 10 km: the bars over it, weighted by their km in it
        for (int k = 0; k < int(bars.last().to / 10); ++k) {
            double kwh = 0, d = 0;
            for (const Bar &b : bars) {
                const double o = qMin(b.to, k * 10.0 + 10) - qMax(b.from, k * 10.0);
                if (o > 0) {
                    kwh += o * b.per100;
                    d += o;
                }
            }
            l << (d > 0 ? kwh / d : batteryPer100());
        }
        return l;
    }
    const int n = steps.isEmpty() ? 0 : int(steps.last().first / 10);
    for (int k = 0; k < n; ++k)
        l << (levelAt(k * 10) - levelAt(k * 10 + 10)) * capacityKwh() / 10;  // % x kWh / 100 per 10 km, x 10 = per 100 km
    return l;
}

void Energy::onRawValues(const QHash<int, QByteArray> &raw)
{
    auto u = [&raw](int id, int size) {  // big-endian; -1 if missing or all ff (no value)
        const QByteArray b = raw.value(id);
        if (b.size() != size || b == QByteArray(size, '\xff'))
            return -1;
        int v = 0;
        for (char c : b)
            v = v << 8 | quint8(c);
        return v;
    };
    const int odo = u(404, 3), soc = u(744, 1), r755 = u(755, 2), r346 = u(346, 2), speed = u(368, 2);
    if (odo < 0 || soc < 0 || soc > 100)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const int t = u(405, 1);
    tempC = t >= 0 && t <= 250 ? t / 2.0 - 40 : 1000;
    // 346 01ff: no range, below 16 km (SensorReader)
    feed(now, odo / 10.0, soc, r755 >= 0 ? r755 : r346 >= 0 && r346 != 0x1ff ? r346 * 2 : -1, speed >= 0 ? speed * 0.01 : -1);
    QByteArray six;
    for (int id = 898; id <= 903; ++id)
        six += raw.value(id).left(1);
    history(now, six);
}

void Energy::feed(qint64 ms, double odoKm, int s, int r, double kmh)
{
    if (!started) {
        started = true;
        odo0 = odoKm;
        soc0 = soc = s;
        startMs = persist ? QDateTime::currentMSecsSinceEpoch() : ms;
        lastMs = ms;
        if (r >= 0) {
            range0 = range = r;
            trend << QVariant(QVariantList{ 0.0, r });
        }
        if (persist)
            logLine("energy", QString("trip start: odometer %1 km, battery %2 %, range %3; capacity %4 kWh from %5 km")
                                  .arg(odoKm, 0, 'f', 1).arg(s).arg(r).arg(capacityKwh(), 0, 'f', 1).arg(learnedKm(), 0, 'f', 0));
        save();
        emit changed();
        return;
    }
    const double d = odoKm - odo0;
    if (d < km - 0.05 || d > km + 5)  // odometer went back or jumped: a bad sample
        return;
    const double hours = qBound<qint64>(0, ms - lastMs, 1000) / 3600000.0;  // the wall clock can jump (time from GPS)
    if (kmh > 0.5)
        movingMs += hours * 3600000;
    lastMs = ms;
    if (kmh >= 0 && tempC < 999) {  // Maps's model over this poll (EvModel.h)
        const double v = kmh / 3.6, p = EvModel::wheelPower(v);
        cum.base += (p + EvModel::drivetrainLoss(v, p, 0) + EvModel::auxPower(tempC, 0)) * hours;
        cum.wheel += p * hours;
        cum.cold += qMax(18 - tempC, 0.0) * hours;
    } else {
        cum.gapH += hours;
    }
    cum.ms = ms;
    if (cums.isEmpty() || ms - cums.last().ms >= 1000) {
        cums << cum;
        while (cums.size() > 2 && ms - cums.at(1).ms > 600000)
            cums.removeFirst();
    }
    bool any = d != km;
    const bool wasCharging = charging;
    const qint64 lastRise = rises.isEmpty() ? -1 : rises.last();
    chargeSeen(ms, any || kmh > 0.5, s);
    any = any || charging != wasCharging || (rises.isEmpty() ? -1 : rises.last()) != lastRise;
    km = d;
    if (s != soc) {
        steps << qMakePair(km, (soc + s) / 2.0);
        soc = s;
        any = true;
        if (persist)
            logLine("energy", QString("%1 km, battery %2 %, %3 kWh, %4 kWh/100 km, range %5")
                                  .arg(km, 0, 'f', 1).arg(s).arg(trip()["kwh"].toDouble(), 0, 'f', 2)
                                  .arg(per100(), 0, 'f', 1).arg(r));
        save();
    }
    if (r >= 0 && r != range) {
        if (range0 < 0)
            range0 = r;
        range = r;
        trend << QVariant(QVariantList{ km, r });
        if (trend.size() > kMaxTrend)  // keep the whole trip, at half the detail
            for (int i = 1; i < trend.size() - 1; ++i)
                trend.removeAt(i);
        any = true;
    }
    if (any) {
        kmAt << qMakePair(ms, km);
        while (kmAt.size() > 2 && ms - kmAt.at(1).first > 600000)
            kmAt.removeFirst();
        emit changed();
    }
}

void Energy::history(qint64 ms, const QByteArray &six)
{
    if (!started || six.size() != 6)
        return;
    const bool same = six == lastHistory;
    if (lastHistory.isEmpty() || (same && (lastShiftMs < 0 || ms - lastShiftMs < 302000))) {
        lastHistory = six;  // the first seen holds earlier drives' bars
        return;
    }
    lastHistory = six;
    const qint64 at = same ? lastShiftMs + 300000 : ms;  // same: a shift that changed nothing (see Energy.h)
    // since the previous shift, at most 5 minutes back, never before the trip start
    const qint64 since = qMax(lastShiftMs, at - 300000);
    double from = 0;
    for (const auto &p : kmAt)
        if (p.first <= since)
            from = p.second;
    lastShiftMs = at;
    const int per = quint8(six[0]);
    if (per > 100 || km - from < 0.05)  // ff: no value
        return;
    bars << Bar{ from, km, double(per) };
    const double modelWh = fitRow(since, km - from, per * (km - from) * 10);
    if (persist) {  // to trace a wrong fit: each bar against the model, and where the fit stands
        double share, perK, fitKm;
        lossFit(share, perK, &fitKm);
        logLine("energy", modelWh < 0 ? QString("maps fit: bar not used (speed or outside temperature missing)")
                                      : QString("maps fit: car %1 Wh, model %2 Wh at %3 °C; now loss share %4, auxiliary %5 W/K (%6)")
                                            .arg(per * (km - from) * 10, 0, 'f', 0).arg(modelWh, 0, 'f', 0).arg(tempC, 0, 'f', 1)
                                            .arg(share, 0, 'f', 3).arg(perK, 0, 'f', 0)
                                            .arg(fitKm > 0 ? QString("from %1 km").arg(fitKm, 0, 'f', 0) : QString("defaults, under %1 km").arg(kMinFitKm)));
    }
    if (persist)
        logLine("energy", QString("car: 5 min at %1 kWh/100 km over %2 km; trip %3 kWh, %4 kWh/100 km (battery line: %5); "
                                  "capacity %6 kWh from %7 km")
                              .arg(per).arg(km - from, 0, 'f', 1).arg(trip()["kwh"].toDouble(), 0, 'f', 2)
                              .arg(per100(), 0, 'f', 1).arg(batteryPer100(), 0, 'f', 1).arg(capacityKwh(), 0, 'f', 2)
                              .arg(learnedKm(), 0, 'f', 0));
    save();
    emit changed();
}

static const qint64 kStillMs = 60000, kMinTimeoutMs = 20 * 60000;

void Energy::chargeSeen(qint64 ms, bool moving, int newSoc)
{
    auto stop = [this](const char *why) {
        charging = false;
        rises.clear();
        if (persist)
            logLine("energy", QString("charging ended (%1), battery %2 %").arg(why).arg(soc));
    };
    if (moving || stillSince < 0)
        stillSince = ms;
    if (charging && moving)
        return stop("the car moves");
    if (charging && newSoc < soc)
        return stop("battery going down");
    const qint64 step = rises.size() >= 2 ? (rises.last() - rises.first()) / (rises.size() - 1) : 0;
    if (charging && newSoc == soc && ms - rises.last() > qMax(kMinTimeoutMs, step * 5 / 2))
        return stop("no battery step");
    if (newSoc <= soc || soc < 0 || ms - stillSince < kStillMs)
        return;
    rises << ms;
    while (rises.size() > 4)  // the last 3 steps
        rises.removeFirst();
    if (!charging) {
        charging = true;
        chargedThisTrip = true;  // its battery line is no use for the capacity
        if (persist)
            logLine("energy", QString("charging (battery %1 -> %2 %, standing)").arg(soc).arg(newSoc));
    } else if (persist) {
        const QVariantMap c = charge();
        logLine("energy", QString("charging: battery %1 %, %2 kW, full in %3 min").arg(newSoc)
                              .arg(c["kw"].toDouble(), 0, 'f', 1).arg(c["minutesToFull"].toInt()));
    }
}

QVariantMap Energy::charge() const
{
    QVariantMap m;
    m["charging"] = charging;
    const qint64 step = charging && rises.size() >= 2 ? (rises.last() - rises.first()) / (rises.size() - 1) : 0;
    m["kw"] = step > 0 ? capacityKwh() / 100 / (step / 3600000.0) : -1.0;
    m["minutesToFull"] = step > 0 ? int((100 - soc) * step / 60000) : -1;
    return m;
}

void Energy::save() const
{
    if (!persist)
        return;
    QVariantMap m;
    m["trips"] = done;
    m["legs"] = legs;
    if (started && !leg().isEmpty())
        m["currentLeg"] = leg();
    m["fits"] = fits;
    if (started && !fitLeg().isEmpty())
        m["currentFit"] = fitLeg();
    if (started) {
        const QVariantMap t = trip();
        const double p = per100();
        QVariantMap c;
        c["km"] = km;
        c["kwh"] = t["kwh"];
        c["per100"] = p >= 0 ? p : km > 0 ? t["kwh"].toDouble() / km * 100 : -1;
        c["start"] = startMs;
        m["current"] = c;
    }
    QDir().mkpath(SystemStore::dir());
    QFile f(file());
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(QJsonDocument::fromVariant(m).toJson());
    else
        logLine("energy", "cannot write " + file());
}

// 50 km at 50 km/h and 15 kWh/100 km, polled every 200 ms as on the car: whole % and 0.1 km steps only.
bool Energy::selfCheck()
{
    Energy e(false);
    const double pctPerKm = 0.15 / kDefaultCapacityKwh * 100;
    for (int k = 0; k <= 18000; ++k) {
        const double d = k * 50 / 3600.0 / 5;
        e.feed(k * 200, 12345.6 + std::floor(d * 10 + 1e-9) / 10, int(std::lround(84 - pctPerKm * d)),
               268 - 2 * int(d * 1.1 / 2), 50);
    }
    const QVariantMap t = e.trip();
    const QVariantList b = e.bins();
    bool ok = b.size() >= 4 && std::fabs(t["per100"].toDouble() - 15) < 0.5 && std::fabs(t["kmh"].toDouble() - 50) < 1
              && std::fabs(t["km"].toDouble() - 50) < 0.15 && t["socStart"].toInt() == 84 && e.trend.size() > 20;
    QStringList bs;
    for (const QVariant &v : b) {
        ok = ok && std::fabs(v.toDouble() - 15) < 1.5;
        bs << QString::number(v.toDouble(), 'f', 1);
    }
    // Charging: standing 2 min, then 1 % per 3.75 min (6.70 kW at 41.9 kWh) from 60 %, then the car drives off. A regen step
    // right after stopping (30 s) must not count.
    Energy c(false);
    qint64 ct = 0;
    auto poll = [&c, &ct](double odo, int s, double v) { c.feed(ct, odo, s, -1, v); ct += 200; };
    poll(100, 59, 30);
    for (int i = 0; i < 150; ++i)
        poll(100, 59, 0);  // 30 s standing
    poll(100, 60, 0);                       // regen step after 30 s: not charging
    bool chargeOk = !c.charge()["charging"].toBool();
    for (int i = 0; i < 600; ++i)
        poll(100, 60, 0);                   // 2 min standing
    const qint64 per = 225000;              // 3.75 min per %
    for (int s = 61; s <= 64; ++s) {
        const qint64 until = ct + per;
        while (ct < until)
            poll(100, s - 1, 0);
        poll(100, s, 0);
    }
    const QVariantMap ch = c.charge();
    chargeOk = chargeOk && ch["charging"].toBool() && std::fabs(ch["kw"].toDouble() - kDefaultCapacityKwh / 100 / (per / 3600000.0)) < 0.1
               && std::abs(ch["minutesToFull"].toInt() - 135) <= 1;
    poll(100.1, 64, 5);  // drives off
    chargeOk = chargeOk && !c.charge()["charging"].toBool();
    ok = ok && chargeOk;
    // The car's bars: 50 km at 50 km/h, the battery falling as at 20 kWh/100 km but the car's 5-minute history at a
    // steady 15 (so after 6 shifts nothing changes any more): the trip must say 15, from the bars.
    Energy h(false);
    const double pct20 = 0.20 / kDefaultCapacityKwh * 100;
    QByteArray six("\x1e\x1f\x20\x21\x22\x23", 6);  // earlier drives
    for (int k = 0; k <= 18100; ++k) {  // 20 s past the hour: the 12th shift changes nothing, seen 2 s late
        const double d = k * 50 / 3600.0 / 5;
        h.feed(k * 200, 12345.6 + std::floor(d * 10 + 1e-9) / 10, int(std::lround(84 - pct20 * d)), -1, 50);
        if (k > 0 && k % 1500 == 0)  // a shift every 300 s
            six = QByteArray(1, '\x0f') + six.left(5);
        h.history(k * 200, six);
    }
    const QVariantMap ht = h.trip();
    const QVariantList hb = h.bins();
    bool barsOk = h.bars.size() == 12 && std::fabs(ht["per100"].toDouble() - 15) < 0.3
                  && std::fabs(ht["kwh"].toDouble() - 7.5) < 0.2 && hb.size() == 5;
    for (const QVariant &v : hb)
        barsOk = barsOk && std::fabs(v.toDouble() - 15) < 0.3;
    ok = ok && barsOk;
    // Capacity: no legs -> the default; ten 100 km legs at 18 kWh for 40 % (45 kWh) after an older 500 km one at
    // 40 kWh: only the newest 1000 km count.
    Energy cap(false);
    bool capOk = std::fabs(cap.capacityKwh() - kDefaultCapacityKwh) < 1e-9 && cap.learnedKm() == 0;
    cap.legs << QVariantMap{ { "km", 500.0 }, { "kwh", 200.0 }, { "pct", 500.0 } };
    for (int i = 0; i < 10; ++i)
        cap.legs << QVariantMap{ { "km", 100.0 }, { "kwh", 18.0 }, { "pct", 40.0 } };
    capOk = capOk && std::fabs(cap.capacityKwh() - 45) < 1e-6 && std::fabs(cap.learnedKm() - 1000) < 1e-6;
    const QVariantMap st = cap.stats();  // the details page: the window holds the ten newest, each at 45
    capOk = capOk && st["windowTrips"].toInt() == 10 && st["legCaps"].toList().size() == 10
            && std::fabs(st["legCaps"].toList().last().toDouble() - 45) < 1e-6 && st["carPer100"].toDouble() < 0;
    cap.resetCapacity();  // Reset on the details page: back to the default, nothing learned
    capOk = capOk && std::fabs(cap.capacityKwh() - kDefaultCapacityKwh) < 1e-9 && cap.stats()["windowTrips"].toInt() == 0;
    ok = ok && capOk;
    // Maps's model: 60 bars of 5 minutes at 40 to 130 km/h and 2 to 14 °C, the car using what the model gives with a
    // loss share of 0.2 and 300 W/K: the fit must find both. The same at 20 °C: the share, and the default W/K.
    bool fitOk = true;
    for (int warm = 0; warm < 2; ++warm) {
        Energy f(false);
        double odo = 1000;
        qint64 ms = 0;
        f.feed(ms, odo, 80, -1, 0);
        for (int w = 0; w < 60; ++w) {
            const double kmh = 40 + (w * 37) % 91, from = odo;
            const Cum a = f.cum;
            f.tempC = warm ? 20 : 2 + (w * 5) % 13;
            for (int i = 0; i < 300; ++i) {
                ms += 1000;
                odo += kmh / 3600;
                f.feed(ms, odo, 80, -1, kmh);
            }
            f.fitRow(ms - 300000, odo - from, f.cum.base - a.base + 0.2 * (f.cum.wheel - a.wheel) + 300 * (f.cum.cold - a.cold));
        }
        double share, perK, fitKm;
        f.lossFit(share, perK, &fitKm);
        fitOk = fitOk && fitKm > kMinFitKm && std::fabs(share - 0.2) < 0.002
                && std::fabs(perK - (warm ? kDefaultAuxPerK : 300)) < 1;
        Energy none(false);
        none.lossFit(share, perK, &fitKm);
        fitOk = fitOk && share == kDefaultLossShare && perK == kDefaultAuxPerK && fitKm == 0;
    }
    ok = ok && fitOk;
    logLine("energy", QString("self-check %1: %2 kWh/100 km, %3 km/h, bins %4, charging %5 kW %6 min, car bars %7 x %8 kWh/100 km")
                          .arg(ok ? "ok" : "FAILED").arg(t["per100"].toDouble(), 0, 'f', 2).arg(t["kmh"].toDouble(), 0, 'f', 1)
                          .arg(bs.join(" ")).arg(ch["kw"].toDouble(), 0, 'f', 2).arg(ch["minutesToFull"].toInt())
                          .arg(h.bars.size()).arg(ht["per100"].toDouble(), 0, 'f', 2)
                          + (capOk ? ", capacity ok" : ", capacity FAILED") + (fitOk ? ", maps fit ok" : ", maps fit FAILED"));
    return ok;
}
