// The GENIVI AudioManager pieces shared by every audio source we serve (Android Auto: projection/AapAudio, USB and
// Bluetooth: media/MediaPlayer) and the route calls (media/AudioRoute).
#pragma once
#include <functional>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>

extern const char kAudioManager[];      // com.contiautomotive.Multimedia.AudioManager
extern const char kAudioManagerPath[];  // /com/contiautomotive/Multimedia/AudioManager
extern const char kAudioCommand[];      // org.genivi.audiomanager.CommandInterface

// One entry of a GENIVI audio source list, D-Bus (ss(ii)): name, info, (availability 1 yes / 2 no, reason).
struct AudioSourceData {
    QString name, info;
    int availability, reason;
};
Q_DECLARE_METATYPE(AudioSourceData)
Q_DECLARE_METATYPE(QList<AudioSourceData>)

// GENIVI sound properties, D-Bus a(ii) (type, value): the router sets them on a source (SetSourceSoundProperties).
struct SoundProperty {
    int type, value;
};
Q_DECLARE_METATYPE(SoundProperty)
Q_DECLARE_METATYPE(QList<SoundProperty>)

// Registers AudioSourceData and SoundProperty with QtDBus; every class that sends it calls this first (calling twice is fine).
void registerAudioSourceType();

// AudioManager SetSystemProperty((type, value)), sent without waiting (calls on one connection keep their order). The vendor apps send them around sessions and
// source switches (aarecon, radiorec: 38 = 0 before every Connect). shortcut: their meanings are unknown.
void setAudioSystemProperty(short type, short value);

// AudioManager Connect(source, sink): `done` gets the connection id, 0 on failure; Disconnect(id). Neither waits (the
// GUI thread goes on); logged under `tag`. Callers keep -1 as the id while connecting: a route that ended meanwhile
// is disconnected when the id arrives.
void audioConnect(const char *tag, int source, int sink, QObject *context, std::function<void(int)> done);
void audioDisconnect(const char *tag, int connection);
