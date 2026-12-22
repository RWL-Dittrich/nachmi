// The car's own settings for Car settings (and the instrument panel's units for System settings > Language) (notes/car-settings.md, from the vendor drive app CVehicleSettingsLogic):
// PSA "BSI parameters" through the Sensor Framework. Each setting has a presence id (1 = this car has it), a read id
// (its current value, one byte) and a write id; a write is setSignals([{write, 0, [value]}, {54 DISPO_PARAM_ECRAN,
// 0, [1]}, the other settings]) (two sound settings without 54), and the car answers by changing the read id. 54 = 1
// makes the car take every setting's screen value, and one never sent since the start counts as 0 (seen 2026-11-04,
// -05 and 2026-12-21: one change reset eleven others), so each write also carries the car's own values of the others,
// as the vendor does (others(), ADR-0023), also of ids not in NACHMI_WRITES. The whole menu needs 517
// and 578 = 1. The table is fixed here: QML picks a setting by key and cannot write any other id (ADR-0009), and a
// write needs its id (and 54) in NACHMI_WRITES.
// shortcut: decoded from the vendor code, no setting seen on the car yet; on/off = 1/0 and the duration/level
// codings are inferred. Left out on purpose: country, the ambient pack's "bloc" (164: which zone
// is unknown), smart device, sound harmony (not decoded or not a setting).
// Delayed charging (CarCharging; libDriveHMILib ElectricalBusinessAppImpl): start time 709 (2 bytes big-endian,
// minutes 0..1439; 2047 = none), on/off 711 (byte != 0); written as setSignals([{216, [hi, lo]}, {215, [on]}]) without
// 54, as the vendor's setChargingTime does (it only re-sends the on/off it read; that 215 switches it is inferred).
// Needs 215 and 216 in NACHMI_WRITES.
// QML (`vehicle`): items (list of {key, category, group, title, detail, kind "switch" | "choice" | "level", options, first,
// max, parent, read, presence, push}; kind "color": options are the swatch colours; push: a key, presence 0), canWrite(key),
// write(key, value), raw(id) (the car's byte, -1 if none), pending(key) (the tapped value until the car answers); chargeStart (minutes, -1 none), chargeDelayed,
// chargeWritable, setCharging(delayed, minutes).
// Tyres (CarTyres; DriveApplication CTpmsLogic, notes/car-settings.md "Tyres"): states only, no pressures. 543 = 1..3:
// the car feeds the states; 664 general (7 OK, 4 learning, 1 fault); 660..663 front left, front right, rear left, rear
// right (16 OK, 2 low, 1/4 flat, 8 not monitored), valid only while 664 = 7. Reset (presence 539): setSignals([{77, [1]},
// {54, [1]}, the settings as they are]), only when stopped; the car answers by changing 602 or 664 going to 4. shortcut: 1 = reset is
// inferred (the vendor QML's value is not decoded); needs one vendor reset logged, until then 77 stays out of writes.
// A car without that item (539 = 0, the owner's e-208) gets the vendor's other reset: a press and release of 128
// (ENT_PUSH_DSGI, notes/tyres.md 2a), two setSignals back to back. shortcut: the vendor offers it by a coding we
// cannot read, so it is offered on every car that shows tyre states; the answer (602, 664 or a wheel state changing) is
// a guess until one reset is seen on the car. 664 = 4 also holds while the car wants a reset, so it never blocks one.
// QML: tyreWritable, tyreReset (0 idle, 1 sent and waiting, 2 the car did not answer), stopped, resetTyres().
#pragma once
#include <QtCore/qhash.h>
#include <QtCore/qobject.h>
#include <QtCore/qset.h>
#include <QtCore/qvariant.h>

class SensorReader;

class VehicleSettings : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList items READ items CONSTANT)
    Q_PROPERTY(int revision READ revision NOTIFY valuesChanged)  // bump: re-read raw() in bindings
    Q_PROPERTY(int chargeStart READ chargeStart NOTIFY valuesChanged)
    Q_PROPERTY(bool chargeDelayed READ chargeDelayed NOTIFY valuesChanged)
    Q_PROPERTY(bool chargeWritable READ chargeWritable CONSTANT)
    Q_PROPERTY(bool tyreWritable READ tyreWritable NOTIFY valuesChanged)
    Q_PROPERTY(int tyreReset READ tyreReset NOTIFY valuesChanged)
    Q_PROPERTY(bool stopped READ stopped NOTIFY valuesChanged)
public:
    VehicleSettings(SensorReader &reader, const QByteArray &allowed);
    QVariantList items() const;
    int revision() const { return rev; }
    QList<int> ids() const;  // every id to poll

    Q_INVOKABLE bool canWrite(const QString &key) const { return writable.contains(key); }
    Q_INVOKABLE void write(const QString &key, int value);
    Q_INVOKABLE int raw(int id) const { return values.value(id, -1); }
    // the value a tap asked for until the car confirms it (or 5 s pass): QML shows it greyed out at once; -1 = none
    Q_INVOKABLE int pending(const QString &key) const { return pendingValue.value(key, -1); }
    int chargeStart() const { return chargeStart_; }
    bool chargeDelayed() const { return values.value(kChargeState, 0) != 0; }
    bool chargeWritable() const { return chargeWritable_; }
    Q_INVOKABLE void setCharging(bool delayed, int minutes);
    enum { kChargeTime = 709, kChargeState = 711, kChargeTimeWrite = 216, kChargeOnWrite = 215 };
    bool tyreWritable() const { return raw(kTyreResetPresent) == 1 ? tyreWritable_ : idAllowed(kTyrePush); }
    int tyreReset() const { return tyreReset_; }
    bool stopped() const { return stopped_; }
    Q_INVOKABLE void resetTyres();
    // For other car settings (DriverDisplay): whether NACHMI_WRITES allows an id, and one setSignals call with
    // {id, 0, [byte]} records in this order, without waiting (logged as `what`). Ids not allowed are left out.
    bool idAllowed(int id) const;
    void sendSignals(const QList<QPair<int, int> > &records, const QString &what);
    enum { kPersoFirst = 776, kPersoLast = 791 };  // the driver display layouts the car offers (DriverDisplay)
    enum { kTyreReset = 77, kTyrePush = 128, kTyreAnswer = 602, kTyreResetPresent = 539, kTyresPresent = 543, kTyresGeneral = 664 };

public slots:
    void onValues(const QHash<int, int> &v);
    void onRawValues(const QHash<int, QByteArray> &raw);

signals:
    void valuesChanged();

private:
    SensorReader &reader;
    QByteArray allowed_;
    QList<QString> writable;
    QHash<int, int> values;
    QSet<int> shown;  // ids QML reads through raw(): only their changes bump the revision
    QHash<QString, int> lastSent;  // per setting: only the latest tap is checked for the car's answer
    QHash<QString, int> pendingValue;  // key -> asked value, cleared when the read id follows or after 5 s
    int rev = 0;
    int chargeStart_ = -1;
    bool chargeWritable_ = false;
    bool tyreWritable_ = false;
    int tyreReset_ = 0;
    QList<QPair<int, int> > others(int except) const;  // {write id, the car's byte} of every setting sent with 54, but `except`
    QList<int> tyreAnswer() const;  // 602, the four wheel states and 664
    QList<int> tyreBefore;      // tyreAnswer() when the reset was sent
    bool stopped_ = false;      // speed 368 reads 0000
};
