# newhmi: our replacement HMI

One Qt 5.5 process for the centre display (ADR-0007), built from the "nachmi HMI" design system (link under
References): black and blue, climate always in the side columns, rounded cards. Vendor `ovip-sys-*` apps get
stopped. Climate values come read-only from the Sensor Framework over its peer connection (ADR-0004,
`car-controls/climate-endpoints.md` §2): climate (§2.1 there), outside temperature, battery % and range
(`car-controls/vehicle-data.md`). Values without data show `--`; every control without a
function is dimmed and captioned "NOT IMPLEMENTED"; tapping it shows a notice.

## Layout

| Path | What |
|---|---|
| `src/main.cpp` | composition root only: builds the parts below and hands them to QML (ADR-0012, "Code structure") |
| `src/shell/` | `IviShell`: shows the window fullscreen, registers it with the compositor as `nachmi` (`NACHMI_HMI_IVI_ID` overrides), places other programs' surfaces, logs `first frame`; `FrameRate` (QML `frameRate.animating`, and 50 fps while a finger is on the screen; commands through one shell started with us, ADR-0002); `DirectTouch` (ADR-0010); `IconProvider` (`image://icon/<name>/<colour>`: the tinted icons of `Icon.qml`, one plain Image each) |
| `src/car/` | `SensorReader`: one peer connection to the Sensor Framework, `getSignals` of the climate ids plus 405/744/755 every 200 ms (ids that are only logged and the Car settings ids: once a second, and with every poll for 3 s after a write) (and right after each order), decoded into the QML context object `carData`; logs every raw signal change. `CarOrders` (QML `carOrders.send(id, v)`, `canWrite(id)`): climate orders for ids allowed by `NACHMI_WRITES` (ADR-0009). `ClimateDecode` (pure, self-tested). `StatusLineLog`: logs every vendor status-line change. `WheelKeys` (QML `wheelKeys`): the steering-wheel keys from `/dev/vuc_key` (the stopped vendor master read them; record layout in `notes/wheel-keys-and-presets.md`), every record logged as `keys: <hex>`; with media on, seek steps radio favourites (long: seeks) or USB/Bluetooth tracks (`main.cpp`), source/list open Media and mute pauses (`main.qml`); `NACHMI_WHEEL_KEYS` overrides the device. `NACHMI_HEADLESS=1` (with `-platform minimal`): no window, readers and log only |
| `src/projection/` | `ProjectionScreen` (QML `projection`: `shown`, `androidAuto`, `carPlay`, `show()`, `hide()`): which phone projection is shown, placed beside the left column; sources behind the `ProjectionSource` port: `VendorAndroidAuto` (ADR-0011: starts Android Auto by itself when the wireless adapter appears, serves its audio source), `OwnAndroidAuto` (our nachmi-aa: shown while its surface `NACHMI_AA` exists, 1:1 at (288, 0)) and `VendorCarPlay` (no audio yet). What the phone plays (QML `projection.title`, `artist`, `album`, `cover`, `playing`, `position`, `duration`): nachmi-aa's media file (OwnAndroidAuto) or the iPhone's mms device (VendorCarPlay). Both talk to their daemon only after our first frame and once it is on the bus. `VendorBootConfig`: with `NACHMI_BOOT` (early start, ADR-0017, `bootstart/`) they also send the daemons' set-up the vendor apps send at boot, and `PowerState` registers the NSM session; from the stick none of it runs (check: `bootstart/test/hmi-check.sh`) |
| `src/media/` | ADR-0014. `RadioTuner` (QML `radio`): the car's radio core brsCore over its binary protocol (`RadioProtocol`, pure, self-tested with car bytes): station, radio text, presets (8 favourites), station lists, seek, list update, station logos from `/media/datastore/radio` (`NACHMI_RADIO_LOGOS`). `MediaPlayer` (QML `player`): USB stick and Bluetooth phone through mms (Cinemo); serves `IAudioSource.media` as the vendor media app did; library read-only from mms's SQLite database (`/var/lib/mms`, `NACHMI_MMS_DIR`). `AudioRoute` (QML `audioRoute`): which main source plays, `select(id)` (1 radio, 48 USB, 50 Bluetooth, 39 Android Auto, 35 CarPlay), `pause()`/`resume()` through the router as the vendor (system property 12 / 38), so the radio pauses too. All start after the startup screen; only with `NACHMI_MEDIA` (stick file `nachmi/media`) |
| `src/dev/` | `DevNetwork` (QML `devNetwork`, ADR-0013): System settings > Wi-Fi & SSH: join a Wi-Fi network (connman + our passphrase agent), the car's hotspot (vendor wifimgr), SSH for root on either (`scripts/devnet.sh`, Dropbear from `tools-src/dropbear`); everything undone at exit (`devnet.sh restore`, also run by `nachmi.cmd`) |
| `src/settings/` | System settings' vendor services, which keep running under our HMI: `DateTimeSettings` (QML `dateTime`, CarInfo: time from GPS or by hand, 12/24 h, date format, time zone, summer time), `DisplaySettings` (`display`, DisplayManager: brightness, day/night, screen off), `BluetoothSettings` (`bluetooth`, btsvc_main: paired phones, calls/music per phone, forget, answering pairing requests; shared with the Phone menu), `SystemStore` (`systemStore`: our own `system.json` next to `sound.json`, reset). Signatures in `notes/system-settings.md`. They are called only while a section shows |
| `qml/modules/Settings.qml` | System settings (design SystemSettings): a hub of 8 tiles, each a section with `components/SectionHeader.qml` (back to the hub): `SettingsBluetooth` (+ pairing sheet), `SoundTab`, `SettingsDisplay`, `SettingsDateTime` (`components/SetterUnit.qml`), `SettingsLanguage` (units, written as car settings), Privacy (not available), `SettingsWifi` (`components/PasswordKeyboard.qml` + `Key.qml`, `SshStrip.qml`), `SettingsAbout`; `win.settingsSection` / `win.openSettings(section)`; a phone's pairing request opens Bluetooth |
| `qml/modules/Car.qml` | Car settings (design CarSettings): a hub of 6 categories (`components/HubTile.qml`), `CarCategory` = one card per group of `vehicle.items` (category, group from `VehicleSettings`), rows in `CarSettingRow` (switch, duration, level, ambient colour swatches), `CarCharging`; `win.carSection` / `win.openCar(section)` |
| `src/common/` | log line format, system bus helpers |
| `qml/main.qml` `car`, `orders`, `frames`, `phone` | `carData`, `carOrders`, `frameRate`, `projection`, or inert stand-ins in a preview; plus derived state (`autoOn`, `acOn`, `fanText`, `tempText()`, `airTo()`); keys and codes follow the vendor status line |
| `qml/main.qml` | shell: top bar (outside temp, title, clock), left column (Home, driver temperature), right column (settings, fan, AUTO + A/C; no seat heating: the car takes it only from its own key), `Loader` for the module, notice toast |
| `qml/Theme.qml` | the design system's tokens (singleton, `qml/qmldir`) |
| `qml/components/` | `HmiButton` (with `implemented`, `order`), `NotImplemented` caption, `Card`, `AppTile`, `SideColumn`, `Icon`, `Label`, `LogoTile` (station logo / cover or initials), `MediaRow` (88px list row), `CardTitle` (accent icon + name at the top of a card), `ScrollFrames` (50 fps while its list scrolls; in every Flickable/ListView) |
| `qml/modules/Home.qml` | range card, app tiles (Climate opens the climate screen; Android Auto shows its state and reopens it; Media shows what plays and opens the Media screen; Car opens Car settings), **Restore factory HMI** |
| `src/car/Performance` + `qml/modules/Performance.qml` | design PerformanceScreen / PerformanceSlider (QML `perf`): while the screen shows, speed 368, gyro 4097 and accelerometer 12289 every 50 ms on the Sensor Framework peer, timed on the car's own sample time (the record's status); G-meter (the force you feel; lateral = speed × yaw rate, slider without the gyro), runs 0-50 / 0-100 / 80-120 / quarter / half mile, bests in `performance.json` next to `system.json`; logs `perf: done: …` and a once-a-second `perf: t= v= gLong= yaw= gLat= acc=` trace for calibration; self-check at start (`perf: self-check ok`). Home tile under Car |
| `qml/modules/Media.qml` | design MediaScreen / MediaStations / MediaUsb: now playing, favourites (tap recall, hold save) or the station list with Update list, the USB library (folders, artists, albums, songs), the source bar (FM, DAB, AM, USB, Bluetooth, Android Auto, CarPlay) |
| `qml/modules/Climate.qml` | temperature dial, fan and air distribution, toggle bar; each control works when its order id is in `NACHMI_WRITES`, else it is dimmed with "NOT IMPLEMENTED" |
| `qml/icons/*.svg` | white line icons, tinted by `Icon` |
| `build.sh` | cross-build → `build/nachmi-hmi` + `build/qml/` |
| `build-host.sh` | laptop build with the laptop's Qt 5.5.1 (`work/qt55-host`) → `build-host/nachmi-hmi` + `build-host/qml/` (car emulator) |
| `src/car/Energy` + `qml/modules/Energy.qml` | design EnergyScreen (QML `energy`, opened from the range card on Home): this trip from SensorReader's `rawValues` (744 battery % x 46 kWh usable, 404 odometer, 346 range, 368 speed); the battery level is a line through its 1 % steps, so consumption and the per-10 km bars (`components/BarChart.qml`) are not jumpy; one trip per run of our HMI, the last 10 in `energy.json` next to `system.json`; logs `energy: …` at each battery step; self-check at start (`energy: self-check ok`) |
| `test/` | `checks.sh [name...]`: every check below at once (about 25 s), one line each; `cardata-check.sh`: car data to the phones (nachmi-aa state file with GPS, battery, range, outside temperature; CarPlay NMEA sentences checked by the fake cedc; vehicle status to the fake mms); `power-check.sh`: screen off with the car against the fake Node State Manager; `camera-check.sh`: the reverse camera page (signal 483, park sensors, close and view through the fake parkaid); `touch-check.sh`: the side columns' touch areas (HmiButton `touchLeft/Right/Top/Bottom`) neither overlap nor leave their column; `settings-check.sh`: System settings against the emulator's fake CarInfo, DisplayManager and Bluetooth manager (time, format, zone, summer time, brightness, screen off, connect, forget, pairing) and the units; `vehicle-check.sh`: Car settings' writes (allowed id sent and confirmed by the fake car, others refused; the tyre reset refused while moving, then sent and answered); `sound-check.sh`: the Sound tab's AudioManager calls (bands, ambiance, loudness, all sources, presets, balance, fader, distribution, speed volume); `dev-check.sh`: developer settings against the emulator's fake connman/wifimgr (join with a wrong and the right password, hotspot, restore at exit); `devnet-dry.cmd`: `devnet.sh` on the unit's busybox (`scripts/unit-dryrun.sh`, stubs in `test/devnet-stubs`); `shot.qml`: screenshot probe (`nachmi-hmi [keyboard] test/shot.qml` on the WSLg display); `energy-check.sh`: the Energy data against the emulator (a 30 km drive in odometer steps, battery 80 -> 75 %, range; the trip kept at the next start); `perf-check.sh`: the Performance data against the emulator's scripted launch (`/api/drive`: exact 0-100 8.00 s, 80-120 3.20 s, quarter mile 15.22 s, left turn, braking; bests stored; without the gyro the slider); `climate-check.sh`: self-check of the car side against the car emulator (below); `aa-check.sh`: Android Auto auto-start against the emulator's fake adapter (laptop build); `cp-check.sh`: the adapter plugged in before the HMI starts, and CarPlay (split off aa-check so both run at once); `cpvideo-check.sh`: CarPlay's picture against the emulator daemon's video rules (an answer within 5 s of every video status): the iPhone taking the screen under the reverse camera, giving it back and taking it again at once, a late video, plugged in again, car off and on; `projsize-check.sh`: the Android Auto & CarPlay size; `volume-check.sh`: volume panel and drawer against the emulator's fake AudioManager (knob, mute, per-sink SetVolume); `shot.qml volume`: screenshot with the drawer open; `shot.qml module:Media delay:6000 [source:USB] [tab:Stations] out:x.png` against the emulator; `media-check.sh`: radio (favourites store/recall/remove, seek, band, list update with progress, pause), USB (switch, pause/play through the router, next, library, picking a song, shuffle/repeat) and steering-wheel keys (a FIFO in place of `/dev/vuc_key`) against the emulator's fake radio core and media service (`media-probe.qml`; `KEEP=1` keeps the logs) |

