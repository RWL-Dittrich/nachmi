// USB sticks and Bluetooth phones through the car's media service mms (Cinemo), which keeps running next to our
// HMI and does the playing, indexing and AVRCP (notes/media-stack.md). What the stopped vendor media app did, we do:
// serve the audio source the car's router asks to switch on (com.contiautomotive.IAudioSource.media), tell it which
// sources are available, ask for the route (AudioRoute 48 USB / 50 Bluetooth) and start/pause mms when the router
// switches us. The stick's library is read from mms's own SQLite database (read-only; NACHMI_MMS_DIR overrides
// /var/lib/mms).
// QML (`player`): usb (stick name, "" none), usbSync (0-20, browsing works from 11), bluetooth (phone name),
// device ("usb", "bt", ""), title, artist, album, duration, position (ms), playing, cover (url), shuffle, repeat
// (mms values: 1 off, 2 one, 3 the list); select("usb"/"bt"), play(), pause(), next(), previous(), seekTo(ms), toggleShuffle(),
// cycleRepeat(), browse(view, key) -> rows {kind, title, sub, key, trackId, duration}, playTrack(trackId).
#pragma once
#include <functional>
#include "../common/AudioSource.h"
#include <QtCore/qhash.h>
#include <QtCore/qobject.h>
#include <QtCore/qtimer.h>
#include <QtCore/qvariant.h>
#include <QtDBus/qdbusmessage.h>

class AudioRoute;

// The vendor media app's audio source (aarecon): names as in /etc/audiomanager/avPulseAudioRoutingCfg.xml; info
// "<player process>:<pid>" lets the router find the player's PulseAudio stream.
class MediaAudioSource : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.genivi.audiomanager.IAudioSource")
public:
    MediaAudioSource();
    void setAvailable(const QString &name, const QString &info);  // empty info: not available

public slots:
    QList<AudioSourceData> GetSources(int &result);
    int AsyncSetSourceState(uint requestID, const QString &sourceID, int sourceState);

signals:
    void SourceAvailabilityStatus(const AudioSourceData &source);
    void AckSetSourceState(uint requestID, int result);
    void stateRequested(const QString &name, int state);  // for MediaPlayer: 1 on, 2 off

private:
    AudioSourceData entry(const QString &name) const;
    QHash<QString, QString> infos;  // available sources -> info
};

class MediaPlayer : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString usb READ usb NOTIFY devicesChanged)
    Q_PROPERTY(int usbSync READ usbSync NOTIFY devicesChanged)
    Q_PROPERTY(QString bluetooth READ bluetooth NOTIFY devicesChanged)
    Q_PROPERTY(QString device READ device NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString artist READ artist NOTIFY changed)
    Q_PROPERTY(QString album READ album NOTIFY changed)
    Q_PROPERTY(int duration READ duration NOTIFY changed)
    Q_PROPERTY(int position READ position NOTIFY positionChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
    Q_PROPERTY(QString cover READ cover NOTIFY changed)
    Q_PROPERTY(bool shuffle READ shuffle NOTIFY changed)
    Q_PROPERTY(int repeat READ repeat NOTIFY changed)
public:
    explicit MediaPlayer(AudioRoute &route);
    QString usb() const { return devices.value(usbUuid).name; }
    int usbSync() const { return usbSync_; }
    QString bluetooth() const { return devices.value(btUuid).name; }
    QString device() const;
    QString title() const { return meta.value("Title").toString(); }
    QString artist() const { return meta.value("Artist").toString(); }
    QString album() const { return meta.value("Album").toString(); }
    int duration() const { return meta.value("Track Duration").toInt(); }
    int position() const { return position_; }
    bool playing() const { return playing_; }
    QString cover() const { return cover_; }
    bool shuffle() const { return shuffle_; }
    int repeat() const { return repeat_; }

    Q_INVOKABLE void start();  // after the startup screen (main.qml)
    Q_INVOKABLE void select(const QString &kind);
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void seekTo(int ms);
    Q_INVOKABLE void toggleShuffle();
    Q_INVOKABLE void cycleRepeat();
    // view: "folders", "artists", "albums", "songs", "folder" (key = directory id), "artist" (key = name),
    // "album" (key = name)
    Q_INVOKABLE QVariantList browse(const QString &view, const QString &key = QString());
    Q_INVOKABLE bool playTrack(const QString &trackId);

signals:
    void devicesChanged();
    void changed();
    void positionChanged();
    void trackRefused();  // playTrack(): mms refused the song

public slots:
    void onDevices(const QDBusMessage &m);
    void onDeviceEvent(const QDBusMessage &m);
    void onDeviceGone(const QDBusMessage &m);
    void onTrack(const QDBusMessage &m);
    void onStatus(const QDBusMessage &m);
    void onPosition(const QDBusMessage &m);
    void onSync(const QDBusMessage &m);
    void onMetadata(const QDBusMessage &m);
    void onArtwork(const QDBusMessage &m);
    void onSourceState(const QString &name, int state);

private:
    struct Device { QString name, uuid; int type; };
    QString activeUuid() const;
    bool routed() const;
    void call(const char *method, const QVariantList &args);  // sent, no answer awaited
    void ask(const char *method, const QVariantList &args, std::function<void(const QDBusMessage &)> done = nullptr);
    void addDevice(const QString &uuid, int type, const QString &name);
    void announce(const QString &uuid, std::function<void()> then = nullptr);
    void readTrack(const QString &uuid);
    void requestArtwork(const QString &uuid);
    bool openLibrary();

    AudioRoute &route;
    MediaAudioSource source;
    QHash<QString, Device> devices;
    QString usbUuid, btUuid, chosen;  // chosen: the device the user picked last ("usb"/"bt")
    int usbSync_ = 0;
    QVariantMap meta;
    int position_ = 0;
    bool playing_ = false, shuffle_ = false;
    int repeat_ = 1;
    QString cover_;
    QString libraryUuid;  // the database open now
};
