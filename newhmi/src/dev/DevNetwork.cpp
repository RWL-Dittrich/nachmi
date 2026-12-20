#include "DevNetwork.h"
#include "../common/Log.h"
#include <QtCore/qcoreapplication.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qprocess.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusmessage.h>
#include <QtDBus/qdbuspendingcall.h>
#include <algorithm>

static const char kConnman[] = "net.connman";
static const char kWifiTech[] = "/net/connman/technology/wifi";
static const char kAgentPath[] = "/nachmi/connman_agent";
static const char kWifiMgr[] = "com.contiautomotive.WIFI.MgrService";
static const char kWifiMgrPath[] = "/com/contiautomotive/WIFI/WIFIObject";
static const char kStaIface[] = "unifi0";  // the car joining a network
static const char kApIface[] = "unifi1";   // the car's hotspot (wifimgr's hostapd)

static void log(const QString &s) { logLine("dev", s); }

static QString scriptPath() { return QCoreApplication::applicationDirPath() + "/devnet.sh"; }

// 12 characters without look-alikes (0/O, 1/l/I), as xxxx-xxxx-xxxx: typed on a laptop, read off the car's screen.
static QString makePassword()
{
    static const char alphabet[] = "abcdefghjkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    QFile r("/dev/urandom");
    QByteArray bytes = r.open(QIODevice::ReadOnly) ? r.read(12) : QByteArray();
    if (bytes.size() != 12)
        return QString();  // no SSH without a random password
    QString pw;
    for (int i = 0; i < 12; ++i) {
        if (i && i % 4 == 0)
            pw += '-';
        pw += alphabet[quint8(bytes[i]) % (sizeof(alphabet) - 1)];
    }
    return pw;
}

void ConnmanAgent::ReportError(const QDBusObjectPath &svc, const QString &error)
{
    log(QString("connman error for %1: %2").arg(svc.path()).arg(error));
    lastError = error;  // a normal return means no retry
}

QVariantMap ConnmanAgent::RequestInput(const QDBusObjectPath &svc, const QVariantMap &fields)
{
    if (svc.path() != service || passphrase.isEmpty() || !fields.contains("Passphrase")) {
        log(QString("connman asked for %1 of %2: cancelled").arg(QStringList(fields.keys()).join(',')).arg(svc.path()));
        sendErrorReply("net.connman.Agent.Error.Canceled", "nachmi has no input for this");
        return QVariantMap();
    }
    QVariantMap answer;
    answer["Passphrase"] = passphrase;
    passphrase.clear();  // once: a second request means the first was wrong
    return answer;
}

DevNetwork::DevNetwork() : password_(makePassword())
{
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(kConnman, "/", "net.connman.Manager", "ServicesChanged", this, SLOT(refreshServices()));
    agentRegistered = bus.registerObject(kAgentPath, &agent, QDBusConnection::ExportAllSlots);
    connect(&pollTimer, &QTimer::timeout, this, &DevNetwork::poll);
    pollTimer.setInterval(3000);
    log(QString("SSH server %1, password %2").arg(sshAvailable() ? "available" : "missing (no dropbear next to the HMI)")
        .arg(password_.isEmpty() ? "NOT generated" : "generated"));
}

DevNetwork::~DevNetwork()
{
    QProcess p;
    p.start("/bin/sh", QStringList() << scriptPath() << "restore");
    if (!p.waitForFinished(20000))
        p.kill();
    log("network settings restored: " + QString::fromLocal8Bit(p.readAllStandardError()).trimmed().replace('\n', "; "));
}

bool DevNetwork::sshAvailable() const
{
    // exists, not isExecutable: copied from the FAT stick it may lack the bit until devnet.sh sets it
    return QFileInfo(QCoreApplication::applicationDirPath() + "/dropbear").exists() && !password_.isEmpty();
}

