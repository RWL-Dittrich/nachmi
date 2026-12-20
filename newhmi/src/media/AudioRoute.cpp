#include "AudioRoute.h"
#include "../common/AudioSource.h"
#include "../common/DBus.h"
#include "../common/Log.h"
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbuspendingcall.h>

static void log(const QString &s) { logLine("audio", s); }

AudioRoute::AudioRoute() {}

void AudioRoute::start()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    bool ok = bus.connect(kAudioManager, kAudioManagerPath, kAudioCommand, "NewMainConnection", this,
                          SLOT(onNewConnection(QDBusMessage)));
    ok &= bus.connect(kAudioManager, kAudioManagerPath, kAudioCommand, "RemovedMainConnection", this,
                      SLOT(onRemovedConnection(QDBusMessage)));
    ok &= bus.connect(kAudioManager, kAudioManagerPath, kAudioCommand, "MainConnectionStateChanged", this,
                      SLOT(onConnectionState(QDBusMessage)));
    ok &= bus.connect(kAudioManager, kAudioManagerPath, kAudioCommand, "SystemPropertyChanged", this,
                      SLOT(onSystemProperty(QDBusMessage)));
    log(ok ? "following the main source" : "NOT following the main source");
    refresh();
}

void AudioRoute::refresh()
{
    QDBusMessage m = QDBusMessage::createMethodCall(kAudioManager, kAudioManagerPath, kAudioCommand, "GetListMainConnections");
    QDBusConnection::systemBus().callWithCallback(m, this, SLOT(onConnections(QDBusMessage)));
}

// (result n, a(qqqnn)): connection id, source, sink, delay, state (2 = connected) (aarecon, aatest6)
void AudioRoute::onConnections(const QDBusMessage &m)
{
    QVariantList list = plainDBus(m.arguments().value(1)).toList();
    for (const QVariant &c : list) {
        QVariantList f = c.toList();
        if (f.size() >= 5 && f[2].toInt() == 1 && f[4].toInt() == 2) {
            connection_ = f[0].toInt();
            setSource(f[1].toInt());
        }
    }
    log(QString("main source now %1 (connection %2)").arg(source_).arg(connection_));
}

void AudioRoute::onNewConnection(const QDBusMessage &m)
{
    QVariantList f = plainDBus(m.arguments().value(0)).toList();
    if (f.size() >= 5 && f[2].toInt() == 1) {
        log(QString("new connection %1: source %2 state %3").arg(f[0].toInt()).arg(f[1].toInt()).arg(f[4].toInt()));
        if (f[4].toInt() == 2) {
            connection_ = f[0].toInt();
            setSource(f[1].toInt());
        }
    }
}

void AudioRoute::onRemovedConnection(const QDBusMessage &m)
{
    if (m.arguments().value(0).toInt() == connection_ && connection_) {
        connection_ = 0;
        setSource(0);
        refresh();  // the router falls back to the previous source by itself
    }
}

// (connection q, state n): 2 connected, 5 suspended (aatest3)
void AudioRoute::onConnectionState(const QDBusMessage &m)
{
    if (m.arguments().value(1).toInt() == 2)
        refresh();
}

void AudioRoute::select(int id)
{
    if (id == source_)
        return;
    setAudioSystemProperty(38, 0);  // as the vendor's source selector before every Connect (radiorec)
    QDBusMessage c = QDBusMessage::createMethodCall(kAudioManager, kAudioManagerPath, kAudioCommand, "Connect");
    c << QVariant::fromValue(quint16(id)) << QVariant::fromValue(quint16(1));
    // without waiting: a source tap must not hold the screen; the router's signals bring the new source
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(c, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, id]() {
        w->deleteLater();
        QDBusMessage r = w->reply();
        int result = r.arguments().value(0).toInt();  // 5 = this connection exists already (radiorec)
        bool ok = r.type() == QDBusMessage::ReplyMessage && (result == 0 || result == 5);
        log(QString("connect %1 -> 1: %2").arg(id).arg(ok ? QString("connection %1").arg(r.arguments().value(1).toInt())
                                                         : r.errorMessage() + " result " + QString::number(r.arguments().value(0).toInt())));
    });
}

void AudioRoute::setSource(int id)
{
    if (id == source_)
        return;
    source_ = id;
    emit sourceChanged();
}

void AudioRoute::pause()
{
    setAudioSystemProperty(12, 1);
    log("pause");
}

void AudioRoute::resume()
{
    setAudioSystemProperty(38, 0);
    log("resume");
}

// SystemPropertyChanged((type, value)): 12 = 1 while the user paused the main source
void AudioRoute::onSystemProperty(const QDBusMessage &m)
{
    QVariantList p = plainDBus(m.arguments().value(0)).toList();
    if (p.value(0).toInt() != 12 || (p.value(1).toInt() == 1) == paused_)
        return;
    paused_ = p.value(1).toInt() == 1;
    emit pausedChanged();
}
