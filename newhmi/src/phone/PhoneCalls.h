// Bluetooth phone calls (design: PhoneCall, PhoneCallActive, PhoneCallBar; notes/bluetooth-calls.md). The vendor's
// TelephonyService (com.contiautomotive.TelephonyService, /com/contiautomotive/TelephonyService/TSObject) keeps running
// under our HMI and does the signalling with the phone; the vendor phone app, which we stop, made the call's audio
// routes, so we make them: AudioManager Connect(10, 3) (the call to the speakers) and Connect(11, 21) (the car
// microphone to the phone) while a call is active, held, dialling or alerting; Connect(92, 3) while the phone rings with
// its own tone, SoundGenerator PlayRingtone while the car's tone is asked for (RingStateChanged 1 / 2). hfc moves the
// audio once both routes are on. A call made in Android Auto is the same Bluetooth call, so it gets the same routes.
// shortcut: the call struct's field order is from the vendor client (state in field 2) and the wrapper's code
// disagrees (state in field 3); decoded both ways (callState) and logged raw until a car run shows it.
// QML (`calls`): state "" (none) | "incoming" | "waiting" | "dialing" | "alerting" | "active" | "held", number,
// phoneName, activeSince (ms since the epoch, 0 until answered), muted, privacy; answer(), decline(), hangUp(),
// setMuted(on), dtmf(key), setPrivacy(on), dial(number); the phone's signalBars (0-5), operatorName, battery (bars 0-5, -1 unknown).
#pragma once
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtDBus/qdbusmessage.h>

class PhoneCalls : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString number READ number NOTIFY changed)
    Q_PROPERTY(QString phoneName READ phoneName NOTIFY changed)
    Q_PROPERTY(double activeSince READ activeSince NOTIFY changed)
    Q_PROPERTY(bool muted READ muted NOTIFY changed)
    Q_PROPERTY(bool privacy READ privacy NOTIFY changed)
    Q_PROPERTY(int signalBars READ signalBars NOTIFY changed)
    Q_PROPERTY(QString operatorName READ operatorName NOTIFY changed)
    Q_PROPERTY(int battery READ battery NOTIFY changed)
public:
    PhoneCalls();
    ~PhoneCalls();
    void start();
    QString state() const { return state_; }
    QString number() const { return number_; }
    QString phoneName() const { return phoneName_; }
    double activeSince() const { return activeSince_; }
    bool muted() const { return muted_; }
    bool privacy() const { return privacy_; }
    int signalBars() const { return bars_; }
    QString operatorName() const { return operator_; }
    int battery() const { return battery_; }

    Q_INVOKABLE void answer();
    Q_INVOKABLE void decline();
    Q_INVOKABLE void hangUp();
    Q_INVOKABLE void setMuted(bool on);
    Q_INVOKABLE void dtmf(const QString &key);
    Q_INVOKABLE void setPrivacy(bool on);
    Q_INVOKABLE void dial(const QString &number);
    // the steering-wheel phone key: true when a call used it (ringing: short answers, long declines; in a call: hangs up)
    bool wheelKey(const QString &kind);
    // the state from one call struct's fields 2 and 3 (see the shortcut above); public for the self-check
    static QString callState(int f2, int f3);

signals:
    void changed();

private slots:
    void onCalls(const QDBusMessage &m);
    void onRing(const QDBusMessage &m);
    void onDevices(const QDBusMessage &m);
    void onNetwork(const QDBusMessage &m);
    void onBattery(const QDBusMessage &m);

private:
    void setCalls(const QVariant &list);
    void setNetwork(const QVariant &info);
    void setRing(int type);
    void routes();
    void route(bool want, int &conn, int source, int sink, const bool &stillWanted);
    QString state_, number_, phoneName_;
    double activeSince_ = 0;
    int bars_ = 0, battery_ = -1;
    QString operator_;
    bool muted_ = false, privacy_ = false;
    bool wantCall = false, wantRing = false, carTone = false;
    int callConn = 0, micConn = 0, ringConn = 0;  // AudioManager connection ids; -1 while connecting
    int refused = 0;  // refused route Connects in a row (tried again each second)
};
