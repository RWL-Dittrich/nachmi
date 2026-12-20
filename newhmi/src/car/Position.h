// The car's GPS position from the vendor positioning service (GENIVI EnhancedPosition, positioning-app.service; a
// core service that keeps running next to our HMI). notes/projection-vehicle-data.md §2.1: the a{qv} keys are
// read off the recordings: 32 lat, 33 lon, 34 alt (m), 48 heading (°), 49 speed (m/s, inferred), 112 GNSS fix
// status (3 = 3D, inferred), 131 accuracy (m, inferred), 192 satellites used, 194 visible.
// shortcut: polls once a second (the vendor CarPlay app's rate) instead of following PositionUpdate signals.
#pragma once
#include <QtCore/qobject.h>
#include <QtCore/qtimer.h>
#include <QtCore/qvariant.h>

class Position : public QObject {
    Q_OBJECT
public:
    Position();
    // Keys as in GENIVI (strings, e.g. "32"); empty until the first reply. Old values stay until replaced.
    QVariantMap values;
    // A usable fix: fix status 2 (2D) or 3 (3D) and a position, refreshed within the last 3 s.
    bool fix() const;

private:
    void poll();
    QTimer timer;
    qint64 lastReply = 0;
    int logged = 0;
};
