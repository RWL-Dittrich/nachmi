// Display for System settings (design: SettingsDisplay; notes/sysinfo-2026-10-29.md "Display and brightness"): the
// vendor's DisplayManager (DispMgrDaemon), which keeps running under our HMI. com.contiautomotive.DisplayManager,
// /com/contiautomotive/DisplayManager, interface com.contiautomotive.BacklightControl: SetHMIBacklight(i) -> i,
// GetBacklightParams() -> (dayNight, backlight, error), BacklightChanged(backlight, dayNight), SetHMIDarkMode(i) (the
// vendor's DARK screen: panel off until a touch or a key).
// shortcut: the brightness range on this car is unknown; levels 0..maxLevel (10, or 15 / 100 when the car reports a
// larger value) are sent raw; check the logged GetBacklightParams on the car.
// QML (`display`): available, brightness, maxLevel, night, dark; refresh(), setBrightness(v), screenOff(), wake().
#pragma once
#include <QtCore/qobject.h>
#include <QtDBus/qdbusmessage.h>

class DisplaySettings : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(int brightness READ brightness NOTIFY changed)
    Q_PROPERTY(int maxLevel READ maxLevel NOTIFY changed)
    Q_PROPERTY(bool night READ night NOTIFY changed)
    Q_PROPERTY(bool dark READ dark NOTIFY changed)
public:
    DisplaySettings();
    ~DisplaySettings();  // never leave the panel dark behind us
    bool available() const { return available_; }
    int brightness() const { return brightness_; }
    int maxLevel() const { return brightness_ > 15 ? 100 : brightness_ > 10 ? 15 : 10; }
    bool night() const { return night_; }
    bool dark() const { return dark_; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setBrightness(int v);
    Q_INVOKABLE void screenOff();
    Q_INVOKABLE void wake();

signals:
    void changed();

private slots:
    void onBacklight(int backlight, int dayNight);

private:
    bool available_ = false, night_ = false, dark_ = false;
    int brightness_ = 7;
};
