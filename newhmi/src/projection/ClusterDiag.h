// Cluster diagnostics (design ClusterDiagnostics; System settings, Developer settings): a temporary mode for the
// instrument cluster's Android Auto map, to find where the cluster's own white car arrow over Google's map comes from
// (owner, 2026-12-21). QML `clusterDiag`. Each mode is a picture (key "cluster-picture <n>" to nachmi-aa: 0 the phone's
// map, 1 its grey grid, 2 nothing) and the turns to the cluster's widget sent or held (ClusterNav::setHeld):
//   0 Normal           map, sent          1 Map only       map, held        2 Test pattern  grid, held
//   3 Grid with turns  grid, sent         4 No picture     nothing, held
// A photo of each tells whether our picture or the turn data brings the cluster's arrow.
// Only in P (gear 439 = 0, notes/car-log-answers-2026-11-05.md): leaving P goes back to Normal with a notice, so the
// test pattern is never on the cluster while driving. Not kept: every start is Normal (and every nachmi-aa start).
#pragma once
#include <QtCore/qhash.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>

class ClusterNav;
class OwnAndroidAuto;

class ClusterDiag : public QObject {
    Q_OBJECT
    Q_PROPERTY(int mode READ mode NOTIFY changed)              // 0..4, as above
    Q_PROPERTY(bool parked READ parked NOTIFY changed)         // the car says P
    Q_PROPERTY(int view READ view NOTIFY changed)              // signal 774; -1 not reported yet
    Q_PROPERTY(bool aaConnected READ aaConnected NOTIFY changed)  // nachmi-aa has a session
    Q_PROPERTY(QString turns READ turns NOTIFY changed)        // "sent", "held", "off" (car writes)
public:
    enum { kGearId = 439, kViewId = 774 };
    ClusterDiag(ClusterNav &nav, OwnAndroidAuto &aa, QObject *parent = nullptr);

    int mode() const { return mode_; }
    bool parked() const { return parked_; }
    int view() const { return view_; }
    bool aaConnected() const { return aa_; }
    QString turns() const;
    Q_INVOKABLE void setMode(int mode);  // refused (with a notice) unless in P
    void onValues(const QHash<int, int> &v);  // SensorReader::values

    // The mode a gear leaves (pure): any mode in P, else Normal; gear -1 = not reported (not P)
    static int allowedMode(int mode, int gear) { return gear == 0 ? mode : 0; }
    static int pictureOf(int mode) { return mode == 2 || mode == 3 ? 1 : mode == 4 ? 2 : 0; }
    static bool heldIn(int mode) { return mode == 1 || mode == 2 || mode == 4; }
    enum { kModes = 5 };
    static int selfTest();  // NACHMI_SELFTEST: 0 if ok

signals:
    void changed();
    void notice(const QString &text);

private:
    void apply(int mode);

    ClusterNav &nav;
    OwnAndroidAuto &ownAa;
    int mode_ = 0;
    bool parked_ = false;
    int view_ = -1;
    bool aa_ = false;
};
