"""Fake vendor positioning service (GENIVI EnhancedPosition, positioning-app.service) for the car emulator.

org.genivi.positioning.EnhancedPosition /org/genivi/enhancedpositionservice with the a{qv} replies recorded on the
car (notes/projection-vehicle-data.md §2.1): GetPosition {1, 32 lat, 33 lon, 34 alt, 48 heading, 49 speed},
GetSatelliteInfo {1, 192 used, 193 tracked, 194 visible}, GetStatus {1, 112 fix status, 113 DR}, GetData(aq).
The car drives slowly west from the recorded fix at 3.5 m/s; set .fix = False for no fix (status 1).
"""
import dbus, dbus.service, time

IFACE = "org.genivi.positioning.EnhancedPosition"
START = (52.25, 5.505)


class Positioning(dbus.service.Object):
    def __init__(self, bus, log):
        self.name = dbus.service.BusName(IFACE, bus)
        super().__init__(bus, "/org/genivi/enhancedpositionservice")
        self.log, self.fix, self.t0, self.calls = log, True, time.time(), 0

    def values(self):
        t = time.time() - self.t0
        v = {1: dbus.UInt64(int(t)), 32: START[0], 33: START[1] - t * 0.00005, 34: 10.32, 48: 270.0, 49: 3.5,
             131: 5.0, 132: 5.0, 192: dbus.Byte(7), 193: dbus.Byte(9), 194: dbus.Byte(9),
             112: dbus.Byte(3 if self.fix else 1), 113: True}
        return {dbus.UInt16(k): x for k, x in v.items()}

    def pick(self, keys):
        self.calls += 1
        v = self.values()
        return dbus.Dictionary({k: v[k] for k in v if k in keys or k == 1}, signature="qv")

    @dbus.service.method(IFACE, in_signature="", out_signature="a{qv}")
    def GetPosition(self):
        return self.pick((32, 33, 34, 48, 49))

    @dbus.service.method(IFACE, in_signature="", out_signature="a{qv}")
    def GetSatelliteInfo(self):
        return self.pick((192, 193, 194))

    @dbus.service.method(IFACE, in_signature="", out_signature="a{qv}")
    def GetStatus(self):
        return self.pick((112, 113))

    @dbus.service.method(IFACE, in_signature="aq", out_signature="a{qv}")
    def GetData(self, keys):
        return self.pick(tuple(int(k) for k in keys))

    def view(self):
        return {"fix": self.fix, "calls": self.calls}
