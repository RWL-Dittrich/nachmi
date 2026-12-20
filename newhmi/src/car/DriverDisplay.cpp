#include "DriverDisplay.h"
#include "VehicleSettings.h"
#include "../common/Log.h"
#include "../settings/SystemStore.h"
#include <cstdio>

static void log(const QString &s) { logLine("driver display", s); }

// The layout values (SettingsConfigDefinitions::EInfoFieldP1_P2Setup) with our names and the id that says the car
// offers them. Names are ours: the vendor's are keys only; "Power" for RPM_MOTOR is inferred.
struct Layout {
    int value, offeredId;
    const char *name;
};
static const Layout kLayouts[] = {
    { 10, 788, "Trip computer" }, { 8, 786, "Navigation, large" }, { 9, 787, "Navigation, small" },
    { 6, 784, "Media, large" }, { 7, 785, "Media, small" }, { 1, 777, "Driving aids" }, { 11, 776, "Power" },
    { 5, 781, "Gauges" }, { 3, 779, "Dynamics 1" }, { 4, 780, "Dynamics 2" }, { 13, 782, "Energy 1" },
    { 14, 783, "Energy 2" }, { 17, 791, "Energy 3" }, { 15, 789, "Driver attention" }, { 16, 790, "Eco coaching" },
    { 2, 778, "Empty" },
};
static const int kSeedP1 = 10;  // the owner's Personal 1 under the vendor HMI: trip counters (2026-11-03)
static const int kSeedP2 = -1;  // the owner's "heating energy use": value not known yet (scripts/unit/persofind.cmd)

DriverDisplay::DriverDisplay(VehicleSettings &vehicle, SystemStore &store, bool atBoot)
    : vehicle(vehicle), store(store), bootSent(!atBoot)
{
    // the first values from the car mean the Sensor Framework answers: then the boot set-up goes, once
    connect(&vehicle, &VehicleSettings::valuesChanged, this, [this]() {
        emit changed();
        if (bootSent)
            return;
        bootSent = true;
        const QList<QPair<int, int> > r = layoutRecords();
        if (!r.isEmpty())
            this->vehicle.sendSignals(r, "boot: personal layouts");
        this->vehicle.sendSignals({ qMakePair(int(kPhase), int(kPhaseNormal)) }, "boot: head unit ready");
    });
    connect(&store, &SystemStore::wasReset, this, &DriverDisplay::changed);
}

int DriverDisplay::personal(int which) const
{
    return store.value(which == 1 ? "driverDisplay/p1" : "driverDisplay/p2", which == 1 ? kSeedP1 : kSeedP2).toInt();
}

QList<QPair<int, int> > DriverDisplay::layoutRecords() const
{
    QList<QPair<int, int> > r;
    if (personal(1) >= 0)
        r << qMakePair(int(kP1), personal(1));
    if (personal(2) >= 0)
        r << qMakePair(int(kP2), personal(2));
    return r;
}

QVariantList DriverDisplay::offered() const
{
    QVariantList out;
    for (const Layout &l : kLayouts)
        if (vehicle.raw(l.offeredId) == 1) {
            QVariantMap m;
            m["value"] = l.value;
            m["name"] = QString(l.name);
            out << m;
        }
    return out;
}

bool DriverDisplay::writable() const
{
    return vehicle.idAllowed(kP1) && vehicle.idAllowed(kP2) && vehicle.idAllowed(kPersoMode);
}

QString DriverDisplay::name(int value) const
{
    for (const Layout &l : kLayouts)
        if (l.value == value)
            return l.name;
    return value < 0 ? "As the car has it" : QString("Layout %1").arg(value);
}

void DriverDisplay::choose(int which, int value)
{
    bool known = false;
    for (const Layout &l : kLayouts)
        known |= l.value == value && vehicle.raw(l.offeredId) == 1;
    if ((which != 1 && which != 2) || !known || !writable()) {
        log(QString("Personal %1 = %2 not sent (not offered by the car, or writes off)").arg(which).arg(value));
        return;
    }
    store.setValue(which == 1 ? "driverDisplay/p1" : "driverDisplay/p2", value);
    emit changed();
    vehicle.sendSignals(layoutRecords() << qMakePair(int(kPersoMode), 1),
                        QString("Personal %1: %2").arg(which).arg(name(value)));
}

int DriverDisplay::selfTest()
{
    // every layout once, its offered id in 776..791, the values those ids stand for in the vendor's notify table
    QList<int> values, ids;
    for (const Layout &l : kLayouts) {
        values << l.value;
        ids << l.offeredId;
    }
    bool ok = values.size() == 16 && values.toSet().size() == 16 && ids.toSet().size() == 16;
    for (int id : ids)
        ok &= id >= VehicleSettings::kPersoFirst && id <= VehicleSettings::kPersoLast;
    const int expect[][2] = { { 776, 11 }, { 777, 1 }, { 778, 2 }, { 781, 5 }, { 784, 6 }, { 787, 9 }, { 788, 10 }, { 791, 17 } };
    for (const auto &e : expect)
        for (const Layout &l : kLayouts)
            if (l.offeredId == e[0])
                ok &= l.value == e[1];
    fprintf(stderr, "driver display selftest: %s\n", ok ? "ok" : "layout table does not match the vendor's ids");
    return ok ? 0 : 1;
}
