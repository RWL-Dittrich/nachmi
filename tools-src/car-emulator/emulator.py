#!/usr/bin/env python3
"""Car emulator: a virtual car for running nachmi-hmi on the laptop (plan and usage: car-emulator.md).

Serves, on the D-Bus bus in DBUS_SESSION_BUS_ADDRESS (the HMI gets the same address as its "system bus"):
- com.contiautomotive.sensor /com/contiautomotive/sensor ISensorConnection.getSockAddress, and behind each address
  a peer-to-peer ISensorServer at /com/contiautomotive/sensorserver (getSignals, setSignals, ...), with the real
  daemon's quirks: one connection per address, a connection limit, errors for unknown ids;
- com.ovip.hmi.ClimateService /OClimateHMIService getStructuredata (status line derived from the state).
- a wireless Android Auto adapter with the USB service, Android Auto daemon and AudioManager around it
  (androidauto.py), and an iPhone with the CarPlay daemon (carplay.py), plugged in and out from the web page.
- the radio core and the media service with a USB stick and a Bluetooth phone (media.py).
And a web page with sliders on http://localhost:PORT (web/index.html, JSON API in Web.post).

usage: /usr/bin/python3 tools-src/car-emulator/emulator.py [--port 8765] [--preset NAME] [--ignore-orders]
Every order the HMI sends is printed as "ORDER <id> <value>" (newhmi/test/climate-check.sh reads it).
"""
import argparse, glob, json, math, os, re, tempfile, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import dbus, dbus.mainloop.glib, dbus.server, dbus.service
from gi.repository import GLib

import androidauto, carplay, contactbook, media, model, parkaid, positioning, power, syssettings, telephony, wifi

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
BASE_PRESET = "parked-2026-10-29"
SERVER_IFACE = "com.contiautomotive.sensor.ISensorServer"
ERR = "org.freedesktop.DBus.Error.Failed"


def load_names():
    names = {}
    for line in open(os.path.join(ROOT, "car-controls", "signal-ids.txt")):
        m = re.match(r"(\d+) (\S+)$", line.strip())
        if m:
            names[int(m.group(1))] = m.group(2)
    return names


class Car:
    """Everything shared between D-Bus (GLib main thread) and the web server (its threads), behind one lock."""

    def __init__(self, ignore_orders):
        self.lock = threading.Lock()
        self.state = {}             # signal id -> payload bytes
        self.stamps = {}            # signal id -> the car's sample time (ms), sent as the record's status
        self.mode = "up"            # up | down (calls fail) | slow (replies after 3 s)
        self.ignore_orders = ignore_orders
        self.max_connections = 8
        self.connections = 0
        self.orders = []            # newest last
        self.held = {}              # order id -> press time
        self.version = 0
        self.preset = None
        self.replay = None
        self.names = load_names()

    def changed(self):
        self.version += 1

    def load_preset(self, name):
        s = dict(model.DEFAULTS)
        for n in (BASE_PRESET, name):
            data = json.load(open(os.path.join(HERE, "presets", n + ".json")))
            s.update({int(k): bytes.fromhex(v) for k, v in data["signals"].items()})
        with self.lock:
            self.state, self.preset = s, name
            self.changed()

    def order(self, sid, value):
        with self.lock:
            note = ""
            if value == 1:
                self.held[sid] = time.time()
                if self.ignore_orders:
                    note = "ignored (car ignores orders)"
                elif sid in model.REACTIONS:
                    model.REACTIONS[sid](self.state)
                else:
                    note = "no reaction modelled"
            else:
                self.held.pop(sid, None)
            self.orders.append({"t": time.strftime("%H:%M:%S"), "id": sid, "name": self.names.get(sid, "?"),
                                "value": value, "note": note})
            del self.orders[:-200]
            self.changed()
        print("ORDER %d %d %s" % (sid, value, note), flush=True)


CAR = None


