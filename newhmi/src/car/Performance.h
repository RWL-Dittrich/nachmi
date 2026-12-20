// Performance screen (design PerformanceScreen / PerformanceSlider): speed, G-forces and timed runs (0-50, 0-100,
// 80-120, quarter and half mile). QML `perf`.
//
// While `active` (QML sets it while the screen shows), polls speed 368 and the gyro 4097 / accelerometer 12289 every
// 50 ms over the Sensor Framework peer (kSensorPeer). 50 ms is the car's own step: each record's status field is the
// car's sample time in ms, so runs are timed on the car's clock, not on when we read it. Ids the car does not serve
// are left out after the first failed call, as SensorReader does.
// The gyro and accelerometer ids are the vendor nav's (libNavClientCommon NavSnsSfwkEventHandler::processSensorData:
// 0x1001 and 0x3001, 32 bytes each, GENIVI TGyroscopeData / TAccelerationData).
//
// Speed: 368 SIG_ID_VITV, 2 bytes big-endian.
// shortcut: 0.01 km/h per step is a guess (max 0x00a7 seen while parking); check against the cluster on a car run
//   (notes/car-data-wanted.md, Performance 1).
// Longitudinal G: the slope of the speed over the last 200 ms. Lateral G: speed x yaw rate (4097).
// shortcut: GENIVI's yaw rate is positive turning left (assumed, not yet seen on the car); flip kYawSign if a right
//   turn shows as left. The accelerometer (12289) is only logged until its axes are known.
#pragma once
#include <QtCore/qdatetime.h>
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qtimer.h>
#include <QtCore/qvariant.h>

class Performance : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY changed)
    Q_PROPERTY(double speed READ speed NOTIFY changed)     // km/h, -1 = no data
    Q_PROPERTY(double gLong READ gLong NOTIFY changed)     // g, + = speeding up, - = braking
    Q_PROPERTY(double gLat READ gLat NOTIFY changed)       // g, + = turning right
    // the car's sustained pull at the current speed (g): the calibration line (fullAt(), design PerformanceCalibration),
    // from the hard pulls measured while the screen shows, kept in performance.json: the flames are full near it.
    // gLong is cut at 0.8 g for it, so a speed glitch cannot teach it a pull the car cannot make.
    Q_PROPERTY(double gFull READ gFull NOTIFY changed)
    // design PerformanceSettings, kept in performance.json: the launch effect on/off, its colour (0 fire, 1 red,
    // 2 blue, 3 green), the G-meter (0 auto: the circle once the gyro answers, 1 circle, 2 slider)
    Q_PROPERTY(bool flames READ flames WRITE setFlames NOTIFY settingsChanged)
    Q_PROPERTY(int flameColour READ flameColour WRITE setFlameColour NOTIFY settingsChanged)
    Q_PROPERTY(int meter READ meter WRITE setMeter NOTIFY settingsChanged)
    // design PerformanceCalibration: pulls (newest first: label, best, bestKmh, from, to, g = 20 values per 10 km/h,
    // 0 = not reached), curve and prior (20 values each, g at 5, 15, ... 195 km/h)
    Q_PROPERTY(QVariantMap calibration READ calibration NOTIFY calibrationChanged)
    // main.qml while the launch effect burns in its own windows: changed() only every second sample (10 Hz), so our
    // window redraws half as often; the runs are still timed on every sample, and sampled() still comes 20 times a second
    Q_PROPERTY(bool slow MEMBER slowPublish)
    // The benchmark (the FPS readout on Performance, standing; owner, 2026-11-06): a scripted drive fed through feed()
    // as the car's samples would be (four pulls from a stop, e-208-like, braking hard after each, then a hard turn), so
    // the whole screen and the launch effect run as on a real pull. The phase ("pull1".."pull4", "turn"; "" = none).
    // Nothing of it is kept: no saving while it runs, the bests, calibration and peaks are as before afterwards.
    Q_PROPERTY(QString bench READ bench NOTIFY benchChanged)
    Q_PROPERTY(bool lateral READ lateral NOTIFY changed)   // the gyro answers: circle, else the slider
    Q_PROPERTY(QVariantMap peaks READ peaks NOTIFY peaksChanged)  // accel, brake, left, right (g, >= 0), while shown
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)    // idle, ready, running, done
    Q_PROPERTY(double elapsed READ elapsed NOTIFY changed) // s since the start of the run
    Q_PROPERTY(double distance READ distance NOTIFY changed)  // m
    Q_PROPERTY(double top READ top NOTIFY changed)         // km/h, the run's top speed
    // one map per run: name, time (s; live while timing; -1 none), live, trap (km/h, -1), metres (0 = speed run),
    // best (s, -1), newBest
    Q_PROPERTY(QVariantList times READ times NOTIFY timesChanged)

