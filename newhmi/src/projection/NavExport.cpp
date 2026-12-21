#include "NavExport.h"
#include "../common/Log.h"

static QByteArray b1(int v) { return QByteArray(1, char(v)); }
static QByteArray b2(int v) { return QByteArray().append(char(v >> 8)).append(char(v)); }  // big-endian, as the vendor

int NavExport::families(const QByteArray &spec)
{
    if (spec.trimmed().isEmpty())
        return kAll;
    int f = 0;
    for (const QByteArray &w : spec.split(',')) {
        const QByteArray t = w.trimmed();
        f |= t == "infonav" ? kInfoNav : t == "zoom" ? kZoom : t == "rosace" ? kRosace : t == "nav2" ? kNav2 : 0;
    }
    return f;
}

// The lower bound of each code in metres (CInstructionMetricDistanceEncoder, run under qemu): 10..100 m in 10 m steps,
// 150..400 m in 50 m steps, 600..3000 m in 200 m steps, 4 km, 5 km; then one code per km.
int NavExport::instructionDistance(int m)
{
    if (m < 0)
        return 0x1fff;
    static const int bounds[] = { 0, 5, 15, 25, 35, 45, 55, 65, 75, 85, 95, 125, 175, 225, 275, 325,
                                  375, 500, 700, 900, 1100, 1300, 1500, 1700, 1900, 2100, 2300, 2500, 2700, 2900, 3500, 4500 };
    if (m >= 5500)
        return qMin(426, 32 + (m - 5500) / 1000);
    int code = 0;
    for (int i = 0; i < 32; i++)
        if (m >= bounds[i])
            code = i;
    return code;
}

// CDestinationMetricDistanceEncoder: whole km as the number, the steps between as 10000 + sub-code
int NavExport::destinationDistance(int m)
{
    if (m < 0)
        return 0x3fff;
    if (m >= 2900)
        return qMin(0x3ffe, (m + 500) / 1000);
    struct Step { int from, code; };
    static const Step steps[] = { { 0, 10000 }, { 15, 10001 }, { 25, 10002 }, { 35, 10003 }, { 45, 10004 },
                                  { 55, 10005 }, { 65, 10006 }, { 75, 10007 }, { 85, 10008 }, { 95, 10009 },
                                  { 125, 10010 }, { 175, 10011 }, { 225, 10012 }, { 275, 10013 }, { 325, 10014 },
                                  { 375, 10015 }, { 500, 10016 }, { 700, 10017 }, { 900, 1 }, { 1100, 10018 },
                                  { 1300, 10019 }, { 1500, 10020 }, { 1700, 10021 }, { 1900, 2 }, { 2100, 10022 },
                                  { 2300, 10023 }, { 2500, 10024 }, { 2700, 10025 } };
    int code = 10000;
    for (const Step &s : steps)
        if (m >= s.from)
            code = s.code;
    return code;
}

// CBargraphEncoder: min(8, d / (start / 9))
int NavExport::bargraph(int m, int start)
{
    if (m < 0 || start <= 0)
        return 0;
    const int step = start / 9;
    return step <= 0 ? 0 : qMin(8, m / step);
}

// The vendor's exit slot (mapToSegmentId): 16 slots of 22.5°, slot 0 the entry at 6 o'clock, counting
// counter-clockwise seen from above (4 = right, 8 = straight on, 12 = left). The phone's angle is the way round
// from the entry (car 2026-12-21, counter-clockwise ring: exit 1 at 90°, exit 2 at 180° straight on); clockwise
// rings (AA 32, 33, driving on the left) mirror it. 0: not a roundabout or no angle (then no slot, as the vendor
// without side roads). Slot 15 has no SEG_ANGLE (the vendor drops it too).
int NavExport::roundaboutSlot(int maneuver, int angle)
{
    if (maneuver < 30 || maneuver > 35 || angle <= 0)
        return 0;
    const int k = qBound(1, int((angle % 360) / 22.5 + 0.5), 15);
    return maneuver == 32 || maneuver == 33 ? 16 - k : k;
}