void DevNetwork::setActive(bool on)
{
    if (on == active_)
        return;
    active_ = on;
    if (on) {
        // our agent only while the screen is used: the vendor's internet app is stopped with the vendor HMI
        if (agentRegistered) {
            QDBusMessage m = QDBusMessage::createMethodCall(kConnman, "/", "net.connman.Manager", "RegisterAgent");
            m << QVariant::fromValue(QDBusObjectPath(kAgentPath));
            QDBusConnection::systemBus().asyncCall(m, 3000);
        }
        QDBusConnection::systemBus().asyncCall(
            QDBusMessage::createMethodCall(kConnman, kWifiTech, "net.connman.Technology", "Scan"), 15000);
        readHotspotConfig();
        refreshServices();
        poll();
        pollTimer.start();
    } else {
        pollTimer.stop();
    }
    emit changed();
}

// GetServices: a(oa{sv}); the Wi-Fi ones with a name, joined first, then by strength.
void DevNetwork::refreshServices()
{
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(
        QDBusMessage::createMethodCall(kConnman, "/", "net.connman.Manager", "GetServices"), 3000), this);
    connect(w, &QDBusPendingCallWatcher::finished, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusMessage r = w->reply();
        if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty())
            return;
        QVariantList list;
        bool joinedSeen = false;
        const QString stateBefore = wifiState_, addressBefore = wifiAddress_;
        const QDBusArgument a = r.arguments().first().value<QDBusArgument>();
        a.beginArray();
        while (!a.atEnd()) {
            QDBusObjectPath path;
            QVariantMap props;
            a.beginStructure();
            a >> path >> props;
            a.endStructure();
            if (props.value("Type").toString() != "wifi" || props.value("Name").toString().isEmpty())
                continue;
            QStringList security = props.value("Security").toStringList();
            QString state = props.value("State").toString();
            QVariantMap ipv4;
            if (props.value("IPv4").userType() == qMetaTypeId<QDBusArgument>())
                props.value("IPv4").value<QDBusArgument>() >> ipv4;
            QVariantMap row;
            row["path"] = path.path();
            row["name"] = props.value("Name").toString();
            row["strength"] = props.value("Strength").toInt();
            row["secured"] = !security.isEmpty() && !security.contains("none");
            row["favourite"] = props.value("Favorite").toBool();
            row["state"] = state;  // idle, association, configuration, ready, online, failure
            row["address"] = ipv4.value("Address").toString();
            row["joined"] = path.path() == joinedPath_;
            list << row;
            if (path.path() == joinedPath_) {
                joinedSeen = true;
                if (state == "ready" || state == "online") {
                    wifiAddress_ = ipv4.value("Address").toString();
                    if (wifiState_ != "connected") {
                        log(QString("%1 %2, address %3").arg(wifiState_ == "connecting" ? "joined" : "back on")
                            .arg(wifiName_).arg(wifiAddress_));
                        wifiState_ = "connected";
                    }
                } else if (wifiState_ == "connected" || wifiState_ == "reconnecting" || wifiState_ == "connection lost") {
                    // dropped after joining (the phone's hotspot paused, out of range): connman tries again by itself
                    QString now = state == "association" || state == "configuration" ? "reconnecting" : "connection lost";
                    if (now != wifiState_) {
                        log(QString("%1: %2 (%3)").arg(wifiName_).arg(now).arg(state));
                        wifiState_ = now;
                        wifiAddress_.clear();
                    }
                }
            }
        }
        a.endArray();
        if (!joinedSeen && wifiState_ == "connected") {  // the network is gone from the list altogether
            log(QString("%1: connection lost (not seen)").arg(wifiName_));
            wifiState_ = "connection lost";
            wifiAddress_.clear();
        }
        std::stable_sort(list.begin(), list.end(), [this](const QVariant &x, const QVariant &y) {
            bool jx = x.toMap().value("path") == joinedPath_, jy = y.toMap().value("path") == joinedPath_;
            return jx != jy ? jx : x.toMap().value("strength").toInt() > y.toMap().value("strength").toInt();
        });
        if (list != networks_ || wifiState_ != stateBefore || wifiAddress_ != addressBefore) {  // every 3 s; an unchanged list rebuilds no rows
            networks_ = list;
            emit changed();
        }
    });
}

