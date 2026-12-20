// Bluetooth for System settings (design: SettingsBluetooth, BluetoothPairing; notes/system-settings.md "Bluetooth"):
// the vendor's btsvc_main, which keeps running under our HMI; the vendor's own Bluetooth app is stopped, so pairing
// requests are ours to answer. com.contiautomotive.Bluetooth.MgrService, /com/contiautomotive/Bluetooth/BtObject,
// interface com.contiautomotive.Bluetooth.Manager (signatures from the car's introspection, run radiorec):
// GetDeviceList() -> a(sayayauuuuuuuu) = (name, address, class of device, services, flags...), where flag 0 = calls
// (HFP 4383) connected and flag 1 = music (A2DP 4362) connected (seen against ConnectionStatus in radiorec's dbus.log);
// Connect / Disconnect(ay address, u profile); ConnectionStatus((uayu)) state 1 connected, 2 connecting,
// 4 disconnected, 6 disconnecting; RemoveDevice(ay); GetHostName; AcceptPasskeyNotification((uayss)) (address,
// number, name) answered with AcceptPasskey(ay, y 1|0); AuthenticationStatus((uay)) 0 ok, 8 failed, 16 too many.
// The Phone menu (PhoneScreen) shares this object.
// QML (`bluetooth`): devices (list of {name, address (hex), calls, music, busy}), hostName, pairing ({address, pin,
// name} while a phone asks, else {}), pairResult ("", "paired", "failed", "full"); refresh(), connectPhone(addr),
// disconnectPhone(addr), setProfile(addr, "calls"|"music", on), forget(addr), answerPairing(accept), clearPairResult().
#pragma once
#include <QtCore/qobject.h>
#include <QtCore/qset.h>
#include <QtCore/qtimer.h>
#include <QtCore/qvariant.h>
#include <QtDBus/qdbusmessage.h>

class BluetoothSettings : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)
    Q_PROPERTY(QString hostName READ hostName NOTIFY changed)
    Q_PROPERTY(QVariantMap pairing READ pairing NOTIFY pairingChanged)
    Q_PROPERTY(QString pairResult READ pairResult NOTIFY pairingChanged)
public:
    enum { kCalls = 4383, kMusic = 4362 };
    BluetoothSettings();
    QVariantList devices() const { return list; }
    QString hostName() const { return host; }
    QVariantMap pairing() const { return pair; }
    QString pairResult() const { return result; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void connectPhone(const QString &address);
    Q_INVOKABLE void disconnectPhone(const QString &address);
    Q_INVOKABLE void setProfile(const QString &address, const QString &profile, bool on);
    Q_INVOKABLE void forget(const QString &address);
    Q_INVOKABLE void answerPairing(bool accept);
    Q_INVOKABLE void clearPairResult();
    // Android Auto plays the phone's media itself. While a session runs, music (A2DP) is off for the phones that had
    // it, as the vendor's Bluetooth app did (initiateAAPDevicePairing -> Disconnect(phone, 4362), run aarecon); with
    // it on, a call during wireless Android Auto made the adapter drop every 30-70 s (car 2026-11-03). Music comes
    // back 10 s after the session ends, so an adapter that reconnects at once does not toggle it.
    void setAndroidAuto(bool on);

signals:
    void changed();
    void pairingChanged();
    void pairingRequested();  // main.qml opens Settings -> Bluetooth with the sheet

private slots:
    void onConnection(const QDBusMessage &m);
    void onListChange(const QDBusMessage &m);
    void onPasskey(const QDBusMessage &m);
    void onAuthentication(const QDBusMessage &m);

private:
    void profileCall(const char *method, const QString &address, int profile);
    void markBusy();  // the rows say "Connecting…" at once
    QVariantList list;
    QString host, result;
    QVariantMap pair;
    QSet<QString> busy;  // addresses with a profile connecting or disconnecting
    int reading = 0;     // refresh(): replies still to come
    bool readAgain = false;  // refresh() asked while reading: once more after it
    bool androidAuto = false, parkWanted = false;  // parkWanted: turn music off after the next read
    QStringList parked;      // addresses whose music we turned off for Android Auto
    QTimer unpark;
};
