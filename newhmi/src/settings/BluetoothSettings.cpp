#include "BluetoothSettings.h"
#include "../common/DBus.h"
#include "../common/Log.h"
#include <QtDBus/qdbusconnection.h>

static const char kService[] = "com.contiautomotive.Bluetooth.MgrService";
static const char kPath[] = "/com/contiautomotive/Bluetooth/BtObject";
static const char kIface[] = "com.contiautomotive.Bluetooth.Manager";

static void log(const QString &s) { logLine("bluetooth", s); }

// ay arrives as QByteArray at the top level, as a list of bytes inside a structure (plainDBus)
static QByteArray bytesOf(const QVariant &v)
{
    if (v.type() == QVariant::ByteArray)
        return v.toByteArray();
    QByteArray b;
    for (const QVariant &x : v.toList())
        b.append(char(x.toInt()));
    return b;
}

static QVariant addr(const QString &hex) { return QByteArray::fromHex(hex.toLatin1()); }

BluetoothSettings::BluetoothSettings()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(kService, kPath, kIface, "ConnectionStatus", this, SLOT(onConnection(QDBusMessage)));
    bus.connect(kService, kPath, kIface, "DeviceListChange", this, SLOT(onListChange(QDBusMessage)));
    bus.connect(kService, kPath, kIface, "AcceptPasskeyNotification", this, SLOT(onPasskey(QDBusMessage)));
    bus.connect(kService, kPath, kIface, "AuthenticationStatus", this, SLOT(onAuthentication(QDBusMessage)));
    unpark.setSingleShot(true);
    unpark.setInterval(10000);
    connect(&unpark, &QTimer::timeout, this, [this]() {
        for (const QString &a : parked)
            profileCall("Connect", a, kMusic);
        if (!parked.isEmpty())
            log(QString("music back on after Android Auto: %1").arg(parked.join(", ")));
        parked.clear();
        markBusy();
    });
}

void BluetoothSettings::setAndroidAuto(bool on)
{
    if (on == androidAuto)
        return;
    androidAuto = on;
    if (on) {
        unpark.stop();
        parkWanted = true;
        refresh();  // the list may be old or empty: QML reads it only when a screen shows it
    } else {
        parkWanted = false;
        unpark.start();
    }
}

// Two reads without waiting. A phone connecting sends several signals in a row: one round at a time, and one more
// after it when asked meanwhile. QML is told only when the list or the name changed.
void BluetoothSettings::refresh()
{
    if (reading) {
        readAgain = true;
        return;
    }
    reading = 2;
    const QVariantList listBefore = list;
    const QString hostBefore = host;
    auto done = [this, listBefore, hostBefore]() {
        if (--reading)
            return;
        if (list != listBefore || host != hostBefore)
            emit changed();
        if (readAgain) {
            readAgain = false;
            refresh();
        } else if (parkWanted) {
            parkWanted = false;
            for (const QVariant &d : list) {
                QVariantMap m = d.toMap();
                if (!m["music"].toBool())
                    continue;
                profileCall("Disconnect", m["address"].toString(), kMusic);
                parked << m["address"].toString();
                log(QString("music off for Android Auto: %1").arg(m["address"].toString()));
            }
            markBusy();
        }
    };
    callAsync("bluetooth", kService, kPath, kIface, "GetDeviceList", QVariantList(), this, [this, done](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ReplyMessage) {
            QVariantList out;
            for (const QVariant &d : plainDBus(r.arguments().value(0)).toList()) {
                QVariantList f = d.toList();  // name, address, class, services, flags...
                if (f.size() < 6)
                    continue;
                QVariantMap m;
                m["name"] = f[0].toString();
                m["address"] = QString(bytesOf(f[1]).toHex());
                m["calls"] = f[4].toInt() == 1;
                m["music"] = f[5].toInt() == 1;
                m["busy"] = busy.contains(m["address"].toString());
                out << m;
            }
            list = out;
            QStringList shown;
            for (const QVariant &d : list) {
                QVariantMap m = d.toMap();
                shown << QString("%1 %2%3").arg(m["name"].toString()).arg(m["calls"].toBool() ? "calls" : "")
                         .arg(m["music"].toBool() ? " music" : "");
            }
            log(QString("%1 paired: %2").arg(list.size()).arg(shown.join(", ")));
        }
        done();
    }, 3000);
    callAsync("bluetooth", kService, kPath, kIface, "GetHostName", QVariantList(), this, [this, done](const QDBusMessage &h) {
        if (h.type() == QDBusMessage::ReplyMessage)
            host = h.arguments().value(0).toString();
        done();
    }, 3000);
}

