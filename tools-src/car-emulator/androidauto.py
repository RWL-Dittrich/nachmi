"""Fake wireless Android Auto adapter for the car emulator (notes/projection.md, recording 2026-10-30).

Serves what nachmi-hmi's Projection talks to, with the signatures of the real unit:
- com.contiautomotive.USBService: USB.Manager DeviceAdded/DeviceRemoved and the Devices property on
  /com/contiautomotive/USB/MgrObject; the adapter's Device / Configuration / Interface objects with their properties.
- com.contiautomotive.AAPService /com/contiautomotive/AAPService: CEDevice.connect, ResourceSynchronization.set*,
  and the signals the real daemon sends during a session (connection state, audio and video focus requests).
- com.contiautomotive.Multimedia.AudioManager: CommandInterface.Connect / Disconnect / SetSystemProperty. Like the
  car's router, Connect turns Android Auto's audio source (com.contiautomotive.IAudioSource.aap, served by the HMI as
  the vendor app did) on with AsyncSetSourceState and logs its AckSetSourceState ("AAP source ack <id> <result>").
Like the real adapter it enumerates as an Android phone (18d1:4ee1), gives up after 10 s without connect, and
re-enumerates as an accessory (18d1:2d00) once connected. Every call from the HMI is printed as "AAP <call>".
All D-Bus work runs on the GLib main loop; the web side calls in through GLib.idle_add.
"""
import dbus, dbus.service
from gi.repository import GLib

PROPS = "org.freedesktop.DBus.Properties"
USB = "com.contiautomotive.USB."
BASE = "/com/contiautomotive/USB/devices/soc0/soc_1/2100000_aips_bus/2184000_usb/ci_hdrc_0/usb1"
DEV = BASE + "/1_1"
AAP = "com.contiautomotive.AAPService."
RS = AAP + "ResourceSynchronization"
EXPIRE_S = 10


class PropsObject(dbus.service.Object):
    """Properties.Get from {interface: {name: value}}."""

    def __init__(self, bus, path, props):
        super().__init__(bus, path)
        self.props = props

    @dbus.service.method(PROPS, in_signature="ss", out_signature="v")
    def Get(self, iface, name):
        try:
            return self.props[iface][name]
        except KeyError:
            raise dbus.exceptions.DBusException("no property %s.%s" % (iface, name),
                                                name="org.freedesktop.DBus.Error.InvalidArgs")


class UsbManager(PropsObject):
    @dbus.service.signal(USB + "Manager", signature="o")
    def DeviceAdded(self, path):
        pass

    @dbus.service.signal(USB + "Manager", signature="o")
    def DeviceRemoved(self, path):
        pass