def _param(self, records):
    """A vehicle-settings write: the read id follows the value (the car's BSI answer). As on the car (2026-12-21), 54 = 1
    makes it take the screen value of every setting: 0 for one never sent since the start."""
    with self.lock:
        self.screen = getattr(self, "screen", {})
        self.screen.update(records)
        if self.screen.get(model.PARAM_FLAG) == b"\x01" and any(sid == model.PARAM_FLAG for sid, _ in records):
            for sid, read in model.VEHICLE_WRITES.items():
                if sid not in model.APART and read in self.state:
                    self.state[read] = self.screen.get(sid, b"\x00")
        for sid, data in records:
            if sid in model.VEHICLE_WRITES and len(data) == 1:
                self.state[model.VEHICLE_WRITES[sid]] = data
            elif sid in model.CHARGE_WRITES:
                self.state[model.CHARGE_WRITES[sid]] = data
            elif sid == model.TYRE_RESET and data == b"\x01":
                self.state[664] = b"\x04"
                self.state[602] = bytes([(self.state.get(602, b"\x00")[0] + 1) & 0xff])
        self.changed()
    print("PARAM " + " ".join("%d=%s" % (sid, data.hex()) for sid, data in records), flush=True)


Car.param = _param




def drive_thread(profile, gyro):
    """Performance screen run (newhmi/src/car/Performance): 1.5 s standing, then a constant 3.4722 m/s^2 for 16.5 s
    (0-100 in 8.00 s, 80-120 3.20 s, quarter mile 15.22 s) turning left at 6 deg/s, then braking at 0.8 g to a stop.
    Speed 368 (2 bytes big-endian, 0.01 km/h) and, with gyro, 4097 (GENIVI TGyroscopeData, little-endian) every 50 ms,
    stamped on a 50 ms clock as the car does, the speed only when it changes (none while standing, as the car); without gyro 4097 is removed (the car does not serve it)."""
    import struct
    a, base, v, k = 100 / 3.6 / 8, int(time.monotonic() * 1000) // 50 * 50, 0.0, 0
    with CAR.lock:
        CAR.drive = gen = getattr(CAR, "drive", 0) + 1  # a new drive ends the one before
        if not gyro:
            CAR.state.pop(4097, None)
    while True:
        s = k * 0.05 - 1.5
        if profile == "demo":  # endless pull for showing the launch flames: 0.37-0.55 g, back to 0 at 600 km/h
            v = 0.0 if s <= 0 or v > 600 / 3.6 else v + 9.80665 * (0.46 + 0.09 * math.sin(s * math.pi / 3)) * 0.05
            yaw = 0.0
        elif s <= 0:
            v, yaw = 0.0, 0.0
        elif s <= 16.5:
            v, yaw = a * s, 6.0
        else:
            v, yaw = max(0.0, a * 16.5 - 0.8 * 9.80665 * (s - 16.5)), 0.0
        with CAR.lock:
            if CAR.drive != gen:
                return
            t = base + k * 50
            b = struct.pack(">H", int(round(v * 3.6 * 100)))
            if CAR.state.get(368) != b:  # like the car: a new sample (and stamp) only when the speed changes
                CAR.state[368], CAR.stamps[368] = b, t
            if gyro:
                CAR.state[4097], CAR.stamps[4097] = struct.pack("<QffffI4x", t, yaw, 0, 0, 25.0, 0x0F), t
            CAR.changed()
        if (s > 25 and profile != "demo") or CAR.drive != gen:  # stopped at 23.9 s
            return
        k += 1
        time.sleep(0.05)