void DevNetwork::join(const QString &path, const QString &passphrase)
{
    if (!joinedPath_.isEmpty())
        leave();
    QVariantMap row;
    for (const QVariant &v : networks_)
        if (v.toMap().value("path") == path)
            row = v.toMap();
    joinedPath_ = path;
    joinedWasFavourite_ = row.value("favourite").toBool();
    wifiName_ = row.value("name").toString();
    wifiAddress_.clear();
    wifiState_ = "connecting";
    agent.service = path;
    agent.passphrase = passphrase;
    agent.lastError.clear();
    emit changed();
    log(QString("joining %1 (%2)").arg(wifiName_).arg(row.value("secured").toBool() ? "secured" : "open"));
    // recorded before connman can save it, so restore forgets it even if we crash while joining
    script(QStringList() << "wifi-joined" << path << (joinedWasFavourite_ ? "1" : "0"), [](bool, const QString &) {});
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(
        QDBusMessage::createMethodCall(kConnman, path, "net.connman.Service", "Connect"), 60000), this);
    connect(w, &QDBusPendingCallWatcher::finished, [this, path](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (path != joinedPath_)
            return;  // left or replaced meanwhile
        if (w->isError() && w->error().name() != "net.connman.Error.AlreadyConnected") {
            wifiState_ = agent.lastError == "invalid-key" ? "wrong password" : w->error().name().section('.', -1);
            log(QString("joining %1 failed: %2 (%3)").arg(wifiName_).arg(w->error().message()).arg(agent.lastError));
            joinedPath_.clear();
            emit changed();
            return;
        }
        refreshServices();  // address and "connected" come with the service's properties
    });
}

void DevNetwork::leave()
{
    if (joinedPath_.isEmpty())
        return;
    QString path = joinedPath_;
    if (sshWifi_)
        setSshWifi(false);
    QDBusConnection::systemBus().asyncCall(QDBusMessage::createMethodCall(kConnman, path, "net.connman.Service", "Disconnect"));
    if (!joinedWasFavourite_)  // the car did not know it before: forget it again
        QDBusConnection::systemBus().asyncCall(QDBusMessage::createMethodCall(kConnman, path, "net.connman.Service", "Remove"));
    log(QString("left %1%2").arg(wifiName_).arg(joinedWasFavourite_ ? "" : " and forgot it"));
    joinedPath_.clear();
    wifiState_.clear();
    wifiName_.clear();
    wifiAddress_.clear();
    emit changed();
    refreshServices();
}

void DevNetwork::setHotspot(bool on)
{
    if (!on && sshHotspot_)
        setSshHotspot(false);
    busy_ = on ? "hotspot on" : "hotspot off";
    emit changed();
    script(QStringList() << (on ? "hotspot-on" : "hotspot-off"), [this](bool, const QString &) {
        busy_.clear();
        poll();
    });
}

void DevNetwork::setSshWifi(bool on)
{
    if (on && (wifiState_ != "connected" || !sshAvailable()))
        return;
    script(on ? QStringList() << "ssh-on" << kStaIface << password_ : QStringList() << "ssh-off" << kStaIface,
           [this, on](bool ok, const QString &) {
        sshWifi_ = on && ok;
        emit changed();
    });
}

void DevNetwork::setSshHotspot(bool on)
{
    if (on && (!hotspotOn() || !sshAvailable()))
        return;
    script(on ? QStringList() << "ssh-on" << kApIface << password_ : QStringList() << "ssh-off" << kApIface,
           [this, on](bool ok, const QString &) {
        sshHotspot_ = on && ok;
        emit changed();
    });
}

