// Phone part of phone-check.sh: src/phone/Contacts (`contacts`) against the emulator's fake cbManager (files from the
// "last vendor session": 9 contacts), then a sync (10), a caller name, favourites, the call list, dialling.
import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    width: 10; height: 10
    property int step: 0
    function line(s) { console.log("probe: " + s) }
    Timer {
        interval: 700; repeat: true; running: true
        onTriggered: {
            switch (step++) {
            case 1:
                line("start " + contacts.count + " contacts, first " + contacts.list[0].name + " " + contacts.list[0].numbers[0].kind
                     + ", favourites " + contacts.favourites.length + " " + contacts.favourites[0].name)
                line("calls " + contacts.recents.length + " first " + contacts.recents[0].kind + " " + contacts.recents[0].name
                     + " missed " + contacts.missed)
                line("name " + contacts.nameFor("+31 6 11 11 11 11") + " | unknown '" + contacts.nameFor("0699999999") + "'")
                contacts.sync(); break
            case 3: line("synced " + contacts.count + " syncing " + contacts.syncing); contacts.seenRecents(); line("missed now " + contacts.missed)
                    calls.dial("06 11 11 11 11"); break
            case 4: Qt.quit()
            }
        }
    }
}