# ----------------------------------------------------------------------------------------------- D-Bus side
class SensorServer(dbus.service.Object):
    """ISensorServer on one peer connection."""

    @dbus.service.method(SERVER_IFACE, in_signature="ai", out_signature="a(iiay)",
                         async_callbacks=("reply", "error"))
    def getSignals(self, ids, reply, error):
        with CAR.lock:
            mode, missing = CAR.mode, [int(i) for i in ids if int(i) not in CAR.state]
            records = [dbus.Struct((i, CAR.stamps.get(int(i), 0), dbus.ByteArray(CAR.state[int(i)])), signature="iiay")
                       for i in ids if int(i) in CAR.state]
        if mode == "down":
            return error(dbus.exceptions.DBusException("emulator: connection down", name=ERR))
        if missing:  # the real daemon fails the whole call, without saying which id (car 2026-11-01)
            return error(dbus.exceptions.DBusException(
                "One or more SignalId do not exist or not supported for reception", name=ERR))
        if mode == "slow":
            GLib.timeout_add(3000, lambda: reply(dbus.Array(records, signature="(iiay)")) and False)
        else:
            reply(dbus.Array(records, signature="(iiay)"))

    @dbus.service.method(SERVER_IFACE, in_signature="a(iiay)", out_signature="")
    def setSignals(self, records):
        # the cluster's navigation widget (newhmi NavExport, ADR-0022): logged whole, one message per call
        if records and (91 <= int(records[0][0]) <= 100 or 302 <= int(records[0][0]) <= 328
                        or 934 <= int(records[0][0]) <= 1069):
            print("NAVEXPORT " + " ".join("%d=%s" % (int(r[0]), bytes(r[2]).hex()) for r in records), flush=True)
            return
        if any(int(r[0]) in model.VEHICLE_WRITES or int(r[0]) in model.CHARGE_WRITES or int(r[0]) in (model.PARAM_FLAG, model.TYRE_RESET) or int(r[0]) in model.DRIVER_DISPLAY_WRITES for r in records):
            return CAR.param([(int(r[0]), bytes(r[2])) for r in records])
        for sid, status, data in records:
            data = bytes(data)
            if len(data) != 1 or data[0] > 1:
                raise dbus.exceptions.DBusException("One or more signals are not supported by setSignals", name=ERR)
            CAR.order(int(sid), data[0])

    # shortcut: registrations are accepted but no newSignalNotification is sent (nachmi-hmi polls getSignals).
    @dbus.service.method(SERVER_IFACE, in_signature="ai", out_signature="")
    def registerFor(self, ids):
        pass

    @dbus.service.method(SERVER_IFACE, in_signature="ai", out_signature="")
    def unRegisterFor(self, ids):
        pass

    @dbus.service.method(SERVER_IFACE, in_signature="i", out_signature="ai")
    def getSensorList(self, criteria):
        with CAR.lock:
            return dbus.Array(sorted(CAR.state), signature="i")

    @dbus.service.method(SERVER_IFACE, in_signature="", out_signature="y")
    def getDrivingState(self):
        return dbus.Byte(0)

    @dbus.service.method(SERVER_IFACE, in_signature="", out_signature="u")
    def getCanVersion(self):
        return dbus.UInt32(0)

    @dbus.service.method(SERVER_IFACE, in_signature="", out_signature="ai")
    def getControllerList(self):
        return dbus.Array([], signature="i")


class OneShotServer(dbus.server.Server):
    """One getSockAddress address: accepts one connection, then its socket is gone (as on the unit)."""

    def connection_added(self, conn):
        SensorServer(conn, "/com/contiautomotive/sensorserver")
        self.disconnect()
        path = self.address.split("path=", 1)[-1].split(",")[0]
        if os.path.exists(path):
            os.unlink(path)
        with CAR.lock:
            CAR.connections += 1
            CAR.changed()
        conn.call_on_disconnection(self.closed)
        print("sensor: client connected (%d open)" % CAR.connections, flush=True)

    def closed(self, conn):
        with CAR.lock:
            CAR.connections -= 1
            CAR.changed()
        print("sensor: client gone (%d open)" % CAR.connections, flush=True)


class SensorConnection(dbus.service.Object):
    def __init__(self, bus):
        super().__init__(bus, "/com/contiautomotive/sensor")
        self.dir = tempfile.mkdtemp(prefix="nachmi-emu-")
        self.count = 0
        self.servers = []  # keep the server objects alive

    @dbus.service.method("com.contiautomotive.sensor.ISensorConnection", in_signature="", out_signature="s")
    def getSockAddress(self):
        with CAR.lock:
            if CAR.connections >= CAR.max_connections:
                raise dbus.exceptions.DBusException("The maximum number of connections is reached", name=ERR)
        self.count += 1
        server = OneShotServer("unix:path=%s/ovip-SensorServer%d" % (self.dir, self.count))
        self.servers.append(server)
        return "unix:path=%s/ovip-SensorServer%d" % (self.dir, self.count)