// While the screen is shown: the networks (in case a connman signal was missed), the hotspot's address (it is on
// when unifi1 has one) and its devices.
void DevNetwork::poll()
{
    refreshServices();
    if (addrRunning)  // a hung devnet.sh would otherwise gain one more process every 3 s
        return;
    addrRunning = true;
    script(QStringList() << "addr" << kApIface, [this](bool, const QString &out) {
        addrRunning = false;
        QString addr = out.trimmed();
        if (addr != hotspotAddress_) {
            hotspotAddress_ = addr;
            log(QString("hotspot %1").arg(addr.isEmpty() ? "off" : "on at " + addr));
            if (addr.isEmpty() && sshHotspot_)
                setSshHotspot(false);
            emit changed();
        }
    });
    if (!hotspotOn())
        return;
    // ApListSta: one entry per connected device; its reply type is not known, so it is only counted
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(
        QDBusMessage::createMethodCall(kWifiMgr, kWifiMgrPath, "com.contiautomotive.WIFIManager", "ApListSta"), 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusMessage r = w->reply();
        int n = -1;
        if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()) {
            const QVariant v = r.arguments().first();
            if (v.userType() == qMetaTypeId<QDBusArgument>() && v.value<QDBusArgument>().currentType() == QDBusArgument::ArrayType) {
                const QDBusArgument a = v.value<QDBusArgument>();
                n = 0;
                a.beginArray();
                while (!a.atEnd()) {
                    a.asVariant();  // skipped, only counted
                    ++n;
                }
                a.endArray();
            }
        }
        if (n != hotspotDevices_) {
            hotspotDevices_ = n;
            emit changed();
        }
    });
}

// ApReadConfig: a struct whose strings are the passphrase, then the SSID (seen as (0,2,"<pass>",0,0,"<ssid>")).
void DevNetwork::readHotspotConfig()
{
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(
        QDBusMessage::createMethodCall(kWifiMgr, kWifiMgrPath, "com.contiautomotive.WIFIManager", "ApReadConfig"), 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusMessage r = w->reply();
        if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty()
                || r.arguments().first().userType() != qMetaTypeId<QDBusArgument>()) {
            log("hotspot config: " + (r.type() == QDBusMessage::ErrorMessage ? r.errorMessage() : QString("no struct")));
            return;
        }
        const QDBusArgument a = r.arguments().first().value<QDBusArgument>();
        QStringList strings;
        a.beginStructure();
        while (!a.atEnd()) {
            QVariant v = a.asVariant();
            if (v.type() == QVariant::String)
                strings << v.toString();
        }
        a.endStructure();
        if (strings.size() >= 2) {
            hotspotPassword_ = strings.first();
            hotspotName_ = strings.last();
            emit changed();
        }
    });
}

void DevNetwork::script(const QStringList &args, std::function<void(bool, const QString &)> done)
{
    QProcess *p = new QProcess(this);
    connect(p, static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
            [p, args, done](int code, QProcess::ExitStatus status) {
        bool ok = status == QProcess::NormalExit && code == 0;
        QString err = QString::fromLocal8Bit(p->readAllStandardError()).trimmed();
        if (!err.isEmpty())
            log(err.replace('\n', "; "));
        if (!ok && args.first() != "addr")
            log(QString("devnet.sh %1 failed (%2)").arg(args.first()).arg(code));
        done(ok, QString::fromLocal8Bit(p->readAllStandardOutput()));
        p->deleteLater();
    });
    // no finished() then: answer and free it here
    connect(p, static_cast<void (QProcess::*)(QProcess::ProcessError)>(&QProcess::error), [p, args, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        log(QString("devnet.sh %1 did not start").arg(args.first()));
        done(false, QString());
        p->deleteLater();
    });
    p->start("/bin/sh", QStringList() << scriptPath() << args);
}
