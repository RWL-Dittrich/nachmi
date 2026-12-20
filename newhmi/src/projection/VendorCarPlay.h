// CarPlay through the vendor daemon (notes/projection.md "CarPlay"). Not recorded yet (no iPhone); taken from the
// vendor's libCarPlayAL.so. The vendor connects as soon as the CarPlay daemon (cedc, conn_DigitalIPodOut, keeps
// running next to our HMI) reports a device available (CCarPlayConnectionManager::sltNewDeviceAvailabilityState).
// Who has the screen follows Apple's modes: modesChanged lists (resource, owner), main screen = resource 1, owner
// 1 = phone, 2 = car (CCarPlayVideoManager::sltModesChanged): our window follows it. The video is a second,
// separate exchange: the daemon reports newVideoStatus (1 the phone's video starts, 2 it stopped) and waits 5 s for
// setVideoActivationState(dev, 1 approve / 2 refuse, window); without an answer the video fails. The vendor answers
// every status (CCarPlayResourceManager::sltNewVideoStatus / approveVideo), and so do we, whatever our window does.
// Our Home tile and Home button ask for the screen with changeModesRequest.
// Audio (notes/carplay-audio.md, from libCarPlayAL; aarecon has the source names): we serve the vendor app's
// sources /audio/source/dipo and sinks /audio/sink/dipo; when the phone starts media (newAudioStatus) we route
// SRC_DIPO_MEDIA 35 -> 1 and, once the router turns dipo_media on, tell the daemon which ALSA device to play on
// (setAudioActivationState); navigation prompts (stream 2) the same way on 34 -> 12. The daemon plays the PCM itself.
// Calls, FaceTime and Siri (types 4/7/5) go 36/37/38 -> 3 with their microphone 17/20/21 -> 44, through hfc's
// echo-cancelling synchroloop ports, which hfc opens on a request in /tmp/HFCWritePipe; the ring tone (type 2) 8 -> 1.
// shortcut: never seen on the car (no CarPlay call recorded); losing main audio to the radio does not tell the phone
// (vendor: changeModesRequest); the default stream (type 1, 90 -> 1, 91 -> 47) is not routed; call the iPhone in a run.
// Now playing: the iPhone is also an mms device (ipod-player, iAP2) with the daemon's device id ("ipod_<serial>", car
// 2026-11-01); its Playback signals and GetMetadata / GetArtwork (image 0, request 4: the vendor's for iPod) as for USB.
// shortcut: from the firmware only (ipod-player's CarPlay media functions default to all, nowplay included); the
// car's first CarPlay run with music shows whether mms sends it (log "projection: now playing").
#pragma once
#include <functional>
#include "AapAudio.h"
#include "ProjectionScreen.h"
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qobject.h>
#include <QtDBus/qdbusmessage.h>

class QDBusServiceWatcher;

class VendorCarPlay : public QObject, public ProjectionSource {
    Q_OBJECT
public:
    explicit VendorCarPlay(ProjectionScreen &screen);
    // Talks to the daemon once it is on the bus.
    void start() override;

