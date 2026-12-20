#include "SoundSettings.h"
#include "../common/AudioSource.h"
#include "../common/DBus.h"
#include "../common/Log.h"
#include <QtDBus/qdbusargument.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qjsondocument.h>
#include <QtDBus/qdbusconnection.h>

static void log(const QString &s) { logLine("sound", s); }
static const int kMediaSources[] = { 1, 35, 39, 48, 50 };  // radio, CarPlay, Android Auto, USB, Bluetooth

static QString stateFile()
{
    return qEnvironmentVariableIsSet("NACHMI_STATE") ? QString(qgetenv("NACHMI_STATE")) : QString("/var/lib/nachmi/sound.json");
}

// (nn) as the AudioManager takes it
static QVariant prop(int type, int value)
{
    QDBusArgument a;
    a.beginStructure();
    a << qint16(type) << qint16(value);
    a.endStructure();
    return QVariant::fromValue(a);
}

// a(nn) -> type -> value
static QHash<int, int> props(const QVariant &v)
{
    QHash<int, int> h;
    for (const QVariant &p : plainDBus(v).toList()) {
        QVariantList l = p.toList();
        if (l.size() == 2)
            h[l[0].toInt()] = l[1].toInt();
    }
    return h;
}

// a change: sent without waiting (calls on one connection keep their order, so User still comes before a band); the
// AudioManager's *PropertyChanged signals move the controls
static void amSet(QObject *context, const char *method, const QVariantList &args)
{
    callAsync("sound", kAudioManager, kAudioManagerPath, kAudioCommand, method, args, context, nullptr, 2000);
}

SoundSettings::SoundSettings()
{
    QFile f(stateFile());
    if (f.open(QIODevice::ReadOnly))
        store = QJsonDocument::fromJson(f.readAll()).toVariant().toMap();
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(kAudioManager, kAudioManagerPath, kAudioCommand, "MainSourceSoundPropertyChanged", this, SLOT(onSourceProperty(QDBusMessage)));
    bus.connect(kAudioManager, kAudioManagerPath, kAudioCommand, "MainSinkSoundPropertyChanged", this, SLOT(onSinkProperty(QDBusMessage)));
    bus.connect(kAudioManager, kAudioManagerPath, kAudioCommand, "SystemPropertyChanged", this, SLOT(onSystemProperty(QDBusMessage)));
}

// The playing source (main connection on sink 1), then every value; all without waiting (Settings calls this while
// its screen change animates). QML is told once, when the last reply is in.
void SoundSettings::refresh()
{
    if (reading) {
        readAgain = true;
        return;
    }
    reading = 3;
    auto done = [this]() {
        if (--reading)
            return;
        emit changed();
        if (readAgain) {
            readAgain = false;
            refresh();
        }
    };
    auto read = [this](const char *method, const QVariantList &args, std::function<void(const QDBusMessage &)> use) {
        callAsync("sound", kAudioManager, kAudioManagerPath, kAudioCommand, method, args, this, use, 2000);
    };
    read("GetListMainConnections", QVariantList(), [this, read, done](const QDBusMessage &c) {
        if (c.type() == QDBusMessage::ReplyMessage)
            for (const QVariant &conn : plainDBus(c.arguments().value(1)).toList()) {
                QVariantList l = conn.toList();  // (id, source, sink, delay, state)
                if (l.size() >= 3 && l[2].toInt() == 1)
                    source_ = l[1].toInt();
            }
        read("GetListMainSourceSoundProperties", QVariantList() << QVariant::fromValue(quint16(source_)),
             [this, done](const QDBusMessage &s) {
                 if (s.type() == QDBusMessage::ReplyMessage)
                     src = props(s.arguments().value(1));
                 done();
             });
    });
    read("GetListMainSinkSoundProperties", QVariantList() << QVariant::fromValue(quint16(1)), [this, done](const QDBusMessage &k) {
        if (k.type() == QDBusMessage::ReplyMessage)
            sink = props(k.arguments().value(1));
        done();
    });
    read("GetListSystemProperties", QVariantList(), [this, done](const QDBusMessage &y) {
        if (y.type() == QDBusMessage::ReplyMessage)
            sys = props(y.arguments().value(1));
        done();
    });
}

