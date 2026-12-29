#include "ClusterDiag.h"
#include "ClusterNav.h"
#include "OwnAndroidAuto.h"
#include "../common/Log.h"

static const char *const kNames[] = { "Normal", "Map only", "Test pattern", "Grid with turns", "No picture" };

ClusterDiag::ClusterDiag(ClusterNav &nav, OwnAndroidAuto &aa, QObject *parent) : QObject(parent), nav(nav), ownAa(aa) {}

QString ClusterDiag::turns() const
{
    return !nav.sending() ? "off" : heldIn(mode_) ? "held" : "sent";
}

void ClusterDiag::setMode(int mode)
{
    if (mode < 0 || mode >= kModes || mode == mode_)
        return;
    if (allowedMode(mode, parked_ ? 0 : -1) != mode) {
        emit notice("Cluster diagnostics: only in P");
        return;
    }
    apply(mode);
}

void ClusterDiag::apply(int mode)
{
    mode_ = mode;
    logLine("cluster", QString("mode %1").arg(kNames[mode]));
    nav.setHeld(heldIn(mode));
    ownAa.setClusterPicture(pictureOf(mode));
    emit changed();
}

void ClusterDiag::onValues(const QHash<int, int> &v)
{
    bool change = false;
    if (v.contains(kGearId) && parked_ != (v.value(kGearId) == 0)) {
        parked_ = !parked_;
        change = true;
        if (allowedMode(mode_, parked_ ? 0 : -1) != mode_) {
            apply(0);
            emit notice("Cluster back to Normal: not in P");
        }
    }
    if (v.contains(kViewId) && v.value(kViewId) != view_) {
        view_ = v.value(kViewId);
        change = true;
    }
    if (ownAa.connected() != aa_) {
        aa_ = !aa_;
        change = true;
    }
    if (change)
        emit changed();
}

int ClusterDiag::selfTest()
{
    const bool ok = allowedMode(2, 0) == 2 && allowedMode(1, 0) == 1 && allowedMode(2, 3) == 0 && allowedMode(1, 1) == 0
                    && allowedMode(2, -1) == 0 && allowedMode(0, 3) == 0 && allowedMode(4, 2) == 0;
    const bool map = pictureOf(0) == 0 && pictureOf(1) == 0 && pictureOf(2) == 1 && pictureOf(3) == 1 && pictureOf(4) == 2;
    const bool held = !heldIn(0) && heldIn(1) && heldIn(2) && !heldIn(3) && heldIn(4);
    logLine("cluster", ok && map && held ? "diagnostics self-check ok" : "diagnostics self-check FAILED");
    return ok && map && held ? 0 : 1;
}