    bool connected() const override { return !device.isEmpty(); }
    // False while a session is on or being connected: the car's Bluetooth is then off (main.cpp), as the vendor app
    // had it (newBTPermissionState -> Manager.Disable). An iPhone on wired CarPlay and on Bluetooth at once had every
    // call twice, both taking the microphone (car 2026-11-13: hfc ack 0, the CarPlay microphone off mid-call).
    // Also while a connect is due (the car on, an iPhone announced, not given up on), so Bluetooth is not woken for
    // the two seconds before it.
    bool bluetoothAllowed() const { return device.isEmpty() && !connecting && availableDev.isEmpty(); }
    // Our tile: give the main screen to the phone (untake); it answers with modesChanged (owner 1), which shows it.
    void show() override;
    // Home: take the main screen back for the car, and hide at once (the phone confirms with modesChanged owner 2).
    void hide() override;
    void setCarOn(bool on) override;
    void setWidth(int w) override;
    // The car's day/night (SensorReader): System.setDayNightState(1 day / 2 night), now and when the daemon comes.
    void setNight(bool night);
    // Car data (CarDataFeed, once a second; notes/projection-vehicle-data.md §4). The NMEA sentences go to the daemon
    // (System.setGPSLocationData) while the iPhone asks for location (newLocationUpdateState). The vehicle status
    // goes to mms (Resourceshare.SetVehicleInfo) while the iPhone asks for it (VehicleUpdatesStatusChange), on a
    // change; invalid = unknown, left out.
    void setLocation(const QByteArray &gga, const QByteArray &rmc);
    void setVehicleInfo(const QVariant &outsideTemp, const QVariant &range, const QVariant &rangeWarning);

public slots:
    void onActivationState(const QDBusMessage &m);
    void onAvailability(const QDBusMessage &m);
    void onConnectionState(const QDBusMessage &m);
    void onModesChanged(const QDBusMessage &m);
    void onVideoStatus(const QDBusMessage &m);
    void onAudioStatus(const QDBusMessage &m);
    void onFade(const QDBusMessage &m);
    void onLocationState(const QDBusMessage &m);
    void onVehicleUpdates(const QDBusMessage &m);
    void onBtPermission(const QDBusMessage &m);
    void onBtClock(const QDBusMessage &m);
    void onTrack(const QDBusMessage &m);
    void onPlayStatus(const QDBusMessage &m);
    void onPlayPosition(const QDBusMessage &m);

signals:
    void bluetoothAllowedChanged();

private:
    void daemonUp();
    void wideScreen();
    uint wide = 1920 - ProjectionScreen::kColumnWidth;  // the display we give the iPhone: 1632, 1344 or 1920 (setWidth)
    bool bootPropsSent = false;  // early start: the vendor's properties from the boot capture went once
    // The CarPlay window (ProjectionScreen), shown or waiting for the reverse camera: it follows the screen's owner.
    void window(bool on);
    // The answer the daemon waits for after each newVideoStatus: setVideoActivationState(dev, 1 approve / 2 refuse).
    void videoAnswer(const QString &dev, bool approve, bool again = false);
    // a signal of the running session, or of the one whose connect is not answered yet
    bool ours(const QString &id) const { return !id.isEmpty() && (id == device || id == availableDev); }
    void screenRequest(int transfer, const char *reason);
    // calls to the daemon, none waits (the GUI thread goes on); `done` gets the answer
    void cp(const char *iface, const char *method, const QVariantList &args,
            std::function<void(const QDBusMessage &)> done = nullptr);
public:
    // the steering wheel's assistant key: CEDevice.requestSiri(CE_SIRI_Actions) as button down, then up
    // shortcut: the action values are Apple's (2 down, 3 up), not seen in the firmware
    void siri();
private:

    ProjectionScreen &screen;
    QDBusServiceWatcher *watcher = 0;
    bool up = false;
    QString device;  // the iPhone the daemon has as its current device (CEDevice.connect answered 0), also with no session
    int owner = 0;   // the main screen's owner from modesChanged (1 phone, 2 car), 0 = none yet
    QString lastModes;          // modesChanged as last logged in full: only a change is logged again
    QElapsedTimer phoneScreen;  // since the main screen went to the phone (owner 1)
    QElapsedTimer screenAsked;  // since our last changeModesRequest for the main screen ...
    int screenAskedFor = 0;     // ... and its transfer: 1 take for the car, 2 give to the phone
    QElapsedTimer sessionSince; // since the session came up (sessionUp)
    int videoStatus = 0;     // newVideoStatus: 1 the phone's video is ready, 2 gone, 0 none yet
    // The daemon keeps the window it approved last and answers a repeated approve with 0 without doing anything
    // (notes/projection.md "The daemon's video approve, decoded"); only a refuse empties it. Each session starts
    // with the video off in every window, so an approve kept from an earlier session needs a refuse first.
    bool layerApproved = false;  // our last answer was an approve
    bool layerStale = false;     // ... and it is from an earlier session, or the refuse after it was not taken
    bool carOn = true;
    bool resumeMedia = false;  // CarPlay music was the car's source at car off: route it again at the next session
    bool connecting = false;  // a connect sent, its answer not yet in
    bool stated = false;      // a session is up: "connected" came, or its picture did
    void registerDevice();
    void sessionUp(const char *why);
    void sessionEnd();
    void resumeRoute();
    bool btAllowed = true;  // bluetoothAllowed() as last signalled
    void btCheck();
    QString availableDev;  // the device cedc last announced as available (cleared when it is no longer)
    int availableType = 0;
    int night = -1;
    bool sendGga = false, sendRmc = false;  // what the iPhone asked for
    QString vehicleDevice;                  // mms device id while the iPhone wants vehicle status
    QString lastInfo;                       // the last status sent, to send only changes
    NowPlaying np;                          // what the iPhone plays (mms)
    void readTrack();
    void setMeta(const QVariant &list);

