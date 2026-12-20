// Android Auto's audio in the car's routing, for whichever Android Auto runs (the vendor daemon or our nachmi-aa):
// the audio source the router waits for, the microphone sink, the vendor app's system properties around a session, and the AudioManager
// route of Android Auto's media (source 39) to the main sink (1). The PCM itself goes from the projection program
// straight to ALSA (vendor: hw:imxesai,1 48 kHz media, hw:imxspdif,0 16 kHz system; notes/projection.md).
#pragma once
#include "../common/AudioSource.h"
#include <QtCore/qobject.h>
#include <QtCore/qstringlist.h>
#include <functional>

// A projection's audio sources in the car's audio routing, as the stopped vendor app served them:
// com.contiautomotive.IAudioSource.<tag> /audio/source/<tag> (libAudioServicesPlugin's IAudioSource). Android Auto
// (aatest3): when its media is routed (AudioManager Connect 39 -> 1) the router turns the source on with
// AsyncSetSourceState and waits for AckSetSourceState; with the vendor app stopped nobody answered and the
// connection stayed suspended (silent). We answer as the vendor apps did: always ack, sources available while a
// session runs. `onState` (CarPlay) runs before the ack.
class ProjectionAudioSource : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.genivi.audiomanager.IAudioSource")
public:
    ProjectionAudioSource(const char *tag, const QStringList &names);
    void setAvailable(bool on);
    std::function<void(const QString &name, int state)> onState;

public slots:
    QList<AudioSourceData> GetSources(int &result);
    int AsyncSetSourceState(uint requestID, const QString &sourceID, int sourceState);
    int SetSourceSoundProperties(const QString &sourceID, const QList<SoundProperty> &properties);

signals:
    void SourceAvailabilityStatus(const AudioSourceData &source);
    void AckSetSourceState(uint requestID, int result);

private:
    QList<AudioSourceData> sources() const;
    const char *tag;
    QStringList names;
    bool available = false;
};

// A projection's microphone sinks, com.contiautomotive.IAudioSink.<tag> /audio/sink/<tag> (Android Auto: "usb_phone",
// aarecon: the vendor app made it available during a session; the voice-recognition microphone route
// SRC_AAP_VR_MIC (44) -> SINK_AAP (45) needs it available; nachmi-aa asks for that route when the phone opens the
// microphone. CarPlay: "usb_phone", "usb_phone_default").
// The router switches a sink only by volume (notes/bluetooth-calls.md "Microphone routes", libavPluginRoutingDirana):
// AsyncSetSinkVolume, -3000 = microphone off, anything else on; without an AckSetSinkVolume the connection stays in
// state 3 (car 2026-11-01). AsyncSetSinkState is kept in case something calls it.
class ProjectionAudioSink : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.genivi.audiomanager.IAudioSink")
public:
    ProjectionAudioSink(const char *tag, const QStringList &names);
    void setAvailable(bool on);

public slots:
    QList<AudioSourceData> GetSinks(int &result);
    int AsyncSetSinkState(uint requestID, const QString &sinkID, int sinkState);
    int AsyncSetSinkVolume(uint requestID, const QString &sinkID, int volume, int ramp, uint time);
    int SetSinkSoundProperties(const QString &sinkID, const QList<SoundProperty> &properties);

signals:
    void SinkAvailabilityStatus(const AudioSourceData &sink);
    void AckSetSinkState(uint requestID, int result);
    void AckSetSinkVolume(uint requestID, int result);

private:
    QList<AudioSourceData> sinks() const;
    const char *tag;
    QStringList names;
    bool available = false;
};

class AapAudio {
public:
    void sessionStarted();  // a phone is connected: our source and sink are available
    void routeMedia();      // the phone plays: route its media to the speakers (once per session)
    void sessionEnded();    // release everything

private:
    void connectMedia(int attempt);  // Connect(39, 1); on a refusal again a second later, up to 5 attempts
    ProjectionAudioSource source{ "aap", QStringList() << "aap_guidance" << "aap_media" << "aap_vr" };
    ProjectionAudioSink sink{ "aap", QStringList() << "usb_phone" };
    int route = 0;    // AudioManager main connection id, -1 while connecting
    int session = 0;  // counts ended sessions: a retry from an earlier session stops
};
