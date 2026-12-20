// Phone projection on our screen (ADR-0011): which projection is shown, and where. Its size is the owner's choice
// (design SettingsDisplay, `size`): "left" right of our left column (1632x720, the default), "both" between the
// columns (1344x720) or "full" (1920x720); areaX / areaWidth say where the shown one is. The vendor Android Auto
// daemon (fallback) keeps "left". QML (`projection`): shown, size, areaX, areaWidth,
// androidAuto ("", "connecting", "connected"), carPlay (connected), show() (Home tile), hide() (Home button),
// and what the phone plays: title, artist, album, cover (url or ""), playing, position and duration (ms; 0 unknown).
// Sources (vendor Android Auto, vendor CarPlay, later our own nachmi-aa) implement ProjectionSource; the screen asks
// them in order, the first connected one is shown.
#pragma once
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>

class IviShell;

// One phone projection behind a vendor daemon (or ours). show/hide may be asked when nothing is connected.
class ProjectionSource {
public:
    virtual ~ProjectionSource() {}
    virtual void start() = 0;  // talk to its daemon from now on
    virtual bool connected() const = 0;
    virtual void show() = 0;
    virtual void hide() = 0;
    // Car off (PowerState): end the session so the phone drops back to its own UI, and connect none until car on.
    virtual void setCarOn(bool on) = 0;
    // The picture's width (1632, 1344, 1920) from the next session; a running session with another width reconnects.
    virtual void setWidth(int) {}
};

// What the phone plays, from its source (OwnAndroidAuto: nachmi-aa's media file; VendorCarPlay: mms).
struct NowPlaying {
    QString title, artist, album, cover;
    bool playing = false;
    int position = 0, duration = 0;  // ms
    bool operator==(const NowPlaying &o) const
    {
        return title == o.title && artist == o.artist && album == o.album && cover == o.cover && playing == o.playing
               && position == o.position && duration == o.duration;
    }
};

class ProjectionScreen : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool shown READ shown NOTIFY changed)
    Q_PROPERTY(QString androidAuto READ androidAuto NOTIFY changed)
    Q_PROPERTY(bool carPlay READ carPlay NOTIFY changed)
    Q_PROPERTY(QString size READ size WRITE setSize NOTIFY sizeChanged)
    Q_PROPERTY(int areaX READ areaX NOTIFY changed)
    Q_PROPERTY(int areaWidth READ areaWidth NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY nowPlayingChanged)
    Q_PROPERTY(QString artist READ artist NOTIFY nowPlayingChanged)
    Q_PROPERTY(QString album READ album NOTIFY nowPlayingChanged)
    Q_PROPERTY(QString cover READ cover NOTIFY nowPlayingChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY nowPlayingChanged)
    Q_PROPERTY(int position READ position NOTIFY nowPlayingChanged)
    Q_PROPERTY(int duration READ duration NOTIFY nowPlayingChanged)
public:
    static const int kColumnWidth = 288;  // Theme.columnWidth
    static const char kAaSurface[];
    static const char kOwnAaSurface[];  // nachmi-aa (OwnAndroidAuto)
    static const char kCpSurface[];

    explicit ProjectionScreen(IviShell &shell);
    void addSource(ProjectionSource *source) { sources << source; }

    bool shown() const { return shownSurface_ != 0; }
    QString androidAuto() const { return androidAuto_; }
    bool carPlay() const { return carPlay_; }
    QString title() const { return np.title; }
    QString artist() const { return np.artist; }
    QString album() const { return np.album; }
    QString cover() const { return np.cover; }
    bool playing() const { return np.playing; }
    int position() const { return np.position; }
    int duration() const { return np.duration; }
    // the surface shown now (kAaSurface / kCpSurface), else 0
    const char *shownSurface() const { return shownSurface_; }
    // the surface asked to show while the reverse camera has the screen (shown when it ends), else 0
    const char *waitingSurface() const { return waiting_; }
    QString size() const { return size_; }
    void setSize(const QString &s);  // "left", "both" or "full"; anything else is ignored
    int width() const { return size_ == "both" ? 1344 : size_ == "full" ? 1920 : 1920 - kColumnWidth; }
    // where the shown projection's picture lies (the vendor Android Auto daemon: always beside the left column)
    bool vendorAa() const;
    int areaX() const { return size_ == "full" && !vendorAa() ? 0 : kColumnWidth; }
    int areaWidth() const { return vendorAa() ? 1920 - kColumnWidth : width(); }
    // Touches at screen x go to the shown projection's surface, not to us.
    bool covers(double x) const { return shown() && !behind_ && x >= areaX() && x < areaX() + areaWidth(); }

    // After the startup screen (main.qml): every source starts talking to its daemon.
    Q_INVOKABLE void startSources();
    void setCarOn(bool on);
    Q_INVOKABLE void show();
    Q_INVOKABLE void hide();
    // The volume drawer (main.qml): the shown picture goes under our window, which is see-through there, so the
    // drawer draws over it and gets the touches; the phone keeps drawing. false puts it back on top.
    Q_INVOKABLE void setBehind(bool on);
    // The reverse camera has the screen (main.cpp: ReverseCamera::shown): nothing is shown over it. A projection that
    // asks meanwhile (a phone that connects while reversing came over the camera, car 2026-11-10) shows when it ends.
    void setCameraShown(bool on);

    // for the sources
    void place(const char *surface, bool shown);
    void setAndroidAuto(const QString &state);
    void setCarPlay(bool connected);
    // CarPlay's picture width (VendorCarPlay: ours once the daemon took it, else the vendor's 1280)
    void setCarPlayWidth(int w) { cpWidth = w; }
    // NowPlaying() when the phone is gone; logs each new song as "projection: now playing: <artist> - <title>"
    void setNowPlaying(const NowPlaying &n);

signals:
    void changed();
    void nowPlayingChanged();
    void sizeChanged();

private:
    IviShell &shell;
    QList<ProjectionSource *> sources;
    const char *shownSurface_ = 0;
    bool camera_ = false;
    const char *waiting_ = 0;  // asked to show while the camera had the screen
    bool behind_ = false;
    QString androidAuto_;
    bool carPlay_ = false;
    int cpWidth = 1280;
    QString size_ = "left";
    bool started = false;
    NowPlaying np;
};
