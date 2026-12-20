// Energy screen (design EnergyScreen): this trip's consumption, a bar per 10 km, the range trend and the last trips.
// QML `energy`.
//
// Worked out from signals SensorReader already reads (every 200 ms, `rawValues`):
// - consumption: the car's own 5-minute history, 898-903 (ConsumptionStatisticsBusinessAppImpl): 898 is the newest
//   5 minutes of driving in whole kWh/100 km, shifted on to 899-903 every 300 s while driving. Fitted 2026-11-09 on
//   14 logged drives (225 km): bar x km over each 5 minutes adds up to the battery's drop at 43.7 kWh usable, close to
//   the e-208's 46 kWh (the BCD reading would mean 32 kWh). Each shift gives one bar over the km since the previous
//   shift (or the trip start); the trip's kWh/100 km, kWh used and the 10 km bars come from those bars once there is
//   one. A shift that leaves all six as they were (steady driving) shows no change: 302 s after the last shift with no
//   change, one is counted at 300 s with the same value (every logged shift came exactly 300 s after the one before).
// - before the first bar (and for charging): battery % (744) x capacityKwh(). The % moves in whole steps (0.42 kWh), so the battery level along the trip
//   is a line through the steps: a step from a to b at km d means the level was (a + b) / 2 there; at the start it
//   is the value read. Consumption and the 10 km bars come from that line, up to the last step.
// - distance: odometer 404 (3 bytes, 0.1 km). Speed: 368 (0.01 km/h, a guess, see Performance.h); only for the
//   average speed (km / time above 0 km/h). Range: 346 (2 km steps), as SensorReader.
// Usable capacity, learned (owner, 2026-11-09: "based on the last 1000 km"): each trip is one leg, the kWh of its
// bars against the battery line's drop over the same km (the line goes through the middle of each 1 % step, so a leg is
// good to a fraction of a %). Capacity = all kWh / all % x 100 over the newest legs that add up to kLearnKm (rolling:
// each new trip pushes the oldest out; after a Reset it fills again from zero); until
// they hold kMinLearnKm and kMinLearnPct, kDefaultCapacityKwh (the 2026-11-09 fit). Trips with charging in them are
// left out. Kept in energy.json ("legs"). Used for the battery fallback, charging kW and Android Auto (CarDataFeed
// "capacityWh" -> nachmi-aa's energy model). hmi.out: `energy: capacity X kWh from N km`.
// Google Maps's consumption model, learned the same way (owner, 2026-11-16: "build as much of it up from the real data
// in the car"): scripts/make-ev-model.py's formulas (EvModel.h) run over each 5 minutes' speed (368) and outside
// temperature (405), against the car's bar for those 5 minutes. Model Wh = base + lossShare x wheel Wh + auxPerK x
// (K below 18 °C x hours); least squares over the newest trips that add up to kLearnKm gives the two numbers
// (lossFit(); the defaults until kMinFitKm, and for auxPerK when the window holds no cold driving). Each trip keeps only
// its sums (energy.json "fits"). At the start our HMI writes them into nachmi-aa's model file (EvModel::rewrite).
// shortcut: road load and the 7 kW cap on auxiliary power are not fitted; a fit outside its bounds falls back.
// One trip = one run of our HMI (car on to car off). The running trip is saved to energy.json at each battery step;
// at the next start it becomes the newest finished trip (trips under 1 km are dropped, the last 10 kept).
// shortcut: restarting our HMI mid-drive starts a new trip; merge with the last one if that turns out to matter.
//
// Charging (design HomeScreen "Charging state"): no signal for "plugged in / charging" is known yet (none in the vendor
// HMI's code; candidates logged, notes/car-data-wanted.md). So it is worked out: the battery % rising after the car has
// stood still for 60 s (so regen just before stopping does not count). Each further step gives the speed: kW = one
// step (0.42 kWh) over the time between steps, averaged over the last 3; time to full = steps left x that time
// (shortcut: ignores the slow-down above 80 % on DC). It ends when the car moves, the % drops, or no step comes for
// 2.5 x the step time (at least 20 min). Our HMI runs only while the car is on, so this covers charging with the car on.
#pragma once
#include <QtCore/qhash.h>
#include <QtCore/qobject.h>
#include <QtCore/qvariant.h>

