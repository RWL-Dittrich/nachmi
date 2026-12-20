"""Fake vendor services behind nachmi's System settings, for the car emulator (signatures recorded on the car or
taken from its binaries):

- carinfo com.contiautomotive.carinfo /com/contiautomotive/carinfo/DateTime: display format (yyy), GPS synchro,
  time zone (nn), SetTime (qyyyyy) - refused with a D-Bus error while GPS synchro is on. Printed "CARINFO <call>".
- DisplayManager com.contiautomotive.DisplayManager, BacklightControl: backlight level, day/night, dark mode.
  Printed "DISPLAY <call>". toggle_day_night() is the page's "daynight" action.
- Bluetooth manager com.contiautomotive.Bluetooth.MgrService /com/contiautomotive/Bluetooth/BtObject: three paired
  phones, Connect/Disconnect per service (4383 calls/HFP, 4362 music/A2DP; only one phone has calls), RemoveDevice,
  pairing (pair() is the page's "btpair" action, then AcceptPasskey). Printed "BT <call> <address hex> <args>".
"""
import time
import dbus, dbus.service
from gi.repository import GLib

CI = "com.contiautomotive.carinfo.DateTime"
BL = "com.contiautomotive.BacklightControl"
BT = "com.contiautomotive.Bluetooth.Manager"
HFP, A2DP = 4383, 4362
SERVICES = [4362, 4383, 4374, 4373]
COD = bytes.fromhex("0c025a")
MAX_PAIRED = 10


class DateTime(dbus.service.Object):
    def __init__(self, bus, log):
        super().__init__(bus, "/com/contiautomotive/carinfo/DateTime")
        self.log = lambda *a: log("CARINFO", " ".join(str(int(x)) if not isinstance(x, str) else x for x in a))
        self.fmt, self.gps, self.tz, self.time = (1, 0, 0), True, (1, 0), None

    @dbus.service.method(CI, in_signature="", out_signature="(yyy)")
    def GetDisplayFormat(self):
        self.log("GetDisplayFormat")
        return dbus.Struct([dbus.Byte(x) for x in self.fmt], signature="yyy")

    @dbus.service.method(CI, in_signature="(yyy)", out_signature="")
    def SetDisplayFormat(self, fmt):
        self.log("SetDisplayFormat", *fmt)
        self.fmt = tuple(int(x) for x in fmt)
        self.TimeFormatUpdated(dbus.Byte(self.fmt[0]))
        self.DateFormatUpdated(dbus.Byte(self.fmt[1]))

    @dbus.service.method(CI, in_signature="", out_signature="b")
    def GetGPSynchro(self):
        self.log("GetGPSynchro")
        return self.gps

    @dbus.service.method(CI, in_signature="b", out_signature="")
    def SetGpsSynchro(self, on):
        self.log("SetGpsSynchro", on)
        self.gps = bool(on)
        self.GPSTimeSynchronized(self.gps)

    @dbus.service.method(CI, in_signature="", out_signature="(nn)")
    def GetTimezone(self):
        self.log("GetTimezone")
        return dbus.Struct([dbus.Int16(x) for x in self.tz], signature="nn")

    @dbus.service.method(CI, in_signature="(nn)", out_signature="")
    def SetTimeZone(self, tz):
        self.log("SetTimeZone", *tz)
        self.tz = tuple(int(x) for x in tz)
        self.TimeZoneUpdated(dbus.Struct([dbus.Int16(x) for x in self.tz], signature="nn"))

    @dbus.service.method(CI, in_signature="(qyyyyy)", out_signature="")
    def SetTime(self, t):
        self.log("SetTime", *t)
        if self.gps:
            raise dbus.exceptions.DBusException("GPS synchro on", name="org.freedesktop.DBus.Error.Failed")
        self.time = tuple(int(x) for x in t)
        self.SystemTimeUpdated()

    @dbus.service.method(CI, in_signature="", out_signature="y")
    def GetDateTimeStatus(self):
        self.log("GetDateTimeStatus")
        return dbus.Byte(0)

    @dbus.service.method(CI, in_signature="", out_signature="")
    def CompleteDateTimeSettings(self):
        self.log("CompleteDateTimeSettings")

    @dbus.service.signal(CI, signature="y")
    def TimeFormatUpdated(self, f):
        pass

    @dbus.service.signal(CI, signature="y")
    def DateFormatUpdated(self, f):
        pass

    @dbus.service.signal(CI, signature="b")
    def GPSTimeSynchronized(self, on):
        pass

    @dbus.service.signal(CI, signature="(nn)")
    def TimeZoneUpdated(self, tz):
        pass

    @dbus.service.signal(CI, signature="")
    def SystemTimeUpdated(self):
        pass