class AapService(dbus.service.Object):
    def __init__(self, bus, adapter):
        super().__init__(bus, "/com/contiautomotive/AAPService")
        self.adapter = adapter

    # Like the car once the vendor app is stopped (aatest2): state 2, connect refused (6) until activated (1).
    @dbus.service.method(AAP + "ServiceControl", in_signature="", out_signature="ii")
    def getSvcActivationState(self):
        return 0, self.adapter.activation

    @dbus.service.method(AAP + "Configuration", in_signature="qa(iuuiuuuu)", out_signature="i")
    def setMultipleVideoConfigurations(self, size, configs):
        self.adapter.call("setMultipleVideoConfigurations", size, [tuple(int(x) for x in c) for c in configs])
        return 0

    # The vendor app's boot set-up (notes/boot-capture-2026-11-01.md), sent by the HMI only at the early start
    # (NACHMI_BOOT, ADR-0017). Signatures from the vendor app's own marshalling, so a wrong type is refused here as on
    # the car. Each is printed as "AAP boot <method> <args>".
    def boot(self, method, *args):
        plain = lambda v: [plain(x) for x in v] if isinstance(v, (list, tuple)) else v
        self.adapter.call("boot", method, *[plain(a) for a in args])
        return 0

    @dbus.service.method(AAP + "Configuration", in_signature="(sa(i))", out_signature="i")
    def setBluetoothConfiguration(self, p): return self.boot("setBluetoothConfiguration", p)

    @dbus.service.method(AAP + "Configuration", in_signature="a(suiii)q", out_signature="i")
    def setSystemAudioConfiguration(self, devices, n): return self.boot("setSystemAudioConfiguration", devices, n)

    @dbus.service.method(AAP + "Configuration", in_signature="(iuu)", out_signature="i")
    def setScreenConfiguration(self, p): return self.boot("setScreenConfiguration", p)

    @dbus.service.method(AAP + "Configuration", in_signature="(uuuui)", out_signature="i")
    def setNavigationConfiguration(self, p): return self.boot("setNavigationConfiguration", p)

    @dbus.service.method(AAP + "Configuration", in_signature="qa(i)", out_signature="i")
    def setKeyConfiguration(self, n, keys): return self.boot("setKeyConfiguration", n, keys)

    @dbus.service.method(AAP + "Configuration", in_signature="s", out_signature="i")
    def setAapIconPath(self, path): return self.boot("setAapIconPath", path)

    @dbus.service.method(AAP + "Configuration", in_signature="(ssssi)", out_signature="i")
    def setVehicleConfiguration(self, p): return self.boot("setVehicleConfiguration", p)

    @dbus.service.method(AAP + "Configuration", in_signature="(sss)", out_signature="i")
    def setCertificateConfiguration(self, p): return self.boot("setCertificateConfiguration", p)

    @dbus.service.method(AAP + "Configuration", in_signature="qa(i)s", out_signature="i")
    def setSensorConfiguration(self, n, sensors, pipe): return self.boot("setSensorConfiguration", n, sensors, pipe)

    @dbus.service.method(AAP + "Configuration", in_signature="(sssss)", out_signature="i")
    def setHeadUnitConfiguration(self, p): return self.boot("setHeadUnitConfiguration", p)

    @dbus.service.method(AAP + "Configuration", in_signature="(bbbbbuu)", out_signature="i")
    def setSessionConfiguration(self, p): return self.boot("setSessionConfiguration", p)

    @dbus.service.method(AAP + "Configuration", in_signature="(bbbbbbbbb)", out_signature="i")
    def setSensorLocationCharacterization(self, p): return self.boot("setSensorLocationCharacterization", p)

    @dbus.service.method(AAP + "Configuration", in_signature="qa(i)", out_signature="i")
    def setFuelType(self, n, types): return self.boot("setFuelType", n, types)

    @dbus.service.method(AAP + "Configuration", in_signature="qa(i)", out_signature="i")
    def setEvConnectorType(self, n, types): return self.boot("setEvConnectorType", n, types)

    @dbus.service.method(AAP + "ServiceControl", in_signature="i", out_signature="i")
    def setSvcActivationState(self, state):
        self.adapter.call("setSvcActivationState", state)
        self.adapter.activation = state
        self.newSvcActivationState(state)
        return 0

    @dbus.service.signal(AAP + "ServiceControl", signature="i")
    def newSvcActivationState(self, state):
        pass

    @dbus.service.method(AAP + "CEDevice", in_signature="si", out_signature="is")
    def connect(self, url, conn_type):
        return self.adapter.connect(url, conn_type)

    @dbus.service.method(AAP + "CEDevice", in_signature="s", out_signature="i")
    def disconnect(self, dev):
        return self.adapter.disconnect(dev)

    @dbus.service.method(RS, in_signature="sii", out_signature="i")
    def setVideoFocus(self, dev, focus, action):
        self.adapter.call("setVideoFocus", dev, focus, action)
        return 0

    @dbus.service.method(RS, in_signature="sii", out_signature="i")
    def setAudioFocus(self, dev, focus, action):
        self.adapter.call("setAudioFocus", dev, focus, action)
        return 0

    @dbus.service.method(RS, in_signature="siii", out_signature="i")
    def setAudioActivationState(self, dev, request, direction, stream):
        self.adapter.call("setAudioActivationState", dev, request, direction, stream)
        return 0

    @dbus.service.signal(AAP + "CEDevice", signature="siii")
    def newConnectionState(self, dev, conn_type, state, error):
        pass

    @dbus.service.signal(RS, signature="si")
    def newVideoFocusReq(self, dev, focus):
        pass

    @dbus.service.signal(RS, signature="si")
    def newAudioFocusReq(self, dev, focus):
        pass

    @dbus.service.signal(RS, signature="siii")
    def newAudioStatus(self, dev, stream, direction, state):
        pass


