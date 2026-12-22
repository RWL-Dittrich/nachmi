#include "ClusterNav.h"
#include "../car/SensorReader.h"
#include "../common/Log.h"
#include <QtCore/qdatetime.h>
#include <QtCore/qfile.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusmessage.h>
#include <QtDBus/qdbusmetatype.h>
#include <QtDBus/qdbuspendingcall.h>

// One Sensor Framework signal record, D-Bus (iiay): id, status, payload (as CarOrders' SSignal)
struct NavSignal {
    int id, status;
    QByteArray data;
};
Q_DECLARE_METATYPE(NavSignal)
Q_DECLARE_METATYPE(QList<NavSignal>)
static QDBusArgument &operator<<(QDBusArgument &a, const NavSignal &s)
{
    a.beginStructure();
    a << s.id << s.status << s.data;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, NavSignal &s)
{
    a.beginStructure();
    a >> s.id >> s.status >> s.data;
    a.endStructure();
    return a;
}

static void log(const QString &s) { logLine("cluster", s); }

static QString navPath()
{
    return qEnvironmentVariableIsSet("NACHMI_AA_NAV") ? QString::fromLocal8Bit(qgetenv("NACHMI_AA_NAV"))
                                                      : QString("/tmp/nachmi-aa-nav");
}

bool NavGuidance::operator==(const NavGuidance &o) const
{
    return status == o.status && maneuver == o.maneuver && exit == o.exit && angle == o.angle && road == o.road
           && cue == o.cue && distance == o.distance && distanceText == o.distanceText && unit == o.unit
           && stepSeconds == o.stepSeconds && lanes == o.lanes && destMeters == o.destMeters && eta == o.eta
           && etaSeconds == o.etaSeconds;
}

QString NavGuidance::summary() const
{
    if (!active())
        return status;
    return QString("%1 maneuver %2%3 in %4 m onto \"%5\"%6%7")
        .arg(status)
        .arg(maneuver)
        .arg(exit ? QString(" exit %1").arg(exit) : QString())
        .arg(distance)
        .arg(road)
        .arg(lanes.isEmpty() ? QString() : " lanes " + lanes)
        .arg(destMeters >= 0 ? QString(", destination %1 m, arrival %2").arg(destMeters).arg(eta) : QString());
}

NavGuidance NavGuidance::parse(const QByteArray &text)
{
    QHash<QByteArray, QString> v;
    for (const QByteArray &line : text.split('\n')) {
        int eq = line.indexOf('=');
        if (eq > 0)
            v.insert(line.left(eq), QString::fromUtf8(line.mid(eq + 1)));
    }
    NavGuidance g;
    if (v.isEmpty())
        return g;
    auto num = [&](const char *key, int none) {
        bool ok = false;
        int n = v.value(key).toInt(&ok);
        return ok ? n : none;
    };
    g.status = v.value("status", "none");
    g.maneuver = num("maneuver", 0);
    g.exit = num("exit", 0);
    g.angle = num("angle", 0);
    g.road = v.value("road");
    g.cue = v.value("cue");
    g.distance = num("distance", -1);
    g.distanceText = v.value("distance_text");
    g.unit = num("unit", 0);
    g.stepSeconds = num("step_s", -1);
    g.lanes = v.value("lanes");
    g.destMeters = num("dest_m", -1);
    g.eta = v.value("eta");
    g.etaSeconds = num("eta_s", -1);
    return g;
}

ClusterNav::ClusterNav(bool send, int families, QObject *parent)
    : QObject(parent), sendOn(send), families(families), exporter(families)
{
    qDBusRegisterMetaType<NavSignal>();
    qDBusRegisterMetaType<QList<NavSignal> >();
    connect(&poll, &QTimer::timeout, this, &ClusterNav::read);
    poll.start(500);
    connect(&repeat, &QTimer::timeout, this, [this]() { this->send(true); });
    log(QString("turns to the cluster: %1, families %2").arg(send ? "on" : "off (car writes)").arg(families));
}

