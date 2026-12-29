#include "OwnAndroidAuto.h"
#include "../common/Log.h"
#include "../shell/IviShell.h"
#include <QtCore/qfile.h>
#include <QtCore/qhash.h>
#include <QtCore/qurl.h>
#include <fcntl.h>
#include <unistd.h>

static void log(const QString &s) { logLine("nachmi-aa", s); }

static QString mediaPath()
{
    return qEnvironmentVariableIsSet("NACHMI_AA_MEDIA") ? QString::fromLocal8Bit(qgetenv("NACHMI_AA_MEDIA"))
                                                        : QString("/tmp/nachmi-aa-media");
}

// state=playing|paused|stopped, song, artist, album, duration and position (s), art (a counter, 0 = no cover)
NowPlaying OwnAndroidAuto::parseMedia(const QByteArray &text, const QString &artPath)
{
    QHash<QByteArray, QString> v;
    for (const QByteArray &line : text.split('\n')) {
        int eq = line.indexOf('=');
        if (eq > 0)
            v.insert(line.left(eq), QString::fromUtf8(line.mid(eq + 1)));
    }
    NowPlaying n;
    n.title = v.value("song");
    n.artist = v.value("artist");
    n.album = v.value("album");
    n.playing = v.value("state") == "playing";
    n.position = v.value("position").toInt() * 1000;
    n.duration = v.value("duration").toInt() * 1000;
    if (v.value("art").toInt() > 0)  // the counter in the url makes QML load a new cover
        n.cover = QUrl::fromLocalFile(artPath).toString() + "?" + v.value("art");
    return n;
}

OwnAndroidAuto::OwnAndroidAuto(ProjectionScreen &screen, IviShell &shell, AapAudio &audio)
    : screen(screen), audio(audio)
{
    carOff.setSingleShot(true);
    carOff.setInterval(1000);
    connect(&carOff, &QTimer::timeout, this, [this]() { sendKey("quit"); });
    connect(&shell, &IviShell::surfaceRegistered, this, [this](const QString &name) {
        if (name != ProjectionScreen::kOwnAaSurface)
            return;
        up = true;
        if (started)
            appeared();
    });
    connect(&shell, &IviShell::surfaceDeregistered, this, [this](const QString &name) {
        if (name != ProjectionScreen::kOwnAaSurface || !up)
            return;
        log("session ended");
        hide();
        up = false;
        this->audio.sessionEnded();
        this->screen.setAndroidAuto(QString());
        QFile::remove(mediaPath());  // nachmi-aa removes it too, unless it died
        readMedia();
    });
    connect(&mediaPoll, &QTimer::timeout, this, &OwnAndroidAuto::readMedia);

    NowPlaying t = parseMedia("state=playing\nsong=A=B\nartist=C\nduration=200\nposition=3\nart=2\n", "/tmp/x-art");
    bool ok = t.title == "A=B" && t.artist == "C" && t.playing && t.position == 3000 && t.duration == 200000
              && t.cover == "file:///tmp/x-art?2" && parseMedia("", "x") == NowPlaying();
    log(ok ? "media self-check ok" : "media self-check FAILED");
}

// shortcut: polled once a second (a stat and a read of under 1 KB); watch it if that ever shows in the CPU time
void OwnAndroidAuto::readMedia()
{
    QFile f(mediaPath());
    QByteArray text = f.open(QIODevice::ReadOnly) ? f.read(64 * 1024) : QByteArray();
    if (text == lastMedia)
        return;
    lastMedia = text;
    screen.setNowPlaying(parseMedia(text, mediaPath() + "-art"));
}

// After the startup screen: a session that began during it shows now.
void OwnAndroidAuto::start()
{
    started = true;
    mediaPoll.start(1000);
    if (up)
        appeared();
}

void OwnAndroidAuto::setClusterView(int view)
{
    if (view == clusterView)
        return;
    clusterView = view;
    log(QString("cluster view %1").arg(view));
    sendKey(QByteArray("cluster-view ").append(QByteArray::number(view)).constData());
}

void OwnAndroidAuto::setClusterPicture(int picture)
{
    if (picture == clusterPicture)
        return;
    clusterPicture = picture;
    sendKey(QByteArray("cluster-picture ").append(QByteArray::number(picture)).constData());
}

void OwnAndroidAuto::appeared()
{
    log("session started");
    if (clusterView >= 0)  // nachmi-aa may have restarted since
        sendKey(QByteArray("cluster-view ").append(QByteArray::number(clusterView)).constData());
    if (clusterPicture != 0)
        sendKey(QByteArray("cluster-picture ").append(QByteArray::number(clusterPicture)).constData());
    screen.setAndroidAuto("connected");
    audio.sessionStarted();
    audio.routeMedia();
    show();
}

void OwnAndroidAuto::show()
{
    if (up && !screen.shown()) {
        screen.place(ProjectionScreen::kOwnAaSurface, true);
        sendKey("show");  // the phone draws again (it stopped on hide)
    }
}

void OwnAndroidAuto::setCarOn(bool on)
{
    if (!on)
        carOff.start();
    else if (carOff.isActive())
        carOff.stop();  // the boot's off/on blip: nachmi-aa never went idle
    else
        sendKey("resume");
}

void OwnAndroidAuto::sendKey(const char *word)
{
    static const QByteArray path = qEnvironmentVariableIsSet("NACHMI_AA_KEYS") ? qgetenv("NACHMI_AA_KEYS")
                                                                                : QByteArray("/tmp/nachmi-aa-keys");
    int fd = ::open(path.constData(), O_WRONLY | O_NONBLOCK);  // fails at once when nachmi-aa does not read it
    bool ok = fd >= 0 && ::write(fd, (QByteArray(word) + '\n').constData(), qstrlen(word) + 1) > 0;
    if (fd >= 0)
        ::close(fd);
    log(QString("key %1 to the phone%2").arg(word).arg(ok ? "" : ": nachmi-aa not listening"));
}

void OwnAndroidAuto::hide()
{
    if (screen.shownSurface() == ProjectionScreen::kOwnAaSurface) {
        screen.place(ProjectionScreen::kOwnAaSurface, false);
        if (up)
            sendKey("hide");  // the phone stops drawing while nobody sees it
    }
}
