// The platform set-up the vendor apps send to the Android Auto and CarPlay daemons once at boot (boot capture
// 2026-11-01, notes/boot-capture-2026-11-01.md). With the early start (ADR-0017) the vendor apps never run, so our
// adapters send it themselves, only when bootMode() is on; started from the stick (nachmi.cmd) the vendor apps have
// already sent it and nothing here is used.
#pragma once
#include <QtCore/qvariant.h>
#include <functional>

// NACHMI_BOOT is set: started at boot instead of the vendor HMI (bootstart/, ADR-0017).
bool bootMode();

// This car's own values come from the unit, never from the source (ADR-0018).
// The car's Bluetooth address: conti_pan's MAC, the file nachmi-aa reads too. Empty while conti_pan is not up.
// NACHMI_BTADDR overrides it (laptop checks).
QString carBluetoothAddress();
// Runs fn when the address is known: at once if it is, else when conti_pan appears (asked every 500 ms).
class QObject;
void whenCarBluetoothKnown(QObject *context, std::function<void()> fn);
// CarPlay display UUID and Android Auto vehicle id.
// shortcut: where the unit keeps the vendor's own is not known, so ours are made once and kept in SystemStore::dir()
// (a phone sees a new car once); read the vendor's instead when notes/car-data-wanted.md has the place.
QString carPlayDisplayUuid();
QString androidAutoVehicleId();

// One D-Bus call on the daemon's object: interface suffix ("Configuration"), method, arguments.
using DaemonCall = std::function<void(const char *iface, const char *method, const QVariantList &args)>;

// Android Auto (AAPService), the vendor AndroidAutoApp's 14 Configuration calls in its order. Not included: the video
// configuration and the activation, which VendorAndroidAuto::activate sends (ours, not the vendor's, video set-up).
void sendAapBootConfig(const DaemonCall &call);

// CarPlay (cedc), the vendor CarPlay app's audio and video set-up before its activation. The client properties are
// VendorCarPlay's (it owns that struct and widens the display).
void sendCedcBootConfig(const DaemonCall &call);
// setVideoConfiguration, which makes the daemon's video windows at the display size of the client properties: only
// after setClientProperties, as the vendor app does (sent before it, CarPlay had no picture: car 2026-11-11).
void sendCedcVideoConfig(const DaemonCall &call);

// AudioManager: the sound setting only the vendor audio app restores at boot (AVC). Sent at start in boot mode.
class QObject;
void sendAudioBootConfig(QObject *context);

// Bluetooth: what the vendor ConnectivityApplication does at boot (Enable, which wakes the chip, host name, pairable,
// the reconnection list from the history, AutoReconnect), so paired phones come back. `done` after the last reply.
void sendBluetoothBootConfig(QObject *context, std::function<void()> done);

// Car off: Bluetooth.Manager.Disable, as the vendor did (radiorec 2026-10-31): the phone drops at once, the chip sleeps.
// sendBluetoothBootConfig brings it back (the vendor's own sequence after a Disable).
void sendBluetoothOff(QObject *context);

// With NACHMI_HEARTBEAT=<file> (set by bootstart/run.sh): writes a growing number there every 5 s from the GUI
// thread, so run.sh can tell a frozen HMI (still running, no longer drawing or answering) from a working one.
void startHeartbeat(QObject *context);

// Builds every call and checks its D-Bus signature against the vendor apps' own marshalling (the daemons'
// introspection is out of date for AAPService's session configuration). Prints "boot config selftest: ok" or the
// first mismatch; returns 0 if ok. NACHMI_SELFTEST (main.cpp).
int bootConfigSelfTest();
