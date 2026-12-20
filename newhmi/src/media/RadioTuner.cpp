#include "RadioTuner.h"
#include "../common/Log.h"
#include <QtCore/qdiriterator.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qurl.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusmessage.h>

using namespace radio;

static const char kService[] = "com.continental_corporation.DBus.radioservices.RadioMessageService";
static const char kPath[] = "/RadioServicesDBusServer";
static const char kIface[] = "com.continental_corporation.DBus.RadioMessageInterface";

static void log(const QString &s) { logLine("radio", s); }

RadioTuner::RadioTuner()
{
    seekTimeout.setSingleShot(true);
    seekTimeout.setInterval(15000);
    connect(&seekTimeout, &QTimer::timeout, [this]() { seeking_ = false; emit changed(); });
    // A list build ends when brsCore's tuner state leaves "list build" or its progress says 0 or 100 (radiorec); this
    // timer is only the fallback. shortcut: a build that ran to its end was not recorded (both were cancelled).
    updateQuiet.setSingleShot(true);
    updateQuiet.setInterval(60000);
    connect(&updateQuiet, &QTimer::timeout, [this]() {
        if (updating_) {
            log(QString("list build done (quiet), %1 stations").arg(updateCount_));
            updating_ = false;
            emit changed();
        }
    });
    listQuery.setSingleShot(true);  // a burst of "list changed" asks for the list once
    listQuery.setInterval(700);
    connect(&listQuery, &QTimer::timeout, [this]() {
        send(0x23, QByteArray(1, char(updating_ ? updateList_ : listOf(current.band))));
    });
}

void RadioTuner::start()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    bool ok = bus.connect(kService, kPath, kIface, "radioMessage", this, SLOT(onMessage(QByteArray)));
    log(ok ? "listening to brsCore" : "NOT listening to brsCore");
    loadLogos();
    // The vendor clients' init (RadioApp and WebBrowser, aatest6): interface version, tuner info, a1, radio text
    // RDS and DLS; then our lists: presets 0..23, FM and DAB station lists.
    send(0xb0, QByteArray::fromHex("020e"));
    send(0xab, QByteArray::fromHex("03"));
    send(0xa1);
    send(0x60, QByteArray::fromHex("00"));
    send(0x60, QByteArray::fromHex("01"));
    send(0x40, u16(0) + u16(23) + QByteArray::fromHex("01"));
    send(0x23, QByteArray(1, char(kListFm)));
    send(0x23, QByteArray(1, char(kListDab)));
}

void RadioTuner::send(quint8 op, const QByteArray &payload)
{
    QByteArray frame = command(op, payload);
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kIface, "radioCommand");
    m << frame;
    bool ok = QDBusConnection::systemBus().send(m);
    log(QString("command %1%2").arg(QString(frame.toHex())).arg(ok ? "" : " NOT sent"));
}

