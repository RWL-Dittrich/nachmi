#include "DisplaySettings.h"
#include "../common/DBus.h"
#include "../common/Log.h"
#include <QtDBus/qdbusconnection.h>

static const char kService[] = "com.contiautomotive.DisplayManager";
static const char kPath[] = "/com/contiautomotive/DisplayManager";
static const char kIface[] = "com.contiautomotive.BacklightControl";

static QDBusMessage call(const char *method, const QVariantList &args = QVariantList())
{
    return callLogged("display", kService, kPath, kIface, method, args, 2000);
}

DisplaySettings::DisplaySettings()
{
    QDBusConnection::systemBus().connect(kService, kPath, kIface, "BacklightChanged", this, SLOT(onBacklight(int, int)));
}

DisplaySettings::~DisplaySettings()
{
    if (dark_)  // quitting: this one waits, so the panel is on before we are gone
        call("SetHMIDarkMode", QVariantList() << 0);
}

// a change: sent without waiting (a tap must not wait for the DisplayManager); its answer is only logged
static void send(QObject *context, const char *method, int v)
{
    callAsync("display", kService, kPath, kIface, method, QVariantList() << v, context, nullptr, 2000);
}

void DisplaySettings::refresh()
{
    callAsync("display", kService, kPath, kIface, "GetBacklightParams", QVariantList(), this, [this](const QDBusMessage &r) {
        available_ = r.type() == QDBusMessage::ReplyMessage;
        if (available_) {
            // three out arguments, or one struct of three: dayNight, backlight, error
            QVariantList l = r.arguments().size() >= 2 ? r.arguments() : plainDBus(r.arguments().value(0)).toList();
            if (l.size() >= 2) {
                night_ = l[0].toInt() == 1;
                brightness_ = l[1].toInt();
            }
            logLine("display", QString("backlight %1, %2").arg(brightness_).arg(night_ ? "night" : "day"));
        }
        emit changed();
    }, 2000);
}

void DisplaySettings::onBacklight(int backlight, int dayNight)
{
    brightness_ = backlight;
    night_ = dayNight == 1;
    logLine("display", QString("BacklightChanged %1, %2").arg(backlight).arg(night_ ? "night" : "day"));
    emit changed();
}

void DisplaySettings::setBrightness(int v)
{
    if (v < 0 || v > maxLevel())
        return;
    send(this, "SetHMIBacklight", v);
    brightness_ = v;  // shown at once; BacklightChanged from the DisplayManager corrects it
    emit changed();
}

void DisplaySettings::screenOff()
{
    send(this, "SetHMIDarkMode", 1);
    dark_ = true;
    emit changed();
}

void DisplaySettings::wake()
{
    send(this, "SetHMIDarkMode", 0);
    dark_ = false;
    emit changed();
}
