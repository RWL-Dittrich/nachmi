// Android Auto through our own nachmi-aa (tools-src/nachmi-aa, notes/openauto.md) instead of the vendor daemon:
// nachmi.cmd runs it when the stick has nachmi/aa/nachmi-aa. It draws the phone's picture into its own surface
// NACHMI_AA, which exists exactly while a session runs: that surface is our only sign of it. Shown at once when it
// appears (the phone asks for the screen at the start of a session, as with the vendor daemon), placed 1:1 right
// of our column; Home hides it, our tile shows it again.
// Audio: nachmi-aa plays to ALSA itself; we route Android Auto's media to the speakers for the whole session.
// shortcut: routed at the session start, not when the phone takes audio focus (nachmi-aa does not tell us); the
// radio stays muted while a phone is connected. Add a channel to nachmi-aa for focus when that matters.
// shortcut: hiding does not tell the phone (it keeps sending video); add a channel to nachmi-aa for video focus
// when Android Auto should know (e.g. to pause navigation guidance on screen).
// Now playing: nachmi-aa writes what the phone plays to /tmp/nachmi-aa-media (NACHMI_AA_MEDIA; key=value lines, the
// cover beside it as <file>-art), read once a second; the session's end removes it.
#pragma once
#include "AapAudio.h"
#include "ProjectionScreen.h"
#include <QtCore/qobject.h>
#include <QtCore/qtimer.h>

class OwnAndroidAuto : public QObject, public ProjectionSource {
    Q_OBJECT
public:
    OwnAndroidAuto(ProjectionScreen &screen, IviShell &shell, AapAudio &audio);
    void start() override;

    bool connected() const override { return up; }
    void show() override;
    void hide() override;
    // nachmi-aa's "quit" (ByeByeRequest to the phone, then it waits for no phone) and "resume" (waits again).
    // "quit" only once the car has stayed off for 1 s: every boot reads off, then on 0.1 s later (car 2026-11-09
    // 17:55), and that quit/resume pair 2 ms apart came right before Android Auto never connected. Back on in time: nothing sent.
    void setCarOn(bool on) override;
    void setWidth(int w) override { sendKey(QByteArray("size ").append(QByteArray::number(w)).constData()); }
    // A steering-wheel key for the phone (nachmi-aa reads them from a FIFO): next, previous, playpause, call.
    void sendKey(const char *word);
    // The instrument cluster's view (signal 774: 0 no map, 1 full map, 2 pop-up, 3 window), for nachmi-aa's map on the
    // cluster (tools-src/nachmi-aa/src/ClusterPipe.h): sent on a change and again when a session starts.
    void setClusterView(int view);
    enum { kClusterViewId = 774 };
    // What goes on the cluster (ClusterDiag): 0 the phone's map, 1 nachmi-aa's test pattern, 2 nothing; sent on a
    // change and again when a session starts (a restarted nachmi-aa starts at 0)
    void setClusterPicture(int picture);

    // nachmi-aa's media file -> NowPlaying (pure; self-checked at start)
    static NowPlaying parseMedia(const QByteArray &text, const QString &artPath);

private:
    void appeared();
    void readMedia();

    ProjectionScreen &screen;
    AapAudio &audio;
    bool started = false;
    bool up = false;  // the NACHMI_AA surface exists
    QTimer mediaPoll;
    QTimer carOff;  // pending "quit" (setCarOn)
    QByteArray lastMedia;
    int clusterView = -1;
    int clusterPicture = 0;
};
