#include "MediaPlayer.h"
#include "AudioRoute.h"
#include "../common/DBus.h"
#include "../common/Log.h"
#include <QtCore/qfile.h>
#include <QtCore/qurl.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbuspendingcall.h>
#include <QtDBus/qdbusextratypes.h>
#include <QtSql/qsqldatabase.h>
#include <QtSql/qsqlerror.h>
#include <QtSql/qsqlquery.h>
#include <QtSql/qsqlrecord.h>

static const char kMms[] = "com.contiautomotive.Multimedia";
static const char kMmsPath[] = "/com/contiautomotive/Multimedia";
static const char kManager[] = "com.contiautomotive.Multimedia.Manager";
static const char kPlayback[] = "com.contiautomotive.Multimedia.Playback";
static const int kAudio = 256;               // content type in every vendor call
static const int kUsbType = 1026, kBtType = 2049;
static const char kDb[] = "mms-library";     // our QSqlDatabase connection name

static void log(const QString &s) { logLine("media", s); }

// ------------------------------------------------------------------------------------------------ audio source
// Every source the vendor's media source listed (aatest4 GetSources); we only ever make usb_audio and bt_streaming
// available.
static const char *kSourceNames[] = { "bt_streaming", "cdc", "ipod_iphone", "usb_1_video", "usb_2_audio", "usb_2_video", "usb_audio" };

MediaAudioSource::MediaAudioSource()
{
    registerAudioSourceType();
    QDBusConnection bus = QDBusConnection::systemBus();
    bool ok = bus.registerObject("/audio/source/media", this, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals)
              && bus.registerService("com.contiautomotive.IAudioSource.media");
    log(QString("audio source %1").arg(ok ? "registered" : "NOT registered"));
}

AudioSourceData MediaAudioSource::entry(const QString &name) const
{
    bool on = infos.contains(name);
    return AudioSourceData{ name, on ? infos.value(name) : QString(), on ? 1 : 2, on ? 2 : 0 };
}

void MediaAudioSource::setAvailable(const QString &name, const QString &info)
{
    if (info.isEmpty() ? !infos.contains(name) : infos.value(name) == info)
        return;
    if (info.isEmpty())
        infos.remove(name);
    else
        infos.insert(name, info);
    log(QString("source %1 %2").arg(name).arg(info.isEmpty() ? "not available" : "available (" + info + ")"));
    AudioSourceData e = entry(name);
    if (info.isEmpty())
        e.info = ":";  // as the vendor announced a source going away (radiorec)
    emit SourceAvailabilityStatus(e);
}

QList<AudioSourceData> MediaAudioSource::GetSources(int &result)
{
    result = 0;
    QList<AudioSourceData> l;
    for (const char *n : kSourceNames)
        l << entry(n);
    return l;
}

int MediaAudioSource::AsyncSetSourceState(uint requestID, const QString &sourceID, int sourceState)
{
    log(QString("source %1 state %2").arg(sourceID).arg(sourceState));
    QTimer::singleShot(0, this, [this, requestID, sourceID, sourceState]() {
        emit AckSetSourceState(requestID, 0);  // after the reply, as the vendor
        emit stateRequested(sourceID, sourceState);
    });
    return 0;
}

// ------------------------------------------------------------------------------------------------------ player
MediaPlayer::MediaPlayer(AudioRoute &r) : route(r)
{
    connect(&source, &MediaAudioSource::stateRequested, this, &MediaPlayer::onSourceState);
    connect(&route, &AudioRoute::sourceChanged, this, &MediaPlayer::changed);
}

void MediaPlayer::start()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    bool ok = true;
    for (const char *s : { "DeviceConnected", "DeviceReady", "ActiveDeviceChanged" })
        ok &= bus.connect(kMms, kMmsPath, kManager, s, this, SLOT(onDeviceEvent(QDBusMessage)));
    ok &= bus.connect(kMms, kMmsPath, kManager, "DeviceDisconnected", this, SLOT(onDeviceGone(QDBusMessage)));
    ok &= bus.connect(kMms, kMmsPath, kPlayback, "TrackChange", this, SLOT(onTrack(QDBusMessage)));
    ok &= bus.connect(kMms, kMmsPath, kPlayback, "PlaybackStatusChange", this, SLOT(onStatus(QDBusMessage)));
    ok &= bus.connect(kMms, kMmsPath, kPlayback, "PlaybackPosition", this, SLOT(onPosition(QDBusMessage)));
    ok &= bus.connect(kMms, kMmsPath, kPlayback, "SyncStatusChange", this, SLOT(onSync(QDBusMessage)));
    log(ok ? "listening to mms" : "NOT listening to mms");
    QDBusMessage m = QDBusMessage::createMethodCall(kMms, kMmsPath, kManager, "ListDevices");
    m << 0;  // 0 = connected devices (aarecon)
    QDBusConnection::systemBus().callWithCallback(m, this, SLOT(onDevices(QDBusMessage)));
}

