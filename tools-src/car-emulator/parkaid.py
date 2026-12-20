"""Fake parkaid (the vendor's park-assist/camera service, notes/reverse-camera.md) for the car emulator: bus
com.contiautomotive.ParkAidService /ParkAidServer, interface com.contiautomotive.ParkAidInterface. The camera
picture itself is not emulated; the HMI's calls are printed as "PARKAID <call>"."""
import dbus, dbus.service

IFACE = "com.contiautomotive.ParkAidInterface"


class ParkAid(dbus.service.Object):
    def __init__(self, bus, log):
        self.name = dbus.service.BusName("com.contiautomotive.ParkAidService", bus)
        super().__init__(bus, "/ParkAidServer")
        self.log = log

    @dbus.service.method(IFACE, in_signature="b", out_signature="")
    def setRenderingState(self, on):
        self.log("PARKAID", "setRenderingState %s" % bool(on))
        self.renderingStateChanged(bool(on))

    @dbus.service.method(IFACE, in_signature="y", out_signature="")
    def setRenderingView(self, view):
        self.log("PARKAID", "setRenderingView %d" % view)
        self.renderingViewChanged(dbus.Byte(int(view)))  # the car reports the same numbers (2 standard, 3 zoom)

    @dbus.service.method(IFACE, in_signature="", out_signature="s")
    def getSurfaceName(self):
        return "v4lcapture"

    @dbus.service.signal(IFACE, signature="b")
    def renderingStateChanged(self, on):
        pass

    @dbus.service.signal(IFACE, signature="y")
    def renderingViewChanged(self, view):
        pass

    @dbus.service.signal(IFACE, signature="b")
    def autoViewModeChanged(self, on):
        pass