void ClusterNav::setHeld(bool h)
{
    if (h == held)
        return;
    if (h && !sent.isEmpty()) {  // clear the cluster's widget once
        const NavGuidance keep = now;
        now = NavGuidance();
        send(true);
        now = keep;
    }
    held = h;
    log(held ? "turns held (Cluster diagnostics)" : "turns sent again");
    if (!held && now.active())
        send(true);
}

void ClusterNav::send(bool all)
{
    if (!sendOn || !families || held)
        return;
    const QTime t = QTime::currentTime();
    const QList<NavMessage> messages = exporter.encode(now, t.hour() * 60 + t.minute());
    for (const NavMessage &m : messages) {
        QList<NavSignal> list;
        QByteArray bytes;
        for (const auto &s : m.signalList) {
            list << NavSignal{ s.first, 0, s.second };
            bytes += QByteArray::number(s.first) + ':' + s.second.toHex() + ' ';
        }
        const QString name = m.name;
        if (!all && sent.value(name) == bytes)
            continue;
        sent.insert(name, bytes);
        QDBusMessage call = QDBusMessage::createMethodCall(QString(), "/com/contiautomotive/sensorserver",
                                                           "com.contiautomotive.sensor.ISensorServer", "setSignals");
        call << QVariant::fromValue(list);
        QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection(kSensorPeer).asyncCall(call, 1000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, name]() {
            w->deleteLater();
            // one line per message and failure kind (a family the car's Sensor Framework does not know fails every time)
            if (w->isError() && failures[name]++ == 0)
                log(QString("%1 not sent: %2").arg(name, w->error().message()));
        });
    }
}

// shortcut: polled every 500 ms (the phone's own minimum interval, NavStatus.cpp); watch the file if that ever shows
void ClusterNav::read()
{
    QFile f(navPath());
    QByteArray text = f.open(QIODevice::ReadOnly) ? f.read(16 * 1024) : QByteArray();
    if (text == last)
        return;
    last = text;
    NavGuidance g = NavGuidance::parse(text);
    // seq= changes with every write: compare the parsed fields
    if (g == now)
        return;
    NavGuidance before = now;
    now = g;
    // log a new step at once; the counting distances only with it
    if (g.status != before.status || g.maneuver != before.maneuver || g.road != before.road || g.lanes != before.lanes
        || g.exit != before.exit)
        log("guidance: " + g.summary());
    if (now.active() || before.active())  // changes while guided, and the "no guidance" values once at its end
        send(now.active() != before.active());
    if (now.active() && !repeat.isActive())
        repeat.start(1000);
    else if (!now.active())
        repeat.stop();
}

int ClusterNav::selfTest()
{
    NavGuidance g = NavGuidance::parse("status=active\nmaneuver=7\nexit=0\nangle=0\nroad=Main=St\ncue=\ndistance=150\n"
                                       "distance_text=150\nunit=1\nstep_s=12\nlanes=1|1*\ndest_m=4200\neta=14:32\n"
                                       "eta_s=600\nseq=9\n");
    bool ok = g.active() && g.maneuver == 7 && g.road == "Main=St" && g.distance == 150 && g.unit == 1
              && g.stepSeconds == 12 && g.lanes == "1|1*" && g.destMeters == 4200 && g.eta == "14:32"
              && g.etaSeconds == 600;
    NavGuidance none = NavGuidance::parse("");
    ok = ok && none.status == "none" && !none.active() && none.distance == -1 && none == NavGuidance();
    ok = ok && NavGuidance::parse("status=rerouting\ndistance=x\n").active()
         && NavGuidance::parse("status=rerouting\ndistance=x\n").distance == -1;
    log(ok ? "guidance self-check ok" : "guidance self-check FAILED");
    return (ok ? 0 : 1) | NavExport::selfTest();
}