// changes go without waiting: the phone's row says "Connecting…" at once, ConnectionStatus brings the rest
void BluetoothSettings::profileCall(const char *method, const QString &address, int profile)
{
    busy << address;
    callAsync("bluetooth", kService, kPath, kIface, method, QVariantList() << addr(address) << QVariant::fromValue(uint(profile)),
              this, nullptr, 3000);
}

void BluetoothSettings::markBusy()
{
    for (int i = 0; i < list.size(); ++i) {
        QVariantMap m = list[i].toMap();
        m["busy"] = busy.contains(m["address"].toString());
        list[i] = m;
    }
    emit changed();
}

void BluetoothSettings::connectPhone(const QString &address)
{
    profileCall("Connect", address, kCalls);
    profileCall("Connect", address, kMusic);
    markBusy();
}

void BluetoothSettings::disconnectPhone(const QString &address)
{
    for (const QVariant &d : list) {
        QVariantMap m = d.toMap();
        if (m["address"] != address)
            continue;
        if (m["calls"].toBool())
            profileCall("Disconnect", address, kCalls);
        if (m["music"].toBool())
            profileCall("Disconnect", address, kMusic);
    }
    markBusy();
}

void BluetoothSettings::setProfile(const QString &address, const QString &profile, bool on)
{
    int p = profile == "calls" ? kCalls : profile == "music" ? kMusic : 0;
    if (p) {
        profileCall(on ? "Connect" : "Disconnect", address, p);
        markBusy();
    }
}

void BluetoothSettings::forget(const QString &address)
{
    callAsync("bluetooth", kService, kPath, kIface, "RemoveDevice", QVariantList() << addr(address), this,
              [this](const QDBusMessage &) { refresh(); }, 3000);
}

void BluetoothSettings::onConnection(const QDBusMessage &m)
{
    QVariantList l = plainDBus(m.arguments().value(0)).toList();  // state, address, profile
    if (l.size() < 3)
        return;
    QString a = bytesOf(l[1]).toHex();
    int state = l[0].toInt();
    log(QString("ConnectionStatus %1 %2 %3").arg(state).arg(a).arg(l[2].toInt()));
    if (state == 2 || state == 6)
        busy << a;
    else
        busy.remove(a);
    refresh();
}

void BluetoothSettings::onListChange(const QDBusMessage &) { refresh(); }

void BluetoothSettings::onPasskey(const QDBusMessage &m)
{
    QVariantList l = plainDBus(m.arguments().value(0)).toList();  // ?, address, number, name
    if (l.size() < 4)
        return;
    pair.clear();
    pair["address"] = QString(bytesOf(l[1]).toHex());
    pair["pin"] = l[2].toString();
    pair["name"] = l[3].toString();
    result.clear();
    log(QString("pairing request from %1 (%2), number %3").arg(pair["name"].toString()).arg(pair["address"].toString())
        .arg(pair["pin"].toString()));
    emit pairingChanged();
    emit pairingRequested();
}

void BluetoothSettings::answerPairing(bool accept)
{
    if (pair.isEmpty())
        return;
    callAsync("bluetooth", kService, kPath, kIface, "AcceptPasskey",
              QVariantList() << addr(pair["address"].toString()) << QVariant::fromValue(uchar(accept ? 1 : 0)), this, nullptr, 3000);
    if (!accept) {
        pair.clear();
        emit pairingChanged();
    }
}

void BluetoothSettings::onAuthentication(const QDBusMessage &m)
{
    QVariantList l = plainDBus(m.arguments().value(0)).toList();  // status, address
    int status = l.value(0).toInt();
    log(QString("AuthenticationStatus %1").arg(status));
    result = status == 0 || status == 13 ? "paired" : status == 16 ? "full" : "failed";
    pair.clear();
    emit pairingChanged();
    refresh();
}

void BluetoothSettings::clearPairResult()
{
    result.clear();
    emit pairingChanged();
}
