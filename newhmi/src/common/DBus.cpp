#include "DBus.h"
#include "Log.h"
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusconnectioninterface.h>
#include <QtDBus/qdbusextratypes.h>
#include <QtDBus/qdbusmetatype.h>
#include <QtDBus/qdbuspendingcall.h>
#include <QtDBus/qdbusservicewatcher.h>
#include <QtCore/qcoreapplication.h>
#include <QtCore/qhash.h>

static QString shownArgs(const QVariantList &args)
{
    QStringList shown;
    for (const QVariant &v : args)
        shown << (v.type() == QVariant::ByteArray ? QString(v.toByteArray().toHex()) : v.toString());  // ay: addresses
    return shown.join(',');
}

QDBusMessage callLogged(const char *area, const QString &service, const QString &path, const QString &iface,
                        const char *method, const QVariantList &args, int timeout)
{
    QDBusMessage m = QDBusMessage::createMethodCall(service, path, iface, method);
    m.setArguments(args);
    QDBusMessage r = QDBusConnection::systemBus().call(m, QDBus::Block, timeout);
    logLine(area, QString("%1(%2) -> %3").arg(method).arg(shownArgs(args))
            .arg(r.type() == QDBusMessage::ReplyMessage ? QString::number(r.arguments().value(0).toInt()) : r.errorMessage()));
    return r;
}

void callAsync(const char *area, const QString &service, const QString &path, const QString &iface, const char *method,
               const QVariantList &args, QObject *context, std::function<void(const QDBusMessage &)> done, int timeout)
{
    QDBusMessage m = QDBusMessage::createMethodCall(service, path, iface, method);
    m.setArguments(args);
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, timeout), context);
    const QString what = QString("%1(%2)").arg(method).arg(shownArgs(args));
    const QByteArray a(area);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, context, [w, what, a, done]() {
        w->deleteLater();
        QDBusMessage r = w->reply();
        logLine(a.constData(), QString("%1 -> %2").arg(what).arg(r.type() == QDBusMessage::ReplyMessage
                ? QString::number(r.arguments().value(0).toInt()) : r.errorMessage()));
        if (done)
            done(r);
    });
}

bool onBus(const QString &service)
{
    // Asked once per service (blocking), then kept up to date by a watcher: Position asks every second.
    static QHash<QString, bool> known;
    auto it = known.constFind(service);
    if (it != known.constEnd())
        return *it;
    QDBusServiceWatcher *w = new QDBusServiceWatcher(service, QDBusConnection::systemBus(),
                                                     QDBusServiceWatcher::WatchForOwnerChange, qApp);
    QObject::connect(w, &QDBusServiceWatcher::serviceOwnerChanged,
                     [](const QString &name, const QString &, const QString &owner) { known[name] = !owner.isEmpty(); });
    QDBusConnectionInterface *bus = QDBusConnection::systemBus().interface();
    const bool up = bus && bus->isServiceRegistered(service).value();  // after the watcher: no change is missed
    known[service] = up;
    return up;
}

QString pathOf(const QVariant &v)
{
    return v.userType() == qMetaTypeId<QDBusObjectPath>() ? v.value<QDBusObjectPath>().path() : v.toString();
}

QStringList pathsOf(const QVariant &v)
{
    QStringList out;
    if (v.userType() != qMetaTypeId<QDBusArgument>())
        return v.toStringList();
    const QDBusArgument a = v.value<QDBusArgument>();
    if (a.currentSignature() == "ao") {
        QList<QDBusObjectPath> l;
        a >> l;
        for (const QDBusObjectPath &p : l)
            out << p.path();
    } else {
        a >> out;
    }
    return out;
}

QVariantMap mapOf(const QVariant &v)
{
    QVariantMap m;
    if (v.userType() == qMetaTypeId<QDBusArgument>())
        v.value<QDBusArgument>() >> m;
    return m;
}

static QVariant readArg(const QDBusArgument &a)
{
    switch (a.currentType()) {
    case QDBusArgument::StructureType: {
        QVariantList l;
        a.beginStructure();
        while (!a.atEnd())
            l << readArg(a);
        a.endStructure();
        return l;
    }
    case QDBusArgument::ArrayType: {
        QVariantList l;
        a.beginArray();
        while (!a.atEnd())
            l << readArg(a);
        a.endArray();
        return l;
    }
    case QDBusArgument::MapType: {
        QVariantMap m;
        a.beginMap();
        while (!a.atEnd()) {
            a.beginMapEntry();
            QVariant k = readArg(a);
            m.insert(k.toString(), readArg(a));
            a.endMapEntry();
        }
        a.endMap();
        return m;
    }
    case QDBusArgument::VariantType: {
        QDBusVariant v;
        a >> v;
        return plainDBus(v.variant());
    }
    default:
        return plainDBus(a.asVariant());  // basic types
    }
}

QVariant plainDBus(const QVariant &v)
{
    if (v.userType() == qMetaTypeId<QDBusArgument>())
        return readArg(v.value<QDBusArgument>());
    if (v.userType() == qMetaTypeId<QDBusVariant>())
        return plainDBus(v.value<QDBusVariant>().variant());
    if (v.userType() == qMetaTypeId<QDBusObjectPath>())
        return v.value<QDBusObjectPath>().path();
    return v;
}