void RadioTuner::onMessage(const QByteArray &frame)
{
    int op = messageOp(frame);
    QByteArray p = payload(frame);
    if (!available_) {
        available_ = true;
        emit changed();
    }
    if (op == 0x11 || op == 0x13 || op == 0xaa || op == 0xac) {  // station status (11 band switch, 13 tune)
        Station s;
        if (!parseStatus(p, s))
            return;
        bool moved = s.uid != current.uid || s.name != current.name || s.freq != current.freq;
        bool bandChanged = listOf(s.band) != listOf(current.band);
        bool other = s.quality != current.quality || s.presetIndex != current.presetIndex || s.pty != current.pty
                     || s.ensemble != current.ensemble;
        bool marks = s.presetIndex != current.presetIndex;  // the lists' only input besides the station itself
        current = s;
        if (moved) {
            log(QString("station %1 (%2, uid %3, id %4, preset %5)").arg(s.name).arg(band()).arg(s.uid).arg(s.id, 0, 16)
                .arg(s.presetIndex));
            text_.clear();
            emit changed();
            emit listsChanged();  // "current" marks
        } else if (other) {
            emit changed();
            if (marks)  // FM quality changes about twice a second: no list rebuild for that
                emit listsChanged();
        }
        if (bandChanged)
            send(0x23, QByteArray(1, char(listOf(s.band))));
    } else if (op == 0x24) {
        int type = -1, cur = -1;
        QList<Station> l;
        if (parseList(p, type, cur, l)) {
            // brsCore sends the list again every 10-20 s while driving (car 2026-11-10: 150 times in 50 minutes), mostly
            // unchanged: the screen's list is only rebuilt when something it shows differs
            const QList<Station> old = lists.value(type);
            bool same = lists.contains(type) && old.size() == l.size();
            for (int i = 0; same && i < l.size(); ++i)
                same = old[i].uid == l[i].uid && old[i].id == l[i].id && old[i].band == l[i].band && old[i].freq == l[i].freq
                       && old[i].name == l[i].name && old[i].ensemble == l[i].ensemble && old[i].pty == l[i].pty;
            lists[type] = l;
            log(QString("list %1: %2 stations%3").arg(type).arg(l.size()).arg(same ? " (unchanged)" : ""));
            if (!same)
                emit listsChanged();
        }
    } else if (op == 0x25) {
        int type = -1, count = 0;
        if (parseListChanged(p, type, count)) {
            if (updating_ && type == updateList_) {
                updateCount_ = count;
                updateQuiet.start();
                emit changed();
            }
            listQuery.start();
        }
    } else if (op == 0xa2 || op == 0xa3) {  // tuner state
        int state = p.isEmpty() ? 0 : quint8(p[0]);
        bool seek = state == kSeeking, build = state == kBuilding;
        if (seek != seeking_ || (updating_ && !build && state != kTuning)) {
            seeking_ = seek;
            if (!seek)
                seekTimeout.stop();
            if (updating_ && !build && state != kTuning) {
                log(QString("list build ended, %1 stations").arg(updateCount_));
                updating_ = false;
                updateQuiet.stop();
                listQuery.start();
            }
            emit changed();
        }
    } else if (op == 0x17) {  // FM seek passing a frequency: show it while it searches
        quint32 khz = 0;
        if (parseU32(p, khz) && khz) {
            current.freq = khz;
            current.name.clear();
            emit changed();
        }
    } else if (op == 0x22) {  // list build progress
        int pct = 0, type = 0;
        if (parseBuildProgress(p, pct, type) && updating_) {
            updateProgress_ = pct;
            updateQuiet.start();
            if (pct >= 100) {
                updating_ = false;
                listQuery.start();
            }
            emit changed();
        }
    } else if (op == 0x47) {  // preset list changed: read it again
        send(0x40, u16(0) + u16(23) + QByteArray::fromHex("01"));
    } else if (op == 0x43) {
        QList<Station> l;
        if (parsePresets(p, l)) {
            presets_.clear();
            for (const Station &s : l)
                presets_[s.index] = s;
            log(QString("presets: %1 stored").arg(l.size()));
            emit listsChanged();
            emit changed();
        }
    } else if (op == 0x61 || op == 0x62) {
        int src = -1;
        QString t;
        if (parseRadioText(p, src, t) && t != text_) {
            text_ = t;
            emit changed();
        }
    }
}

QString RadioTuner::band() const
{
    return current.isDab() ? "DAB" : current.isFm() ? "FM" : current.band == 1 || current.band == 2 ? "AM" : "";
}

int RadioTuner::listOf(int band) const
{
    return band == 4 || band == 5 ? kListDab : band == 3 ? kListFm : kListAm;
}

// brsCore reports the preset slot of the station playing; other stations match a preset by their PI/SId, because
// brsCore gives a station a new uid when it follows it to another ensemble (radiorec: 538 uid 0x24 -> 0x8e).
bool RadioTuner::favourite() const
{
    return (current.presetIndex >= 0 && current.presetIndex < kSlots) || isFavourite(current);
}

