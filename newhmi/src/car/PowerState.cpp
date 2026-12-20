#include "PowerState.h"
#include "../common/DBus.h"
#include "../common/Log.h"
#include "../projection/VendorBootConfig.h"
#include <QtCore/qprocess.h>
#include <QtDBus/qdbusconnection.h>

static const char kNsm[] = "org.genivi.NodeStateManager";
static const char kNsmPath[] = "/org/genivi/NodeStateManager/Consumer";
static const char kNsmIface[] = "org.genivi.NodeStateManager.Consumer";
static const int kUserOn = 32, kVisualOff = 48;

static QVariantList hmiSession(int hmiState)
{
    return QVariantList() << QString("HmiSessionState") << QString("HmiLc") << 1 << hmiState;
}

PowerState::~PowerState()
{
    if (reportedOff)  // quitting: this one waits, so the panel is on again before the vendor HMI comes back
        callLogged("power", kNsm, kNsmPath, kNsmIface, "SetSessionState", hmiSession(3));
}

void PowerState::start()
{
    QDBusConnection::systemBus().connect(kNsm, kNsmPath, kNsmIface, "SessionStateChanged", this,
                                         SLOT(onSessionState(QString, int, int)));
    // Early start (ADR-0017): the vendor master never ran, so the session it registers at boot does not exist yet;
    // register it as it does (state 1 = not ready), before the first SetSessionState (calls keep their order).
    // From the stick it exists already (the reply would be 6).
    if (bootMode())
        callAsync("power", kNsm, kNsmPath, kNsmIface, "RegisterSession", hmiSession(1), this);
    // without waiting: start() runs before our first frame
    callAsync("power", kNsm, kNsmPath, kNsmIface, "GetSessionState", QVariantList() << QString("ProductLcSession") << 1, this,
              [this](const QDBusMessage &r) {
                  // A signal before this reply is newer: the car switched on during the call, and the NSM still
                  // answered 48 after its 32 signal (car 2026-12-15 16:39: the screen stayed dark with the car on).
                  if (r.type() == QDBusMessage::ReplyMessage && !heardSignal)
                      apply(r.arguments().value(0).toInt());  // (state, error)
                  else if (heardSignal)
                      logLine("power", "start answer ignored: a session change came first");
              });
}

void PowerState::onSessionState(const QString &name, int, int state)
{
    if (name == "ProductLcSession") {
        heardSignal = true;
        apply(state);
    }
}

void PowerState::apply(int state)
{
    if (state != kUserOn && state != kVisualOff)
        return;
    bool nowOn = state == kUserOn;
    logLine("power", nowOn ? "car on: screen on" : "car off: screen off");
    if (nowOn != on) {
        on = nowOn;
        emit screenOnChanged();  // black first, then the panel goes (as the vendor's black panel)
    }
    callAsync("power", kNsm, kNsmPath, kNsmIface, "SetSessionState", hmiSession(on ? 3 : 2), this);
    reportedOff = !on;
    if (on)
        emit carSwitchedOn();
}

bool PowerState::restartUnit()
{
    const bool ok = QProcess::startDetached("/usr/bin/nsm-reboot");
    logLine("power", ok ? "restart requested (nsm-reboot)" : "restart: nsm-reboot could not be started");
    return ok;
}