void MediaPlayer::call(const char *method, const QVariantList &args)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kMms, kMmsPath, kPlayback, method);
    m.setArguments(args);
    QDBusConnection::systemBus().send(m);
    log(QString("%1(%2)").arg(method).arg(args.value(0).toString()));
}

// A call whose answer is used or logged: without waiting (nothing here holds the screen), logged as
// "<method>(<first arg>) -> ok" when the answer comes, then `done`.
void MediaPlayer::ask(const char *method, const QVariantList &args, std::function<void(const QDBusMessage &)> done)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kMms, kMmsPath, kPlayback, method);
    m.setArguments(args);
    QDBusPendingCallWatcher *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 3000), this);
    const QString what = QString("%1(%2)").arg(method).arg(args.value(0).toString());
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, what, done]() {
        w->deleteLater();
        QDBusMessage r = w->reply();
        log(what + " -> " + (r.type() == QDBusMessage::ReplyMessage ? QString("ok") : r.errorName() + " " + r.errorMessage()));
        if (done)
            done(r);
    });
}

// ListDevices reply: [(name, uuid, audio device, video device, type, capabilities)] (aarecon)
void MediaPlayer::onDevices(const QDBusMessage &m)
{
    if (m.type() != QDBusMessage::ReplyMessage) {
        log("device list failed: " + m.errorMessage());
        return;
    }
    for (const QVariant &d : plainDBus(m.arguments().value(0)).toList()) {
        QVariantList f = d.toList();
        if (f.size() >= 5)
            addDevice(f[1].toString(), f[4].toInt(), f[0].toString());
    }
}

// DeviceConnected / DeviceReady (uuid, type), ActiveDeviceChanged (uuid, type, audio, video)
void MediaPlayer::onDeviceEvent(const QDBusMessage &m)
{
    QString uuid = m.arguments().value(0).toString();
    int type = m.arguments().value(1).toInt();
    if (type != kUsbType && type != kBtType)
        return;
    if (!devices.contains(uuid)) {  // the name comes with the device list
        QDBusMessage l = QDBusMessage::createMethodCall(kMms, kMmsPath, kManager, "ListDevices");
        l << 0;
        QDBusConnection::systemBus().callWithCallback(l, this, SLOT(onDevices(QDBusMessage)));
    } else if (m.member() == "DeviceReady") {
        announce(uuid);
    }
}

void MediaPlayer::onDeviceGone(const QDBusMessage &m)
{
    QString uuid = m.arguments().value(0).toString();
    if (!devices.contains(uuid))
        return;
    log("gone: " + devices[uuid].name);
    source.setAvailable(uuid == btUuid ? "bt_streaming" : "usb_audio", QString());
    devices.remove(uuid);
    if (uuid == usbUuid) {
        usbUuid.clear();
        usbSync_ = 0;
        if (libraryUuid == uuid) {
            QSqlDatabase::database(kDb, false).close();
            libraryUuid.clear();
        }
    }
    if (uuid == btUuid)
        btUuid.clear();
    emit devicesChanged();
    emit changed();
}

void MediaPlayer::addDevice(const QString &uuid, int type, const QString &name)
{
    if (type != kUsbType && type != kBtType)
        return;
    bool fresh = !devices.contains(uuid);
    devices[uuid] = Device{ name, uuid, type };
    if (type == kUsbType)
        usbUuid = uuid;
    else
        btUuid = uuid;
    if (fresh) {
        log(QString("%1: %2 (%3)").arg(type == kUsbType ? "USB" : "Bluetooth").arg(name).arg(uuid));
        if (type == kUsbType)
            ask("GetSyncStatus", { uuid }, [this, uuid](const QDBusMessage &r) {
                if (uuid != usbUuid)
                    return;  // gone meanwhile
                usbSync_ = r.arguments().value(0).toInt();
                emit devicesChanged();
            });
        announce(uuid);
        readTrack(uuid);
    }
    emit devicesChanged();
}