class ClimateService(dbus.service.Object):
    @dbus.service.method("com.ovip.hmi.ClimateHMIService", in_signature="",
                         out_signature="(bbbbssssssssssssssssssssbii)")
    def getStructuredata(self):
        with CAR.lock:
            return dbus.Struct(model.status_line(CAR.state), signature="bbbbssssssssssssssssssssbii")


# ------------------------------------------------------------------------------------------------- web side
def view():
    with CAR.lock:
        return {"version": CAR.version, "preset": CAR.preset, "controls": model.controls_view(CAR.state),
                "auto": model.auto_on(CAR.state), "mode": CAR.mode, "ignoreOrders": CAR.ignore_orders,
                "connections": CAR.connections, "orders": CAR.orders[-60:],
                "held": [{"id": i, "name": CAR.names.get(i, "?"), "since": round(time.time() - t, 1)}
                         for i, t in CAR.held.items()],
                "replay": CAR.replay and {k: CAR.replay[k] for k in ("name", "pos", "total", "speed")},
                "presets": sorted(os.path.basename(p)[:-5] for p in glob.glob(os.path.join(HERE, "presets", "*.json"))),
                "aa": ADAPTER.view(), "carplay": PHONE.view(), "media": MEDIA.view(),
                "power": NSM.view(), "position": POSITION.view()}


def signals_view():
    with CAR.lock:
        ids = sorted(set(CAR.names) | set(CAR.state))
        return [{"id": i, "name": CAR.names.get(i, ""), "hex": CAR.state[i].hex() if i in CAR.state else None}
                for i in ids]


def parse_log(text):
    """`sig` lines of a nachmi-hmi log (SENSORLOG.log / NACHMI.log): 'hh:mm:ss.zzz sig ID status=S bytes=HEX'."""
    events = []
    for m in re.finditer(r"(\d\d):(\d\d):(\d\d)\.(\d{3}) sig (\d+) status=-?\d+ bytes=([0-9a-f]*)", text):
        h, mi, s, ms, sid, data = m.groups()
        events.append((int(h) * 3600 + int(mi) * 60 + int(s) + int(ms) / 1000, int(sid), bytes.fromhex(data)))
    return events


def replay_thread(run):
    t0, start = run["events"][0][0], time.time()
    for i, (t, sid, data) in enumerate(run["events"]):
        while not run["stop"] and (time.time() - start) * run["speed"] < t - t0:
            time.sleep(0.05)
        if run["stop"]:
            break
        with CAR.lock:
            CAR.state[sid] = data
            run["pos"] = i + 1
            CAR.changed()
    with CAR.lock:
        if CAR.replay is run:
            CAR.replay = None
        CAR.changed()