// Android Auto's NavigationManeuver.NavigationType onto the vendor's pictogram numbers: straight 0, keep / exit left 1,
// right 2, U-turn left 3, right 4, roundabout 5 (0x169 only: the detailed frames draw it from spokes), turn left 6,
// right 7, destination 24; nothing 63 on 0x169.
int NavExport::arrow(int t, bool detailed)
{
    switch (t) {
    case 3: case 5: case 13: case 15: case 17: case 21: case 23: case 25: case 27:
        return 1;  // keep, slight, ramps, fork, merge: left
    case 4: case 6: case 14: case 16: case 18: case 22: case 24: case 26: case 28:
        return 2;
    case 11: case 19: return 3;  // U-turn left
    case 12: case 20: return 4;
    case 7: case 9: return 6;   // turn left, sharp left
    case 8: case 10: return 7;
    case 30: case 31: case 32: case 33: case 34: case 35:
        return detailed ? 0 : 5;
    case 39: case 40: case 41: case 42: return 24;
    case 1: case 2: case 29: case 36: case 37: case 38: return 0;  // depart, name change, merge, straight, ferries
    default: return detailed ? 0 : 63;
    }
}

QByteArray NavExport::street(const QString &road, int maxBytes)
{
    QByteArray u = road.toUtf8();
    if (u.size() >= maxBytes) {
        int n = maxBytes - 1;
        while (n > 0 && (uchar(u[n]) & 0xc0) == 0x80)  // not in the middle of a character
            n--;
        u.truncate(n);
    }
    return u.append('\0');
}

QList<NavMessage> NavExport::encode(const NavGuidance &g, int minutesOfDay)
{
    const bool on = g.active();
    const bool shown = on && (g.maneuver > 0 || g.distance >= 0);
    // The detailed frames (zoom, rosace, nav2) only near the maneuver, as the vendor shows them only once the
    // instruction "appeared" (its advice range); further away only 0x169's small arrow. Car 2026-12-21: code 30
    // (3.7 km) read "10 km" on the cluster, which the vendor never sends there.
    const bool detailed = shown && g.distance >= 0 && g.distance <= kDetailFrom;
    // a new step: another maneuver or road, or the distance went up (the phone moved on to the next one)
    const bool newStep = g.maneuver != stepManeuver || g.road != stepRoad || (g.distance > lastDistance + 50 && lastDistance >= 0);
    if (on && newStep) {
        stepManeuver = g.maneuver;
        stepRoad = g.road;
    }
    if (detailed && (newStep || !wasDetailed))  // the bargraph counts down from where the detailed frames began
        stepStart = g.distance;
    wasDetailed = detailed;
    if (!on)
        stepManeuver = -1;
    lastDistance = g.distance;

    const int precons = shown ? instructionDistance(g.distance) : 0x1fff;
    const int cons = detailed ? qMin(31, instructionDistance(g.distance)) : 0x1a;  // 0x1a: the vendor's start value
    const int bars = detailed ? bargraph(g.distance, stepStart) : 0;
    const bool arrival = on && (g.destMeters >= 0 || g.etaSeconds >= 0);
    int hour = 31, minute = 63;
    if (on && g.etaSeconds >= 0) {
        const int at = (minutesOfDay + int((g.etaSeconds + 30) / 60)) % (24 * 60);
        hour = at / 60;  // shortcut: 24 h; the vendor sends hour % 12 in 12 h mode (the car's setting is not read here)
        minute = at % 60;
    }
    // a roundabout as the vendor draws it (notes/cluster-navexport.md §3.6): the exit's slot, the ring mask, and on
    // nav2 the stretch of ring driven
    const int slot = detailed ? roundaboutSlot(g.maneuver, g.angle) : 0;
    const bool clockwise = g.maneuver == 32 || g.maneuver == 33;
    const QByteArray road = street(on ? g.road : QString(), 72);

    // the arrow, distance, bargraph and spokes block shared by zoom, rosace and nav2 (from FIN_CONSIGNE on)
    auto detail = [&](int id, QList<QPair<int, QByteArray> > &out) {
        out << qMakePair(id++, b1(detailed ? 1 : 0)) << qMakePair(id++, b1(cons));
        for (int i = 1; i <= 8; i++)  // SEG_DEC_1..8: the last `bars` lit
            out << qMakePair(id++, b1(i > 8 - bars ? 1 : 0));
        for (int i = 1; i <= 15; i++)  // SEG_ANGLE_i carries slot i - 1 (slot 0, the entry, is never set)
            out << qMakePair(id++, b1(slot && i == slot + 1 ? 2 : 0));
        out << qMakePair(id++, b1(slot ? 1 : 0));  // SEG_MQ_RP: 1 = roundabout, 0 = junction
        out << qMakePair(id++, b1(detailed ? arrow(g.maneuver, true) : 0));
        return id;
    };

    QList<NavMessage> out;
    if (fams & kInfoNav) {
        NavMessage m{ "infonav 0x169", {} };
        m.signalList << qMakePair(91, b1(on ? 1 : 0)) << qMakePair(92, b1(g.status == "rerouting" ? 1 : 0))
                     << qMakePair(93, b1(shown ? arrow(g.maneuver, false) : 63)) << qMakePair(94, b2(0x3fff))
                     << qMakePair(95, b1(arrival ? 1 : 0)) << qMakePair(96, b1(arrival ? 1 : 0))
                     << qMakePair(97, b2(on ? destinationDistance(g.destMeters) : 0x3fff)) << qMakePair(98, b2(precons))
                     << qMakePair(99, b1(hour)) << qMakePair(100, b1(minute));
        out << m;
    }
    if (fams & kRosace) {
        NavMessage m{ "rosace 0x3A1", {} };
        detail(302, m.signalList);
        out << m;
    }
    if (fams & kZoom) {
        NavMessage z{ "zoom 0x229/1", {} };
        z.signalList << qMakePair(961, b1(1));
        int id = detail(962, z.signalList);
        z.signalList << qMakePair(id, road);
        NavMessage n{ "street 0x229/2", {} };
        n.signalList << qMakePair(958, b1(2)) << qMakePair(959, b1(1)) << qMakePair(960, road);  // ZONE_CARTO 1: mapped
        out << z << n;
    }
    if (fams & kNav2) {
        NavMessage z{ "nav2 zoom 0x0A9/1", {} };
        z.signalList << qMakePair(1017, b1(1));
        int id = detail(1018, z.signalList);
        // shortcut: lanes left at the vendor's start value 1 (what the cluster draws for each value is not known)
        for (int i = 0; i < 8; i++)
            z.signalList << qMakePair(id++, b1(1));
        for (int i = 0; i < 16; i++)  // SEG_RP_0..15: the ring from the entry to the exit, the way round driven
            z.signalList << qMakePair(id++, b1(slot && (clockwise ? i >= slot : i <= slot) ? 1 : 0));
        z.signalList << qMakePair(id, road);
        NavMessage n{ "nav2 street 0x0A9/2", {} };
        n.signalList << qMakePair(1014, b1(2)) << qMakePair(1015, b1(1)) << qMakePair(1016, road);
        out << z << n;
    }
    return out;
}