// The router finds the player's PulseAudio stream by "<process>:<pid>" (mms GetProperty, aarecon).
// Read again each time, without waiting; `then` runs once the source is announced (select(): then the route).
void MediaPlayer::announce(const QString &uuid, std::function<void()> then)
{
    const QString name = uuid == btUuid ? "bt_streaming" : "usb_audio";
    ask("GetProperty", { uuid, QString("Process Name") }, [this, uuid, name, then](const QDBusMessage &p) {
        const QString proc = plainDBus(p.arguments().value(0)).toString();
        ask("GetProperty", { uuid, QString("PID") }, [this, name, proc, then](const QDBusMessage &q) {
            const QString pid = plainDBus(q.arguments().value(0)).toString();
            source.setAvailable(name, proc.isEmpty() ? QString(":") : proc + ":" + pid);
            if (then)
                then();
        });
    });
}

void MediaPlayer::readTrack(const QString &uuid)
{
    // GetMetadata(uuid, 256, 4, <0>, all fields) as the vendor asks for the current track (aarecon)
    QDBusMessage m = QDBusMessage::createMethodCall(kMms, kMmsPath, kPlayback, "GetMetadata");
    // the track variant must be 'u' for request types 0, 1 and 4 (mms answers InvalidArgument to 'i', radiorec)
    m << uuid << kAudio << 4 << QVariant::fromValue(QDBusVariant(0u)) << QVariant::fromValue(Q_UINT64_C(0xffffffffffffffff));
    QDBusConnection::systemBus().callWithCallback(m, this, SLOT(onMetadata(QDBusMessage)));
}

QString MediaPlayer::device() const
{
    if (route.source() == 48 && !usbUuid.isEmpty())
        return "usb";
    if (route.source() == 50 && !btUuid.isEmpty())
        return "bt";
    return chosen == "usb" && !usbUuid.isEmpty() ? "usb" : chosen == "bt" && !btUuid.isEmpty() ? "bt" : "";
}

QString MediaPlayer::activeUuid() const
{
    QString d = device();
    return d == "usb" ? usbUuid : d == "bt" ? btUuid : QString();
}

void MediaPlayer::select(const QString &kind)
{
    chosen = kind;
    if (kind == "usb" && !usbUuid.isEmpty())
        announce(usbUuid, [this]() { route.select(48); });  // the router finds our stream by what we announced
    else if (kind == "bt" && !btUuid.isEmpty())
        announce(btUuid, [this]() { route.select(50); });
    readTrack(activeUuid());
    emit changed();
}

// The router switches us on (1) or off (2): start or pause the player, as the vendor app did.
void MediaPlayer::onSourceState(const QString &name, int state)
{
    QString uuid = name == "usb_audio" ? usbUuid : name == "bt_streaming" ? btUuid : QString();
    if (uuid.isEmpty())
        return;
    call(state == 1 ? "Play" : "Pause", { uuid, kAudio });
}

// When our source is the one the router plays, pause and play go through it, as the vendor app does (radiorec): the
// router then switches our source to state 3 / 1 and onSourceState pauses or starts mms.
bool MediaPlayer::routed() const
{
    return (device() == "usb" && route.source() == 48) || (device() == "bt" && route.source() == 50);
}

void MediaPlayer::play()
{
    if (routed() && route.paused())
        route.resume();
    else
        call("Play", { activeUuid(), kAudio });
}

void MediaPlayer::pause()
{
    if (routed())
        route.pause();
    else
        call("Pause", { activeUuid(), kAudio });
}
void MediaPlayer::next() { call("NextTrack", { activeUuid(), kAudio }); }
void MediaPlayer::previous() { call("PrevTrack", { activeUuid(), kAudio }); }
void MediaPlayer::seekTo(int ms) { call("SetPosition", { activeUuid(), qMax(0, ms) }); }

// mms modes (libcas-mms.so tables, mms handlers; notes/media-recording-results.md): 0 = not supported (refused).
// Random 1 off, 2 the list, 3 albums, 4 all; repeat 1 off, 2 one, 3 the list, 4 all (USB refuses 4).
// The playback status reports them back (onStatus).
void MediaPlayer::toggleShuffle()
{
    ask("SetRandom", { activeUuid(), kAudio, shuffle_ ? 1 : 2 });
}

void MediaPlayer::cycleRepeat()
{
    ask("SetRepeat", { activeUuid(), kAudio, repeat_ == 1 ? 3 : repeat_ == 3 ? 2 : 1 });  // off -> list -> one
}

// TrackChange(uuid, content type, [(field, value)])
void MediaPlayer::onTrack(const QDBusMessage &m)
{
    if (m.arguments().value(0).toString() != activeUuid() && !activeUuid().isEmpty())
        return;
    QVariantMap mm;
    for (const QVariant &f : plainDBus(m.arguments().value(2)).toList())
        mm.insert(f.toList().value(0).toString(), f.toList().value(1));
    meta = mm;
    log(QString("track: %1 - %2").arg(artist()).arg(title()));
    requestArtwork(m.arguments().value(0).toString());
    emit changed();
}