// A band, loudness or the ambiance on the playing source (or every media source); a band first selects User, as
// the vendor app did (bands are heard only there).
void SoundSettings::setSource(int type, int value)
{
    QList<int> targets;
    if (allSources())
        for (int s : kMediaSources)
            targets << s;
    else
        targets << source_;
    bool band = type == kBass || type == kMiddle || type == kTreble;
    for (int s : targets) {
        if (band && (allSources() || ambiance() != 0))
            amSet(this, "SetMainSourceSoundProperty", QVariantList() << QVariant::fromValue(quint16(s)) << prop(kAmbiance, 0));
        amSet(this, "SetMainSourceSoundProperty", QVariantList() << QVariant::fromValue(quint16(s)) << prop(type, value));
    }
}

void SoundSettings::setSink(int type, int value)
{
    amSet(this, "SetMainSinkSoundProperty", QVariantList() << QVariant::fromValue(quint16(1)) << prop(type, value));
}

void SoundSettings::setSystem(int type, int value)
{
    setAudioSystemProperty(short(type), short(value));
}

void SoundSettings::setAllSources(bool on)
{
    store["allSources"] = on;
    save();
    emit changed();
}

QVariantList SoundSettings::presets() const
{
    QVariantList l;
    for (int i = 0; i < 3; ++i)
        l << store.value(QString("preset%1").arg(i));
    return l;
}

int SoundSettings::activePreset() const
{
    if (ambiance() != 0)
        return -1;
    const int cur[] = { bass(), middle(), treble(), int(loudness()) };
    QVariantList l = presets();
    for (int i = 0; i < l.size(); ++i) {
        QVariantList p = l[i].toList();
        if (p.size() == 4 && p[0].toInt() == cur[0] && p[1].toInt() == cur[1] && p[2].toInt() == cur[2] && p[3].toInt() == cur[3])
            return i;
    }
    return -1;
}

void SoundSettings::loadPreset(int i)
{
    QVariantList p = presets().value(i).toList();  // bass, middle, treble, loudness
    if (p.size() != 4)
        return;
    log(QString("preset %1").arg(i + 1));
    setSource(kBass, p[0].toInt());
    setSource(kMiddle, p[1].toInt());
    setSource(kTreble, p[2].toInt());
    setSource(kLoudness, p[3].toInt());
}

void SoundSettings::savePreset(int i)
{
    store[QString("preset%1").arg(i)] = QVariantList() << bass() << middle() << treble() << int(loudness());
    save();
    log(QString("preset %1 saved").arg(i + 1));
    emit changed();
}

void SoundSettings::save()
{
    QFile f(stateFile());
    QDir().mkpath(QFileInfo(f).absolutePath());
    if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument::fromVariant(store).toJson()) < 0)
        log("cannot write " + f.fileName());
}

// (q source, (nn) property): only the playing source's values are shown
void SoundSettings::onSourceProperty(const QDBusMessage &m)
{
    if (m.arguments().value(0).toInt() != source_)
        return;
    QVariantList p = plainDBus(m.arguments().value(1)).toList();
    if (p.size() == 2) {
        src[p[0].toInt()] = p[1].toInt();
        emit changed();
    }
}

void SoundSettings::onSinkProperty(const QDBusMessage &m)
{
    if (m.arguments().value(0).toInt() != 1)
        return;
    QVariantList p = plainDBus(m.arguments().value(1)).toList();
    if (p.size() == 2) {
        sink[p[0].toInt()] = p[1].toInt();
        emit changed();
    }
}

void SoundSettings::onSystemProperty(const QDBusMessage &m)
{
    QVariantList p = plainDBus(m.arguments().value(0)).toList();
    if (p.size() == 2 && p[0].toInt() == kSpeedVolume) {
        sys[kSpeedVolume] = p[1].toInt();
        emit changed();
    }
}

void SoundSettings::forget()
{
    store.clear();
    emit changed();
}
