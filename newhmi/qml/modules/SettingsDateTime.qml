// System settings, Date & time (design: SettingsDateTime; src/settings/DateTimeSettings as `dateTime`, CarInfo): the
// time (from GPS or set by hand), 24-hour clock, the date and its format, the time zone and summer time. The setters
// edit a local copy; it is sent once, 1 s after the last tap, and the figures then follow the clock again.
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: dt
    onVisibleChanged: if (visible && win.warming !== "Settings") { dateTime.refresh(); dt.editing = false }

    // the time being set by hand (minutes and days roll over like a clock)
    property bool editing: false
    property date edit: new Date()
    readonly property date shownTime: editing ? edit : win.now
    function bump(field, step) {
        if (dateTime.gps)
            return
        if (!editing) { edit = new Date(); editing = true }
        var d = new Date(edit.getTime())
        if (field === "hour") d.setHours((d.getHours() + step + 24) % 24)
        else if (field === "minute") d.setMinutes((d.getMinutes() + step + 60) % 60)
        else if (field === "day") d.setDate(d.getDate() + step)
        else if (field === "month") d.setMonth(d.getMonth() + step)
        else if (field === "year") d.setFullYear(d.getFullYear() + step)
        edit = d
        sendTimer.restart()
    }
    Timer {
        id: sendTimer
        interval: 1000
        onTriggered: {
            dateTime.setTime(dt.edit.getFullYear(), dt.edit.getMonth() + 1, dt.edit.getDate(), dt.edit.getHours(), dt.edit.getMinutes())
            dt.editing = false
            win.now = new Date()
        }
    }
    function two(n) { return (n < 10 ? "0" : "") + n }
    function formatted(f) {
        var d = shownTime, D = two(d.getDate()), M = two(d.getMonth() + 1), Y = d.getFullYear()
        return f === 0 ? D + "/" + M + "/" + Y : f === 1 ? D + "." + M + "." + Y : f === 2 ? Y + "-" + M + "-" + D : M + "/" + D + "/" + Y
    }
    function zoneText(m) { var a = Math.abs(m); return (m < 0 ? "−" : "+") + Math.floor(a / 60) + ":" + two(a % 60) }

    Text {
        visible: !dateTime.available
        anchors.centerIn: parent
        text: "Date and time are not available: the car's CarInfo service does not answer"
        font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim
    }

    Row {
        anchors.fill: parent
        spacing: Theme.gap
        visible: dateTime.available
        readonly property real unit: (width - 2 * spacing) / 3

        Card {
            width: parent.unit * 1.15; height: parent.height
            Item {
                id: timeHead
                width: parent.width; height: 56
                CardTitle {
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "clock"
                    text: "Time"
                }
                Row {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    spacing: 16
                    Text { text: "FROM GPS"; font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold; font.letterSpacing: 2.5; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter }
                    Switch { checked: dateTime.gps; onClicked: dateTime.setGps(!dateTime.gps) }
                }
            }
            Row {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -10
                spacing: 14
                SetterUnit { value: dt.two(dateTime.hour24 ? dt.shownTime.getHours() : (dt.shownTime.getHours() + 11) % 12 + 1); label: "Hour"; off: dateTime.gps
                             onUp: dt.bump("hour", 1); onDown: dt.bump("hour", -1) }
                Text { text: ":"; font.family: Theme.fontFamily; font.pixelSize: 104; font.weight: Font.Light; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter; anchors.verticalCenterOffset: -20 }
                SetterUnit { value: dt.two(dt.shownTime.getMinutes()); label: "Minute"; off: dateTime.gps
                             onUp: dt.bump("minute", 1); onDown: dt.bump("minute", -1) }
            }
            OptionRow {
                anchors.bottom: parent.bottom
                width: parent.width
                title: "24-hour clock"
                detail: dateTime.hour24 ? "Off: " + Qt.formatTime(dt.shownTime, "h:mm AP") : "On: " + Qt.formatTime(dt.shownTime, "HH:mm")
                checked: dateTime.hour24
                onClicked: dateTime.setHour24(!dateTime.hour24)
            }
        }

        Card {
            width: parent.unit; height: parent.height
            CardTitle {
                id: dateHead
                height: 40
                icon: "clock"
                text: "Date"
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                y: dateHead.height + 20
                spacing: 12
                SetterUnit { size: 64; value: dt.shownTime.getDate(); label: "Day"; off: dateTime.gps; onUp: dt.bump("day", 1); onDown: dt.bump("day", -1) }
                SetterUnit { size: 64; value: dt.shownTime.getMonth() + 1; label: "Month"; off: dateTime.gps; onUp: dt.bump("month", 1); onDown: dt.bump("month", -1) }
                SetterUnit { size: 64; value: dt.shownTime.getFullYear(); label: "Year"; off: dateTime.gps; onUp: dt.bump("year", 1); onDown: dt.bump("year", -1) }
            }
            Column {
                anchors.bottom: parent.bottom
                width: parent.width
                spacing: 12
                Text { text: "FORMAT"; font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold; font.letterSpacing: 2.5; color: Theme.textDim }
                Grid {
                    columns: 2; spacing: 8
                    Repeater {
                        model: 4
                        Rectangle {
                            readonly property bool on: dateTime.dateFormat === index
                            width: (parent.parent.width - 8) / 2; height: 60; radius: height / 2
                            color: on ? Theme.accent : Theme.raised
                            Text { anchors.centerIn: parent; text: dt.formatted(index); font.family: Theme.fontFamily; font.pixelSize: 20
                                   font.weight: parent.on ? Font.DemiBold : Font.Normal; color: parent.on ? Theme.onAccent : Theme.textDim }
                            MouseArea { anchors.fill: parent; anchors.margins: -12; onClicked: dateTime.setDateFormat(index) }
                        }
                    }
                }
            }
        }

        Card {
            width: parent.unit * 0.85; height: parent.height
            CardTitle {
                height: 40
                icon: "language"
                text: "Time zone"
            }
            Column {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -20
                spacing: 12
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 10
                    HmiButton { width: 64; height: 64; radius: 32; icon: "minus"; iconSize: 22; anchors.verticalCenter: parent.verticalCenter
                                onClicked: dateTime.setZone(dateTime.zoneMinutes - 15) }
                    Text { width: 150; horizontalAlignment: Text.AlignHCenter; text: dt.zoneText(dateTime.zoneMinutes); font.family: Theme.fontFamily
                           font.pixelSize: 52; font.weight: Font.Light; color: Theme.text; anchors.verticalCenter: parent.verticalCenter }
                    HmiButton { width: 64; height: 64; radius: 32; icon: "plus"; iconSize: 22; anchors.verticalCenter: parent.verticalCenter
                                onClicked: dateTime.setZone(dateTime.zoneMinutes + 15) }
                }
                Text { anchors.horizontalCenter: parent.horizontalCenter; text: "UTC · STEPS OF 15 MIN"; font.family: Theme.fontFamily; font.pixelSize: 15
                       font.weight: Font.DemiBold; font.letterSpacing: 2; color: Theme.textDim }
            }
            OptionRow {
                anchors.bottom: parent.bottom
                width: parent.width
                title: "Summer time"
                checked: dateTime.summer
                onClicked: dateTime.setSummer(!dateTime.summer)
            }
        }
    }
}