void MediaPlayer::onMetadata(const QDBusMessage &m)
{
    if (m.type() != QDBusMessage::ReplyMessage)
        return;
    QVariantMap mm;
    for (const QVariant &f : plainDBus(m.arguments().value(0)).toList())
        mm.insert(f.toList().value(0).toString(), f.toList().value(1));
    if (!mm.isEmpty()) {
        meta = mm;
        requestArtwork(activeUuid());
        emit changed();
    }
}

// GetArtwork(uuid, 256, image type 21, request 4 = current, <u 0>) -> (s path, u, i). Phones give no artwork.
// shortcut: 21/4 for USB is from the mms handlers (the vendor used 21/2 for Android Auto, 0/4 for iPod); a run with a
// tagged music stick confirms it.
void MediaPlayer::requestArtwork(const QString &uuid)
{
    if (uuid.isEmpty() || uuid == btUuid)
        return;
    QDBusMessage a = QDBusMessage::createMethodCall(kMms, kMmsPath, kPlayback, "GetArtwork");
    a << uuid << kAudio << 21 << 4 << QVariant::fromValue(QDBusVariant(0u));
    QDBusConnection::systemBus().callWithCallback(a, this, SLOT(onArtwork(QDBusMessage)));
}

void MediaPlayer::onArtwork(const QDBusMessage &m)
{
    QString path = m.type() == QDBusMessage::ReplyMessage ? plainDBus(m.arguments().value(0)).toList().value(0).toString()
                                                          : QString();
    if (path.isEmpty() && m.type() == QDBusMessage::ReplyMessage)
        path = m.arguments().value(0).toString();
    cover_ = !path.isEmpty() && QFile::exists(path) ? QUrl::fromLocalFile(path).toString() : QString();
    emit changed();
}

// PlaybackStatusChange(uuid, content type, (state, random, repeat, equalizer, scan, active)): state 1 playing,
// 2 paused, 3 stopped (radiorec)
void MediaPlayer::onStatus(const QDBusMessage &m)
{
    QString uuid = m.arguments().value(0).toString();
    if (uuid != activeUuid())
        return;
    QVariantList f = plainDBus(m.arguments().value(2)).toList();
    bool on = f.value(0).toInt() == 1;
    bool shuffle = f.value(1).toInt() > 1;
    int repeat = f.value(2).toInt() > 0 ? f.value(2).toInt() : 1;
    if (on != playing_ || shuffle != shuffle_ || repeat != repeat_) {
        playing_ = on;
        shuffle_ = shuffle;
        repeat_ = repeat;
        emit changed();
    }
}

void MediaPlayer::onPosition(const QDBusMessage &m)
{
    if (m.arguments().value(0).toString() != activeUuid())
        return;
    position_ = int(m.arguments().value(1).toUInt());
    emit positionChanged();
}

// SyncStatusChange(uuid, state): 11 files indexed, 14 metadata, 20 done (EMmsSyncState)
void MediaPlayer::onSync(const QDBusMessage &m)
{
    if (m.arguments().value(0).toString() != usbUuid)
        return;
    usbSync_ = m.arguments().value(1).toInt();
    emit devicesChanged();
}

// ------------------------------------------------------------------------------------------------------ library
bool MediaPlayer::openLibrary()
{
    if (usbUuid.isEmpty())
        return false;
    if (libraryUuid == usbUuid && QSqlDatabase::database(kDb, false).isOpen())
        return true;
    QString dir = qEnvironmentVariableIsSet("NACHMI_MMS_DIR") ? QString(qgetenv("NACHMI_MMS_DIR")) : QString("/var/lib/mms");
    QSqlDatabase db = QSqlDatabase::contains(kDb) ? QSqlDatabase::database(kDb, false) : QSqlDatabase::addDatabase("QSQLITE", kDb);
    db.close();
    db.setDatabaseName(dir + "/" + usbUuid + ".db");
    db.setConnectOptions("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=200");  // mms owns it and writes while it indexes;
    // a locked database fails a browse after 0.2 s instead of freezing the screen for 5 s
    if (!db.open()) {
        log("library " + db.databaseName() + ": " + db.lastError().text());
        return false;
    }
    libraryUuid = usbUuid;
    log("library " + db.databaseName() + " open");
    return true;
}

static QString minutes(int ms)
{
    int s = ms / 1000;
    return ms > 0 ? QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0')) : QString();
}