class AudioManager(dbus.service.Object):
    # Sink volumes as in aarecon's GetListMainSinks (main 10, phone 9, alt mix 18, TTS mix 18); 0-30.
    SINKS = [(1, "SINK_MAIN_INTERN", 10), (3, "SINK_DIRANA_PHONE", 9), (12, "SINK_ALT_MIX", 18), (18, "SINK_TTS_MIX", 18)]

    def __init__(self, bus, adapter):
        super().__init__(bus, "/com/contiautomotive/Multimedia/AudioManager")
        self.adapter = adapter
        self.volumes = {sid: vol for sid, _, vol in self.SINKS}
        self.muted = False
        self.main = 1            # main source on sink 1: the radio plays when the car starts (every car run)
        self.paused = False      # system property 12
        self.history = []        # earlier main sources, newest last
        self.waiting = {}        # AsyncSetSourceState request -> source
        self.refuse = {}         # source -> Connects to refuse, as the car did right after an Android Auto session start (39,
                                 # 2026-11-03) and a call on a booting unit (10, 2026-11-04)
        self.car_on = True       # the ignition (emulator's ignoff / ignon): CarPlay's routes are refused while it is off
        self.race = False        # "cprace": the next refused 35 is made by the router itself 95 ms later
        # sound settings (notes/equalizer.md): per source 13 bass, 14 middle, 15 treble, 16 ambiance, 20 loudness;
        # sink 1: 11 balance, 12 fader, 17 distribution, 26 AVC; system: 33 speed volume. The owner's radio has bass -1.
        self.source_props = {src: {13: 0, 14: 0, 15: 0, 16: 0, 20: 1} for src in (1, 35, 39, 48, 50)}
        self.source_props[1][13] = -1
        self.sink_props = {11: 0, 12: 0, 17: 1, 26: 0}
        self.system_props = {33: 0}
        self.next_req = 100
        for path in ("/audio/source/media", "/AudioSource"):
            bus.add_signal_receiver(lambda req, result, path=path: (adapter.call("media source ack", path, req, result),
                                                                    self._acked(req, result)),
                                    "AckSetSourceState", "org.genivi.audiomanager.IAudioSource", path=path)

        bus.add_signal_receiver(lambda req, result: (adapter.call("source ack", req, result), self._acked(req, result)),
                                "AckSetSourceState", "org.genivi.audiomanager.IAudioSource", path="/audio/source/aap")
        bus.add_signal_receiver(lambda req, result: (adapter.call("carplay source ack", req, result), self._acked(req, result)),
                                "AckSetSourceState", "org.genivi.audiomanager.IAudioSource", path="/audio/source/dipo")

    # Main sources and who serves their IAudioSource (notes/media-stack.md §3): id -> (bus name, object, source name).
    # The radio's is the fake radio core (media.py), USB and Bluetooth the HMI's (as the vendor media app did).
    SOURCES = {1: ("com.continental_corporation.DBus.radioservices.AudioSource", "/AudioSource", "radio"),
               35: ("com.contiautomotive.IAudioSource.dipo", "/audio/source/dipo", "dipo_media"),
               39: ("com.contiautomotive.IAudioSource.aap", "/audio/source/aap", "aap_media"),
               48: ("com.contiautomotive.IAudioSource.media", "/audio/source/media", "usb_audio"),
               50: ("com.contiautomotive.IAudioSource.media", "/audio/source/media", "bt_streaming")}
    SIDE_SOURCES = {10, 11, 92, 17, 20, 21}  # Bluetooth call 10 -> 3, its microphone 11 -> 21, the phone's ring tone 92 -> 3,
                                             # CarPlay's call / FaceTime / Siri microphones -> 44; ids from 101
    # CarPlay's call, FaceTime, Siri (-> 3) and ring tone (-> 1, kept out of the main source switching): the router turns
    # the HMI's source on, and gives the connection a side id
    CARPLAY_CALL_SOURCES = {36: "dipo_phone", 37: "dipo_facetime", 38: "dipo_siri", 8: "dipo_ringtone"}
    CARPLAY_ROUTE_SOURCES = {35, 34, 36, 37, 38, 8, 17, 20, 21}  # every CarPlay route, microphones included

    def set_car_on(self, on):
        self.car_on = on

    def cp_race(self):
        self.refuse[35] = 1
        self.race = True
    CONNECTION_IDS = {1: 1, 35: 6, 39: 3, 48: 4, 50: 5}  # aa-check expects Android Auto's to be 3
    REQUEST_IDS = {39: 38}                         # and its AsyncSetSourceState request to be 38

    def _source_state(self, source, state, req):
        service, path, name = self.SOURCES[source]
        src = dbus.Interface(self.adapter.bus.get_object(service, path, introspect=False), "org.genivi.audiomanager.IAudioSource")
        src.AsyncSetSourceState(dbus.UInt32(req), name, state, reply_handler=lambda r: None,
                                error_handler=lambda e: self.adapter.call("source error", source, e.get_dbus_name()))

    @dbus.service.method("org.genivi.audiomanager.CommandInterface", in_signature="qq", out_signature="nq")
    def Connect(self, source, sink):
        """Like the car's router: one main source on sink 1; the old one is switched off and its connection removed,
        the new one switched on and connected (state 2) once its IAudioSource acks."""
        self.adapter.call("AudioManager.Connect", source, sink)
        source = int(source)
        # Like the car: every CarPlay route refused while it is off (2026-11-30 16:57 35->1, 2026-12-04 09:59 36->3 and
        # 17->44). shortcut: only CarPlay's here; the car refused Android Auto's and Bluetooth calls' too.
        if not self.car_on and source in self.CARPLAY_ROUTE_SOURCES:
            return 7, 0  # E_NOT_POSSIBLE
        if self.refuse.get(source):
            self.refuse[source] -= 1
            if source == 35 and self.race:  # car 2026-12-04 07:37:44: refused, and the router's own route 95 ms later
                self.race = False
                GLib.timeout_add(95, lambda: self.Connect(dbus.UInt16(35), dbus.UInt16(1)) and False)
            return 7, 0  # E_NOT_POSSIBLE
        if source == self.main and int(sink) == 1:
            return 5, 0  # E_ALREADY_EXISTS (car 2026-12-04 07:37:56, 35->1 made by the router)
        if source in self.CARPLAY_CALL_SOURCES:
            dipo = dbus.Interface(self.adapter.bus.get_object("com.contiautomotive.IAudioSource.dipo", "/audio/source/dipo",
                                                              introspect=False), "org.genivi.audiomanager.IAudioSource")
            dipo.AsyncSetSourceState(dbus.UInt32(self._req()), self.CARPLAY_CALL_SOURCES[source], 1, reply_handler=lambda r: None,
                                     error_handler=lambda e: self.adapter.call("source error", source, e.get_dbus_name()))
        if int(sink) != 1 and source in self.SIDE_SOURCES or source in self.CARPLAY_CALL_SOURCES:  # a phone call's routes
            self.side_id = getattr(self, "side_id", 100) + 1
            return 0, self.side_id
        if source not in self.SOURCES:
            return 2, 0  # E_NON_EXISTENT
        old = self.main
        self.paused = False
        if old and old != source:
            self._source_state(old, 2, self._req())
            self.history = [s for s in self.history if s != old] + [old]
            self.RemovedMainConnection(dbus.UInt16(self.CONNECTION_IDS[old]))
        self.main = source
        cid = self.CONNECTION_IDS[source]
        self.NewMainConnection((dbus.UInt16(cid), dbus.UInt16(source), dbus.UInt16(1), dbus.Int16(0), dbus.Int16(1)))
        self.waiting[self.REQUEST_IDS.get(source) or self._req(peek=True)] = source
        self._source_state(source, 1, self.REQUEST_IDS.get(source) or self._req())
        return 0, cid

    def _req(self, peek=False):
        if not peek:
            self.next_req += 1
            return self.next_req
        return self.next_req + 1

    def _acked(self, req, result):
        source = self.waiting.pop(int(req), None)
        if source and source == self.main and int(result) == 0:
            self.MainConnectionStateChanged(dbus.UInt16(self.CONNECTION_IDS[source]), dbus.Int16(2))

    @dbus.service.method("org.genivi.audiomanager.CommandInterface", in_signature="", out_signature="na(qqqnn)")
    def GetListMainConnections(self):
        if not self.main:
            return 0, dbus.Array([], signature="(qqqnn)")
        return 0, [(dbus.UInt16(self.CONNECTION_IDS[self.main]), dbus.UInt16(self.main), dbus.UInt16(1), dbus.Int16(0), dbus.Int16(2))]

    @dbus.service.signal("org.genivi.audiomanager.CommandInterface", signature="(qqqnn)")
    def NewMainConnection(self, connection):
        pass

    @dbus.service.signal("org.genivi.audiomanager.CommandInterface", signature="q")
    def RemovedMainConnection(self, connection):
        pass

    @dbus.service.signal("org.genivi.audiomanager.CommandInterface", signature="qn")
    def MainConnectionStateChanged(self, connection, state):
        pass

    @staticmethod
    def _plist(d):
        return dbus.Array([dbus.Struct((dbus.Int16(k), dbus.Int16(v)), signature="nn") for k, v in sorted(d.items())], signature="(nn)")

    @dbus.service.method("org.genivi.audiomanager.CommandInterface", in_signature="q", out_signature="na(nn)")
    def GetListMainSourceSoundProperties(self, source):
        props = self.source_props.get(int(source))
        return (0, self._plist(props)) if props is not None else (2, self._plist({}))

    @dbus.service.method("org.genivi.audiomanager.CommandInterface", in_signature="q", out_signature="na(nn)")
    def GetListMainSinkSoundProperties(self, sink):
        return (0, self._plist(self.sink_props)) if int(sink) == 1 else (2, self._plist({}))

    @dbus.service.method("org.genivi.audiomanager.CommandInterface", in_signature="", out_signature="na(nn)")
    def GetListSystemProperties(self):
        return 0, self._plist(self.system_props)

    @dbus.service.method("org.genivi.audiomanager.CommandInterface", in_signature="q(nn)", out_signature="n")
    def SetMainSourceSoundProperty(self, source, prop):
        source, kind, value = int(source), int(prop[0]), int(prop[1])
        self.adapter.call("AudioManager.SetMainSourceSoundProperty", source, kind, value)
        if source not in self.source_props:
            return 2
        self.source_props[source][kind] = value
        self.MainSourceSoundPropertyChanged(dbus.UInt16(source), (dbus.Int16(kind), dbus.Int16(value)))
        return 0

    @dbus.service.method("org.genivi.audiomanager.CommandInterface", in_signature="q(nn)", out_signature="n")
    def SetMainSinkSoundProperty(self, sink, prop):
        sink, kind, value = int(sink), int(prop[0]), int(prop[1])
        self.adapter.call("AudioManager.SetMainSinkSoundProperty", sink, kind, value)
        if sink != 1:
            return 2
        self.sink_props[kind] = value
        self.MainSinkSoundPropertyChanged(dbus.UInt16(sink), (dbus.Int16(kind), dbus.Int16(value)))
        return 0

    @dbus.service.signal("org.genivi.audiomanager.CommandInterface", signature="q(nn)")
    def MainSourceSoundPropertyChanged(self, source, prop):
        pass

    @dbus.service.signal("org.genivi.audiomanager.CommandInterface", signature="q(nn)")
    def MainSinkSoundPropertyChanged(self, sink, prop):
        pass

    @dbus.service.method("org.genivi.audiomanager.CommandInterface", in_signature="(nn)", out_signature="n")
    def SetSystemProperty(self, prop):
        """Like the car's router (radiorec): 12 = 1 pauses the main source (state 3), 38 = 0 resumes it (12 back to 0)."""
        kind, value = int(prop[0]), int(prop[1])
        self.adapter.call("AudioManager.SetSystemProperty", kind, value)
        self.system_props[kind] = value
        self.SystemPropertyChanged((dbus.Int16(kind), dbus.Int16(value)))
        if kind == 12 and value == 1 and self.main and not self.paused:
            self.paused = True
            self._source_state(self.main, 3, self._req())
        elif kind == 38 and self.paused:
            self.paused = False
            self.SystemPropertyChanged((dbus.Int16(12), dbus.Int16(0)))
            if self.main:
                self._source_state(self.main, 1, self._req())
        return 0

    @dbus.service.signal("org.genivi.audiomanager.CommandInterface", signature="(nn)")
    def SystemPropertyChanged(self, prop):
        pass

    @dbus.service.method("org.genivi.audiomanager.CommandInterface", in_signature="q", out_signature="n")
    def Disconnect(self, connection):
        """The router falls back to the previous main source by itself (aatest6: radio after Android Auto)."""
        self.adapter.call("AudioManager.Disconnect", connection)
        source = next((s for s, c in self.CONNECTION_IDS.items() if c == int(connection)), None)
        if source and source == self.main:
            self._source_state(source, 2, self._req())
            self.RemovedMainConnection(dbus.UInt16(connection))
            self.main = None
            back = self.history.pop() if self.history else 1
            GLib.timeout_add(100, lambda: self.Connect(dbus.UInt16(back), dbus.UInt16(1)) and False)
        return 0

    # Volume (VolumeDisplay): the car's AudioSystemAdapter calls SetVolume(1, n) for the knob and the steering wheel.
    @dbus.service.method("org.genivi.audiomanager.CommandInterface", in_signature="qn", out_signature="n")
    def SetVolume(self, sink, volume):
        self.adapter.call("AudioManager.SetVolume", sink, volume)
        if sink not in self.volumes or not 0 <= volume <= 30:
            return 2  # E_OUT_OF_RANGE
        self.volumes[int(sink)] = int(volume)
        self.VolumeChanged(sink, volume)
        return 0

    @dbus.service.method("org.genivi.audiomanager.CommandInterface", in_signature="", out_signature="na(qs(nn)nnq)")
    def GetListMainSinks(self):
        return 0, [(dbus.UInt16(sid), name, (dbus.Int16(1), dbus.Int16(0)), dbus.Int16(self.volumes[sid]),
                    dbus.Int16(1 if self.muted and sid == 1 else 2), dbus.UInt16(2)) for sid, name, _ in self.SINKS]

    @dbus.service.signal("org.genivi.audiomanager.CommandInterface", signature="qn")
    def VolumeChanged(self, sink, volume):
        pass

    @dbus.service.signal("org.genivi.audiomanager.CommandInterface", signature="qn")
    def SinkMuteStateChanged(self, sink, state):
        pass

    def knob(self, delta):
        """A turn of the dashboard knob (or a steering-wheel button), as the AudioSystemAdapter does it."""
        self.SetVolume(dbus.UInt16(1), dbus.Int16(max(0, min(30, self.volumes[1] + delta))))

    def duck(self):
        """The car's own drop of the music for a park-sensor beep, in one jump and back (car 2026-11-03 17:10:43:
        sink 1 18 -> 5 -> 18 in 0.4 s)."""
        old = self.volumes[1]
        self.SetVolume(dbus.UInt16(1), dbus.Int16(5))
        GLib.timeout_add(300, lambda: self.SetVolume(dbus.UInt16(1), dbus.Int16(old)) and False)

    def mute(self):
        self.muted = not self.muted
        self.adapter.call("AudioManager.mute", self.muted)
        self.SinkMuteStateChanged(dbus.UInt16(1), dbus.Int16(1 if self.muted else 2))


