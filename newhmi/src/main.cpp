// nachmi-hmi - our replacement HMI for the centre display (one process, ADR-0007). This file only builds the parts
// and hands them to QML; each part lives in its own folder (README "Code structure"):
//   shell/       the vendor compositor (IVI), frame rate, direct touch
//   car/         Sensor Framework: car values (carData), climate orders, decoding
//   projection/  Android Auto / CarPlay on our screen, behind ProjectionScreen
//   dev/         developer settings: Wi-Fi, the car's hotspot, SSH (undone when we end)
//   media/       radio (brsCore), USB and Bluetooth (mms), which source plays (AudioManager)
//   settings/    System settings: date and time (CarInfo), display, Bluetooth phones, our own stored settings
// Usage: nachmi-hmi [-platform wayland] [path/to/main.qml]
// NACHMI_HEADLESS=1 (with -platform minimal): no window, only the car readers and their log on stderr.
// Without a path it loads qml/main.qml next to the binary, so QML can change without a rebuild.
// NACHMI_HMI_IVI_ID (default "nachmi") is the id the root window registers under with the compositor's
// wl_ivi protocol; the vendor compositor only manages windows registered this way.
#include "car/CameraFill.h"
#include "car/CarOrders.h"
#include "car/CarVolume.h"
#include "car/ClimateDecode.h"
#include "car/Energy.h"
#include "car/Performance.h"
#include "car/PowerState.h"
#include "car/Position.h"
#include "car/ReverseCamera.h"
#include "car/SensorReader.h"
#include "car/VehicleSettings.h"
#include "car/DriverDisplay.h"
#include "car/StatusLineLog.h"
#include "car/WheelKeys.h"
#include "common/DBus.h"
#include "common/Log.h"
#include "dev/DevNetwork.h"
#include "media/AudioRoute.h"
#include "media/MediaPlayer.h"
#include "media/RadioTuner.h"
#include "media/SoundSettings.h"
#include "projection/EvModel.h"
#include "projection/CarDataFeed.h"
#include "settings/BluetoothSettings.h"
#include "settings/LogDump.h"
#include "settings/DateTimeSettings.h"
#include "settings/DisplaySettings.h"
#include "settings/SystemStore.h"
#include "projection/ProjectionScreen.h"
#include "projection/OwnAndroidAuto.h"
#include "projection/ClusterDiag.h"
#include "projection/ClusterNav.h"
#include "projection/VendorAndroidAuto.h"
#include "projection/VendorBootConfig.h"
#include "projection/VendorCarPlay.h"
#include "shell/IconProvider.h"
#include "shell/DirectTouch.h"
#include "shell/FrameRate.h"
#include "shell/FpsCounter.h"
#include "shell/PanelRate.h"
#include "shell/IviShell.h"
#include "phone/Contacts.h"
#include "phone/PhoneCalls.h"
#include <QtCore/qfile.h>
#include <QtCore/qscopedpointer.h>
#include <QtCore/qsocketnotifier.h>
#include <csignal>
#include <sys/socket.h>
#include <unistd.h>
#include <QtCore/qtimer.h>
#include <QtCore/qurl.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qsurfaceformat.h>
#include <QtGui/qwindow.h>
#include <QtQml/qqmlapplicationengine.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlcontext.h>
#include <QtQml/qqmlpropertymap.h>

// SIGTERM (nachmi.cmd's restore, the unit powering down) quits through the event loop, so the destructors run:
// held orders released, the network put back, the panel left on. The handler only writes to a socket (signal-safe).
static int termFds[2];
static void onTerm(int) { char c = 1; (void)::write(termFds[0], &c, 1); }

