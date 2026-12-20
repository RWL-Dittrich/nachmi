"""Fake iPhone and CarPlay daemon (cedc) for the car emulator (notes/projection.md "CarPlay").

Serves com.contiautomotive.cedc /com/contiautomotive/cedc with the real daemon's signatures: ServiceControl
newDeviceAvailabilityState, CEDevice connect / newConnectionState, ResourceSynchronization changeModesRequest /
setVideoActivationState / modesChanged. Modes follow Apple's: main screen = resource 1, owner 1 phone / 2 car,
transfer 1 take / 2 untake (the values nachmi-hmi assumes; no vendor recording exists yet). After connect the phone
takes the screen, as an iPhone does, and starts music (newAudioStatus media start, notes/carplay-audio.md); the
HMI must route source 35 and activate the daemon's audio (setAudioActivationState). Every call from the HMI is
printed as "CP <call>".
"""
import time
import dbus, dbus.service
from gi.repository import GLib

CEDC = "com.contiautomotive.cedc."
# the car's cedc names the iPhone as mms does ("ipod_<serial>", car 2026-11-01): one id for both
DEV = "ipod_00008110-000A1C"


class CedcService(dbus.service.Object):
    def __init__(self, bus, phone):
        super().__init__(bus, "/com/contiautomotive/cedc")
        self.phone = phone

    @dbus.service.method(CEDC + "ServiceControl", in_signature="", out_signature="ii")
    def getSvcActivationState(self):
        return 0, self.phone.activation

    @dbus.service.method(CEDC + "ServiceControl", in_signature="i", out_signature="i")
    def setSvcActivationState(self, state):
        self.phone.call("setSvcActivationState", state)
        self.phone.activation = state
        return 0

    # The vendor app's boot set-up (notes/boot-capture-2026-11-01.md), sent by the HMI only at the early start
    # (NACHMI_BOOT, ADR-0017); signatures from the vendor app's own marshalling. Printed as "CP boot <method> <args>".
    def boot(self, method, *args):
        plain = lambda v: [plain(x) for x in v] if isinstance(v, (list, tuple)) else v
        self.phone.call("boot", method, *[plain(a) for a in args])
        return 0

    @dbus.service.method(CEDC + "Configuration", in_signature="a(iii)a(iii)", out_signature="i")
    def setAudioFormats(self, main, alt): return self.boot("setAudioFormats", main, alt)

    @dbus.service.method(CEDC + "Configuration", in_signature="a(iuu)", out_signature="i")
    def setAudioLatencies(self, latencies): return self.boot("setAudioLatencies", latencies)

    @dbus.service.method(CEDC + "Configuration", in_signature="u", out_signature="i")
    def setAudioBuffer(self, ms): return self.boot("setAudioBuffer", ms)

    @dbus.service.method(CEDC + "Configuration", in_signature="u", out_signature="i")
    def setAvailableKeys(self, keys): return self.boot("setAvailableKeys", keys)

    @dbus.service.method(CEDC + "Configuration", in_signature="a(suiii)q", out_signature="i")
    def setAudioConfiguration(self, devices, n): return self.boot("setAudioConfiguration", devices, n)

    @dbus.service.method(CEDC + "Configuration", in_signature="asq", out_signature="i")
    def setVideoConfiguration(self, layers, n): return self.boot("setVideoConfiguration", layers, n)

    @dbus.service.method(CEDC + "CEDevice", in_signature="si", out_signature="i")
    def connect(self, dev, conn_type):
        return self.phone.connect(dev, conn_type)

    @dbus.service.method(CEDC + "CEDevice", in_signature="s", out_signature="i")
    def requestUI(self, url):
        self.phone.call("requestUI", repr(str(url)))
        return 0

    @dbus.service.method(CEDC + "CEDevice", in_signature="s", out_signature="i")
    def disconnect(self, dev):
        return self.phone.disconnect(dev)

    @dbus.service.method(CEDC + "ResourceSynchronization", in_signature="sa(i)a(iiiiii)s", out_signature="i")
    def changeModesRequest(self, dev, app_states, resources, reason):
        return self.phone.change_modes(dev, [tuple(int(x) for x in r) for r in resources], reason)

    @dbus.service.method(CEDC + "ResourceSynchronization", in_signature="sis", out_signature="i")
    def setVideoActivationState(self, dev, request, layer):
        """Like the daemon: Cinemo refuses the window (3) while the client properties have no display, and for any
        window but the vendor's string (the bare surface name: 3 on the car 2026-11-01/08; aarecon: this one, 0).
        The rest is Phone.video_answer."""
        self.phone.call("setVideoActivationState", dev, request, layer)
        if request == 1 and (not self.props[3] or layer != "?ivi-name=CARPLAY_MAIN_ZONE&opaque=1"):
            return 3
        return self.phone.video_answer(dev, request, layer)

    @dbus.service.method(CEDC + "ResourceSynchronization", in_signature="sia(suiii)", out_signature="i")
    def setAudioActivationState(self, dev, request, devices):
        self.phone.call("setAudioActivationState", dev, request, [tuple(str(d[0]) if i == 0 else int(d[i]) for i in range(5)) for d in devices])
        self.phone.audio_answer(request)
        return 0

    # Configuration client properties, CE_CONF_Properties; made-up vendor values, display 1280x720 at 60 fps,
    # 199x112 mm (CCarPlayScreenType's largest size). As on the car, the display list starts empty: the vendor app
    # deactivated the daemon when nachmi.cmd stopped it (run carplay-novideo, 2026-11-01). setClientProperties keeps
    # what it gets and prints the display and whether every other field came back unchanged.
    # The int lists are a(i) as on the car (run sensorfix-run 2026-11-01), not ai.
    PROPS_SIG = "(a(iii)assa(iuuuuus)ta(suayuuss)a(i)bssa(a(i)a(iiiiii)s)sbsssssassss)"
    PROPS = ([(1, 2, 3)], ["s1"], "s2", [(5, 60, 720, 1280, 112, 199, "uuid-1")], 7,
             [("icon", 1, b"\x01\x02", 2, 3, "f", "g")], [(1,), (2,)], True, "s3", "s4", [([(1,), (2,)], [(1, 2, 3, 4, 5, 6)], "hid")],
             "s5", False, "s6", "s7", "s8", "s9", "s10", ["s11"], "s12", "s13", "s14")

    props = PROPS[:3] + ([],) + PROPS[4:]

    @dbus.service.method(CEDC + "Configuration", in_signature="", out_signature=PROPS_SIG)
    def getClientProperties(self):
        return self.props

    @dbus.service.method(CEDC + "Configuration", in_signature=PROPS_SIG, out_signature="i")
    def setClientProperties(self, props):
        plain = lambda v: [plain(x) for x in v] if isinstance(v, (list, tuple, bytes)) else v
        got = plain(props)
        want = plain(self.props)
        self.props = props
        d = got[3][0]
        rest = got[:3] + got[4:] == want[:3] + want[4:]
        self.phone.call("setClientProperties", "%dx%d px %dx%d mm, rest %s" % (d[3], d[2], d[5], d[4], "same" if rest else "changed: %r" % (got,)))
        return 0

    @dbus.service.method(CEDC + "System", in_signature="i", out_signature="i")
    def setDayNightState(self, state):
        """Like the daemon: 0..2 (2 night), a repeat or a bad value answers 3."""
        self.phone.call("setDayNightState", state)
        if not 0 <= state <= 2 or state == self.phone.day_night:
            return 3
        self.phone.day_night = state
        return 0

    @dbus.service.method(CEDC + "System", in_signature="a(ii)u", out_signature="i")
    def setGPSDataTypeAvailability(self, types, size):
        self.phone.call("setGPSDataTypeAvailability", [tuple(int(x) for x in t) for t in types], size)
        self.phone.gps_types = [tuple(int(x) for x in t) for t in types]
        return 0

    @dbus.service.method(CEDC + "System", in_signature="(iayu)", out_signature="i")
    def setGPSLocationData(self, data):
        """Checks the NMEA checksum and length; prints CP setGPSLocationData <type> <ok|bad> <sentence>."""
        kind, raw, size = int(data[0]), bytes(data[1]), int(data[2])
        s = raw.decode("ascii", "replace")
        body, _, cs = s.strip().lstrip("$").partition("*")
        x = 0
        for c in body:
            x ^= ord(c)
        good = cs == "%02X" % x and size == len(raw) and s.endswith("\r\n")
        if self.phone.gps_logged < 4 or not good:
            self.phone.gps_logged += 1
            self.phone.call("setGPSLocationData", kind, "ok" if good else "bad", s.strip())
        return 0 if good else 1

    @dbus.service.signal(CEDC + "System", signature="sa(ii)i")
    def newLocationUpdateState(self, dev, types, error):
        pass

    @dbus.service.method(CEDC + "CEDevice", in_signature="siu", out_signature="i")  # status is u on the car (2026-11-11)
    def sendKeyEvent(self, dev, key, pressed):
        self.phone.call("sendKeyEvent", dev, key, pressed)
        if key == 0 and pressed == 1:
            self.phone.music()
        return 0

    @dbus.service.signal(CEDC + "ResourceSynchronization", signature="siiiiu")
    def newAudioStatus(self, dev, audio_type, stream, direction, state, rate):
        pass

    @dbus.service.signal(CEDC + "ServiceControl", signature="siii")
    def newDeviceAvailabilityState(self, dev, conn_type, state, error):
        pass

    @dbus.service.signal(CEDC + "CEDevice", signature="siii")
    def newConnectionState(self, dev, conn_type, state, error):
        pass

    @dbus.service.signal(CEDC + "ResourceSynchronization", signature="sa(ii)a(ii)")
    def modesChanged(self, dev, app_states, resources):
        pass

    @dbus.service.signal(CEDC + "ResourceSynchronization", signature="si")
    def newVideoStatus(self, dev, status):
        pass