class Adapter:
    NAMES = ("com.contiautomotive.USBService", "com.contiautomotive.AAPService",
             "com.contiautomotive.Multimedia.AudioManager")

    def __init__(self, bus, changed):
        self.bus, self.changed = bus, changed
        self.names = [dbus.service.BusName(n, bus) for n in self.NAMES]
        self.manager = UsbManager(bus, "/com/contiautomotive/USB/MgrObject", {USB + "Manager": {"Devices": dbus.Array([], signature="o")}})
        self.aap = AapService(bus, self)
        self.audio = AudioManager(bus, self)
        self.objects, self.node, self.device, self.expire = [], 0, "", None
        self.state = "unplugged"     # unplugged | waiting (phone mode, expires) | connected | shown
        self.activation = 2           # daemon: 2 waiting for its controller, 1 active
        self.log = []

    def call(self, *what):
        self.log_line("AAP", " ".join(str(w) for w in what))

    def log_line(self, prefix, line):
        """Printed for the tests, and listed on the page (shared with the fake iPhone, carplay.py)."""
        print(prefix + " " + line, flush=True)
        self.log.append(prefix + " " + line)
        del self.log[:-40]
        self.changed()

    def _set(self, state):
        self.state = state
        self.changed()

    def _enumerate(self, pid):
        """(Re)creates the adapter's USB objects, as the real service does on every enumeration."""
        self._remove_objects()
        self.node += 1
        cfg, intf = DEV + "/c_1", DEV + "/1_1_1_0"
        self.objects = [
            PropsObject(self.bus, DEV, {USB + "Device": {
                "ActiveConfiguration": dbus.ObjectPath(cfg), "Manufacturer": "Google", "ProductId": dbus.UInt16(pid),
                "Properties": dbus.Dictionary({"AOA_protocol": dbus.Int32(2)}, signature="sv")}}),
            PropsObject(self.bus, cfg, {USB + "Configuration": {"Interfaces": dbus.Array([dbus.ObjectPath(intf)], signature="o")}}),
            PropsObject(self.bus, intf, {USB + "Interface": {"NodePath": "/dev/bus/usb/001/%03d" % self.node}}),
        ]
        self.manager.props[USB + "Manager"]["Devices"] = dbus.Array([dbus.ObjectPath(DEV)], signature="o")
        self.manager.DeviceAdded(dbus.ObjectPath(DEV))

    def _remove_objects(self):
        if self.objects:
            for o in self.objects:
                o.remove_from_connection()
            self.objects = []
            self.manager.props[USB + "Manager"]["Devices"] = dbus.Array([], signature="o")
            self.manager.DeviceRemoved(dbus.ObjectPath(DEV))

    # web side (through GLib.idle_add)
    def plug(self):
        if self.state != "unplugged":
            return
        self._enumerate(0x4ee1)
        self._set("waiting")
        self.expire = GLib.timeout_add_seconds(EXPIRE_S, self._expired)

    def _expired(self):
        self.expire = None
        if self.state == "waiting":
            self.call("adapter gave up: no connect within %d s" % EXPIRE_S)
            self.unplug()
        return False

    def unplug(self):
        if self.expire:
            GLib.source_remove(self.expire)
            self.expire = None
        self._remove_objects()
        if self.device:
            self.aap.newConnectionState(self.device, 1, 3, 0)
            self.aap.newConnectionState(self.device, 1, 4, 0)
            self.device = ""
        self._set("unplugged")

    def exit_to_car(self):
        if self.device:
            self.aap.newVideoFocusReq(self.device, 2)

    # D-Bus side: the real daemon's sequence after connect (recording 2026-10-30)
    def connect(self, url, conn_type):
        self.call("connect", url, conn_type)
        if self.activation != 1:
            return 6, ""
        if self.state != "waiting" or url != "usb:///dev/bus/usb/001/%03d" % self.node:
            return 1, ""
        if self.expire:
            GLib.source_remove(self.expire)
            self.expire = None
        self.device = "AAP_DEVICE_" + url
        dev = self.device
        self.aap.newConnectionState(dev, 1, 1, 0)

        def accessory():
            self._enumerate(0x2d00)
            return False

        def connected():
            self.aap.newConnectionState(dev, 1, 2, 0)
            self.aap.newAudioFocusReq(dev, 4)
            self.aap.newVideoFocusReq(dev, 1)
            self._set("connected")
            return False

        def music():
            self.aap.newAudioFocusReq(dev, 1)
            self.aap.newAudioStatus(dev, 3, 2, 1)
            return False

        GLib.timeout_add(200, accessory)
        GLib.timeout_add(800, connected)
        GLib.timeout_add(1500, music)
        return 0, dev

    def disconnect(self, dev):
        """The session ends; the phone leaves accessory mode and enumerates as a phone again (assumed), so a
        controller that connects on DeviceAdded would start a new session. Unknown device: 6, as recorded for ""."""
        self.call("disconnect", dev)
        if not self.device or dev != self.device:
            return 6
        self.aap.newConnectionState(dev, 1, 3, 0)
        self.aap.newConnectionState(dev, 1, 4, 0)
        self.device = ""
        GLib.timeout_add(300, lambda: self._enumerate(0x4ee1) or self._set("waiting") or False)
        return 0

    def view(self):
        return {"state": self.state, "device": self.device, "log": self.log[-20:]}