// Tables and columns checked on the car's databases (notes/media-recording-results.md): audio_combine_view (track_id,
// title, artist, album, track_duration ms, track_number), basic_track_data (class 128 directory entries, 256 audio,
// 512 video, 1024 image, 2048 playlist), directorys. Ids are 32-bit FNV hashes of the path, beyond int32.
// shortcut: the vendor sorts with mms's own ICU collation (ovipSorting), which plain SQLite lacks; NOCASE instead.
QVariantList MediaPlayer::browse(const QString &view, const QString &key)
{
    QVariantList rows;
    if (!openLibrary())
        return rows;
    QSqlDatabase db = QSqlDatabase::database(kDb);
    QSqlQuery q(db);
    q.setForwardOnly(true);  // read once front to back: no second copy of every row
    QString tracks = "SELECT track_id, title, artist, album, track_duration, track_number FROM audio_combine_view ";
    if (view == "artists")
        q.prepare("SELECT artist, COUNT(DISTINCT album) FROM audio_combine_view WHERE artist <> '' GROUP BY artist ORDER BY artist COLLATE NOCASE");
    else if (view == "albums")
        q.prepare("SELECT album, artist, COUNT(*) FROM audio_combine_view WHERE album <> '' GROUP BY album ORDER BY album COLLATE NOCASE");
    else if (view == "artist")
        q.prepare("SELECT album, artist, COUNT(*) FROM audio_combine_view WHERE artist = ? GROUP BY album ORDER BY album COLLATE NOCASE");
    else if (view == "album")
        q.prepare(tracks + "WHERE album = ? ORDER BY track_number, title COLLATE NOCASE");
    else if (view == "songs")
        q.prepare(tracks + "ORDER BY title COLLATE NOCASE");
    else if (view == "folders")
        q.prepare("SELECT d.directory_id, d.directory, COUNT(*) FROM basic_track_data b JOIN directorys d ON d.directory_id = b.directory_id "
                  "WHERE b.class & 256 GROUP BY d.directory_id ORDER BY d.directory COLLATE NOCASE");
    else if (view == "folder")
        q.prepare("SELECT b.track_id, COALESCE(NULLIF(a.title, ''), b.filename), '', '', a.track_duration, a.track_number "
                  "FROM basic_track_data b JOIN audio_data a ON a.track_id = b.track_id WHERE b.directory_id = ? AND b.class & 256 "
                  "ORDER BY b.filename COLLATE NOCASE");
    else
        return rows;
    if (view == "artist" || view == "album" || view == "folder")
        q.addBindValue(key);
    if (!q.exec()) {
        log(QString("browse %1: %2").arg(view).arg(q.lastError().text()));
        return rows;
    }
    while (q.next()) {
        QVariantMap r;
        if (view == "artists") {
            r["kind"] = "artist"; r["title"] = q.value(0); r["key"] = q.value(0);
            r["sub"] = QString("%1 album%2").arg(q.value(1).toInt()).arg(q.value(1).toInt() == 1 ? "" : "s");
        } else if (view == "albums" || view == "artist") {
            r["kind"] = "album"; r["title"] = q.value(0); r["key"] = q.value(0);
            r["sub"] = QString("%1 · %2 songs").arg(q.value(1).toString()).arg(q.value(2).toInt());
        } else if (view == "folders") {
            QString dir = q.value(1).toString();
            r["kind"] = "folder"; r["key"] = q.value(0).toString(); r["title"] = dir.section('/', -1, -1, QString::SectionSkipEmpty);
            r["sub"] = QString("%1 · %2 files").arg(dir).arg(q.value(2).toInt());
        } else {
            r["kind"] = "track"; r["trackId"] = q.value(0).toString(); r["title"] = q.value(1);
            r["sub"] = view == "album" || view == "folder" ? QString() : q.value(2).toString();
            r["number"] = q.value(5).toInt();
            r["duration"] = minutes(q.value(4).toInt());
        }
        rows << r;
    }
    return rows;
}

// SelectTrack request type 2 takes the track id as 't' (mms handlers; type 0 is an index into the current list).
// shortcut: next/previous then follow mms's current track list, not the list shown; the vendor's way (SelectCategory
// + index?) needs a run with a tagged music stick.
bool MediaPlayer::playTrack(const QString &trackId)
{
    if (usbUuid.isEmpty())
        return false;
    if (device() != "usb")
        select("usb");
    // without waiting: true = asked; a refusal comes as trackRefused()
    ask("SelectTrack", { usbUuid, kAudio, 2, QVariant::fromValue(QDBusVariant(QVariant::fromValue(trackId.toULongLong()))), 0, true },
        [this](const QDBusMessage &r) {
            if (r.type() != QDBusMessage::ReplyMessage)
                emit trackRefused();
        });
    return true;
}