    // One phone audio stream and its route: source name, AudioManager source -> sink, the ALSA device tuple
    // (device, 0, audio type, stream type, direction) the vendor sent for it; calls also a microphone device (the same
    // tuple, direction 1, sent first), the microphone route micSource -> 44 and hfc's audio type (0: no hfc).
    struct Stream {
        const char *name;
        int source, sink;
        const char *alsa;
        int type, streamType, direction;
        const char *upAlsa;
        int micSource, hfcType;
        bool playing, routerOn;
        int connection, micConnection;  // AudioManager connection ids, -1 while connecting or waiting to try again
        uint rate;                      // newAudioStatus' sample rate, for hfc
        // left out of the lists below (value-initialised: false, not started)
        bool active;          // what we last told the daemon for it (setAudioActivationState 1), route or not
        QElapsedTimer since;  // since its newAudioStatus start, for the log
    };
    Stream media{ "dipo_media", 35, 1, "hw:imxesai,1", 3, 1, 2, 0, 0, 0, false, false, 0, 0, 0 };
    Stream alt{ "dipo_alt_nav", 34, 12, "cpalt", 1, 2, 2, 0, 0, 0, false, false, 0, 0, 0 };
    Stream phone{ "dipo_phone", 36, 3, "synchroloop-0-tx", 4, 1, 2, "synchroloop-1-rx", 17, 4, false, false, 0, 0, 0 };
    Stream facetime{ "dipo_facetime", 37, 3, "synchroloop-0-tx", 4, 1, 2, "synchroloop-1-rx", 20, 7, false, false, 0, 0, 0 };
    Stream siriAudio{ "dipo_siri", 38, 3, "synchroloop-0-tx", 4, 1, 2, "synchroloop-1-rx", 21, 5, false, false, 0, 0, 0 };
    Stream ringtone{ "dipo_ringtone", 8, 1, "hw:imxesai,1", 3, 1, 2, 0, 0, 0, false, false, 0, 0, 0 };
    Stream *const streams[6] = { &media, &alt, &phone, &facetime, &siriAudio, &ringtone };
    ProjectionAudioSource audioSource{ "dipo", QStringList() << "dipo_media" << "dipo_phone" << "dipo_facetime"
                                       << "dipo_siri" << "dipo_alt_nav" << "dipo_ringtone" << "dipo_default" };
    ProjectionAudioSink audioSink{ "dipo", QStringList() << "usb_phone" << "usb_phone_default" };
    void audioSession(bool up);
    void sourceState(const QString &name, int state);
    void activate(Stream &s, bool on);
    void route(Stream &s, bool mic, int attempt = 1);
    void routeFailed(Stream &s, bool mic, int attempt);
    void answerWithoutRoute(Stream &s);
    QString streamState(const Stream &s) const;
    void sendActivation(const Stream &s, bool on, bool fallback = false);
    int hfcAnswer(int in);
    void hfcSnapshot();
    QElapsedTimer hfcAsked, hfcOff;  // since the last request to hfc, and since the last "off"
    bool hfc(const Stream &s, bool on, int attempt = 0);
    void hfcWait(int in, const Stream *s, int attempt, int request, int tries, bool refused);
    int hfcRequest = 0;  // counts activate()'s hfc requests: the wait for an older one's answer is dropped
    void modes(const QList<int> &resource, const char *reason);
};
