// The car's volumes for the VolumeDisplay (design system "VolumeDisplay"). The car sets the main volume, not us: its
// AudioSystemAdapter (a core service that keeps running next to our HMI) turns the dashboard knob and the
// steering-wheel buttons into AudioManager SetVolume(1, n), and the AudioManager announces every change with
// CommandInterface.VolumeChanged(sink, volume) (aatest3/aatest4 recordings). Sink 1 is the main speakers; the
// adapter's gain table has 31 steps, so 0-30.
// The drawer sets media (sink 1), navigation (sinks 12 SINK_ALT_MIX and 18 SINK_TTS_MIX together) and calls
// (sink 3 SINK_DIRANA_PHONE) with SetVolume; a value moves when VolumeChanged confirms it.
// shortcut: the navigation and call sinks come from the AudioManager's sink list (aarecon), never seen in use;
// check on the car which sinks the vendor's own volume settings change.
// While a prompt or the Assistant speaks the car's knob sets navigation (sinks 12 and 18) instead of media (car
// 2026-11-01): `lane` says which volume changed last and `shown` is its value, for the panel. A change of more than
// one step is the car's own (park-sensor beeps duck the music): it updates the levels but shows no panel.
// QML (`carVolume`): volume, muted, maximum, changed() (a volume or mute changed: shows the panel); lane, shown; media, navigation,
// calls, levelsChanged(); refresh() reads every sink's volume; step(lane, +1/-1).
#pragma once
#include <QtCore/qhash.h>
#include <QtCore/qobject.h>
#include <QtCore/qtimer.h>
#include <QtDBus/qdbusmessage.h>

class CarVolume : public QObject {
    Q_OBJECT
    Q_PROPERTY(int volume READ volume NOTIFY levelsChanged)
    Q_PROPERTY(bool muted READ muted NOTIFY levelsChanged)
    Q_PROPERTY(int maximum READ maximum CONSTANT)
    Q_PROPERTY(int media READ volume NOTIFY levelsChanged)
    Q_PROPERTY(int navigation READ navigation NOTIFY levelsChanged)
    Q_PROPERTY(int calls READ calls NOTIFY levelsChanged)
    Q_PROPERTY(QString lane READ lane NOTIFY levelsChanged)
    Q_PROPERTY(int shown READ shown NOTIFY levelsChanged)
public:
    CarVolume();
    int volume() const { return levels.value(kMedia); }
    bool muted() const { return muted_; }
    int maximum() const { return 30; }
    int navigation() const { return levels.value(kNavigation); }
    int calls() const { return levels.value(kCalls); }
    QString lane() const { return lane_; }
    int shown() const { return lane_ == "navigation" ? navigation() : lane_ == "calls" ? calls() : volume(); }

    Q_INVOKABLE void refresh();
    // lane "media", "navigation" or "calls"; delta +1 or -1
    Q_INVOKABLE void step(const QString &lane, int delta);

signals:
    void changed();        // the car changed a volume (media, navigation or calls) or mute: the panel shows on it
    void levelsChanged();  // any value changed (also when read with refresh())

public slots:
    void onVolumeChanged(const QDBusMessage &m);
    void onMuteStateChanged(const QDBusMessage &m);
    void onSinks(const QDBusMessage &m);
    void knobTurned();  // WheelKeys::volumeKey

private:
    enum Sink { kMedia = 1, kCalls = 3, kNavigation = 12, kNavigationTts = 18 };
    void setVolume(int sink, int volume);

    QHash<int, int> levels;  // sink -> volume
    bool muted_ = false;
    int sinkTries = 0;  // sink list reads that failed while no level is known yet
    QString lane_ = "media";
    QTimer unanswered;  // runs from a knob step until a VolumeChanged
    int keys = 0;       // knob steps since the last VolumeChanged
    bool reported = false;
};
