#include "StatusLineLog.h"
#include "../common/Log.h"
#include <QtCore/qstringlist.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusmessage.h>
#include <QtDBus/qdbuspendingcall.h>

StatusLineLog::StatusLineLog()
{
    connect(&timer, &QTimer::timeout, [this]() { poll(); });
    timer.start(1000);
}

void StatusLineLog::poll()
{
    QDBusMessage call = QDBusMessage::createMethodCall("com.ovip.hmi.ClimateService", "/OClimateHMIService",
                                                       "com.ovip.hmi.ClimateHMIService", "getStructuredata");
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call, 800), this);
    connect(w, &QDBusPendingCallWatcher::finished, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusMessage reply = w->reply();
        if (reply.type() != QDBusMessage::ReplyMessage || reply.signature() != "(bbbbssssssssssssssssssssbii)")
            return;
        const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
        QStringList f;
        bool b;
        QString s;
        int i;
        arg.beginStructure();
        for (int n = 0; n < 4; ++n) { arg >> b; f << (b ? "1" : "0"); }
        for (int n = 0; n < 20; ++n) { arg >> s; f << s; }
        arg >> b; f << (b ? "1" : "0");
        arg >> i; f << QString::number(i);
        arg >> i; f << QString::number(i);
        arg.endStructure();
        QString line = f.join('|');
        if (line != last) {
            last = line;
            fprintf(stderr, "%s status %s\n", qPrintable(stamp()), qPrintable(line));
        }
    });
}
