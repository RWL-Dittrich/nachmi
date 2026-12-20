#include "AapAudio.h"
#include "../common/Log.h"
#include <QtCore/qfile.h>
#include <QtCore/qtimer.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusmessage.h>

static void log(const QString &s) { logLine("aa", s); }

// The vendor app's AudioManager system properties around a session (aarecon): 42 = 0 when connected, 38 = 0 before
// routing media, 42 = 1, 36 = 0, 17 = 0 at the end. shortcut: meanings unknown, copied as recorded.

ProjectionAudioSource::ProjectionAudioSource(const char *tag, const QStringList &names) : tag(tag), names(names)
{
    registerAudioSourceType();
    QDBusConnection bus = QDBusConnection::systemBus();
    bool ok = bus.registerObject(QString("/audio/source/") + tag, this, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals)
              && bus.registerService(QString("com.contiautomotive.IAudioSource.") + tag);
    logLine(tag, QString("audio source %1").arg(ok ? "registered" : "NOT registered"));
}

void ProjectionAudioSource::setAvailable(bool on)
{
    available = on;
    for (const AudioSourceData &s : sources())
        emit SourceAvailabilityStatus(s);
}

QList<AudioSourceData> ProjectionAudioSource::GetSources(int &result)
{
    result = 0;
    return sources();
}

int ProjectionAudioSource::AsyncSetSourceState(uint requestID, const QString &sourceID, int sourceState)
{
    logLine(tag, QString("source %1 state %2").arg(sourceID).arg(sourceState));
    if (onState)
        onState(sourceID, sourceState);
    QTimer::singleShot(0, this, [this, requestID]() { emit AckSetSourceState(requestID, 0); });  // after the reply, as the vendor
    return 0;
}

int ProjectionAudioSource::SetSourceSoundProperties(const QString &, const QList<SoundProperty> &)
{
    return 0;  // the vendor's CarPlay app answered 0 (aarecon)
}

QList<AudioSourceData> ProjectionAudioSource::sources() const
{
    QList<AudioSourceData> l;
    for (const QString &n : names)
        l << AudioSourceData{ n, QString(), available ? 1 : 2, available ? 2 : 3 };
    return l;
}

ProjectionAudioSink::ProjectionAudioSink(const char *tag, const QStringList &names) : tag(tag), names(names)
{
    QDBusConnection bus = QDBusConnection::systemBus();
    bool ok = bus.registerObject(QString("/audio/sink/") + tag, this, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals)
              && bus.registerService(QString("com.contiautomotive.IAudioSink.") + tag);
    logLine(tag, QString("microphone sink %1").arg(ok ? "registered" : "NOT registered"));
}

void ProjectionAudioSink::setAvailable(bool on)
{
    available = on;
    for (const AudioSourceData &s : sinks())
        emit SinkAvailabilityStatus(s);
}

QList<AudioSourceData> ProjectionAudioSink::GetSinks(int &result)
{
    result = 0;
    return sinks();
}

int ProjectionAudioSink::AsyncSetSinkState(uint requestID, const QString &sinkID, int sinkState)
{
    logLine(tag, QString("sink %1 state %2").arg(sinkID).arg(sinkState));
    QTimer::singleShot(0, this, [this, requestID]() { emit AckSetSinkState(requestID, 0); });
    return 0;
}

int ProjectionAudioSink::AsyncSetSinkVolume(uint requestID, const QString &sinkID, int volume, int, uint)
{
    bool on = volume != -3000;
    logLine(tag, QString("sink %1 volume %2: microphone %3").arg(sinkID).arg(volume).arg(on ? "on" : "off"));
    if (on && qstrcmp(tag, "aap") == 0) {
        // as the vendor AA app (CAAPAudioStateVoiceReco::sltSinkVolumeAction -> configureASRCClockForVR): the ASRC
        // clocks for the voice-recognition capture, then system property 36 = 1. hfc and CarPlay set their own values.
        static const char asrc[] = "/sys/devices/soc0/soc.1/2000000.aips-bus/2000000.spba-bus/asrc_p2p.4/";
        static const char *const writes[][2] = { { "capture_inclk", "3" }, { "capture_outclk", "15" } };
        for (const auto &w : writes) {
            QFile f(QString(asrc) + w[0]);
            if (!f.open(QIODevice::WriteOnly) || f.write(w[1]) < 0)
                logLine(tag, QString("cannot write %1").arg(f.fileName()));
        }
        setAudioSystemProperty(36, 1);
    }
    QTimer::singleShot(0, this, [this, requestID]() { emit AckSetSinkVolume(requestID, 0); });  // after the reply
    return 0;
}

int ProjectionAudioSink::SetSinkSoundProperties(const QString &, const QList<SoundProperty> &)
{
    return 0;
}

QList<AudioSourceData> ProjectionAudioSink::sinks() const
{
    QList<AudioSourceData> l;
    for (const QString &n : names)
        l << AudioSourceData{ n, QString(), available ? 1 : 2, available ? 2 : 3 };
    return l;
}

void AapAudio::sessionStarted()
{
    setAudioSystemProperty(42, 0);
    source.setAvailable(true);
    sink.setAvailable(true);
}

void AapAudio::routeMedia()
{
    if (route)
        return;
    setAudioSystemProperty(38, 0);
    connectMedia(1);
    // Navigation voice (SRC_AAP_GUIDANCE 40 -> SINK_ALT_MIX 12) is connected by nachmi-aa per prompt: held for the
    // whole session it made the volume knob change the navigation volume (car 2026-11-01).
}

// The AudioManager sometimes refuses the route right after a session starts (car 2026-11-01 and 2026-11-03: the radio
// kept playing for the whole session), and a later session got it: try again every second, 5 times in all.
void AapAudio::connectMedia(int attempt)
{
    route = -1;  // connecting
    const int s = session;
    audioConnect("aa", 39, 1, &source, [this, attempt, s](int id) {  // source: a QObject that lives as long as we do
        if (route != -1 || s != session) {  // the session ended while connecting
            if (id)
                audioDisconnect("aa", id);
            return;
        }
        if (id || attempt == 5) {
            route = id;
            return;
        }
        QTimer::singleShot(1000, &source, [this, attempt, s]() {
            if (route == -1 && s == session)
                connectMedia(attempt + 1);
        });
    });
}

void AapAudio::sessionEnded()
{
    session++;
    source.setAvailable(false);
    sink.setAvailable(false);
    setAudioSystemProperty(42, 1);
    setAudioSystemProperty(36, 0);
    setAudioSystemProperty(17, 0);
    if (route > 0)
        audioDisconnect("aa", route);
    route = 0;  // also while connecting: the reply then disconnects
}
