#include "CarVolume.h"
#include "../common/AudioSource.h"
#include "../common/Log.h"
#include <QtCore/qtimer.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>

static void log(const QString &s) { logLine("volume", s); }

CarVolume::CarVolume()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    bool ok = bus.connect(kAudioManager, kAudioManagerPath, kAudioCommand, "VolumeChanged", this,
                          SLOT(onVolumeChanged(QDBusMessage)));
    // shortcut: the GENIVI name; no mute was ever recorded on this car
    ok &= bus.connect(kAudioManager, kAudioManagerPath, kAudioCommand, "SinkMuteStateChanged", this,
                      SLOT(onMuteStateChanged(QDBusMessage)));
    log(ok ? "listening" : "NOT listening");
    unanswered.setSingleShot(true);
    unanswered.setInterval(2000);
    connect(&unanswered, &QTimer::timeout, this, [this]() {
        // not at either end of the range, where a turn changes nothing; once a boot (bootstart/run.sh keeps the DLT on it)
        if (keys >= 3 && !reported && volume() > 0 && volume() < maximum()) {
            reported = true;
            log(QString("knob turned, no volume change (%1 steps in 2 s)").arg(keys));
            refresh();
        }
        keys = 0;
    });
    refresh();  // the levels before the first change, so a jump can be told from a step
}

// (sinkID q, volume n)
void CarVolume::onVolumeChanged(const QDBusMessage &m)
{
    keys = 0;  // any sink: the knob moves whichever is active
    unanswered.stop();
    int sink = m.arguments().value(0).toInt();
    if (sink != kMedia && sink != kCalls && sink != kNavigation && sink != kNavigationTts)
        return;
    const int level = qBound(0, m.arguments().value(1).toInt(), maximum());
    // The knob and the wheel buttons move one step per signal (every car log); a jump is the car's own change, such
    // as the music dropped for a park-sensor beep and put back (2026-11-03: 18 -> 5 -> 18): no panel for it.
    const bool ownChange = levels.contains(sink) && qAbs(level - levels.value(sink)) > 1;
    levels[sink] = level;
    log(QString("sink %1: %2%3").arg(sink).arg(level).arg(ownChange ? " (the car's own change: not shown)" : ""));
    if (ownChange) {
        emit levelsChanged();
        return;
    }
    if (sink != kNavigationTts)  // 18 moves together with 12: one panel update
        lane_ = sink == kMedia ? "media" : sink == kCalls ? "calls" : "navigation";
    emit levelsChanged();
    if (sink != kNavigationTts)
        emit changed();
}

// (sinkID q, muteState n: 1 muted, 2 unmuted)
void CarVolume::onMuteStateChanged(const QDBusMessage &m)
{
    if (m.arguments().value(0).toInt() != kMedia)
        return;
    muted_ = m.arguments().value(1).toInt() == 1;
    lane_ = "media";
    log(muted_ ? "muted" : "unmuted");
    emit levelsChanged();
    emit changed();
}

// The car's AudioManager answered SetVolume with 0 and kept the level, for a whole boot (car 2026-11-23 17:37, 120
// knob and wheel steps): 3 steps with no VolumeChanged in the 2 s after the first are logged with the sinks.
void CarVolume::knobTurned()
{
    keys++;
    if (!unanswered.isActive())
        unanswered.start();
}

void CarVolume::refresh()
{
    QDBusMessage m = QDBusMessage::createMethodCall(kAudioManager, kAudioManagerPath, kAudioCommand, "GetListMainSinks");
    QDBusConnection::systemBus().callWithCallback(m, this, SLOT(onSinks(QDBusMessage)));
}

// (result n, sinks a(qs(nn)nnq)): id, name, (availability, reason), volume, mute state, class (aarecon)
void CarVolume::onSinks(const QDBusMessage &m)
{
    if (m.type() != QDBusMessage::ReplyMessage || m.arguments().size() < 2) {
        log("sink list failed: " + m.errorMessage());
        if (levels.isEmpty() && ++sinkTries < 15)  // at boot the AudioManager may come after us: again in 2 s
            QTimer::singleShot(2000, this, &CarVolume::refresh);
        return;
    }
    const QDBusArgument a = m.arguments().at(1).value<QDBusArgument>();
    QString mediaState;
    a.beginArray();
    while (!a.atEnd()) {
        quint16 id = 0, cls = 0;
        QString name;
        qint16 avail = 0, reason = 0, volume = 0, mute = 0;
        a.beginStructure();
        a >> id >> name;
        a.beginStructure();
        a >> avail >> reason;
        a.endStructure();
        a >> volume >> mute >> cls;
        a.endStructure();
        if (id == kMedia || id == kCalls || id == kNavigation || id == kNavigationTts)
            levels[id] = qBound(0, int(volume), maximum());
        if (id == kMedia) {
            muted_ = mute == 1;
            mediaState = QString(", media mute %1 availability %2/%3").arg(mute).arg(avail).arg(reason);
        }
    }
    a.endArray();
    log(QString("sinks: media %1, navigation %2/%3, calls %4").arg(levels.value(kMedia)).arg(levels.value(kNavigation))
        .arg(levels.value(kNavigationTts)).arg(levels.value(kCalls)) + mediaState);
    emit levelsChanged();
}

void CarVolume::step(const QString &lane, int delta)
{
    QList<int> sinks = lane == "media" ? QList<int>{ kMedia }
                     : lane == "calls" ? QList<int>{ kCalls }
                     : lane == "navigation" ? QList<int>{ kNavigation, kNavigationTts } : QList<int>{};
    if (sinks.isEmpty())
        return;
    int target = qBound(0, levels.value(sinks.first()) + delta, maximum());
    for (int sink : sinks)
        setVolume(sink, target);
}

void CarVolume::setVolume(int sink, int volume)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kAudioManager, kAudioManagerPath, kAudioCommand, "SetVolume");
    m << QVariant::fromValue(quint16(sink)) << QVariant::fromValue(qint16(volume));
    QDBusConnection::systemBus().call(m, QDBus::NoBlock);
    log(QString("set sink %1 to %2").arg(sink).arg(volume));
}
