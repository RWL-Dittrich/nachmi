// Developer settings (design: SettingsScreen, Developer tab): get a laptop onto the car without a USB stick.
// - Join a Wi-Fi network: connman (net.connman, interface unifi0); the password comes from our passphrase agent.
// - The car's own hotspot: the vendor wifimgr (interface unifi1), its stored name and password, never changed.
// - SSH for root on either: devnet.sh (Dropbear, a password made up at start, port 22 per interface).
// Everything is undone when the HMI ends: the destructor runs `devnet.sh restore`, and nachmi.cmd runs it again
// after the HMI is gone (crash, stick pull). QML: `devNetwork`.
#pragma once
#include <QtCore/qobject.h>
#include <QtCore/qtimer.h>
#include <QtCore/qvariant.h>
#include <QtDBus/qdbuscontext.h>
#include <QtDBus/qdbusextratypes.h>
#include <functional>

class QProcess;

// connman's passphrase agent (net.connman.Agent): answers the one request that follows our Connect with the
// password typed on the keyboard, and cancels any other.
class ConnmanAgent : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "net.connman.Agent")
public:
    QString service;     // the network we are joining
    QString passphrase;  // its password, used once
    QString lastError;   // connman's last ReportError ("invalid-key", ...)

public slots:
    void Release() {}
    void Cancel() {}
    void ReportError(const QDBusObjectPath &service, const QString &error);
    void RequestBrowser(const QDBusObjectPath &, const QString &) {}
    QVariantMap RequestInput(const QDBusObjectPath &service, const QVariantMap &fields);
};

class DevNetwork : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString password READ password CONSTANT)
    Q_PROPERTY(bool sshAvailable READ sshAvailable CONSTANT)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY changed)
    Q_PROPERTY(QVariantList networks READ networks NOTIFY changed)
    Q_PROPERTY(QString wifiState READ wifiState NOTIFY changed)
    Q_PROPERTY(QString wifiName READ wifiName NOTIFY changed)
    Q_PROPERTY(QString wifiAddress READ wifiAddress NOTIFY changed)
    Q_PROPERTY(bool hotspotOn READ hotspotOn NOTIFY changed)
    Q_PROPERTY(QString hotspotName READ hotspotName NOTIFY changed)
    Q_PROPERTY(QString hotspotPassword READ hotspotPassword NOTIFY changed)
    Q_PROPERTY(QString hotspotAddress READ hotspotAddress NOTIFY changed)
    Q_PROPERTY(int hotspotDevices READ hotspotDevices NOTIFY changed)
    Q_PROPERTY(bool sshWifi READ sshWifi NOTIFY changed)
    Q_PROPERTY(bool sshHotspot READ sshHotspot NOTIFY changed)
    Q_PROPERTY(QString busy READ busy NOTIFY changed)
public:
    DevNetwork();
    ~DevNetwork();  // devnet.sh restore

    QString password() const { return password_; }
    bool sshAvailable() const;
    bool active() const { return active_; }
    void setActive(bool on);  // the Settings screen is shown: scan and poll
    QVariantList networks() const { return networks_; }
    QString wifiState() const { return wifiState_; }
    QString wifiName() const { return wifiName_; }
    QString wifiAddress() const { return wifiAddress_; }
    bool hotspotOn() const { return !hotspotAddress_.isEmpty(); }
    QString hotspotName() const { return hotspotName_; }
    QString hotspotPassword() const { return hotspotPassword_; }
    QString hotspotAddress() const { return hotspotAddress_; }
    int hotspotDevices() const { return hotspotDevices_; }
    bool sshWifi() const { return sshWifi_; }
    bool sshHotspot() const { return sshHotspot_; }
    QString busy() const { return busy_; }

    // a network row tapped: join (passphrase "" for an open one), or leave the joined one
    Q_INVOKABLE void join(const QString &path, const QString &passphrase);
    Q_INVOKABLE void leave();
    Q_INVOKABLE void setHotspot(bool on);
    Q_INVOKABLE void setSshWifi(bool on);
    Q_INVOKABLE void setSshHotspot(bool on);

signals:
    void changed();

private slots:
    void refreshServices();
    void poll();

private:
    // runs devnet.sh with args; `done(ok)` afterwards on our thread
    void script(const QStringList &args, std::function<void(bool, const QString &)> done);
    void readHotspotConfig();

    QString password_;
    bool active_ = false;
    QVariantList networks_;
    QString wifiState_, wifiName_, wifiAddress_, joinedPath_;
    bool joinedWasFavourite_ = false;
    QString hotspotName_, hotspotPassword_, hotspotAddress_;
    int hotspotDevices_ = -1;
    bool sshWifi_ = false, sshHotspot_ = false;
    QString busy_;  // what is in progress, for the card's state line
    ConnmanAgent agent;
    bool agentRegistered = false;
    bool addrRunning = false;  // the hotspot address script of poll()
    QTimer pollTimer;
};
