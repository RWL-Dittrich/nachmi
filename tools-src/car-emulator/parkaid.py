"""Fake parkaid (the vendor's park-assist/camera service, notes/reverse-camera.md) for the car emulator: bus
com.contiautomotive.ParkAidService /ParkAidServer, interface com.contiautomotive.ParkAidInterface. The camera
picture itself is not emulated; the HMI's calls are printed as "PARKAID <call>". As the real one (parkaid FUN_00016f40,
notes/reverse-camera.md §1), it sends signals only after clientConnected(pid != 0), which also resends the current
state."""
import dbus, dbus.service

IFACE = "com.contiautomotive.ParkAidInterface"


class ParkAid(dbus.service.Object):
    def __init__(self, bus, log):
        self.name = dbus.service.BusName("com.contiautomotive.ParkAidService", bus)
        super().__init__(bus, "/ParkAidServer")
        self.log = log
        self.client = False  # a client said clientConnected: signals go out
        self.view = 2

    @dbus.service.method(IFACE, in_signature="u", out_signature="")
    def clientConnected(self, pid):
        self.log("PARKAID", "clientConnected %d" % pid)
        if pid:
            self.client = True
            self.autoViewModeChanged(True)
            self.renderingViewChanged(dbus.Byte(self.view))

    @dbus.service.method(IFACE, in_signature="b", out_signature="")
    def setRenderingState(self, on):
        self.log("PARKAID", "setRenderingState %s" % bool(on))
        if self.client:
            self.renderingStateChanged(bool(on))

    @dbus.service.method(IFACE, in_signature="y", out_signature="")
    def setRenderingView(self, view):
        self.log("PARKAID", "setRenderingView %d" % view)
        self.view = int(view)
        if self.client:
            self.renderingViewChanged(dbus.Byte(self.view))  # the car reports the same numbers (2 standard, 3 zoom)
            self.autoViewModeChanged(self.view == 1)  # a manual view turns auto switching off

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