int main(int argc, char **argv)
{
    if (qEnvironmentVariableIsSet("NACHMI_SELFTEST"))  // test/climate-check.sh
        return climateSelfTest() | radio::radioSelfTest() | cameraFillSelfTest() | bootConfigSelfTest()
               | LogDump::selfTest() | DriverDisplay::selfTest() | PanelRate::selfTest() | ClusterNav::selfTest()
               | ClusterDiag::selfTest();
    bool directTouch = DirectTouch::wanted();
    if (directTouch)
        qputenv("QT_QPA_GENERIC_PLUGINS", QByteArray("evdevtouch:") + DirectTouch::kDevice);
    // The vendor's systemd DefaultEnvironment sets QSG_ATLAS_SIZE_LIMIT=1 (its UI uses compressed textures, which an atlas
    // cannot hold): that puts every icon in a texture of its own, so nothing batches and each one is a draw call. Ours are
    // plain images.
    qunsetenv("QSG_ATLAS_SIZE_LIMIT");
    QGuiApplication app(argc, argv);
    // An alpha window, as the vendor HMI's: the reverse camera's picture (parkaid's surface) lies under it and shows
    // where we draw nothing (main.qml hides our UI while it is on). NACHMI_OPAQUE=1: no alpha (no camera picture),
    // if the blending ever costs frames (ADR-0002).
    if (!qEnvironmentVariableIsSet("NACHMI_OPAQUE")) {
        QSurfaceFormat f = QSurfaceFormat::defaultFormat();
        f.setAlphaBufferSize(8);
        QSurfaceFormat::setDefaultFormat(f);
    }
    QString qml = app.arguments().size() > 1 ? app.arguments().last()
                                             : QGuiApplication::applicationDirPath() + "/qml/main.qml";

    // Car values (keys as in main.qml) and orders (ADR-0009).
    QQmlPropertyMap carData;
    SensorReader sensors(&carData);
    // Car writes (ADR-0020): NACHMI_WRITES lists the ids, "all" or "none"; unset or empty: the ids the owner's car
    // has used since 2026-12-16, plus 120 (automatic high beam, 2026-12-20), 165 (privacy, 2026-12-22) and 91 (the phone's turns to the cluster,
    // ADR-0022; it stands for all of NavExport's ids) (not in the headless logger, which never writes). CarOrders and
    // VehicleSettings each still accept only the ids they know.
    QByteArray writes = qgetenv("NACHMI_WRITES");
    if (writes.isEmpty() && !qEnvironmentVariableIsSet("NACHMI_HEADLESS"))
        writes = "91,120,253,254,257,258,259,260,261,262,265,266,270,278,279,280,54,69,62,61,66,64,65,67,68,60,63,53,87,163,162,86,72,78,168,167,82,80,49,50,52,215,216,70,71,74,75,85,77,218,219,220,130,128,165";
    else if (writes == "none")
        writes.clear();
    CarOrders orders(sensors, writes);
    // the phone's turns to the cluster's navigation widget (ADR-0022): when the writes name 91 (guidance on; in the
    // default list) or are "all"; NACHMI_CLUSTER_NAV picks the message families
    ClusterNav clusterNav(writes == "all" || writes.split(',').contains("91"),
                          NavExport::families(qgetenv("NACHMI_CLUSTER_NAV")));
    VehicleSettings vehicle(sensors, writes);  // Car settings, and the units in System settings
    sensors.addSlowIds(vehicle.ids());  // settings: once a second, and at once after a write
    ReverseCamera camera;  // the reverse camera's page (main.qml) over parkaid's picture
    sensors.addIds(ReverseCamera::ids());
    QObject::connect(&sensors, &SensorReader::values, &camera, &ReverseCamera::onValues);
    QObject::connect(&sensors, &SensorReader::values, &vehicle, &VehicleSettings::onValues);
    QObject::connect(&sensors, &SensorReader::rawValues, &vehicle, &VehicleSettings::onRawValues);
    StatusLineLog statusLine;
    FrameRate frameRate;
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [&orders]() { orders.releaseAll(); });
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, termFds) == 0) {
        QSocketNotifier *term = new QSocketNotifier(termFds[1], QSocketNotifier::Read, &app);
        QObject::connect(term, &QSocketNotifier::activated, [&app]() { logLine("hmi", "SIGTERM: quitting"); app.quit(); });
        ::signal(SIGTERM, onTerm);
    }
    // Headless: only the car readers and their log (scripts/unit/sensorlog.cmd runs it next to the vendor HMI).
    if (qEnvironmentVariableIsSet("NACHMI_HEADLESS")) {
        // NACHMI_PROBE=<id>,<id>,... (scripts/unit/orderprobe.cmd): 4 taps, 6 s apart, twice 300 ms then twice 1 s
        // long; tap i sends the i-th id of the list (repeated), e.g. 253,254 = temperature +, -, +, -.
        const QList<QByteArray> ids = qgetenv("NACHMI_PROBE").split(',');
        for (int i = 0; !ids.first().isEmpty() && i < 4; ++i) {
            const int at = 8000 + i * 6000, hold = i < 2 ? 300 : 1000, probe = ids.at(i % ids.size()).toInt();
            QTimer::singleShot(at, &orders, [&orders, probe]() { orders.send(probe, 1); });
            QTimer::singleShot(at + hold, &orders, [&orders, probe]() { orders.send(probe, 0); });
        }
        return app.exec();
    }

    CarVolume carVolume;  // the knob and steering-wheel volume, for the VolumeDisplay
    IviShell shell;
    // shows parkaid's picture under our window while the camera is on
    camera.attach(shell, qEnvironmentVariableIsSet("NACHMI_HMI_IVI_ID") ? qgetenv("NACHMI_HMI_IVI_ID") : QByteArray("nachmi"));
    ProjectionScreen projection(shell);
    QObject::connect(&camera, &ReverseCamera::changed, [&]() { projection.setCameraShown(camera.shown()); });
    VendorCarPlay carPlay(projection);  // asked first: CarPlay wins when both are connected
    AapAudio aapAudio;  // Android Auto's audio routing, for either of the two
    OwnAndroidAuto ownAndroidAuto(projection, shell, aapAudio);  // nachmi-aa: when it runs, the vendor daemon is stopped
    VendorAndroidAuto androidAuto(projection, aapAudio);
    projection.addSource(&carPlay);
    projection.addSource(&ownAndroidAuto);
    // the cluster's view, for the phone's map on it (only nachmi-aa uses it)
    sensors.addIds({ OwnAndroidAuto::kClusterViewId });
    QObject::connect(&sensors, &SensorReader::values, [&ownAndroidAuto](const QHash<int, int> &v) {
        if (v.contains(OwnAndroidAuto::kClusterViewId))
            ownAndroidAuto.setClusterView(v.value(OwnAndroidAuto::kClusterViewId));
    });
    // Cluster diagnostics (Developer settings): Normal, Map only, Test pattern; in P only (gear 439 is polled already)
    ClusterDiag clusterDiag(clusterNav, ownAndroidAuto);
    QObject::connect(&sensors, &SensorReader::values, &clusterDiag, &ClusterDiag::onValues);
    projection.addSource(&androidAuto);

    // Day/night for the projections (notes/projection-night-mode.md): nachmi-aa's SensorService sends night mode while
    // /tmp/night_mode_enabled exists (it looks every 250 ms); CarPlay's daemon gets setDayNightState.
    const QString nightFile = qEnvironmentVariableIsSet("NACHMI_NIGHT_FILE") ? QString(qgetenv("NACHMI_NIGHT_FILE"))
                                                                            : QString("/tmp/night_mode_enabled");
    QFile::remove(nightFile);  // a stale one from an earlier run
    QObject::connect(&sensors, &SensorReader::nightChanged, [&carPlay, nightFile](bool night) {
        logLine("car", night ? "night" : "day");
        if (night)
            QFile(nightFile).open(QIODevice::WriteOnly);
        else
            QFile::remove(nightFile);
        carPlay.setNight(night);
    });

    // GPS, battery, range, outside temperature to both phones (notes/projection-vehicle-data.md).
    Energy::selfCheck();
    EvModel::selfTest();  // logs "energy: maps model self-check ok" or "... FAILED"  // logs "energy: self-check ok: ..." or "... FAILED"
    Performance::selfCheck();  // logs "perf: self-check ok" or "... FAILED" with the run times
    if (!CarDataFeed::selfTest())
        logLine("carfeed", "NMEA self-check FAILED");
    Position position;
    CarDataFeed carFeed(position, carData, carPlay);

    DevNetwork devNetwork;  // its destructor puts the car's network settings back

    // Media (design MediaScreen, ADR-0014), only with NACHMI_MEDIA set (nachmi.cmd: nachmi/media on the stick) until
    // it has run on the car; without it none of it exists and QML shows Media as not implemented. They talk to the
    // car's services only after the startup screen (main.qml).
    const bool mediaOn = qEnvironmentVariableIsSet("NACHMI_MEDIA");
    QScopedPointer<AudioRoute> audioRoute(mediaOn ? new AudioRoute : 0);
    QScopedPointer<RadioTuner> radio(mediaOn ? new RadioTuner : 0);
    QScopedPointer<MediaPlayer> player(mediaOn ? new MediaPlayer(*audioRoute) : 0);
    // The steering-wheel keys the stopped vendor master read: logged always. While our Android Auto runs and plays
    // (with media off: always), seek (the e-208's thumbwheel), its push and the phone key go to the phone. With media,
    // seek steps the radio's favourites (long: seeks) or the USB/Bluetooth tracks, as the vendor HMI did (radiorec).
    // Source, list and mute: main.qml.
    // Bluetooth calls (also those made in Android Auto): their audio routes, answer and hang up (design PhoneCall)
    PhoneCalls calls;
    calls.start();
    Contacts contacts;  // the phone book and call list (design PhoneContacts); synced again after each call, as the vendor did
    contacts.start();
    QObject::connect(&calls, &PhoneCalls::changed, [&calls, &contacts]() {
        static QString last;
        if (!last.isEmpty() && calls.state().isEmpty())
            contacts.sync();
        last = calls.state();
    });
    WheelKeys wheelKeys;
    QObject::connect(&wheelKeys, &WheelKeys::volumeKey, &carVolume, &CarVolume::knobTurned);
    QObject::connect(&wheelKeys, &WheelKeys::pressed, [&](const QString &key, const QString &kind) {
        // the phone key answers a ringing call (hold: declines) and hangs up (short or hold) before anything else gets it
        if (key == "phone" && calls.wheelKey(kind)) {
            logLine("keys", QString("phone %1: the call").arg(kind));
            return;
        }
        // the assistant key: Siri or the Google Assistant on the phone that is projected (main.qml shows it)
        if (key == "voice") {
            if (carPlay.connected())
                carPlay.siri();
            else if (ownAndroidAuto.connected())
                ownAndroidAuto.sendKey("voice");
            else
                logLine("keys", "voice: no CarPlay or own Android Auto connected");
            return;
        }
        int dir = key == "seekUp" ? 1 : key == "seekDown" ? -1 : 0;
        int source = mediaOn ? audioRoute->source() : 0;
        logLine("keys", QString("%1 %2, main source %3").arg(key).arg(kind).arg(source));
        if (ownAndroidAuto.connected() && (!mediaOn || source == AudioRoute::kAndroidAuto)) {
            const char *word = dir > 0 ? "next" : dir < 0 ? "previous" : key == "ok" ? "playpause"
                             : key == "phone" ? "call" : 0;
            if (word)
                ownAndroidAuto.sendKey(word);
            return;
        }
        if (!mediaOn || !dir)
            return;
        if (audioRoute->source() == AudioRoute::kRadio)
            kind == "long" ? radio->seek(dir) : radio->stepPreset(dir);
        else if (audioRoute->source() == AudioRoute::kUsb || audioRoute->source() == AudioRoute::kBluetooth)
            dir > 0 ? player->next() : player->previous();
    });

    PowerState power;  // screen off with the car (main.qml: black while carPower.screenOn is false)
    // car off also ends Android Auto and CarPlay (notes/hmi-power-off.md "Projection")
    QObject::connect(&power, &PowerState::screenOnChanged, [&]() { projection.setCarOn(power.screenOn()); });
    power.start();
    if (bootMode())  // early start (ADR-0017): the sound setting the vendor audio app would have restored
        sendAudioBootConfig(&app);
    startHeartbeat(&app);  // only with NACHMI_HEARTBEAT (bootstart/run.sh): a frozen UI counts as a crash there

    DropCompositorTouch dropTouch([&projection](double x) { return projection.covers(x); });
    if (directTouch) {
        app.installEventFilter(&dropTouch);
        QTimer::singleShot(2000, []() {
            fprintf(stderr, "%s touch: %s\n", qPrintable(stamp()), DirectTouch::loaded()
                    ? "direct from Handwriting (evdev)" : "evdev plugin did not start, using the compositor's (late) touch");
        });
    }
    // a finger on the screen: 50 fps (shell/FrameRate). Installed last, so it runs first and sees every release, also
    // one dropTouch swallows (a drag that ends over the projection would otherwise keep 50 fps on).
    app.installEventFilter(&frameRate);

    qmlRegisterType<CameraFill>("Nachmi", 1, 0, "CameraFill");  // the reverse camera's ground memory
    QQmlApplicationEngine engine;
    engine.addImageProvider("icon", new IconProvider(QGuiApplication::applicationDirPath() + "/qml/icons"));  // Icon.qml
    engine.rootContext()->setContextProperty("carData", &carData);
    engine.rootContext()->setContextProperty("carPower", &power);
    SoundSettings sound;  // System settings, Sound
    engine.rootContext()->setContextProperty("sound", &sound);
    // System settings: the vendor services that keep running under us (they are called only once QML shows a section)
    SystemStore systemStore;
    FpsCounter frameCounter(systemStore);  // Developer settings; nothing while off
    PanelRate panelRate(systemStore);  // Developer settings: 60 Hz (experimental), set again at start when on
    QObject::connect(&systemStore, &SystemStore::wasReset, &sound, &SoundSettings::forget);
    // Display, Android Auto & CarPlay size (design SettingsDisplay): stored here, given to the sources when they start
    projection.setSize(systemStore.value("projectionSize", "left").toString());
    QObject::connect(&projection, &ProjectionScreen::sizeChanged, [&]() { systemStore.setValue("projectionSize", projection.size()); });
    QObject::connect(&systemStore, &SystemStore::wasReset, [&]() { projection.setSize("left"); });
    DateTimeSettings dateTime(systemStore);
    DisplaySettings display;
    // Display, Driver display: Personal 1 / 2; at the early start also re-sent at boot, as the vendor master did
    DriverDisplay driverDisplay(vehicle, systemStore, bootMode());
    engine.rootContext()->setContextProperty("driverDisplay", &driverDisplay);
    BluetoothSettings bluetooth;
    // Bluetooth follows the car (owner, 2026-11-05): off at car off (the phone drops, as Android Auto and CarPlay do),
    // and woken again at car on with the vendor ConnectivityApplication's set-up, then the list read again. The unit
    // boots when the car is opened: at the early start nothing has woken the chip yet, so a phone joins only at car on
    // (a phone that joined earlier took a call the car did not play, 2026-11-04). From the stick the vendor app has
    // woken it already. Wi-Fi: the vendor Internet app's Enable at boot (boot capture 2026-11-01); without it no
    // unifi0 under the early start. It D-Bus-starts wifimgr if needed; sent once, Wi-Fi stays on at car off.
    // Bluetooth is also off for as long as a CarPlay session is on or being connected (VendorCarPlay::bluetoothAllowed).
    static bool btAwake = !bootMode(), wifiSent = !bootMode();
    auto bluetoothFollow = [&app, &power, &bluetooth, &carPlay]() {
        const bool want = power.screenOn() && carPlay.bluetoothAllowed();
        if (want == btAwake)
            return;
        btAwake = want;
        if (want)
            sendBluetoothBootConfig(&app, [&bluetooth]() { bluetooth.refresh(); });
        else
            sendBluetoothOff(&app);
    };
    QObject::connect(&carPlay, &VendorCarPlay::bluetoothAllowedChanged, &app, bluetoothFollow);
    QObject::connect(&power, &PowerState::carSwitchedOn, &app, [&app, bluetoothFollow]() {
        bluetoothFollow();
        if (!wifiSent) {
            wifiSent = true;
            callAsync("dev", "com.contiautomotive.WIFI.MgrService", "/com/contiautomotive/WIFI/WIFIObject",
                      "com.contiautomotive.WIFIManager", "Enable", QVariantList(), &app, nullptr, 15000);
        }
    });
    QObject::connect(&power, &PowerState::screenOnChanged, &app, bluetoothFollow);
    engine.rootContext()->setContextProperty("systemStore", &systemStore);
    engine.rootContext()->setContextProperty("dateTime", &dateTime);
    engine.rootContext()->setContextProperty("display", &display);
    engine.rootContext()->setContextProperty("bluetooth", &bluetooth);
    LogDump logDump;  // About: "Save logs to USB"
    // the signal sweep of the Drive logs page: 5 drives from the switch, the count kept over boots
    QObject::connect(&logDump, &LogDump::sweepChanged, [&]() {
        if (systemStore.value("sweepDrives", 0).toInt() != logDump.sweepLeft())
            systemStore.setValue("sweepDrives", logDump.sweepLeft());
    });
    QObject::connect(&systemStore, &SystemStore::wasReset, [&]() { logDump.setSweepOn(false); });
    QObject::connect(&power, &PowerState::screenOnChanged, [&]() { logDump.setCarOn(power.screenOn()); });
    logDump.setSweepLeft(systemStore.value("sweepDrives", 0).toInt());
    // Not power.screenOn() here: it is true until the car's first answer, so every boot counted as a drive and the
    // boots without one (the unit wakes many times while it charges) used up the 5 (car 2026-11-17 to 11-20: the
    // sweep started 5 s before "car on", and was off again after a night).
    QObject::connect(&power, &PowerState::carSwitchedOn, [&]() { logDump.setCarOn(true); });
    engine.rootContext()->setContextProperty("logDump", &logDump);
    QObject::connect(&projection, &ProjectionScreen::changed, &bluetooth,
                     [&]() { bluetooth.setAndroidAuto(projection.androidAuto() == "connected"); });
    engine.rootContext()->setContextProperty("calls", &calls);
    engine.rootContext()->setContextProperty("contacts", &contacts);
    // About: our build date and the vendor firmware (VERSION_ID in /etc/os-release, e.g. NAC_SOC_SYS_44.07.33.32_NAC)
    engine.rootContext()->setContextProperty("nachmiBuild",
        QDate::fromString(QString(__DATE__).simplified(), "MMM d yyyy").toString("d MMM yyyy"));
    QString firmware;
    QFile osRelease("/etc/os-release");
    if (osRelease.open(QIODevice::ReadOnly))
        for (const QByteArray &line : osRelease.readAll().split('\n'))
            if (line.startsWith("VERSION_ID="))
                firmware = QString(line.mid(11)).remove('"').remove("NAC_SOC_SYS_");
    engine.rootContext()->setContextProperty("firmwareVersion", firmware);
    Performance perf;  // Performance screen: speed, G and timed runs; polls fast only while shown
    engine.rootContext()->setContextProperty("perf", &perf);
    Energy energy;  // Energy screen: trip consumption from the car's history and battery %; the learned capacity
    QObject::connect(&sensors, &SensorReader::rawValues, &energy, &Energy::onRawValues);
    auto capacity = [&carData, &energy]() { carData.insert("capacityWh", qRound(energy.capacityKwh() * 1000)); };
    capacity();  // for Android Auto (CarDataFeed -> nachmi-aa)
    QObject::connect(&energy, &Energy::changed, &carData, capacity);
    {   // Google Maps's model for nachmi-aa, with the consumption learned from the car (it reads the file again)
        double share, perK, fitKm;
        energy.lossFit(share, perK, &fitKm);
        EvModel::update(qEnvironmentVariableIsSet("NACHMI_AA_EV_MODEL") ? QString::fromLocal8Bit(qgetenv("NACHMI_AA_EV_MODEL"))
                                                                         : QGuiApplication::applicationDirPath() + "/ev-model.bin",
                        share, perK, fitKm);
    }
    engine.rootContext()->setContextProperty("energy", &energy);
    engine.rootContext()->setContextProperty("vehicle", &vehicle);
    engine.rootContext()->setContextProperty("camera", &camera);
    engine.rootContext()->setContextProperty("carOrders", &orders);
    engine.rootContext()->setContextProperty("carVolume", &carVolume);
    engine.rootContext()->setContextProperty("frameRate", &frameRate);
    engine.rootContext()->setContextProperty("frameCounter", &frameCounter);
    engine.rootContext()->setContextProperty("panelRate", &panelRate);
    engine.rootContext()->setContextProperty("ivi", &shell);  // the launch effect's own windows (main.qml)
    engine.rootContext()->setContextProperty("projection", &projection);
    engine.rootContext()->setContextProperty("clusterDiag", &clusterDiag);
    engine.rootContext()->setContextProperty("devNetwork", &devNetwork);
    engine.rootContext()->setContextProperty("wheelKeys", &wheelKeys);
    if (mediaOn) {
        engine.rootContext()->setContextProperty("audioRoute", audioRoute.data());
        engine.rootContext()->setContextProperty("radio", radio.data());
        engine.rootContext()->setContextProperty("player", player.data());
    }
    engine.load(QUrl::fromLocalFile(qml));
    if (engine.rootObjects().isEmpty()) {
        fprintf(stderr, "nachmi-hmi: could not load %s\n", qPrintable(qml));
        return 1;
    }
    QWindow *window = qobject_cast<QWindow *>(engine.rootObjects().first());
    if (!window)
        return 1;
    // The vendor daemons start when QML calls projection.startSources(), after the startup screen (design
    // StartupScreen): right after boot their calls can block, and nothing must keep our screen empty (aatest5).
    // nachmi.cmd watches for the "first frame" line (IviShell).
    shell.showWindow(window, qEnvironmentVariableIsSet("NACHMI_HMI_IVI_ID") ? qgetenv("NACHMI_HMI_IVI_ID") : QByteArray("nachmi"));
    return app.exec();
}