## Code structure

One folder per feature (ADR-0012). Screens are QML (`qml/modules/`) and never need `main.cpp`; a new car function
or vendor service is a class in its folder plus one line in `main.cpp` to build it and hand it to QML. Commands from
QML are method calls on typed objects; car values are keys in `carData`. A tap never waits for the car or a vendor service:
changes go out without blocking (`callAsync` in `src/common/DBus.h`, `asyncCall` for the Sensor Framework), and a car
setting shows the tapped value at once in `Theme.pending` grey until the car confirms it. Classes that talk to a vendor service do
nothing until our first frame is drawn and their service is on the bus. Log line formats are an interface: the
tests and `nachmi.cmd` grep them. Both build scripts compile every `.cpp` under `src/` and run moc on every header
with `Q_OBJECT`.

**Startup:** Home shows as soon as it has been drawn once (`startup: Home shown after N ms`; the black startup
screen fades onto it) and `projection.startSources()`, the radio and the media player start then. Every other module
is then built behind Home, one after the other, by an asynchronous Loader (built in slices between frames, so the
screen keeps reacting), and drawn once under the module on screen (`win.warming` names it; Qt 5.5 compiles QML and
shaders on first use, so a first visit was slow). A module starts nothing while `win.warming` names it (Settings,
Media and Performance check it). A module the driver opens before its turn is built at once. New modules go in
`preloadModules`. Until 2026-11-10 all of them were built behind a loading bar first (~15 s on the car).
Modules are built once and kept (`page`: one Loader per module, only the current one visible): rebuilding on every
visit cost up to 0.6 s on the car (Media; Settings over 1.5 s), keeping them costs almost nothing (car values notify
only on change, hidden items are not drawn). So a module reacts to being shown (`onVisibleChanged`), not to being
created. The preload logs `startup: <module> built in N ms` (looked at every 100 ms) and `startup: screens prepared in N ms`.

