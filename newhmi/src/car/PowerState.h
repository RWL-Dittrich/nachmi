// Screen off with the car, as the vendor HMI master did (notes/hmi-power-off.md): the Node State Manager moves its
// session "ProductLcSession" to 48 (LcProduct_VisualOff) when the car is switched off and back to 32
// (LcProduct_UserOn); the HMI shows black and reports SetSessionState("HmiSessionState", "HmiLc", 1, 2 off / 3 on),
// and the NSM switches the panel itself (/dev/lvds_ts). The vendor master left the session at 3 when nachmi.cmd
// stopped it, so without us the panel stays lit.
// shortcut: decoded from the vendor code; never seen on the car (every recording was made with the car on).
#pragma once
#include <QtCore/qobject.h>

class PowerState : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool screenOn READ screenOn NOTIFY screenOnChanged)
public:
    ~PowerState();  // leaves the panel on (3) for whoever comes next
    void start();
    bool screenOn() const { return on; }
    // About, "Restart head unit": the vendor's own /usr/bin/nsm-reboot (NSM LifecycleControl.RequestNodeRestart),
    // detached so it outlives us; false when it could not be started (the laptop build has none)
    Q_INVOKABLE bool restartUnit();

public slots:
    void onSessionState(const QString &name, int seat, int state);

signals:
    void screenOnChanged();
    void carSwitchedOn();  // each time the session is 32, also the first answer at start (unlike screenOnChanged)

private:
    void apply(int state);

    bool on = true;
    bool reportedOff = false;
    bool heardSignal = false;  // a SessionStateChanged came: the start's GetSessionState reply is older
};
