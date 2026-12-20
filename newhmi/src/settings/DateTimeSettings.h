// Date & time for System settings (design: SettingsDateTime; notes/system-settings.md "Date and time"): the vendor's
// CarInfo service, which keeps running under our HMI. D-Bus com.contiautomotive.carinfo,
// /com/contiautomotive/carinfo/DateTime, interface com.contiautomotive.carinfo.DateTime: GetDisplayFormat -> (yyy)
// (time format 0 = 12 h / 1 = 24 h, date format 0 DD/MM/YYYY, 1 DD.MM.YYYY, 2 YYYY-MM-DD, 3 MM/DD/YYYY, a third byte
// kept as read), SetDisplayFormat((yyy)), GetGPSynchro -> b, SetGpsSynchro(b), GetTimezone -> (nn) hours, minutes,
// SetTimeZone((nn)), SetTime((qyyyyy)) (only while GPS sync is off; then CompleteDateTimeSettings). CarInfo passes a set
// time to the car (BSI), whose clock is the master. Summer time is the head unit's own, as the vendor did it: one hour
// added to the zone, the flag kept by us (SystemStore "summerTime").
// shortcut: signatures from the CarInfo binary, never called from our HMI on the car yet; the order of the (yyy)
// fields is inferred (logged raw on every read).
// QML (`dateTime`): available, gps, hour24, dateFormat, zoneMinutes (without summer time), summer; refresh(),
// setGps(on), setHour24(on), setDateFormat(i), setZone(minutes), setSummer(on), setTime(y, mo, d, h, mi).
#pragma once
#include <QtCore/qobject.h>
#include <QtDBus/qdbusmessage.h>
#include <functional>

class SystemStore;

class DateTimeSettings : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool gps READ gps NOTIFY changed)
    Q_PROPERTY(bool hour24 READ hour24 NOTIFY changed)
    Q_PROPERTY(int dateFormat READ dateFormat NOTIFY changed)
    Q_PROPERTY(int zoneMinutes READ zoneMinutes NOTIFY changed)
    Q_PROPERTY(bool summer READ summer NOTIFY changed)
public:
    explicit DateTimeSettings(SystemStore &store);
    bool available() const { return available_; }
    bool gps() const { return gps_; }
    bool hour24() const { return timeFormat == 1; }
    int dateFormat() const { return dateFormat_; }
    int zoneMinutes() const;
    bool summer() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setGps(bool on);
    Q_INVOKABLE void setHour24(bool on);
    Q_INVOKABLE void setDateFormat(int f);
    Q_INVOKABLE void setZone(int minutes);
    Q_INVOKABLE void setSummer(bool on);
    Q_INVOKABLE void setTime(int year, int month, int day, int hour, int minute);

signals:
    void changed();

private slots:
    void onUpdated(const QDBusMessage &m);

private:
    void sendFormat(int time, int date);
    void sendZone(int totalMinutes);
    void send(const char *method, const QVariantList &args, std::function<void()> then = nullptr);
    SystemStore &store;
    bool available_ = false, gps_ = true;
    int timeFormat = 1, dateFormat_ = 0, formatExtra = 0;
    int zoneTotal = 0;  // as CarInfo has it: summer time included
    int reading = 0;     // refresh(): replies still to come
    bool readAgain = false;  // refresh() asked while reading: once more after it
};
