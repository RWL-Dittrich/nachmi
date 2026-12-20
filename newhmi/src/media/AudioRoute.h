// Which audio source plays on the main speakers, and switching it (GENIVI AudioManager, notes/media-stack.md §3).
// The car keeps one main source on sink 1: Connect(new, 1) makes the router turn the old one off by itself, and a
// Disconnect makes it fall back to the previous one. The car's AudioSystemAdapter (keeps running next to us)
// remembers the last source across ignition cycles, so we never store it.
// Pause is the vendor's too (radiorec): system property 12 = 1 makes the router pause the main source (its
// IAudioSource gets state 3); 38 = 0 resumes it (12 back to 0, state 1). Works for any source, the radio included.
// QML (`audioRoute`): source (AudioManager source id now playing, 0 = none), paused, select(id), pause(), resume().
#pragma once
#include <QtCore/qobject.h>
#include <QtDBus/qdbusmessage.h>

class AudioRoute : public QObject {
    Q_OBJECT
    Q_PROPERTY(int source READ source NOTIFY sourceChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
public:
    // Main source ids (GetListMainSources on the car)
    enum Source { kRadio = 1, kCarPlay = 35, kAndroidAuto = 39, kUsb = 48, kBluetooth = 50 };

    AudioRoute();
    int source() const { return source_; }
    bool paused() const { return paused_; }
    Q_INVOKABLE void pause();
    Q_INVOKABLE void resume();
    Q_INVOKABLE void start();  // after the startup screen (main.qml): read the current route, follow its changes
    Q_INVOKABLE void select(int sourceId);

signals:
    void sourceChanged();
    void pausedChanged();

public slots:
    void onConnections(const QDBusMessage &m);
    void onNewConnection(const QDBusMessage &m);
    void onRemovedConnection(const QDBusMessage &m);
    void onConnectionState(const QDBusMessage &m);
    void onSystemProperty(const QDBusMessage &m);

private:
    void setSource(int id);
    void refresh();

    int source_ = 0;
    int connection_ = 0;  // main connection id of source_
    bool paused_ = false;
};
