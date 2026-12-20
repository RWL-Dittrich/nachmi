#include "AudioSource.h"
#include "Log.h"
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbuspendingcall.h>
#include <QtDBus/qdbusmessage.h>
#include <QtDBus/qdbusmetatype.h>

const char kAudioManager[] = "com.contiautomotive.Multimedia.AudioManager";
const char kAudioManagerPath[] = "/com/contiautomotive/Multimedia/AudioManager";
const char kAudioCommand[] = "org.genivi.audiomanager.CommandInterface";

static QDBusArgument &operator<<(QDBusArgument &a, const AudioSourceData &s)
{
    a.beginStructure();
    a << s.name << s.info;
    a.beginStructure();
    a << s.availability << s.reason;
    a.endStructure();
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, AudioSourceData &s)
{
    a.beginStructure();
    a >> s.name >> s.info;
    a.beginStructure();
    a >> s.availability >> s.reason;
    a.endStructure();
    a.endStructure();
    return a;
}

static QDBusArgument &operator<<(QDBusArgument &a, const SoundProperty &p)
{
    a.beginStructure();
    a << p.type << p.value;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, SoundProperty &p)
{
    a.beginStructure();
    a >> p.type >> p.value;
    a.endStructure();
    return a;
}

void registerAudioSourceType()
{
    qDBusRegisterMetaType<AudioSourceData>();
    qDBusRegisterMetaType<QList<AudioSourceData> >();
    qDBusRegisterMetaType<SoundProperty>();
    qDBusRegisterMetaType<QList<SoundProperty> >();
}

void audioConnect(const char *tag, int source, int sink, QObject *context, std::function<void(int)> done)
{
    QDBusMessage c = QDBusMessage::createMethodCall(kAudioManager, kAudioManagerPath, kAudioCommand, "Connect");
    c << QVariant::fromValue(quint16(source)) << QVariant::fromValue(quint16(sink));
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(c, 2000), context);
    const QByteArray t(tag);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, context, [w, t, source, sink, done]() {
        w->deleteLater();
        QDBusMessage r = w->reply();
        int id = r.type() == QDBusMessage::ReplyMessage && r.arguments().value(0).toInt() == 0 ? r.arguments().value(1).toInt() : 0;
        logLine(t.constData(), QString("audio route %1->%2: %3").arg(source).arg(sink)
                .arg(id ? QString("connection %1").arg(id)
                        : (r.type() == QDBusMessage::ReplyMessage ? QString("result %1").arg(r.arguments().value(0).toInt())
                                                                  : r.errorMessage()) + " failed"));
        done(id);
    });
}

void audioDisconnect(const char *tag, int connection)
{
    QDBusMessage d = QDBusMessage::createMethodCall(kAudioManager, kAudioManagerPath, kAudioCommand, "Disconnect");
    d << QVariant::fromValue(quint16(connection));
    QDBusConnection::systemBus().asyncCall(d, 2000);  // reply unused; calls on one connection keep their order
    logLine(tag, QString("audio route %1 disconnected").arg(connection));
}

void setAudioSystemProperty(short type, short value)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kAudioManager, kAudioManagerPath, kAudioCommand, "SetSystemProperty");
    QDBusArgument p;
    p.beginStructure();
    p << type << value;
    p.endStructure();
    m << QVariant::fromValue(p);
    QDBusConnection::systemBus().asyncCall(m, 2000);  // reply unused; calls on one connection keep their order
}
