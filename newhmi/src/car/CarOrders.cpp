#include "CarOrders.h"
#include "SensorReader.h"
#include "../common/Log.h"
#include <QtCore/qstringlist.h>
#include <QtCore/qtimer.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusmessage.h>
#include <QtDBus/qdbusmetatype.h>
#include <QtDBus/qdbuspendingcall.h>

// Climate orders our buttons may send (car-controls/climate-endpoints.md §2.2): temperature left +/-, fan +/-,
// distribution feet/body/head, recirculation, A/C, AUTO, A/C MAX, seat heating right / left.
static const int kOrderIds[] = { 253, 254, 257, 258, 259, 260, 261, 262, 265, 266, 270, 279, 280 };

// One Sensor Framework signal record, D-Bus (iiay): id, status, payload.
struct SSignal {
    int id, status;
    QByteArray data;
};
Q_DECLARE_METATYPE(SSignal)
Q_DECLARE_METATYPE(QList<SSignal>)
static QDBusArgument &operator<<(QDBusArgument &a, const SSignal &s)
{
    a.beginStructure();
    a << s.id << s.status << s.data;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, SSignal &s)
{
    a.beginStructure();
    a >> s.id >> s.status >> s.data;
    a.endStructure();
    return a;
}

CarOrders::CarOrders(SensorReader &reader, const QByteArray &allowed) : reader(reader)
{
    qDBusRegisterMetaType<SSignal>();
    qDBusRegisterMetaType<QList<SSignal> >();
    for (int id : kOrderIds)
        if (allowed == "all" || allowed.split(',').contains(QByteArray::number(id)))
            writeIds << id;
    fprintf(stderr, "%s writes allowed for: %s\n", qPrintable(stamp()), writeIds.isEmpty() ? "none" : qPrintable(writeIdsText()));
}

QString CarOrders::writeIdsText() const
{
    QStringList l;
    for (int id : writeIds)
        l << QString::number(id);
    return l.join(',');
}

void CarOrders::send(int id, int value)
{
    bool known = false;
    for (int k : kOrderIds)
        known |= k == id;
    if (!known) {
        fprintf(stderr, "%s order request '%d:%d' rejected\n", qPrintable(stamp()), id, value);
        return;
    }
    sendOrder(id, value, false);
}

void CarOrders::releaseAll()
{
    for (int id : QList<int>(pressed))
        sendOrder(id, 0, true);
}

// One button edge, as the vendor climate app sends it (CAirFlowFunctionLogic::writeToSensor and siblings):
// setSignals([{id, 0, [1]}]) on finger down, [0] on finger up. No hold time or repeat in the vendor logic.
void CarOrders::sendOrder(int id, int value, bool block)
{
    if (!writeIds.contains(id) || (value != 0 && value != 1)) {
        fprintf(stderr, "%s order %d=%d not sent (writes off for this id)\n", qPrintable(stamp()), id, value);
        return;
    }
    pressed.removeAll(id);
    if (value) {
        pressed << id;
        pressOf[id] = ++pressCount;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(QString(), "/com/contiautomotive/sensorserver",
                                                       "com.contiautomotive.sensor.ISensorServer", "setSignals");
    call << QVariant::fromValue(QList<SSignal>() << SSignal{ id, 0, QByteArray(1, char(value)) });
    QDBusConnection peer(kSensorPeer);
    if (block) {
        QDBusMessage r = peer.call(call, QDBus::Block, 500);
        fprintf(stderr, "%s order %d=%d %s\n", qPrintable(stamp()), id, value,
                r.type() == QDBusMessage::ErrorMessage ? qPrintable("failed: " + r.errorMessage()) : "sent");
        return;
    }
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(peer.asyncCall(call, 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, [this, id, value](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        fprintf(stderr, "%s order %d=%d %s\n", qPrintable(stamp()), id, value,
                w->isError() ? qPrintable("failed: " + w->error().message()) : "sent");
        reader.pollNow();  // show the car's reaction now, not at the next tick
    });
    // Never leave a button held: release it after 2 s if the finger-up never came (touch cancelled, a hang).
    // Only the press that started this timer: a later press of the same button gets its own 2 s.
    if (value) {
        int press = pressOf.value(id);
        QTimer::singleShot(2000, this, [this, id, press]() {
            if (pressed.contains(id) && pressOf.value(id) == press) {
                fprintf(stderr, "%s order %d auto-release\n", qPrintable(stamp()), id);
                sendOrder(id, 0, false);
            }
        });
    }
}