class Energy : public QObject {
    Q_OBJECT
    // km, kwh, per100 (kWh/100 km, -1 = not yet), kmh (average, -1), socStart, soc, rangeStart, range, start (ms since
    // epoch); empty until the first odometer and battery values
    Q_PROPERTY(QVariantMap trip READ trip NOTIFY changed)
    Q_PROPERTY(QVariantList bins READ bins NOTIFY changed)        // kWh/100 km per complete 10 km, oldest first
    Q_PROPERTY(QVariantList rangeTrend READ rangeTrend NOTIFY changed)  // [km, range km] pairs, one per range change
    Q_PROPERTY(QVariantList trips READ trips NOTIFY changed)      // finished trips {km, kwh, per100, start}, oldest first
    // {charging (bool), kw (-1 = not yet), minutesToFull (-1 = not yet)}
    Q_PROPERTY(QVariantMap charge READ charge NOTIFY changed)
    // Energy details page (design EnergyStats): capacity (kWh), learnedKm (0 = default), defaultKwh, minKm, learnKm;
    // the learning window windowKm, windowKwh, windowPct, windowTrips; legCaps (each trip's own kWh/% x 100, oldest
    // first, the last 10); this trip carPer100 / batteryPer100 (-1 = not yet) and barValues (its 5-minute values)
    Q_PROPERTY(QVariantMap stats READ stats NOTIFY changed)

public:
    static const double kDefaultCapacityKwh;  // the fit on 14 logged drives (2026-11-09); e-208 2019-2023: 46 kWh new
    static const double kLearnKm, kMinLearnKm, kMinLearnPct;
    double capacityKwh() const;  // learned, else kDefaultCapacityKwh
    double learnedKm() const;    // km the learned value stands on (0: the default is used)
    // Maps's model: drivetrain loss share of wheel power and auxiliary W per K below 18 °C; km = what they stand on
    // (0: the defaults, scripts/fit-ev-model.py 2026-11-09)
    static const double kDefaultLossShare, kDefaultAuxPerK, kMinFitKm;
    void lossFit(double &share, double &perK, double *km = nullptr) const;
    explicit Energy(bool persist = true);
    ~Energy();
    QVariantMap trip() const;
    QVariantList bins() const;
    QVariantList rangeTrend() const { return trend; }
    QVariantList trips() const { return done; }
    QVariantMap charge() const;
    QVariantMap stats() const;
    // Energy details, Reset (two taps): forgets every learned trip; this trip, begun before it, is left out too
    Q_INVOKABLE void resetCapacity();

    void onRawValues(const QHash<int, QByteArray> &raw);
    // One poll: car time in ms, odometer km, battery %, range km (-1 none), speed km/h (-1 none). Public for the self-check.
    void feed(qint64 ms, double odoKm, int soc, int range, double kmh);
    // The car's consumption history after a poll: 898-903, one byte each (empty: not served). Public for the self-check.
    void history(qint64 ms, const QByteArray &six);
    static bool selfCheck();

signals:
    void changed();

private:
    double levelAt(double km) const;  // the battery line, % (km since the trip start)
    double batteryPer100() const;     // from the battery line only (-1 = not yet)
    double per100() const;
    void save() const;

    bool persist, started = false;
    double odo0 = 0, km = 0, movingMs = 0;
    int soc0 = -1, soc = -1, range0 = -1, range = -1;
    qint64 startMs = 0, lastMs = -1;
    QList<QPair<double, double>> steps;  // (km, battery % at that km), one per battery step
    // the car's bars: (km from, km to, kWh/100 km), one per 5-minute shift; the history as last seen; km at car times
    struct Bar { double from, to, per100; };
    QList<Bar> bars;
    QByteArray lastHistory;
    qint64 lastShiftMs = -1;
    QList<QPair<qint64, double>> kmAt;  // (car ms, trip km), the last 10 minutes
    double carKwh() const;
    QVariantList trend, done;
    QVariantList legs;  // finished trips' {km, kwh, pct}, oldest first (capacity)
    bool chargedThisTrip = false;
    bool resetThisTrip = false;  // resetCapacity() during this trip: no leg from it
    QVariantMap leg() const;  // this trip's, empty while it has no bar
    void learnSums(double &km, double &kwh, double &pct, int *trips = nullptr) const;
    // Maps's model fit: the model's parts summed along the trip (one snapshot a second, the last 10 minutes), this
    // trip's least-squares sums and the finished trips' {km, ww, wc, cc, yw, yc}
    double tempC = 1000;  // outside (405); 1000 = not known
    struct Cum { qint64 ms; double base, wheel, cold, gapH; };
    Cum cum{ 0, 0, 0, 0, 0 };
    QList<Cum> cums;
    double fit[6] = { 0, 0, 0, 0, 0, 0 };
    QVariantList fits;
    QVariantMap fitLeg() const;  // this trip's, empty while it has no row
    // adds one bar; returns the model's Wh for it with the numbers in use before it (-1: bar not usable)
    double fitRow(qint64 since, double km, double wh);
    // charging, worked out (see above)
    void chargeSeen(qint64 ms, bool moving, int newSoc);
    qint64 stillSince = -1;     // car time the car last moved
    bool charging = false;
    QList<qint64> rises;        // car times of the last battery steps up while charging
};
