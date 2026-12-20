#include "Position.h"
#include "../common/DBus.h"
#include "../common/Log.h"
#include <QtCore/qdatetime.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusmetatype.h>
#include <QtDBus/qdbuspendingcall.h>

static const char kPos[] = "org.genivi.positioning.EnhancedPosition";

Position::Position()
{
    qDBusRegisterMetaType<QList<quint16> >();  // GetData(aq)
    connect(&timer, &QTimer::timeout, this, &Position::poll);
    timer.start(1000);
}

bool Position::fix() const
{
    int status = values.value("112").toInt();
    return (status == 2 || status == 3) && values.contains("32") && values.contains("33")
        && QDateTime::currentMSecsSinceEpoch() - lastReply < 3000;
}

void Position::poll()
{
    // Not calling it while it is off the bus: a call would D-Bus-activate it.
    if (!onBus(kPos))
        return;
    struct Call { const char *method; QVariantList args; };
    const Call calls[] = { { "GetPosition", {} }, { "GetSatelliteInfo", {} }, { "GetStatus", {} },
                           { "GetData", { QVariant::fromValue(QList<quint16>() << 131) } } };
    for (const Call &c : calls) {
        QDBusMessage m = QDBusMessage::createMethodCall(kPos, "/org/genivi/enhancedpositionservice", kPos, c.method);
        m.setArguments(c.args);
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 1000), this);
        QString method = c.method;
        connect(w, &QDBusPendingCallWatcher::finished, [this, method](QDBusPendingCallWatcher *w) {
            w->deleteLater();
            QDBusMessage r = w->reply();
            if (r.type() != QDBusMessage::ReplyMessage) {
                if (logged++ < 5)
                    logLine("position", QString("%1 failed: %2").arg(method, r.errorMessage()));
                return;
            }
            const QVariantMap v = plainDBus(r.arguments().value(0)).toMap();
            for (auto i = v.begin(); i != v.end(); ++i)
                values[i.key()] = i.value();
            lastReply = QDateTime::currentMSecsSinceEpoch();
            // The first replies and then one a minute, to learn the keys on the car.
            static qint64 next = 0;
            if (method == "GetPosition" && lastReply >= next) {
                next = lastReply + 60000;
                QStringList s;
                for (auto i = values.begin(); i != values.end(); ++i)
                    s << i.key() + "=" + i.value().toString();
                logLine("position", s.join(' '));
            }
        });
    }
}
