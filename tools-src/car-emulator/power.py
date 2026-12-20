"""Fake Node State Manager for the car emulator (notes/hmi-power-off.md): the session "ProductLcSession" is 32
(LcProduct_UserOn) while the car is on and 48 (LcProduct_VisualOff) when it is switched off ("ignoff" / "ignon" on
the web page); SessionStateChanged on each change. The HMI's SetSessionState calls ("HmiSessionState", 2 panel off /
3 on) are printed as "NSM <call>"."""
import dbus, dbus.service

NSM = "org.genivi.NodeStateManager.Consumer"


class Nsm(dbus.service.Object):
    def __init__(self, bus, changed, log):
        self.name = dbus.service.BusName("org.genivi.NodeStateManager", bus)
        super().__init__(bus, "/org/genivi/NodeStateManager/Consumer")
        self.changed, self.log = changed, log
        self.product = 32
        self.panel = "on"
        self.race = False

    @dbus.service.method(NSM, in_signature="si", out_signature="ii")
    def GetSessionState(self, name, seat):
        if self.race and name == "ProductLcSession":  # "ignrace": the car goes on while this call is answered
            self.race = False
            old = self.product
            self.ignition(True)  # the 32 signal leaves before the reply, which still says 48 (car 2026-12-15)
            return old, 1
        return (self.product if name == "ProductLcSession" else 0), 1  # 1 = ok (aarecon)

    # Only at the early start (ADR-0017): the HMI registers the session the vendor master would have.
    @dbus.service.method(NSM, in_signature="ssii", out_signature="i")
    def RegisterSession(self, name, owner, seat, state):
        self.log("NSM", "RegisterSession %s %s %d %d" % (name, owner, seat, state))
        return 1

    @dbus.service.method(NSM, in_signature="ssii", out_signature="i")
    def SetSessionState(self, name, owner, seat, state):
        self.log("NSM", "SetSessionState %s %s %d %d" % (name, owner, seat, state))
        if name == "HmiSessionState" and state in (2, 3):
            self.panel = "off" if state == 2 else "on"
            self.changed()
        return 1

    @dbus.service.signal(NSM, signature="sii")
    def SessionStateChanged(self, name, seat, state):
        pass

    def ignition(self, on):
        self.product = 32 if on else 48
        self.SessionStateChanged("ProductLcSession", 1, self.product)
        self.changed()

    # shortcut: only the NSM's side of a car on (no ADAPTER.audio.set_car_on); enough for the HMI's screen state.
    def race_next(self):
        self.race = True

    def view(self):
        return {"car": "on" if self.product == 32 else "off", "panel": self.panel}