bool RadioTuner::isFavourite(const Station &s) const
{
    for (const Station &p : presets_)
        if (p.index < kSlots && (p.uid == s.uid || (s.id && p.id == s.id && p.isDab() == s.isDab())))
            return true;
    return false;
}

QString RadioTuner::nameOf(int uid) const
{
    if (uid == current.uid)
        return current.name;
    for (const QList<Station> &l : lists)
        for (const Station &s : l)
            if (s.uid == uid)
                return s.name;
    return QString();
}

void RadioTuner::setBand(const QString &b)
{
    int code = b == "FM" ? kFm : b == "DAB" ? kDab : b == "AM" ? kMw : 0;
    if (code && b != band())
        send(0x10, QByteArray(1, char(code)));
}

// search(type 1 = station, mode, 0, 0) as the vendor sends it (radiorec): mode 0 up; down 1 on FM, 3 on DAB
// (SEARCH_GROUP_DOWN_LAST).
void RadioTuner::seek(int direction)
{
    int mode = direction > 0 ? 0 : current.isDab() ? 3 : 1;
    send(0x16, QByteArray(1, char(1)) + QByteArray(1, char(mode)) + u32(0) + u32(0));
    seeking_ = true;
    seekTimeout.start();
    emit changed();
}

// tuneUID / recallPreset with piSearch 1, as the vendor (radiorec); a station of the other band switches band itself.
void RadioTuner::tune(int uid)
{
    if (updating_)
        cancelUpdate();  // the vendor cancels a running list build first
    send(0x15, u16(uid) + QByteArray(1, char(1)));
}

void RadioTuner::recall(int slot)
{
    if (!presets_.contains(slot))
        return;
    if (updating_)
        cancelUpdate();
    send(0x45, u16(slot) + QByteArray(1, char(1)));
}

void RadioTuner::store(int slot, int uid)
{
    if (uid < 0)
        uid = current.uid;
    if (uid < 0 || slot < 0 || slot >= kSlots)
        return;
    // storePreset(slot, uid, name + NUL) as the vendor (radiorec); brsCore answers "preset list changed" (e0 47)
    send(0x44, u16(slot) + u16(uid) + nameOf(uid).toUtf8() + QByteArray(1, char(0)));
}

int RadioTuner::addFavourite(int uid)
{
    for (int slot = 0; slot < kSlots; slot++)
        if (!presets_.contains(slot)) {
            store(slot, uid);
            return slot;
        }
    return -1;
}

void RadioTuner::updateList()
{
    updateList_ = listOf(current.band) == kListFm ? kListFm : kListDab;
    send(0x20, QByteArray(1, char(updateList_)));
    updating_ = true;
    updateCount_ = 0;
    updateProgress_ = 0;
    updateQuiet.start();
    emit changed();
}

void RadioTuner::cancelUpdate()
{
    send(0x21, QByteArray(1, char(updateList_)));
    updating_ = false;
    updateQuiet.stop();
    emit changed();
}

// The vendor's rule (RadioApp CRadioLogoProvider): the home country's logos first, then its neighbours'. Ids exist in
// several countries (8202 is NPO Radio 2 in NLD and something else in PRT), so the first file found wins.
// shortcut: the home country is fixed (NACHMI_RADIO_COUNTRY, NLD); the vendor takes it from the navigation
// (ERG_OVIP_RAD_LASTCOUNTRYCODEKEY), which we stop. DAB's ECC could pick it; FM sends none.
void RadioTuner::loadLogos()
{
    QString base = qEnvironmentVariableIsSet("NACHMI_RADIO_LOGOS") ? QString(qgetenv("NACHMI_RADIO_LOGOS"))
                                                                    : QString("/media/datastore/radio");
    QString home = qEnvironmentVariableIsSet("NACHMI_RADIO_COUNTRY") ? QString(qgetenv("NACHMI_RADIO_COUNTRY")) : QString("NLD");
    QStringList dirs;
    dirs << base + "/stationLogos/" + home;
    QStringList neighbours = QDir(base + "/neighbourhoodLogos/" + home).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &n : neighbours)  // "_NLD" (home) sorts before "BEL", "DEU"
        dirs << base + "/neighbourhoodLogos/" + home + "/" + n;
    for (const QString &d : dirs) {
        QDirIterator it(d, QStringList() << "*.png", QDir::Files, QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            QString f = it.next();
            QString key = QFileInfo(f).completeBaseName().toUpper();
            if (!logos.contains(key))
                logos.insert(key, f);
        }
    }
    log(QString("%1 station logos for %2 in %3").arg(logos.size()).arg(home).arg(base));
}