**Restore factory HMI** (Home, tap twice) quits our HMI. `scripts/unit/nachmi.cmd` restores the vendor HMI
whenever our HMI exits, so quitting is the way back.

QML is loaded from disk, not compiled in, so QML-only changes need no rebuild. Write Qt 5.5 QML only
(`QtQuick 2.5`, `QtQuick.Window 2.2`, `QtGraphicalEffects 1.0`); the host's Qt 5.15 accepts newer syntax the
unit rejects (for example `;` between child objects on one line).

## Build

```bash
sh build.sh          # needs work/qt55-src (notes/qmlrun-build.md); fails on glibc/libstdc++ newer than the unit's
```

## Check without the car

Runs the binary on the unit's own Qt 5.5 under qemu. QML errors of `main.qml` and the active module are
printed; it then aborts at OpenGL context creation (no GPU under qemu), which is expected.

```bash
source ~/nachmi/env.sh
env -i PATH="$PATH" LC_ALL=C QT_PLUGIN_PATH=$NACHMI_ROOTFS/usr/lib/qt5/plugins \
  QML2_IMPORT_PATH=$NACHMI_ROOTFS/usr/lib/qt5/qml \
  qemu-arm-static -L $NACHMI_ROOTFS build/nachmi-hmi -platform offscreen
```