int NavExport::selfTest()
{
    bool ok = instructionDistance(0) == 0 && instructionDistance(4) == 0 && instructionDistance(5) == 1
              && instructionDistance(100) == 10 && instructionDistance(124) == 10 && instructionDistance(125) == 11
              && instructionDistance(450) == 16 && instructionDistance(500) == 17 && instructionDistance(2950) == 29
              && instructionDistance(4499) == 30 && instructionDistance(4500) == 31 && instructionDistance(5500) == 32
              && instructionDistance(399500) == 426 && instructionDistance(-1) == 0x1fff;
    ok = ok && destinationDistance(10) == 10000 && destinationDistance(95) == 10009 && destinationDistance(1000) == 1
         && destinationDistance(1200) == 10018 && destinationDistance(2000) == 2 && destinationDistance(2800) == 10025
         && destinationDistance(2900) == 3 && destinationDistance(42300) == 42 && destinationDistance(-1) == 0x3fff;
    ok = ok && bargraph(500, 500) == 8 && bargraph(0, 500) == 0 && bargraph(55, 500) == 1 && bargraph(110, 500) == 2
         && bargraph(100, 0) == 0;
    ok = ok && arrow(7, false) == 6 && arrow(8, true) == 7 && arrow(3, false) == 1 && arrow(24, false) == 2
         && arrow(34, false) == 5 && arrow(34, true) == 0 && arrow(39, true) == 24 && arrow(0, false) == 63
         && arrow(36, false) == 0 && arrow(11, false) == 3;
    ok = ok && street("abc", 72) == QByteArray("abc", 4) && street(QString(80, 'x'), 72).size() == 72
         && street(QString::fromUtf8("\xc3\xa9\xc3\xa9"), 4) == QByteArray("\xc3\xa9\0", 3);
    ok = ok && roundaboutSlot(35, 90) == 4 && roundaboutSlot(35, 180) == 8 && roundaboutSlot(34, 270) == 12
         && roundaboutSlot(33, 90) == 12 && roundaboutSlot(35, 0) == 0 && roundaboutSlot(7, 90) == 0
         && roundaboutSlot(35, 350) == 15 && roundaboutSlot(35, 5) == 1;
    ok = ok && families("") == kAll && families("infonav, zoom") == (kInfoNav | kZoom) && families("x") == 0;

    // a turn left in 150 m, arriving in 10 min at 12:00 (made-up values)
    NavGuidance g;
    g.status = "active";
    g.maneuver = 7;
    g.road = "Example Road";
    g.distance = 450;
    g.destMeters = 4200;
    g.etaSeconds = 600;
    NavExport e;
    e.encode(g, 12 * 60);
    g.distance = 150;
    QList<NavMessage> m = e.encode(g, 12 * 60);
    ok = ok && m.size() == 6;
    auto value = [&](int msg, int id) {
        for (const auto &s : m.value(msg).signalList)
            if (s.first == id)
                return s.second;
        return QByteArray("missing");
    };
    auto ascending = [&](int msg, int first, int last) {
        const auto &l = m.value(msg).signalList;
        if (l.size() != last - first + 1)
            return false;
        for (int i = 0; i < l.size(); i++)
            if (l[i].first != first + i)
                return false;
        return true;
    };
    ok = ok && ascending(0, 91, 100) && ascending(1, 302, 328) && ascending(2, 961, 989) && ascending(3, 958, 960)
         && ascending(4, 1017, 1069) && ascending(5, 1014, 1016);
    ok = ok && value(0, 91) == b1(1) && value(0, 93) == b1(6) && value(0, 97) == b2(4) && value(0, 98) == b2(11)
         && value(0, 99) == b1(12) && value(0, 100) == b1(10);
    // bargraph: began at 450 m, 150 m now: 150 / 50 = 3 lit, SEG_DEC_6..8
    ok = ok && value(2, 962) == b1(1) && value(2, 963) == b1(11) && value(2, 968) == b1(0) && value(2, 969) == b1(1)
         && value(2, 971) == b1(1) && value(2, 988) == b1(6) && value(2, 989) == QByteArray("Example Road", 13);
    // a roundabout, exit 2 straight on (180°) in 300 m: slot 8 = SEG_ANGLE_9 (zoom 962 + 2 + 8 + 8 = 980) value 2,
    // SEG_MQ_RP (987) 1; nav2 SEG_RP_0..8 (1053..1061) 1, SEG_RP_9 0
    g.maneuver = 35;
    g.angle = 180;
    g.distance = 300;
    m = e.encode(g, 12 * 60);
    ok = ok && value(2, 980) == b1(2) && value(2, 979) == b1(0) && value(2, 987) == b1(1) && value(2, 988) == b1(0)
         && value(0, 93) == b1(5) && value(4, 1053) == b1(1) && value(4, 1061) == b1(1) && value(4, 1062) == b1(0);
    // far from the maneuver (3.7 km): no detailed frames, 0x169 keeps its arrow and distance
    g.distance = 3700;
    m = e.encode(g, 12 * 60);
    ok = ok && value(2, 962) == b1(0) && value(2, 963) == b1(0x1a) && value(2, 987) == b1(0) && value(0, 93) == b1(5)
         && value(0, 98) == b2(30);
    // guidance over: off, no arrow, no distances
    m = e.encode(NavGuidance(), 0);
    ok = ok && value(0, 91) == b1(0) && value(0, 93) == b1(63) && value(0, 98) == b2(0x1fff) && value(0, 99) == b1(31)
         && value(2, 962) == b1(0) && value(2, 989) == QByteArray("", 1);
    logLine("cluster", ok ? "export self-check ok" : "export self-check FAILED");
    return ok ? 0 : 1;
}
