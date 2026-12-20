// Steering-wheel keys from /dev/vuc_key, which the vendor HMI master read and we stop (notes/wheel-keys-and-presets.md):
// one read returns one record of 4-5 bytes: b0 ?, b1 input type (1 key, 2 rotary), b2 key code (EHnetFlux: 10 seek up,
// 11 seek down, 15 list, 17 source, 27 mute, 9 source on the facade), b3 press type (signed: 0 pressed, 1 released
// short, 2 held, 3 repeat, 5 short, 6 long, 9 release), b4 acceleration. The volume keys (12 / 13, the knob as
// rotary 0) come here too but are left alone: the car's AudioSystemAdapter handles them (car logs, 2026-11-05 note). Every record is logged ("keys: <hex>"), so a car run shows the real press
// sequence. NACHMI_WHEEL_KEYS overrides the device (tests use a FIFO).
// QML (`wheelKeys`): signal pressed(key, kind): key "seekUp", "seekDown", "list", "source", "mute"; kind "short" or
// "long"; "voice" (30, the assistant key). The keys under the screen come here too (codes 0-6, 33, 36): "climate", "navigation", "car", "media",
// "apps", "phoneMenu", "energy", sent on the press itself as "short".
// shortcut: which press values follow a short and a long press is from the vendor code, not seen on the car; we act
// on 1 or 5 as short and 2 or 6 as long, once per press.
#pragma once
#include <QtCore/qobject.h>
#include <QtCore/qsocketnotifier.h>
#include <QtCore/qtimer.h>

class WheelKeys : public QObject {
    Q_OBJECT
public:
    WheelKeys();
    ~WheelKeys();
    Q_INVOKABLE void start();  // after the startup screen (main.qml)

signals:
    void pressed(const QString &key, const QString &kind);
    void volumeKey();  // a step of the volume knob or a press of the wheel's volume keys (the car acts on it, not us)

private:
    void tryOpen();
    void readRecord();
    static QString keyName(int code);
    static QString panelName(int code);

    QString path;
    int fd = -1;
    int tries = 0;
    QSocketNotifier *notifier = 0;
    QTimer retry;
    int lastKey = -1;  // a press reported as short and as released-short counts once
    bool lastLong = false;
};