QString RadioTuner::logoFor(quint32 id) const
{
    QString f = id ? logos.value(QString("%1").arg(id, 4, 16, QChar('0')).toUpper()) : QString();
    return f.isEmpty() ? QString() : QUrl::fromLocalFile(f).toString();
}

QVariantMap RadioTuner::stationMap(const Station &s) const
{
    QVariantMap m;
    m["uid"] = s.uid;
    m["name"] = s.name.isEmpty() ? QString::number(s.freq / 1000.0, 'f', 1) : s.name;
    QString freq = s.isDab() ? QString() : s.isFm() ? QString::number(s.freq / 1000.0, 'f', 1) + " MHz" : QString::number(s.freq) + " kHz";
    QStringList sub;
    sub << (s.isDab() ? s.ensemble : freq);
    if (!ptyName(s.pty).isEmpty())
        sub << ptyName(s.pty);
    sub.removeAll(QString());
    m["sub"] = sub.join(" · ");
    m["logo"] = logoFor(s.id);
    m["current"] = s.uid == current.uid || (s.id && s.id == current.id && s.isDab() == current.isDab());
    return m;
}

QVariantList RadioTuner::presets() const
{
    QVariantList l;
    for (int slot = 0; slot < kSlots; slot++) {
        QVariantMap m;
        if (presets_.contains(slot))
            m = stationMap(presets_[slot]);
        if (current.presetIndex >= 0)  // brsCore says which preset plays
            m["current"] = slot == current.presetIndex;
        m["slot"] = slot;
        m["empty"] = !presets_.contains(slot);
        l << m;
    }
    return l;
}

QVariantList RadioTuner::stations() const
{
    QVariantList l;
    for (const Station &s : lists.value(listOf(current.band))) {
        QVariantMap m = stationMap(s);
        m["favourite"] = isFavourite(s);
        l << m;
    }
    return l;
}

// managePresetItem(DELETE 3, slot, slot): d0 46 0005 03 <slot> <slot> (RadioApp deletePreset, libRadioServicesPlugin
// serializer; notes/wheel-keys-and-presets.md B). brsCore answers "preset list changed" (e0 47).
// shortcut: decoded from the vendor code, never seen on the bus; check on the car.
int RadioTuner::removeFavourite(int uid)
{
    int slot = -1;
    if (uid < 0 && current.presetIndex >= 0) {
        slot = current.presetIndex;  // brsCore says which preset plays
    } else {
        quint32 id = uid < 0 ? current.id : stationIdOf(uid);
        if (uid < 0)
            uid = current.uid;
        for (const Station &p : presets_)
            if (p.uid == uid || (id && p.id == id)) {
                slot = p.index;
                break;
            }
    }
    if (slot < 0)
        return -1;
    send(0x46, QByteArray(1, char(3)) + u16(slot) + u16(slot));
    return slot;
}

quint32 RadioTuner::stationIdOf(int uid) const
{
    if (uid == current.uid)
        return current.id;
    for (const QList<Station> &l : lists)
        for (const Station &s : l)
            if (s.uid == uid)
                return s.id;
    return 0;
}

void RadioTuner::stepPreset(int direction)
{
    QList<int> stored = presets_.keys();  // stored slots, ascending
    if (stored.isEmpty())
        return;
    int at = stored.indexOf(current.presetIndex);
    int next = at < 0 ? (direction > 0 ? 0 : stored.size() - 1) : (at + (direction > 0 ? 1 : stored.size() - 1)) % stored.size();
    recall(stored[next]);
}
