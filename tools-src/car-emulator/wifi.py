"""Fake Wi-Fi for the car emulator: connman (net.connman) and the vendor wifimgr (com.contiautomotive.WIFI.MgrService),
for the HMI's developer settings (newhmi/src/dev/DevNetwork, test/dev-check.sh).

connman: Manager.GetServices / RegisterAgent / ServicesChanged, Technology.Scan, and three Wi-Fi services. Connect on
a secured one asks the registered agent (RequestInput) for the passphrase; the right one is "bluebird-42", anything
else is reported with ReportError("invalid-key") and fails, as connman does. wifimgr: ApReadConfig with the struct
shape seen on the car, ApSetTetherMode, ApListSta. Every call is printed as "WIFI <call>".
"""
import dbus, dbus.service

CM = "net.connman."
WM = "com.contiautomotive.WIFIManager"
PASS = "bluebird-42"


class Service(dbus.service.Object):
    def __init__(self, bus, wifi, ident, name, strength, secured):
        self.path = "/net/connman/service/wifi_" + ident
        super().__init__(bus, self.path)
        self.wifi, self.name, self.strength, self.secured = wifi, name, strength, secured
        self.state, self.favourite = "idle", False

    def props(self):
        return dbus.Dictionary({
            "Type": "wifi", "Name": self.name, "Strength": dbus.Byte(self.strength), "State": self.state,
            "Favorite": self.favourite, "Security": dbus.Array(["psk"] if self.secured else ["none"], signature="s"),
            "IPv4": dbus.Dictionary({"Address": "192.168.1.57"} if self.state == "online" else {}, signature="sv"),
        }, signature="sv")

    @dbus.service.method(CM + "Service", in_signature="", out_signature="a{sv}")
    def GetProperties(self):
        return self.props()

    @dbus.service.method(CM + "Service", in_signature="", out_signature="", async_callbacks=("ok", "err"))
    def Connect(self, ok, err):
        self.wifi.log("connect " + self.name)
        if not self.secured:
            return self.wifi.joined(self, ok)
        agent = self.wifi.agent()
        if agent is None:
            return err(dbus.exceptions.DBusException("no agent", name="net.connman.Error.NoAgent"))

        def answer(fields):
            given = str(fields.get("Passphrase", ""))
            self.wifi.log("agent passphrase " + given)
            if given == PASS:
                self.wifi.joined(self, ok)
            else:
                agent.ReportError(dbus.ObjectPath(self.path), "invalid-key", dbus_interface=CM + "Agent",
                                  reply_handler=lambda: None, error_handler=lambda e: None)
                err(dbus.exceptions.DBusException("invalid-key", name="net.connman.Error.InvalidArguments"))

        agent.RequestInput(dbus.ObjectPath(self.path),
                           dbus.Dictionary({"Passphrase": dbus.Dictionary({"Type": "psk"}, signature="sv")}, signature="sv"),
                           dbus_interface=CM + "Agent", reply_handler=answer,
                           error_handler=lambda e: (self.wifi.log("agent error " + e.get_dbus_name()), err(e)))

    @dbus.service.method(CM + "Service", in_signature="", out_signature="")
    def Disconnect(self):
        self.wifi.log("disconnect " + self.name)
        self.state = "idle"
        self.wifi.changed()

    @dbus.service.method(CM + "Service", in_signature="", out_signature="")
    def Remove(self):
        self.wifi.log("remove " + self.name)
        self.favourite = False
        self.state = "idle"
        self.wifi.changed()


class Manager(dbus.service.Object):
    def __init__(self, bus, wifi):
        super().__init__(bus, "/")
        self.wifi = wifi

    @dbus.service.method(CM + "Manager", in_signature="", out_signature="a(oa{sv})")
    def GetServices(self):
        return dbus.Array([(dbus.ObjectPath(s.path), s.props()) for s in self.wifi.services], signature="(oa{sv})")

    @dbus.service.method(CM + "Manager", in_signature="o", out_signature="", sender_keyword="sender")
    def RegisterAgent(self, path, sender=None):
        self.wifi.agent_at = (sender, str(path))
        self.wifi.log("agent registered")

    @dbus.service.signal(CM + "Manager", signature="a(oa{sv})ao")
    def ServicesChanged(self, changed, removed):
        pass


class Technology(dbus.service.Object):
    def __init__(self, bus, wifi):
        super().__init__(bus, "/net/connman/technology/wifi")
        self.wifi = wifi

    @dbus.service.method(CM + "Technology", in_signature="", out_signature="")
    def Scan(self):
        self.wifi.log("scan")


class WifiMgr(dbus.service.Object):
    def __init__(self, bus, wifi):
        super().__init__(bus, "/com/contiautomotive/WIFI/WIFIObject")
        self.wifi = wifi

    @dbus.service.method(WM, in_signature="", out_signature="(iisiis)")
    def ApReadConfig(self):
        return (0, 2, "devpass-123", 0, 0, "Peugeot-208-hotspot")

    @dbus.service.method(WM, in_signature="u", out_signature="")  # uint32 on the car (dev1)
    def ApSetTetherMode(self, mode):
        self.wifi.log("tether %d" % mode)

    # The vendor Internet app's call at boot (boot capture 2026-11-01); without it the radio stays off (no unifi0).
    @dbus.service.method(WM, in_signature="", out_signature="")
    def Enable(self):
        self.wifi.log("enable")

    @dbus.service.method(WM, in_signature="", out_signature="")
    def ApEnable(self):
        self.wifi.log("ap enable")

    @dbus.service.method(WM, in_signature="", out_signature="")
    def ApDisable(self):
        self.wifi.log("ap disable")

    @dbus.service.method(WM, in_signature="", out_signature="as")
    def ApListSta(self):
        return dbus.Array(["aa:bb:cc:dd:ee:ff"], signature="s")


class Wifi:
    NAMES = ("net.connman", "com.contiautomotive.WIFI.MgrService")

    def __init__(self, bus, log_line):
        self.bus, self.log_line = bus, log_line
        self.names = [dbus.service.BusName(n, bus) for n in self.NAMES]
        self.services = [Service(bus, self, "ws5g", "Workshop-5G", 82, True),
                         Service(bus, self, "office", "Garage-office", 67, True),
                         Service(bus, self, "guest", "Ziggo-guest", 41, False)]
        self.manager = Manager(bus, self)
        Technology(bus, self)
        WifiMgr(bus, self)
        self.agent_at = None

    def log(self, line):
        self.log_line("WIFI", line)

    def agent(self):
        return self.bus.get_object(*self.agent_at, introspect=False) if self.agent_at else None

    def joined(self, service, ok):
        service.state, service.favourite = "online", True
        self.log("joined " + service.name)
        ok()
        self.changed()

    def drop(self, back):
        """The joined network drops (back False) or comes back (True), as when a phone's hotspot pauses."""
        for s in self.services:
            if s.favourite:
                s.state = "online" if back else "idle"
                self.log(("back " if back else "dropped ") + s.name)
        self.changed()

    def changed(self):
        self.manager.ServicesChanged(dbus.Array([], signature="(oa{sv})"), dbus.Array([], signature="o"))