class Display(dbus.service.Object):
    def __init__(self, bus, log):
        super().__init__(bus, "/com/contiautomotive/DisplayManager")
        self.log = lambda line: log("DISPLAY", line)
        self.backlight, self.night, self.dark = 7, 0, 0

    @dbus.service.method(BL, in_signature="i", out_signature="i")
    def SetHMIBacklight(self, level):
        self.log("SetHMIBacklight %d" % level)
        self.backlight = int(level)
        self.BacklightChanged(self.backlight, self.night)
        return 0

    @dbus.service.method(BL, in_signature="", out_signature="iii")
    def GetBacklightParams(self):
        self.log("GetBacklightParams")
        return self.night, self.backlight, 0

    @dbus.service.method(BL, in_signature="i", out_signature="i")
    def SetHMIDarkMode(self, mode):
        self.log("SetHMIDarkMode %d" % mode)
        self.dark = int(mode)
        return 0

    @dbus.service.method(BL, in_signature="", out_signature="ii")
    def GetHMIDarkMode(self):
        self.log("GetHMIDarkMode")
        return self.dark, 0

    @dbus.service.signal(BL, signature="ii")
    def BacklightChanged(self, backlight, day_night):
        pass

    def toggle_day_night(self):
        self.night ^= 1
        self.log("daynight %d" % self.night)
        self.BacklightChanged(self.backlight, self.night)