class Web(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def send(self, code, body, ctype="application/json"):
        data = body if isinstance(body, bytes) else json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path == "/":
            try:
                with open(os.path.join(HERE, "web", "index.html"), "rb") as f:
                    return self.send(200, f.read(), "text/html; charset=utf-8")
            except OSError as e:
                return self.send(500, {"error": str(e)})
        if self.path == "/api/state":
            return self.send(200, view())
        if self.path == "/api/signals":
            return self.send(200, signals_view())
        if self.path == "/api/events":  # server-sent events: the state version whenever it changes
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            last = None
            try:
                while True:
                    v = CAR.version
                    if v != last:
                        self.wfile.write(("data: %d\n\n" % v).encode())
                        self.wfile.flush()
                        last = v
                    time.sleep(0.05)
            except (BrokenPipeError, ConnectionResetError):
                return
        self.send(404, {"error": "not found"})

    def do_POST(self):
        try:
            body = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0))) or b"{}")
            return self.send(200, self.post(body))
        except (KeyError, ValueError, TypeError, OSError) as e:
            return self.send(400, {"error": str(e)})

    def post(self, b):
        p = self.path
        if p == "/api/control":  # {"key": "fan", "value": 6}
            with CAR.lock:
                model.set_control(CAR.state, b["key"], int(b["value"]))
                CAR.changed()
        elif p == "/api/raw":  # {"id": 645, "hex": "08"} sets, {"id": 645, "hex": null} removes (getSignals then fails)
            sid = int(b["id"])
            with CAR.lock:
                if b.get("hex") is None:
                    CAR.state.pop(sid, None)
                else:
                    data = bytes.fromhex(b["hex"])
                    if not 1 <= len(data) <= 64:
                        raise ValueError("payload must be 1-64 bytes")
                    CAR.state[sid] = data
                CAR.changed()
        elif p == "/api/emulator":  # {"mode": "up|down|slow", "ignoreOrders": bool}
            with CAR.lock:
                if "mode" in b:
                    if b["mode"] not in ("up", "down", "slow"):
                        raise ValueError("mode: up, down or slow")
                    CAR.mode = b["mode"]
                if "ignoreOrders" in b:
                    CAR.ignore_orders = bool(b["ignoreOrders"])
                CAR.changed()
        elif p == "/api/preset/load":  # {"name": "winter-morning"}
            CAR.load_preset(os.path.basename(b["name"]))
        elif p == "/api/preset/save":  # {"name": "my-test"}: the whole current state
            name = re.sub(r"[^a-z0-9-]", "-", b["name"].lower()).strip("-")
            if not name or name == BASE_PRESET:
                raise ValueError("pick another name")
            with CAR.lock:
                data = {"note": b.get("note", "saved from the emulator page"),
                        "signals": {str(k): v.hex() for k, v in sorted(CAR.state.items())}}
                CAR.preset = name
                CAR.changed()
            with open(os.path.join(HERE, "presets", name + ".json"), "w") as f:
                json.dump(data, f, indent=1)
        elif p == "/api/drive":  # {"profile": "launch", "gyro": true}: a scripted run for the Performance screen; "demo": an endless pull (launch flames)
            threading.Thread(target=drive_thread, args=(b.get("profile", "launch"), bool(b.get("gyro", True))),
                             daemon=True).start()
        elif p == "/api/replay":  # {"text": <log text>, "name": ..., "speed": 1}
            events = parse_log(b["text"])
            if not events:
                raise ValueError("no 'sig' lines in that log")
            run = {"events": events, "pos": 0, "total": len(events), "speed": max(0.1, float(b.get("speed", 1))),
                   "name": b.get("name", "log"), "stop": False}
            with CAR.lock:
                if CAR.replay:
                    CAR.replay["stop"] = True
                CAR.replay = run
                CAR.changed()
            threading.Thread(target=replay_thread, args=(run,), daemon=True).start()
        elif p == "/api/aa":  # {"action": ...}: the Android Auto adapter (plug, unplug, exit), the iPhone (cp…), Wi-Fi, volume knob, USB stick and Bluetooth phone (media.py), day/night and a Bluetooth pairing request (syssettings.py), a phone call coming in or ended by the other side (telephony.py)
            act = {"plug": ADAPTER.plug, "unplug": ADAPTER.unplug, "exit": ADAPTER.exit_to_car,
                   "cpplug": PHONE.plug, "cpunplug": PHONE.unplug, "cpback": PHONE.back_to_car,
                   "cpretake": PHONE.retake_quick, "cpretakeslow": PHONE.retake_slow,
                   "cpcall": PHONE.ring, "cpcallend": PHONE.hang_up, "cpself": PHONE.self_connect, "cpnostate": PHONE.no_state,
                   "ignoff": lambda: (ADAPTER.audio.set_car_on(False), NSM.ignition(False)),
                   "ignon": lambda: (ADAPTER.audio.set_car_on(True), NSM.ignition(True)),
                   "ignrace": NSM.race_next,
                   "cprace": ADAPTER.audio.cp_race, "cpmusic": PHONE.music, "cpmusicstop": PHONE.music_stop,
                   "wifidrop": lambda: WIFI.drop(False), "wifiback": lambda: WIFI.drop(True),
                   "volup": lambda: ADAPTER.audio.knob(1), "duck": ADAPTER.audio.duck, "voldown": lambda: ADAPTER.audio.knob(-1),
                   "mute": ADAPTER.audio.mute, "aarefuse": lambda: ADAPTER.audio.refuse.update({39: 1}),
                   "callrefuse": lambda: ADAPTER.audio.refuse.update({10: 1}),
                   "usbplug": lambda: MEDIA.mms.plug_usb(True), "usbunplug": lambda: MEDIA.mms.plug_usb(False),
                   "btconnect": lambda: MEDIA.mms.connect_bt(True), "btdisconnect": lambda: MEDIA.mms.connect_bt(False),
                   "daynight": SYS.display.toggle_day_night, "btpair": SYS.bt.pair,
                   "callin": TEL.ts.ring, "callanswer": TEL.ts.answer_on_phone, "callend": TEL.ts.hangup}[b["action"]]
            GLib.idle_add(lambda: act() and False)
        elif p == "/api/replay/stop":
            with CAR.lock:
                if CAR.replay:
                    CAR.replay["stop"] = True
        else:
            raise KeyError("unknown endpoint " + p)
        return view()


