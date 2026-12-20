#include "DateTimeSettings.h"
#include "SystemStore.h"
#include "../common/DBus.h"
#include "../common/Log.h"
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>

static const char kService[] = "com.contiautomotive.carinfo";
static const char kPath[] = "/com/contiautomotive/carinfo/DateTime";
static const char kIface[] = "com.contiautomotive.carinfo.DateTime";

static void log(const QString &s) { logLine("datetime", s); }

// a change: sent without waiting (the UI goes on); the values are read again when CarInfo answers
void DateTimeSettings::send(const char *method, const QVariantList &args, std::function<void()> then)
{
    callAsync("datetime", kService, kPath, kIface, method, args, this, [this, then](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ReplyMessage && then)
            then();
        refresh();
    }, 2000);
}

// the struct arguments CarInfo takes
static QVariant bytes3(int a, int b, int c)
{
    QDBusArgument x;
    x.beginStructure();
    x << uchar(a) << uchar(b) << uchar(c);
    x.endStructure();
    return QVariant::fromValue(x);
}

static QVariant zone(int hours, int minutes)
{
    QDBusArgument x;
    x.beginStructure();
    x << qint16(hours) << qint16(minutes);
    x.endStructure();
    return QVariant::fromValue(x);
}

DateTimeSettings::DateTimeSettings(SystemStore &store) : store(store)
{
    QDBusConnection bus = QDBusConnection::systemBus();
    for (const char *s : { "TimeFormatUpdated", "DateFormatUpdated", "GPSTimeSynchronized", "TimeZoneUpdated", "SystemTimeUpdated" })
        bus.connect(kService, kPath, kIface, s, this, SLOT(onUpdated(QDBusMessage)));
}

int DateTimeSettings::zoneMinutes() const { return zoneTotal - (summer() ? 60 : 0); }
bool DateTimeSettings::summer() const { return store.value("summerTime", false).toBool(); }

// Three reads without waiting. A tap's reply and CarInfo's *Updated signal often come together: one round at a time,
// and one more after it when asked meanwhile.
void DateTimeSettings::refresh()
{
    if (reading) {
        readAgain = true;
        return;
    }
    reading = 3;
    auto done = [this]() {
        if (--reading)
            return;
        emit changed();
        if (readAgain) {
            readAgain = false;
            refresh();
        }
    };
    auto read = [this](const char *method, std::function<void(const QDBusMessage &)> use) {
        callAsync("datetime", kService, kPath, kIface, method, QVariantList(), this, use, 2000);
    };
    read("GetDisplayFormat", [this, done](const QDBusMessage &f) {
        available_ = f.type() == QDBusMessage::ReplyMessage;
        if (available_) {
            QVariantList l = plainDBus(f.arguments().value(0)).toList();
            if (l.size() >= 2) {
                timeFormat = l[0].toInt();
                dateFormat_ = l[1].toInt();
                formatExtra = l.value(2).toInt();
            }
            log(QString("display format %1,%2,%3").arg(timeFormat).arg(dateFormat_).arg(formatExtra));
        }
        done();
    });
    read("GetGPSynchro", [this, done](const QDBusMessage &g) {
        if (g.type() == QDBusMessage::ReplyMessage)
            gps_ = g.arguments().value(0).toBool();
        done();
    });
    read("GetTimezone", [this, done](const QDBusMessage &z) {
        if (z.type() == QDBusMessage::ReplyMessage) {
            QVariantList l = plainDBus(z.arguments().value(0)).toList();
            if (l.size() == 2)
                zoneTotal = l[0].toInt() * 60 + (l[0].toInt() < 0 ? -1 : 1) * l[1].toInt();
            log(QString("time zone %1 min (summer time %2)").arg(zoneTotal).arg(summer() ? "on" : "off"));
        }
        done();
    });
}

void DateTimeSettings::onUpdated(const QDBusMessage &m)
{
    log("CarInfo: " + m.member());
    if (m.member() != "SystemTimeUpdated")
        refresh();
}

void DateTimeSettings::setGps(bool on)
{
    gps_ = on;  // shown at once (the next tap builds on it); CarInfo's answer is read back
    emit changed();
    send("SetGpsSynchro", QVariantList() << on);
}

void DateTimeSettings::sendFormat(int time, int date)
{
    timeFormat = time;  // at once: two quick taps must not send the older half back
    dateFormat_ = date;
    emit changed();
    send("SetDisplayFormat", QVariantList() << bytes3(time, date, formatExtra));
    log(QString("display format sent %1,%2,%3").arg(time).arg(date).arg(formatExtra));
}

void DateTimeSettings::setHour24(bool on) { sendFormat(on ? 1 : 0, dateFormat_); }

void DateTimeSettings::setDateFormat(int f)
{
    if (f >= 0 && f <= 3)
        sendFormat(timeFormat, f);
}

void DateTimeSettings::sendZone(int total)
{
    if (total < -12 * 60 || total > 14 * 60)
        return;
    int h = total / 60, m = qAbs(total % 60);
    zoneTotal = total;
    emit changed();
    send("SetTimeZone", QVariantList() << zone(h, m));
    log(QString("time zone sent %1:%2").arg(h).arg(m, 2, 10, QChar('0')));
}

void DateTimeSettings::setZone(int minutes) { sendZone(minutes + (summer() ? 60 : 0)); }

void DateTimeSettings::setSummer(bool on)
{
    if (on == summer())
        return;
    int base = zoneMinutes();
    store.setValue("summerTime", on);
    sendZone(base + (on ? 60 : 0));
}

void DateTimeSettings::setTime(int year, int month, int day, int hour, int minute)
{
    if (gps_) {
        log("time not set: it comes from GPS");
        return;
    }
    QDBusArgument t;
    t.beginStructure();
    t << quint16(year) << uchar(month) << uchar(day) << uchar(hour) << uchar(minute) << uchar(0);
    t.endStructure();
    log(QString("time sent %1-%2-%3 %4:%5").arg(year).arg(month).arg(day).arg(hour).arg(minute, 2, 10, QChar('0')));
    send("SetTime", QVariantList() << QVariant::fromValue(t), [this]() { send("CompleteDateTimeSettings", QVariantList()); });
}