class Bluetooth(dbus.service.Object):
    def __init__(self, bus, log):
        super().__init__(bus, "/com/contiautomotive/Bluetooth/BtObject")
        self.log_line = log
        # each phone: [name, address, services, calls connected, music connected]
        self.devices = [["Pixel 8", bytes.fromhex("3c286d1a2b01"), SERVICES, 1, 1],
                        ["iPhone 13", bytes.fromhex("a4c3f0552e17"), SERVICES, 0, 0],
                        ["Galaxy A54", bytes.fromhex("8c79f5c0de42"), SERVICES + [4353], 0, 0]]
        self.pending = None  # (address, name) of the phone asking to pair

    def log(self, call, addr=b"", *args):
        self.log_line("BT", " ".join([call] + ([bytes(addr).hex()] if addr else []) + [str(a) for a in args]))

    def find(self, addr):
        return next((d for d in self.devices if d[1] == bytes(addr)), None)

    def status(self, state, addr, svc):
        self.ConnectionStatus(dbus.Struct((dbus.UInt32(state), dbus.ByteArray(addr), dbus.UInt32(svc)), signature="uayu"))

    def later(self, fn):
        GLib.timeout_add(300, lambda: fn() and False)

    def set_flag(self, dev, svc, on, state):
        dev[3 if svc == HFP else 4] = on
        self.status(state, dev[1], svc)

    @dbus.service.method(BT, in_signature="", out_signature="a(sayayauuuuuuuu)")
    def GetDeviceList(self):
        self.log("GetDeviceList")
        return dbus.Array([dbus.Struct((n, dbus.ByteArray(a), dbus.ByteArray(COD), dbus.Array(s, signature="u"),
                                        c, m, 0, 0, 0, 0, 0), signature="sayayauuuuuuuu")
                           for n, a, s, c, m in self.devices], signature="(sayayauuuuuuuu)")

    @dbus.service.method(BT, in_signature="ayu", out_signature="")
    def Connect(self, addr, svc):
        self.log("Connect", addr, svc)
        dev = self.find(addr)
        if dev is None or svc not in (HFP, A2DP):
            raise dbus.exceptions.DBusException("unknown device or service", name="org.freedesktop.DBus.Error.Failed")
        self.status(2, dev[1], svc)
        if svc == HFP:  # only one phone has calls: the other one drops them
            for other in self.devices:
                if other is not dev and other[3]:
                    self.set_flag(other, HFP, 0, 4)
        self.later(lambda: self.set_flag(dev, svc, 1, 1))

    @dbus.service.method(BT, in_signature="ayu", out_signature="")
    def Disconnect(self, addr, svc):
        self.log("Disconnect", addr, svc)
        dev = self.find(addr)
        if dev is None or svc not in (HFP, A2DP):
            raise dbus.exceptions.DBusException("unknown device or service", name="org.freedesktop.DBus.Error.Failed")
        self.status(6, dev[1], svc)
        self.later(lambda: self.set_flag(dev, svc, 0, 4))

    @dbus.service.method(BT, in_signature="ay", out_signature="")
    def RemoveDevice(self, addr):
        self.log("RemoveDevice", addr)
        self.devices = [d for d in self.devices if d[1] != bytes(addr)]
        self.list_change(1, addr)

    # The vendor ConnectivityApplication's boot set-up, sent by nachmi only at the early start (NACHMI_BOOT, ADR-0017);
    # signatures from its introspection (boot capture 2026-11-01 for the values). Printed "BT boot <method> <args>".
    # An Enable after a Disable answers at once but the chip wakes later (car 2026-11-11: refused 10-40 ms after it):
    # the set-up calls are refused for 0.5 s, as on the car.
    asleep_until = 0
    was_disabled = False

    def boot(self, method, *args):
        if method != "Enable" and time.time() < self.asleep_until:
            self.log_line("BT", "refused %s: chip is in sleep mode" % method)
            raise dbus.exceptions.DBusException("BTCM_%s rejected, chip is in sleep mode!" % method)
        self.log_line("BT", " ".join(["boot", method] + [str(a) for a in args]))

    @dbus.service.method(BT, in_signature="", out_signature="")
    def Enable(self):
        if self.was_disabled:
            self.asleep_until, self.was_disabled = time.time() + 0.5, False
        self.boot("Enable")

    # Car off (nachmi, 2026-11-05): the chip sleeps, the phone drops; the boot set-up wakes it again at car on.
    @dbus.service.method(BT, in_signature="", out_signature="")
    def Disable(self):
        self.was_disabled = True
        self.log_line("BT", "Disable")

    @dbus.service.method(BT, in_signature="s", out_signature="")
    def SetHostName(self, name):
        self.boot("SetHostName", name)

    @dbus.service.method(BT, in_signature="u", out_signature="")
    def EnterPairableMode(self, timeout):
        self.boot("EnterPairableMode", int(timeout))

    @dbus.service.method(BT, in_signature="", out_signature="a(ayyy)a(uyyy)(yyyy)")
    def GetConnectionHistory(self):
        self.boot("GetConnectionHistory")
        devs = [d[1] for d in self.devices[:2]] * 2  # each device twice, as on the car
        return (dbus.Array([dbus.Struct((dbus.ByteArray(a), dbus.Byte(0), dbus.Byte(5)), signature="ayyy") for a in devs],
                           signature="(ayyy)"),
                dbus.Array([dbus.Struct((dbus.UInt32(p), dbus.Byte(2), dbus.Byte(0), dbus.Byte(0)), signature="uyyy")
                            for p in (A2DP, HFP)], signature="(uyyy)"),
                dbus.Struct([dbus.Byte(0)] * 4, signature="yyyy"))

    @dbus.service.method(BT, in_signature="a(ayyy)a(uyyy)(yyyy)", out_signature="", message_keyword="msg")
    def WriteReconnectionSequencer(self, devices, profiles, common, msg=None):
        self.boot("WriteReconnectionSequencer", "sig " + msg.get_signature(), " ".join("(%s,%d,%d)" % (bytes(a).hex(), o, b) for a, o, b in devices),
                  " ".join("(%d,%d,%d,%d)" % tuple(int(x) for x in p) for p in profiles),
                  "(%s)" % ",".join(str(int(x)) for x in common))

    @dbus.service.method(BT, in_signature="b", out_signature="")
    def AutoReconnect(self, on):
        self.boot("AutoReconnect", bool(on))

    @dbus.service.method(BT, in_signature="", out_signature="s")
    def GetHostName(self):
        self.log("GetHostName")
        return "PEUGEOT 208"

    @dbus.service.method(BT, in_signature="", out_signature="u")
    def GetPairableStatus(self):
        self.log("GetPairableStatus")
        return dbus.UInt32(1)

    @dbus.service.method(BT, in_signature="ayy", out_signature="")
    def AcceptPasskey(self, addr, accept):
        self.log("AcceptPasskey", addr, int(accept))
        addr = bytes(addr)
        if not accept:
            return self.auth(8, addr)
        if len(self.devices) >= MAX_PAIRED:
            return self.auth(16, addr)
        name = self.pending[1] if self.pending and self.pending[0] == addr else "Phone"
        self.devices.append([name, addr, SERVICES, 0, 0])
        self.pending = None
        self.auth(0, addr)
        self.list_change(0, addr)

    def auth(self, state, addr):
        self.AuthenticationStatus(dbus.Struct((dbus.UInt32(state), dbus.ByteArray(addr)), signature="uay"))

    def list_change(self, kind, addr):  # kind 1 = removed; 0 for added is a guess
        self.DeviceListChange(dbus.Struct((dbus.UInt32(kind), dbus.ByteArray(bytes(addr))), signature="uay"))

    def pair(self):
        """A phone asks to pair (web action "btpair")."""
        self.pending = (bytes.fromhex("d0c1b2a39484"), "Galaxy S24")
        self.log("pair request", self.pending[0])
        self.AcceptPasskeyNotification(dbus.Struct((dbus.UInt32(0), dbus.ByteArray(self.pending[0]), "482913",
                                                    self.pending[1]), signature="uayss"))

    @dbus.service.signal(BT, signature="(uayu)")
    def ConnectionStatus(self, s):
        pass

    @dbus.service.signal(BT, signature="(uay)")
    def DeviceListChange(self, s):
        pass

    @dbus.service.signal(BT, signature="(uay)")
    def AuthenticationStatus(self, s):
        pass

    @dbus.service.signal(BT, signature="(uayss)")
    def AcceptPasskeyNotification(self, s):
        pass


class SysSettings:
    NAMES = ("com.contiautomotive.carinfo", "com.contiautomotive.DisplayManager",
             "com.contiautomotive.Bluetooth.MgrService")

    def __init__(self, bus, log):
        self.names = [dbus.service.BusName(n, bus) for n in self.NAMES]
        self.datetime, self.display, self.bt = DateTime(bus, log), Display(bus, log), Bluetooth(bus, log)