class Phone:
    def __init__(self, bus, changed, log):
        self.sessions = 0
        self.changed, self.log = changed, log
        self.name = dbus.service.BusName("com.contiautomotive.cedc", bus)
        self.cedc = CedcService(bus, self)
        self.state, self.connected = "unplugged", False
        self.day_night = 0
        self.gps_types, self.gps_logged = [], 0
        self.mms = None  # media.Mms, set by the emulator: the iPhone asks it for the vehicle status
        # The daemon's video rules (conn_DigitalIPodOut, notes/projection.md "The daemon's video approve, decoded"):
        self.layer = ""        # the window it holds as approved; only a refuse empties it, not a session's end
        self.window = False    # that window shows the video; off again at every session start
        self.stream = "none"   # the iPhone's video: none, waiting (5 s for the HMI's answer), running, failed
        self.wait = None
        self.picture = False   # what the driver sees: printed as "CP picture on / off" when it changes
        self.activation = 2  # as Android Auto's daemon: 2 until our HMI activates it (assumed for CarPlay)
        # The daemon as decompiled and traced on the car (notes/projection.md "CarPlay: what the daemon's connect and
        # disconnect really do", 2026-11-24): a session comes up by itself once the iPhone is there; connect only
        # names the device (self.current), and video answers are taken for that device alone; disconnect makes the
        # daemon forget the device (states 3 and 4, error 6) while the session goes on; after a video status with
        # no answer in 5 s, or an answer it did not take, it asks for no video again (self.video_dead, until restart).
        self.current = ""
        self.video_dead = False
        self.no_state_next = False  # "cpnostate": the next session comes up without "connected" (car 2026-11-13 07:52)
        # The daemon's audio (car 2026-11-30 16:57, 2026-12-04 09:59, twice): a stream start with no
        # setAudioActivationState within 5 s is stopped, and 5 s later the session ends (state 4).
        self.audio_wait = {}  # audio type -> GLib timer

    def call(self, *what):
        self.log("CP", " ".join(str(w) for w in what))

    def _set(self, state):
        self.state = state
        self.changed()

    def _modes(self, owner):
        self.cedc.modesChanged(DEV, dbus.Array([], signature="(ii)"),
                               dbus.Array([dbus.Struct((1, owner), signature="ii")], signature="(ii)"))
        self._set("CarPlay on screen" if owner == 1 else "connected, car screen")

    def _screen(self, owner):
        if not self.connected:  # a mode answer that comes after the session ended (it made the next connect fail)
            return
        self._modes(owner)
        # as on the car (aarecon 2026-10-30): the phone's video comes 25 ms after it takes the screen
        self.video_status(1 if owner == 1 else 2)

    def _show(self):
        on = self.connected and self.window and self.stream == "running"
        if on != self.picture:
            self.picture = on
            self.call("picture", "on" if on else "off")

    def video_status(self, status):
        """newVideoStatus 1: the daemon waits 5 s for setVideoActivationState and lets the video fail without it
        (OnSessionVideoPrepare); an answer that came before the status does not count."""
        if not self.connected:
            return False
        if status == 1 and self.video_dead:
            self.call("video dead: the iPhone wants the screen, the daemon does not ask for the video")
            return False
        if self.wait:  # (on the car the daemon is still waiting then; here the next status may come first)
            GLib.source_remove(self.wait)
            self.wait = None
            self.call("video failed: video status 1 got no answer")
        self.stream = "waiting" if status == 1 else "none"
        if status == 1:
            def late():
                self.wait, self.stream = None, "failed"
                self.video_dead = True
                self.call("video failed: no answer within 5 s of video status 1")
                self._show()
                return False
            self.wait = GLib.timeout_add(5000, late)
        self.cedc.newVideoStatus(DEV, status)
        self._show()
        return False

    def video_answer(self, dev, request, layer):
        if dev != self.current:  # not the daemon's current device: nothing changes, and no video from now on
            self.video_dead = True
            self.call("video dead: an answer for a device the daemon does not have")
            return 3
        if request == 1 and layer != self.layer:  # the layer it holds already: answers 0 and does nothing
            self.layer, self.window = layer, True
        elif request == 2:
            self.layer, self.window = "", False
        if self.wait:
            GLib.source_remove(self.wait)
            self.wait, self.stream = None, "running"
        self._show()
        return 0

    def _session_end(self):
        self.connected = False
        for t in self.audio_wait.values():
            GLib.source_remove(t)
        self.audio_wait = {}
        if self.wait:
            GLib.source_remove(self.wait)
        self.wait, self.stream = None, "none"
        self._show()

    # web side (through GLib.idle_add)
    def plug(self):
        if self.state == "unplugged":
            self._set("available")
            self.cedc.newDeviceAvailabilityState(DEV, 1, 1, 0)
            self.cedc.newConnectionState(DEV, 1, 1, 0)
            GLib.timeout_add(300, self._session_start)

    def _session_start(self):
        """The session comes up by itself, car on or off, connect or not (car 2026-11-24: state 1 with the
        announcement, 2 about 2-4 s later; 300 ms here)."""
        if self.state == "unplugged" or self.connected or self.activation != 1:
            return False
        quiet, self.no_state_next = self.no_state_next, False
        self.connected = True
        self.window = False  # every session starts with the video off in every window; self.layer stays
        again = self.sessions > 0
        self.sessions += 1
        if not quiet:
            self.cedc.newConnectionState(DEV, 1, 2, 0)
        self._screen(1)
        # The iPhone asks for location (GPGGA, GPRMC) and the vehicle status, as an iPhone with Maps would.
        self.cedc.newLocationUpdateState(DEV, dbus.Array([dbus.Struct((1, 1), signature="ii"),
                                                          dbus.Struct((2, 1), signature="ii")], signature="(ii)"), 0)
        if self.mms:
            self.mms.VehicleUpdatesStatusChange(DEV, True, dbus.UInt32(7))
        if not again:  # music starts: the stream, and the song through mms (ipod-player's now playing)
            GLib.timeout_add(500, lambda: self.music() and False)
        return False

    def self_connect(self):  # "cpself": kept as a name; every session is the daemon's own now
        self.plug()

    def no_state(self):
        self.no_state_next = True

    def unplug(self):
        if self.connected:
            self.cedc.newConnectionState(DEV, 1, 4, 0)
        self._session_end()
        if self.mms:
            self.mms.carplay = None
        if self.state != "unplugged":  # the session's end first, then the iPhone gone (car 2026-11-13 20:09:32 / 35)
            self.cedc.newDeviceAvailabilityState(DEV, 1, 2, 0)
        self.current = ""
        self._set("unplugged")

    def back_to_car(self):  # the "back to car" icon on the iPhone's CarPlay screen
        if self.connected:
            self._screen(2)

    # The iPhone gives the screen back and takes it again, as it does by itself after every connect (car: 1.3 to 8 s
    # after it took the screen). Two orders that left the old HMI's window empty:
    def retake_quick(self):  # 1 ms apart; the old video's stop comes after the new take, the new video 250 ms later
        if self.connected:
            self._modes(2)
            self._modes(1)
            GLib.timeout_add(20, lambda: self.video_status(2))
            GLib.timeout_add(250, lambda: self.video_status(1))

    def retake_slow(self):  # the new video comes 1.5 s after the take
        if self.connected:
            self._screen(2)
            GLib.timeout_add(300, lambda: self._modes(1) and False)
            GLib.timeout_add(1800, lambda: self.video_status(1))

    # A call to the iPhone (notes/carplay-audio.md, vendor libCarPlayAL; never recorded): the ring tone (type 2 alert)
    # starts, and 0.5 s later stops as the call (type 4 telephony, stream 1) starts; direction 3 and 16 kHz assumed.
    def ring(self):
        if self.connected:
            self._audio(2, 2, 1, 48000)
            GLib.timeout_add(500, lambda: (self._audio(2, 2, 2, 48000), self._audio(4, 3, 1, 16000)) and False)

    def hang_up(self):
        if self.connected:
            self._audio(4, 3, 2, 16000)

    # D-Bus side
    def connect(self, dev, conn_type):
        """CDipoService::connect: stores the device as the current one and answers 0. Nothing else."""
        self.call("connect", dev, conn_type)
        if self.activation != 1 or self.state == "unplugged" or dev != DEV:
            return 1
        self.current = dev
        return 0

    def music(self):
        if self.connected:
            self._audio(3, 2, 1, 48000)
            if self.mms:
                self.mms.carplay_plays(DEV)

    def music_stop(self):  # "cpmusicstop": the iPhone stops its music (car 2026-12-04 07:36:42, 30 s after car off)
        if self.connected:
            self._audio(3, 2, 2, 48000)

    def _audio(self, audio_type, direction, state, rate):
        """newAudioStatus on stream 1; a start waits 5 s for setAudioActivationState (audio_answer)."""
        self.cedc.newAudioStatus(DEV, audio_type, 1, direction, state, dbus.UInt32(rate))
        t = self.audio_wait.pop(audio_type, None)
        if t:
            GLib.source_remove(t)
        if state != 1:
            return

        def late():
            self.audio_wait.pop(audio_type, None)
            self.call("audio failed: no setAudioActivationState within 5 s of audio type", audio_type)
            self.cedc.newAudioStatus(DEV, audio_type, 1, direction, 2, dbus.UInt32(rate))
            GLib.timeout_add(5000, self._audio_drop)
            return False
        self.audio_wait[audio_type] = GLib.timeout_add(5000, late)

    def audio_answer(self, request):
        # shortcut: an activate answers every waiting stream (its device tuple does not name the audio type it is for)
        if request == 1:
            for t in self.audio_wait.values():
                GLib.source_remove(t)
            self.audio_wait = {}

    def _audio_drop(self):
        if self.connected:
            self.call("session dropped: audio not answered")
            self.cedc.newConnectionState(DEV, 1, 4, 0)
            self._session_end()
        return False

    def disconnect(self, dev):
        """CDipoService::disconnect: states 3 and 4 (error 6) and the daemon forgets the device. The session with the
        iPhone goes on (car 2026-11-24 16:33:51: nothing else in the daemon's trace, its heartbeat went on)."""
        self.call("disconnect", dev)
        if dev != self.current:
            return 1
        self.cedc.newConnectionState(DEV, 1, 3, 6)
        self.cedc.newConnectionState(DEV, 1, 4, 6)
        self.current = ""
        return 0

    def change_modes(self, dev, resources, reason):
        self.call("changeModesRequest", dev, resources, reason)
        for r in resources:
            if r[0] == 1 and r[1] in (1, 2):  # main screen: car takes (1) or gives it back (2)
                GLib.timeout_add(100, lambda owner=2 if r[1] == 1 else 1: self._screen(owner) and False)
        return 0

    def view(self):
        return {"state": self.state}
