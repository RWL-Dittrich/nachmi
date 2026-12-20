// Android Auto through the vendor projection daemon (notes/projection.md, ADR-0011). The daemon (AAPService) keeps
// running and keeps the setup the vendor app gave it at boot; we do what the vendor's AndroidAutoApp did, except
// that we connect as soon as the adapter appears instead of waiting for a tap (the wait is why sessions "expire").
// While Android Auto is shown it covers everything right of our left column; Home, its own exit (video focus back to
// us) or the end of the session gives the screen back.
#pragma once
#include <functional>
#include "AapAudio.h"
#include "ProjectionScreen.h"
#include <QtCore/qlist.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qobject.h>
#include <QtDBus/qdbusmessage.h>

class QDBusServiceWatcher;

class VendorAndroidAuto : public QObject, public ProjectionSource {
    Q_OBJECT
public:
    VendorAndroidAuto(ProjectionScreen &screen, AapAudio &audio);
    // Talks to the daemon once it is on the bus (calling it before would D-Bus-activate it, or block at boot).
    void start() override;

    bool connected() const override { return !device.isEmpty(); }
    void show() override;
    void hide() override;
    void setCarOn(bool on) override;

public slots:
    void onDeviceAdded(const QDBusMessage &m);
    void onActivationState(const QDBusMessage &m);
    void onConnectionState(const QDBusMessage &m);
    void onVideoFocusReq(const QDBusMessage &m);
    void onAudioFocusReq(const QDBusMessage &m);
    void onAudioStatus(const QDBusMessage &m);

private:
    void daemonUp();
    void activate();
    void tryConnect(const QString &dev);
    void tryNext();
    // calls to the daemon, none waits (the GUI thread goes on); `done` gets the answer
    void aap(const char *iface, const char *method, const QVariantList &args,
             std::function<void(const QDBusMessage &)> done = nullptr);

    ProjectionScreen &screen;
    AapAudio &audio;
    QDBusServiceWatcher *watcher = 0;
    bool up = false;  // daemon on the bus and handshake done
    QString device;   // AAPService device id while a session runs
    bool carOn = true;
    QString trying;   // the USB device tryConnect is reading, until it connects or gives up
    QStringList queued;  // devices waiting for their turn
};
