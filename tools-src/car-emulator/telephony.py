"""Fake TelephonyService and SoundGenerator for the car emulator (nachmi's calls, newhmi/src/phone/PhoneCalls;
signatures in notes/bluetooth-calls.md):

- com.contiautomotive.TelephonyService /com/contiautomotive/TelephonyService/TSObject: BasicCall GetCalls, GetRingState,
  AnswerIncomingCall, ReleaseActiveCall, SendDtmf, Dial and the signals CallsChanged / RingStateChanged; PluginManager
  GetPhoneName; Phone SetPrivacyMode. One phone, com.contiautomotive.PhonePlugin_BT. Calls use the vendor client's
  field order (callId, state, direction, mode, (number, type), multiparty), state 0 active, 2 dialing, 4 incoming.
- com.ovip.Audio.SoundGeneratorInterface /: PlayRingtone / StopRingtone.
ring() is the page's "callin" action (the phone's own ring tone), answer_on_phone() "callanswer", hangup() "callend"
(the other side hangs up).
Printed "TEL <call> <args>".
"""
import dbus, dbus.service

TS = "com.contiautomotive.TelephonyService"
BASIC, PLUG, PHONE = TS + ".BasicCall", TS + ".PluginManager", TS + ".Phone"
BT = "com.contiautomotive.PhonePlugin_BT"
SG = "com.ovip.Audio.SoundGeneratorInterface"
CALL = "(qiii(si)b)"


class Telephony(dbus.service.Object):
    def __init__(self, bus, log):
        super().__init__(bus, "/com/contiautomotive/TelephonyService/TSObject")
        self.calls, self.ringing = [], 0

    def _say(self, *what):
        print("TEL " + " ".join(str(w) for w in what), flush=True)

    def _list(self):
        return dbus.Array([dbus.Struct((dbus.UInt16(1), dbus.Int32(s), dbus.Int32(1), dbus.Int32(0),
                                        dbus.Struct((n, dbus.Int32(129)), signature="si"), False), signature="qiii(si)b")
                           for s, n in self.calls], signature=CALL)

    def _set(self, calls, ring):
        self.calls = calls
        if ring != self.ringing:
            self.ringing = ring
            self.RingStateChanged(BT, ring)
        self.CallsChanged(BT, dbus.UInt16(len(calls)), self._list())

    def ring(self):
        self._say("incoming")
        self._set([(4, "0611111111")], 1)

    def answer_on_phone(self):
        self._say("answered on the phone")
        self._set([(0, self.calls[0][1])] if self.calls else [], 0)

    def hangup(self):
        self._say("remote hangs up")
        self._set([], 0)

    @dbus.service.method(BASIC, in_signature="s", out_signature="qa" + CALL)
    def GetCalls(self, phone):
        return dbus.UInt16(len(self.calls)), self._list()

    @dbus.service.method(BASIC, in_signature="s", out_signature="i")
    def GetRingState(self, phone):
        return self.ringing

    @dbus.service.method(BASIC, in_signature="sb", out_signature="i")
    def AnswerIncomingCall(self, phone, accept):
        self._say("AnswerIncomingCall", bool(accept))
        self._set([(0, self.calls[0][1])] if accept and self.calls else [], 0)
        return 0

    @dbus.service.method(BASIC, in_signature="s", out_signature="i")
    def ReleaseActiveCall(self, phone):
        self._say("ReleaseActiveCall")
        self._set([], 0)
        return 0

    @dbus.service.method(BASIC, in_signature="ss", out_signature="i")
    def SendDtmf(self, phone, key):
        self._say("SendDtmf", key)
        return 0

    @dbus.service.method(BASIC, in_signature="ss", out_signature="i")
    def Dial(self, phone, number):
        self._say("Dial", number)
        self._set([(2, number)], 0)
        return 0

    @dbus.service.method(PLUG, in_signature="s", out_signature="s")
    def GetPhoneName(self, phone):
        return "Galaxy S26 Ultra"

    @dbus.service.method(PHONE, in_signature="s", out_signature="(iiisq)")
    def GetNetworkInfo(self, phone):
        return dbus.Struct((1, 3, 0, "Ben", dbus.UInt16(0)), signature="iiisq")  # the car's example had signal 2

    @dbus.service.method(PHONE, in_signature="s", out_signature="i")
    def GetBattery(self, phone):
        return 4  # bars 0-5 (255 = unknown), as the car

    @dbus.service.method(PHONE, in_signature="si", out_signature="i")
    def SetPrivacyMode(self, phone, mode):
        self._say("SetPrivacyMode", int(mode))
        return 0

    @dbus.service.signal(BASIC, signature="sqa" + CALL)
    def CallsChanged(self, phone, count, calls):
        pass

    @dbus.service.signal(BASIC, signature="si")
    def RingStateChanged(self, phone, ring):
        pass


class SoundGenerator(dbus.service.Object):
    def __init__(self, bus, say):
        super().__init__(bus, "/")
        self.say = say

    @dbus.service.method(SG, in_signature="uq", out_signature="i")
    def PlayRingtone(self, pid, track):
        self.say("PlayRingtone", int(track))
        return 0

    @dbus.service.method(SG, in_signature="u", out_signature="i")
    def StopRingtone(self, pid):
        self.say("StopRingtone")
        return 0


class Phone:
    def __init__(self, bus, log):
        self.names = [dbus.service.BusName(TS, bus)]
        self.ts = Telephony(bus, log)
        # SoundGenerator serves "/", which the fake connman already has on the shared connection: its own connection
        self.sgbus = dbus.SessionBus(private=True)
        self.names.append(dbus.service.BusName(SG, self.sgbus))
        self.sg = SoundGenerator(self.sgbus, self.ts._say)