def main():
    global CAR, ADAPTER, PHONE, WIFI, MEDIA, NSM, PARKAID, POSITION, SYS, TEL
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--port", type=int, default=8765)
    ap.add_argument("--preset", default=BASE_PRESET)
    ap.add_argument("--ignore-orders", action="store_true")
    a = ap.parse_args()
    CAR = Car(a.ignore_orders)
    CAR.load_preset(a.preset)

    dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
    bus = dbus.SessionBus()
    names = [dbus.service.BusName(n, bus) for n in ("com.contiautomotive.sensor", "com.ovip.hmi.ClimateService")]
    sensor = SensorConnection(bus)
    ClimateService(bus, "/OClimateHMIService")
    ADAPTER = androidauto.Adapter(bus, lambda: CAR.changed())
    names += ADAPTER.names
    PHONE = carplay.Phone(bus, lambda: CAR.changed(), ADAPTER.log_line)
    NSM = power.Nsm(bus, lambda: CAR.changed(), ADAPTER.log_line)
    PARKAID = parkaid.ParkAid(bus, ADAPTER.log_line)
    names.append(PHONE.name)
    WIFI = wifi.Wifi(bus, ADAPTER.log_line)  # connman and wifimgr for the developer settings
    names += WIFI.names
    MEDIA = media.Media(bus, ADAPTER.log_line, lambda: CAR.changed())
    names += MEDIA.names
    PHONE.mms = MEDIA.mms
    POSITION = positioning.Positioning(bus, ADAPTER.log_line)
    names.append(POSITION.name)
    SYS = syssettings.SysSettings(bus, ADAPTER.log_line)  # carinfo, DisplayManager, Bluetooth manager (System settings)
    names += SYS.names
    TEL = telephony.Phone(bus, ADAPTER.log_line)  # TelephonyService and SoundGenerator (Bluetooth calls)
    names += TEL.names
    CONTACTS = contactbook.ContactBook(bus)  # cbManager: the phone book files (phone app)
    names += CONTACTS.names

    web = ThreadingHTTPServer(("127.0.0.1", a.port), Web)
    web.daemon_threads = True
    threading.Thread(target=web.serve_forever, daemon=True).start()
    print("car emulator: http://localhost:%d  (preset %s, %d D-Bus names)" % (a.port, a.preset, len(names)),
          flush=True)
    try:
        GLib.MainLoop().run()
    except KeyboardInterrupt:
        pass
    finally:
        for f in glob.glob(os.path.join(sensor.dir, "*")):
            os.unlink(f)
        os.rmdir(sensor.dir)


if __name__ == "__main__":
    main()
