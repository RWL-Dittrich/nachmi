// The instrument cluster's navigation widget, fed as the vendor navigation feeds it (notes/cluster-navexport.md): its
// export library (libAfwNavExport) turns each message into a list of Sensor Framework signals, one per CAN signal,
// and sends the whole list with setSignals; the Sensor Framework packs the CAN frames. This builds the same lists
// from the phone's guidance (NavGuidance below; ClusterNav reads it). Values and ranges from our reading of the vendor libraries
// (encoders run under qemu); what the cluster draws for some of them is still to be seen in the car (marked guess).
//
// Families (which of them this car's cluster listens to is in its coding, not read yet: all are sent by default,
// NACHMI_CLUSTER_NAV picks, e.g. "infonav,zoom"):
//   infonav  CAN 0x169, ids 91-100: guidance on, route calculating, small arrow, arrival distance and time
//   zoom     CAN 0x229 type 1 (ids 961-989: arrow, distance, bargraph, road) and type 2 (958-960: road)
//   rosace   CAN 0x3A1, ids 302-328: arrow, distance, bargraph
//   nav2     CAN 0x0A9 type 1 (1017-1069: as zoom, plus lanes) and type 2 (1014-1016: road)
#pragma once
#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qpair.h>
#include <QtCore/qstring.h>

// One state of the phone's guidance (the file's fields)
struct NavGuidance {
    QString status = "none";  // none | active | inactive | rerouting | unavailable
    int maneuver = 0, exit = 0, angle = 0;
    QString road, cue;
    int distance = -1;  // m to the step
    QString distanceText;
    int unit = 0;
    int stepSeconds = -1;
    QString lanes;  // "1|1*|1*+5"
    int destMeters = -1;
    QString eta;
    int etaSeconds = -1;

    bool active() const { return status == "active" || status == "rerouting"; }
    bool operator==(const NavGuidance &o) const;
    bool operator!=(const NavGuidance &o) const { return !(*this == o); }
    QString summary() const;  // one log line
    static NavGuidance parse(const QByteArray &text);
};

struct NavMessage {
    const char *name;
    QList<QPair<int, QByteArray> > signalList;  // ids ascending, all of the message
};

class NavExport {
public:
    enum Family { kInfoNav = 1, kZoom = 2, kRosace = 4, kNav2 = 8, kAll = 15 };
    static int families(const QByteArray &spec);  // "infonav,zoom,rosace,nav2"; empty: all

    explicit NavExport(int families = kAll) : fams(families) {}
    // Every message of the families for this guidance (inactive: the "no guidance" values). minutesOfDay: now, for
    // the arrival time.
    QList<NavMessage> encode(const NavGuidance &g, int minutesOfDay);

    // The vendor encoders, as measured (pure)
    static int instructionDistance(int metres);  // 0..426; 0x1fff when not known (DISTANCE_PRECONS; CONS takes min(31))
    static int destinationDistance(int metres);  // whole km, or 10000 + sub-code; 0x3fff when not known
    static int bargraph(int metres, int start);  // lit segments 0..8, counting down to the maneuver
    static int arrow(int maneuver, bool detailed);
    static int roundaboutSlot(int maneuver, int angle);  // the exit's slot 1..15, 0 = none (vendor mapToSegmentId)
    static const int kDetailFrom = 2000;  // m: the detailed frames from here on (shortcut: vendor's advice range not read, 2 km a guess)  // AA NavigationType -> NUM_PICTO_PRECONS (0x169) / NUM_PICTO_CONS
    static QByteArray street(const QString &road, int maxBytes);  // UTF-8 under maxBytes (cut on a character), + NUL
    static int selfTest();  // 0 if ok

private:
    int fams;
    int stepManeuver = -1;
    QString stepRoad;
    int stepStart = 0, lastDistance = -1;
    bool wasDetailed = false;  // the step's distance when it began (bargraph)
};