public:
    Performance();
    bool active() const { return on; }
    void setActive(bool a);
    double speed() const { return v; }
    double gLong() const { return gl; }
    double gLat() const { return gt; }
    double gFull() const { return fullAt(v); }
    double fullAt(double kmh) const;
    bool flames() const { return flamesOn; }
    void setFlames(bool on) { flamesOn = on; settingChanged(); }
    int flameColour() const { return colour; }
    void setFlameColour(int c) { colour = qBound(0, c, 3); settingChanged(); }
    int meter() const { return meterMode; }
    void setMeter(int m) { meterMode = qBound(0, m, 2); settingChanged(); }
    Q_INVOKABLE void resetCalibration();  // the kept pulls cleared: the line is the prior again
    QVariantMap calibration() const;
    Q_INVOKABLE void resetTimes();        // best times, peaks and the current run's results
    QString bench() const { return benchPhase; }
    Q_INVOKABLE void startBench();  // only standing
    Q_INVOKABLE void stopBench();
    bool lateral() const { return gyroOk; }
    QVariantMap peaks() const;
    QString state() const;
    double elapsed() const { return el; }
    double distance() const { return dist; }
    double top() const { return topSpeed; }
    QVariantList times() const;

    // One speed sample at the car's time t (ms). Public for the self-check.
    void feed(qint64 t, double kmh);
    void feedYaw(double degPerS);
    static bool selfCheck();

signals:
    void sampled();  // every speed sample (20 Hz while moving): the G-ball (components/GBall)
    void changed();  // every sample: speed, G, elapsed, distance, top, active, lateral
    // only when their value changes, so QML does not rebuild maps 20 times a second
    void peaksChanged();
    void stateChanged();
    void timesChanged();
    void settingsChanged();
    void calibrationChanged();
    void benchChanged();

private:
    enum State { Idle, Ready, Running, Done };
    struct Run { double from, to, metres; qint64 start; double time, trap, best; bool newBest; };
    void poll();
    void finish();
    void arm();  // standing still long enough: Ready, the runs cleared
    void save();
    void load();  // performance.json: best times, kept pulls (the line), settings
    void benchStep();
    void settingChanged() { save(); emit settingsChanged(); }
    void publish();  // changed() plus the map signals whose value changed

    QTimer timer;
    bool on = false, pending = false, gyroOk = false;
    QList<int> dropped;
    bool probing = false;  // findUnserved running (SensorReader.h)
    int probes = 0;
    State st = Idle;
    qint64 lastT = -1, stillSince = -1, t0 = 0, lastLog = 0, firstT = -1;
    QElapsedTimer clock;  // ours: the car sends no speed sample while standing
    qint64 stillWall = -1;
    double firstV = 0;
    double v = -1, lastV = 0, gl = 0, gt = 0, yaw = 0, el = 0, dist = 0, topSpeed = 0;
    enum { kBins = 20, kPulls = 10, kTop = 3 };  // 10 km/h bins; pulls kept; strongest pulls averaged per bin
    struct Pull { QDateTime at; double g[kBins]; };  // the best sustained g per bin, 0 = not reached
    static double prior(int bin);
    void recompute();  // curve from pulls
    void endPull();
    double sustained = 0;  // gLong over ~1 s (moving average)
    QList<Pull> pulls;  // the last kPulls hard pulls, oldest first
    double curve[kBins] = {};
    Pull cur = {};  // the pull going on
    bool inPull = false, hard = false;  // a pull is going on; it reached 80 % of the line somewhere
    bool flamesOn = true;
    int colour = 0, meterMode = 0;
    bool store = true;  // false in the self-check: nothing saved
    bool slowPublish = false;
    unsigned samples = 0;
    QTimer benchTimer;
    QString benchPhase;
    int benchSeg = 0;
    double benchSegT = 0, benchT = 0, benchV = 0;  // s in the segment, s since the start, m/s
    qint64 benchMs = 0;  // the bench's own sample clock
    bool benchGyro = false, benchStore = true;
    double benchPk[4] = { 0, 0, 0, 0 };
    double pk[4] = { 0, 0, 0, 0 };  // accel, brake, left, right
    QString accel;  // the last accelerometer record, hex
    QList<QPair<qint64, double>> hist;  // the last 200 ms of speed, for gLong
    QList<Run> runs;
    QVariantList shownTimes;
    QVariantMap shownPeaks;
    State shownState = Idle;
};
