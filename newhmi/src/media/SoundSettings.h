// The car's sound settings for the Sound tab (design: SoundScreen; notes/equalizer.md): what the vendor's AudioApp
// set, through the GENIVI AudioManager our volume already uses. Per source (the one playing, or every media source
// with allSources): 16 ambiance (0 User, 1 Classical, 2 Jazz, 3 Pop/Rock, 4 Techno, 5 Vocal, 6 None), 13 bass,
// 14 middle, 15 treble (-7..7, heard only with ambiance User), 20 loudness. Sink 1: 11 balance, 12 fader (-7..7),
// 17 distribution (1 all seats, 2 driver). System: 33 speed-dependent volume (0 off, 1..4). The car stores and
// restores every value itself; changes from elsewhere come back through the AudioManager's *PropertyChanged signals.
// Ours on top: three presets (bands + loudness) and allSources, kept in $NACHMI_STATE (default
// /var/lib/nachmi/sound.json, the unit's persistent /var; a plain JSON file: Qt 5.5's QSettings locks with
// QLockFile, which aborts under a newer glibc's fortify checks).
// shortcut: ids and ranges from the vendor code; our writes are checked against the emulator only (sound-check.sh);
// which side -7 is (balance, fader) is a car test.
// QML (`sound`): source, ambiance, bass, middle, treble, loudness, balance, fader, distribution, speedVolume,
// allSources, presets (list of {bass, middle, treble, loudness} or null), activePreset; refresh(), setSource(type, v),
// setSink(type, v), setSystem(type, v), setAllSources(on), loadPreset(i), savePreset(i).
#pragma once
#include <QtCore/qhash.h>
#include <QtCore/qobject.h>
#include <QtCore/qvariant.h>
#include <QtDBus/qdbusmessage.h>

class SoundSettings : public QObject {
    Q_OBJECT
    Q_PROPERTY(int source READ source NOTIFY changed)
    Q_PROPERTY(int ambiance READ ambiance NOTIFY changed)
    Q_PROPERTY(int bass READ bass NOTIFY changed)
    Q_PROPERTY(int middle READ middle NOTIFY changed)
    Q_PROPERTY(int treble READ treble NOTIFY changed)
    Q_PROPERTY(bool loudness READ loudness NOTIFY changed)
    Q_PROPERTY(int balance READ balance NOTIFY changed)
    Q_PROPERTY(int fader READ fader NOTIFY changed)
    Q_PROPERTY(int distribution READ distribution NOTIFY changed)
    Q_PROPERTY(int speedVolume READ speedVolume NOTIFY changed)
    Q_PROPERTY(bool allSources READ allSources NOTIFY changed)
    Q_PROPERTY(QVariantList presets READ presets NOTIFY changed)
    Q_PROPERTY(int activePreset READ activePreset NOTIFY changed)
public:
    enum { kBass = 13, kMiddle = 14, kTreble = 15, kAmbiance = 16, kLoudness = 20,
           kBalance = 11, kFader = 12, kDistribution = 17, kSpeedVolume = 33 };
    SoundSettings();

    int source() const { return source_; }
    int ambiance() const { return src.value(kAmbiance, 0); }
    int bass() const { return src.value(kBass, 0); }
    int middle() const { return src.value(kMiddle, 0); }
    int treble() const { return src.value(kTreble, 0); }
    bool loudness() const { return src.value(kLoudness, 0) == 1; }
    int balance() const { return sink.value(kBalance, 0); }
    int fader() const { return sink.value(kFader, 0); }
    int distribution() const { return sink.value(kDistribution, 1); }
    int speedVolume() const { return sys.value(kSpeedVolume, 0); }
    bool allSources() const { return store.value("allSources", false).toBool(); }
    QVariantList presets() const;
    int activePreset() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setSource(int type, int value);
    Q_INVOKABLE void setSink(int type, int value);
    Q_INVOKABLE void setSystem(int type, int value);
    Q_INVOKABLE void setAllSources(bool on);
    Q_INVOKABLE void loadPreset(int i);
    Q_INVOKABLE void savePreset(int i);
    void forget();  // System settings > About: our presets and allSources gone (SystemStore::reset)

signals:
    void changed();

private slots:
    void onSourceProperty(const QDBusMessage &m);
    void onSinkProperty(const QDBusMessage &m);
    void onSystemProperty(const QDBusMessage &m);

private:
    QHash<int, int> src, sink, sys;  // property type -> value (src: the playing source's)
    int source_ = 1;
    int reading = 0;     // refresh(): replies still to come
    bool readAgain = false;  // refresh() asked while reading: once more after it
    void save();
    QVariantMap store;
};
