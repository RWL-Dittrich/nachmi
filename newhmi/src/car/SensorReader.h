// Car signals straight from the Sensor Framework, the way the vendor client does it (SensorPrivate in
// libAfwSensorFwService.so, car-controls/climate-endpoints.md §2): ask the system bus once for a private address,
// open one peer-to-peer D-Bus connection to it and keep it. Each address takes one of the daemon's limited
// connection slots and accepts a single connection, so reconnects are rare and capped per run.
//
// Polls every 200 ms (ids that are only logged and Car settings: every second) into the QML context object `carData` (keys as in
// main.qml); `carData.online` is false while
// there is no connection or a call fails. Every raw change is logged.
// shortcut: polls getSignals instead of registerFor + newSignalNotification; up to 200 ms lag, and CarOrders polls
// right after each order so the car's reaction shows at once.
#pragma once
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qtimer.h>
#include <QtDBus/qdbusmessage.h>
#include <functional>

class QQmlPropertyMap;

// The peer connection's name, shared with CarOrders (orders go over the same connection).
extern const char kSensorPeer[];

// The car refuses a whole getSignals when one id is not served. Its error may name them ("...: [473]") or not (car
// 2026-11-01: "One or more SignalId do not exist or not supported for reception", no list). `unserved` gets the named
// ones at once, else each id is asked alone (without waiting) and it gets the refused ones. Any other error: false,
// nothing called.
bool findUnserved(const QDBusMessage &error, const QList<int> &ids, QObject *context,
                  std::function<void(const QList<int> &)> unserved);

class SensorReader : public QObject {
    Q_OBJECT
public:
    explicit SensorReader(QQmlPropertyMap *car);
    // Asks now, and every id with each poll for the next 3 s: after a write the car's answer shows at once, also
    // when it is one of the once-a-second ids.
    void pollNow();
    void addIds(const QList<int> &more) { extra += more; }  // polled too, handed out raw (values)
    // The same, asked once a second: values that only change when someone changes a setting (Car settings). A poll
    // without them hands out `values` / `rawValues` without their keys.
    void addSlowIds(const QList<int> &more) { slow += more; }

signals:
    // The car's day/night state (473 SIG_ID_ETAT_JN, what the vendor's Android Auto and CarPlay apps follow):
    // on the first value and on each change.
    void nightChanged(bool night);
    // Every poll: the first byte of each id that has one (vehicle settings, reverse camera).
    void values(const QHash<int, int> &firstBytes);
    void rawValues(const QHash<int, QByteArray> &bytes);  // the same poll, every byte (multi-byte settings)

private:
    void connectSensor();
    void poll();

    QQmlPropertyMap *car;
    QTimer timer;
    bool pending = false;
    int idle = 0;
    int polls = 0;  // every fifth one also asks the once-a-second ids (`slow` and the ones that are only logged)
    QElapsedTimer allUntil;  // started by pollNow(): every id with each poll while under 3 s
    QList<int> slow;
    int attempts = 0;
    bool connecting = false;  // getSockAddress sent, its answer not yet in
    int night = -1;
    QList<int> dropped;
    bool probing = false;  // findUnserved running: no polls meanwhile
    int probes = 0;        // at most 3 per run
    QList<int> extra;  // ids the car refused (getSignals fails for all when one is not served)
};
