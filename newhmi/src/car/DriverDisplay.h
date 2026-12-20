// The driver display's (instrument panel's) two personal layouts for System settings > Display (design: SettingsDisplay
// "Driver display"; notes/system-settings.md "Driver display", decoded from the vendor settings app and master
// process). Personal 1 and Personal 2 are the layouts the driver scrolls between, shown left of the middle. Through the
// Sensor Framework (VehicleSettings::sendSignals):
// - the car offers a layout while its id in 776..791 is 1 (offered());
// - a choice: setSignals([{218, P1}, {219, P2}, {220, 1}]), as the vendor's confirm; the car does not report the
//   layouts back, so ours are kept in SystemStore (driverDisplay/p1, /p2);
// - at the early start (bootMode), once the Sensor Framework answers: [{218, P1}, {219, P2}], then [{130, 2}] (head unit
//   ready), as the vendor master process at boot, which the early start skips.
// Needs 218, 219, 220 (and 130 for the boot) in NACHMI_WRITES.
// shortcut: before a choice here, this car's layouts are written in (kSeedP1/P2, from the owner and the vendor's store);
// read the vendor's store (ERG_OVIP_COMBINE_PERSO_FIELD_P1/_P2) once its file format is known. A layout that stops
// being offered is not replaced (the vendor falls back); add that if the car ever withdraws one.
// QML (`driverDisplay`): offered (list of {value, name}), personal1, personal2 (layout values, -1 = as the car has it),
// writable, name(value), choose(which 1 | 2, value).
#pragma once
#include <QtCore/qobject.h>
#include <QtCore/qvariant.h>

class VehicleSettings;
class SystemStore;

class DriverDisplay : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList offered READ offered NOTIFY changed)
    Q_PROPERTY(int personal1 READ personal1 NOTIFY changed)
    Q_PROPERTY(int personal2 READ personal2 NOTIFY changed)
    Q_PROPERTY(bool writable READ writable CONSTANT)
public:
    DriverDisplay(VehicleSettings &vehicle, SystemStore &store, bool atBoot);
    QVariantList offered() const;
    int personal1() const { return personal(1); }
    int personal2() const { return personal(2); }
    bool writable() const;
    Q_INVOKABLE QString name(int value) const;
    Q_INVOKABLE void choose(int which, int value);
    static int selfTest();  // NACHMI_SELFTEST: the names and the offered ids line up; 0 if ok

    enum { kP1 = 218, kP2 = 219, kPersoMode = 220, kPhase = 130, kPhaseNormal = 2 };

signals:
    void changed();

private:
    int personal(int which) const;
    QList<QPair<int, int> > layoutRecords() const;

    VehicleSettings &vehicle;
    SystemStore &store;
    bool bootSent;
};
