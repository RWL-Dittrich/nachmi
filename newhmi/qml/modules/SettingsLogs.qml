// System settings, About, Drive logs (design: SettingsLogs; owner, 2026-11-13): the drive logs the unit holds (the
// last 20, 150 MB at most, on the eMMC: bootstart/run.sh), from when, how long each drive was and its size, and Save to
// USB, which copies them to the stick and then clears them here (src/settings/LogDump, bootstart/nachmi-logs.cmd).
// A drive that has a signal sweep says so in its second line ("· sweep"). The switch in the storage card
// (logDump.setSweepOn) sweeps this drive and the next ones, 5 in all, then goes off by itself.
// The list is read when the page shows and every 30 s while it does (run.sh saves that often).
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: logs
    onVisibleChanged: if (visible) logDump.refresh()
    Timer { interval: 30000; repeat: true; running: logs.visible; onTriggered: logDump.refresh() }
    Connections { target: logDump; onDone: win.notify(text) }

    function length(s) {
        var m = Math.round(s / 60)
        return m < 60 ? m + " min" : Math.floor(m / 60) + " h " + (m % 60) + " min"
    }
    function clock(ms) { return Qt.formatDateTime(new Date(ms), "hh:mm") }

    Card {
        id: list
        width: parent.width - side.width - Theme.gap; height: parent.height
        Label { text: "Saved drives" }
        Text {
            anchors.right: parent.right
            text: logDump.drives.length + " of 20"; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim
        }
        ListView {  // 20 drives do not fit: the list scrolls
            id: rows
            ScrollFrames { view: rows }
            y: 40
            width: parent.width; height: parent.height - y
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: logDump.drives
            delegate: Item {
                    width: rows.width; height: 76
                    Rectangle { width: parent.width; height: 1; color: Theme.hairline; visible: index > 0 }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        Text { text: Qt.formatDateTime(new Date(modelData.start), "ddd d MMM"); font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text }
                        Row {
                            spacing: 10
                            Rectangle { visible: modelData.now; width: 8; height: 8; radius: 4; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                            Text {
                                text: logs.clock(modelData.start) + " – "
                                      + (modelData.now ? "now · recording" : logs.clock(modelData.start + modelData.seconds * 1000))
                                      + (modelData.sweep ? " · sweep" : "")
                                font.family: Theme.fontFamily; font.pixelSize: 17; color: modelData.now ? Theme.accent : Theme.textDim
                            }
                        }
                    }
                    Text {
                        anchors { right: size.left; verticalCenter: parent.verticalCenter }
                        text: logs.length(modelData.seconds); font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text
                    }
                    Text {
                        id: size
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        width: 130; horizontalAlignment: Text.AlignRight
                        text: modelData.mb.toFixed(1) + " MB"; font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim
                    }
            }
        }
        Text {
            visible: logDump.drives.length === 0
            y: 52; width: parent.width; wrapMode: Text.WordWrap
            text: "No drive logs. A drive is logged from car on to car off."
            font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim
        }
    }

    Card {
        id: side
        anchors.right: parent.right
        width: 440; height: parent.height
        Label { id: usedLabel; text: "Storage used" }
        Row {
            id: used
            y: 40
            spacing: 12
            Text { id: usedMb; text: Math.round(logDump.usedMb); font.family: Theme.fontFamily; font.pixelSize: Theme.fontColumn; font.weight: Font.Light; color: Theme.text }
            Text { anchors.baseline: usedMb.baseline; text: "of 150 MB"; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim }
        }
        Rectangle {
            id: bar
            y: used.y + used.height + 14
            width: parent.width; height: 8; radius: 4; color: Theme.raised
            Rectangle {
                height: parent.height; radius: 4; color: Theme.accent
                width: parent.width * Math.min(1, logDump.usedMb / 150)
                visible: width >= height
            }
        }
        Text {
            id: limitNote
            y: bar.y + 24; width: parent.width; wrapMode: Text.WordWrap
            text: "The oldest drive goes when there are more than 20, or more than 150 MB."
            font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim
        }
        Item {  // the signal sweep: every car signal that changes, to sweep.log in the drive's folder; 5 drives, then off
            y: limitNote.y + limitNote.height + 12
            width: parent.width; height: Theme.touchMin
            Rectangle { width: parent.width; height: 1; color: Theme.hairline }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                Text { text: "Signal sweep"; font.family: Theme.fontFamily; font.pixelSize: 24; color: Theme.text }
                Text {
                    readonly property int more: logDump.sweepLeft  // drives still to come
                    text: !logDump.sweepOn ? "For 5 drives, then off"
                          : logDump.sweeping ? (more > 0 ? "This drive and " + more + " more" : "This drive, then off")
                          : more === 1 ? "The next drive" : "The next " + more + " drives"
                    font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim
                }
            }
            Switch {
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                checked: logDump.sweepOn
                onClicked: logDump.setSweepOn(!logDump.sweepOn)
            }
        }

        HmiButton {
            id: saveBtn
            anchors { bottom: saveBar.top; bottomMargin: 6 }
            width: parent.width; height: Theme.touchMin; radius: height / 2; fontSize: 20
            active: true
            text: logDump.busy ? "Saving…" : "Save to USB"
            onClicked: logDump.save()
        }
        // the save's progress under its button (small motion: a bar filling, 180 ms ease-out)
        Rectangle {
            id: saveBar
            anchors { bottom: saveNote.top; bottomMargin: 10 }
            width: parent.width; height: 4; radius: 2
            color: logDump.busy ? Theme.raised : "transparent"
            Rectangle {
                visible: logDump.busy
                height: parent.height; radius: 2; color: Theme.accent
                width: parent.width * logDump.progress
                Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
            }
        }
        Text {
            id: saveNote
            anchors.bottom: parent.bottom; width: parent.width; wrapMode: Text.WordWrap
            text: "Copies every log to the stick, then clears them here."
            font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim
        }
    }
}