PC preview with the host's Qt 5.15 (`qmlscene`, `qml-module-qtquick2`, `qml-module-qtquick-window2` and
`qml-module-qtgraphicaleffects` are installed): `qmlscene qml/main.qml`. To use the unit's Peugeot fonts, point
`FONTCONFIG_FILE` at a config that includes `/etc/fonts/fonts.conf` and adds
`$NACHMI_ROOTFS/usr/lib/fonts` as a `<dir>`. Screenshots with `grabToImage` on the window's `contentItem` have
a transparent background (the window colour is not part of the grab).

Car readers: `sh test/climate-check.sh` runs `build/nachmi-hmi` (window and headless) on the unit's Qt under qemu
against the car emulator (`../tools-src/car-emulator`, base preset = bytes recorded on the car) and checks decoded
values, log lines, and that a button press reaches the car and its reaction comes back.

## Run on the laptop (car emulator)

`sh build-host.sh` builds `build-host/nachmi-hmi` with Qt 5.5.1 built for the laptop (`../notes/qt55-host-build.md`;
the car runs 5.5.0, so QML behaves the same), without the vendor `wl_ivi` and in a normal window. `../tools-src/car-emulator/run.sh` starts a virtual car (fake Sensor Framework with the unit's quirks)
plus this HMI, and serves http://localhost:8765: sliders for every value the HMI shows, a raw editor for all
signals, the orders the HMI's buttons send, presets and replay of car logs. Details: `../car-emulator.md`.

## Run on the unit

`scripts/unit/nachmi.cmd` (dry run: see its header and ADR-0006). On the stick: `nachmi.cmd` in the root and
a copy of `build/` as `nachmi/hmi/`. It waits for boot to finish, stops every vendor HMI unit and SurfaceManager
(parkaid keeps running), runs our HMI from `/tmp/nachmi` and restores the vendor HMI when ours exits: Restore
button, crash, or stick pulled. Logs: `NACHMI-logs/<run start>-<copy>/` on the stick, a new folder per copy. Ignition off and on undoes everything.

## Not done yet

- systemd unit with watchdog/restart and the install layout under `/usr/bin/ovip/` (ADR-0001, ADR-0007); until
  then `nachmi.cmd` starts it.
- Car writes (ADR-0009, ADR-0020): the buttons and settings send only for the ids in `NACHMI_WRITES`
  (`nachmi/writes` on the stick, `conf/writes` on the unit; `none` turns them all off). Without it, the build's
  default list in `main.cpp` is used: the ids the owner's car has used since 2026-12-16.
- Direct touch (ADR-0010) is untested on the car: `main.cpp` reads `/dev/input/handwriting0` (evdev plugin) to
  skip the touch driver's 9-frame hold and drops the compositor's copy; `nachmi/touch` = `wayland` turns it off.
- Reversing camera over our HMI: parkaid keeps running, but its picture with SurfaceManager stopped is untested.
- 25/50 fps switch (ADR-0002) is untested on the car: QML writes `carData.animating` while the screen change
  runs; `main.cpp` runs `xs-output-control -o 0 -i 1`, and 500 ms after the last animation
  `ovip-sys-framerate-reduction.sh nachmi end` (also on exit and in `nachmi.cmd`'s restore).

- Media (ADR-0014) is off on the car until it has run there (`nachmi/media`). Radio and Bluetooth values are
  checked against a recording of the vendor HMI; from vendor code only: removing a favourite (`d0 46`), radio pause
  through the router, the wheel-key press sequence, the USB values (artwork, shuffle/repeat, playing a chosen song).
  Not done: AM (this car's vendor HMI has none), traffic announcements and AM noise control (RadioApp's), the station
  on the instrument cluster, CarPlay audio (`IAudioSource.dipo`).

## References

- Design system (Claude Design, private to the owner): https://claude.ai/artifact/2oESqmXYVJQqjfRwPUzuE7.
  It leads: `qml/Theme.qml` and the shell are rebuilt from its tokens and screens (black + blue, side climate
  columns, rounded cards). The current QML still has the first, plain shell.
- PSA developer portal, infotainment page (`developer.groupe-psa.io/webportal/v1/overview/infotainment-system/`):
  covers only Web Portal apps (HTML on QtWebKit 5.5 in Wave 3/4, ES5 + CSS2). Useful bits: NAC Wave 4 web
  engine is QtWebKit 5.5.0; `Device.GetHMITheme()` theme ids for Peugeot are 0-5, 8, 9.
