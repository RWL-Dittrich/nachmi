// System settings (design: SystemSettings): the head unit's own settings, apart from the car's (Car.qml). A hub of
// eight tiles; each opens a section page with the section header (back to the hub). Sections: Bluetooth
// (SettingsBluetooth), Sound (SoundTab), Display, Date & time, Language (language and units), Privacy
// (SettingsPrivacy), Developer settings (SettingsDeveloper: FPS counter, 60 Hz; its sub-pages "Wi-Fi & SSH" (SettingsWifi) and
// "Cluster diagnostics" (SettingsCluster), whose back buttons return to it), About (its sub-page "Drive logs" is SettingsLogs, back to About). win.settingsSection says which shows ("" = the hub); a change moves like a
// screen change. Built once and kept (main.qml page): it reacts to being shown, not to being created, and talks to
// the vendor services only while shown.
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: settings
    readonly property var dev: win.dev
    readonly property bool active: visible && win.warming !== "Settings"
    property string shown: win.settingsSection  // follows win.settingsSection when the swap reaches it

    readonly property var sections: [
        { name: "Bluetooth", icon: "bluetooth" }, { name: "Sound", icon: "sound" }, { name: "Display", icon: "display" },
        { name: "Date & time", icon: "clock" }, { name: "Language", icon: "language" }, { name: "Privacy", icon: "privacy" },
        { name: "Developer settings", icon: "code" }, { name: "About", icon: "about" }
    ]
    function iconOf(name) {
        if (name === "Wi-Fi & SSH")  // Developer settings' sub-pages
            return "wifi"
        if (name === "Cluster diagnostics")
            return "cluster"
        if (name === "Drive logs")  // About's sub-page
            return "log"
        for (var i = 0; i < sections.length; ++i) if (sections[i].name === name) return sections[i].icon
        return ""
    }

    function refreshAll() {
        bluetooth.refresh()
        dateTime.refresh()
        display.refresh()
        sound.refresh()
    }
    onActiveChanged: { if (active && shown === "") refreshAll(); dev.active = active && shown === "Wi-Fi & SSH" }
    Connections {
        target: win
        onSettingsSectionChanged: settings.visible ? swap.restart() : settings.show()
    }
    function show() {
        shown = win.settingsSection
        dev.active = active && shown === "Wi-Fi & SSH"
        if (active && shown === "")
            refreshAll()
    }

    // ------------------------------------------------------------------------------------------------ statuses
    readonly property var ambiances: ["User", "Classical", "Jazz", "Pop/Rock", "Techno", "Vocal", "None"]
    function bluetoothStatus() {
        var l = bluetooth.devices
        for (var i = 0; i < l.length; ++i)
            if (l[i].calls || l[i].music)
                return "<b>" + l[i].name + "</b> connected"
        return l.length ? "<b>" + l.length + " phones</b> paired" : "<b>Pair a phone</b>"
    }
    // the car has the setting (555) and reports a value we know (668)
    readonly property bool privacyKnown: vehicle.revision >= 0 && vehicle.raw(555) === 1 && vehicle.raw(668) >= 0 && vehicle.raw(668) <= 2
    function unitsText() {
        var r = vehicle.revision >= 0
        var d = vehicle.raw(573), t = vehicle.raw(1052)
        return (d === 1 ? "miles" : "km") + " · " + (t === 1 ? "°F" : "°C")
    }
    function statusOf(name) {
        switch (name) {
        case "Bluetooth": return bluetoothStatus()
        case "Sound": return "<b>" + ambiances[sound.ambiance] + "</b>" + (sound.loudness ? " · loudness" : "")
        case "Display": return display.available ? "<b>Brightness " + display.brightness + "</b> · " + (display.night ? "night" : "day") : "Not available"
        case "Date & time": return dateTime.available ? "<b>" + (dateTime.gps ? "From GPS" : "Set by hand") + "</b> · " + (dateTime.hour24 ? "24 h" : "12 h") : "Not available"
        case "Language": return "<b>English</b> · " + unitsText()
        case "Privacy": return privacyKnown ? "<b>" + ["Nothing", "Data only", "Data and location"][vehicle.raw(668)] + "</b>" : "Not available"
        case "Developer settings": {
            var on = (frameCounter.enabled ? ["FPS counter"] : []).concat(panelRate.hz > 55 ? ["60 Hz"] : [])
                .concat(dev.wifiState === "connected" ? ["Wi-Fi"] : []).concat(dev.hotspotOn ? ["hotspot"] : [])
                .concat(clusterDiag.mode > 0 ? ["cluster " + ["", "map only", "test pattern", "grid with turns", "no picture"][clusterDiag.mode]] : [])
            return on.length ? "<b>" + on[0] + "</b>" + (on.length > 1 ? " · " + on.slice(1).join(" · ") : "") : "<b>Off</b>"
        }
        case "About": return "<b>nachmi</b> · " + (typeof nachmiBuild === "undefined" ? "" : nachmiBuild)
        }
        return ""
    }

    // -------------------------------------------------------------------------------------------- hub and pages
    Item {
        id: body
        anchors.fill: parent
        transform: Translate { id: shift }

        Grid {
            visible: settings.shown === ""
            anchors.fill: parent
            columns: 4
            spacing: Theme.gap
            Repeater {
                model: settings.sections
                HubTile {
                    width: (parent.width - 3 * Theme.gap) / 4
                    height: (parent.height - Theme.gap) / 2
                    name: modelData.name
                    icon: modelData.icon
                    dim: modelData.name === "Privacy" && !settings.privacyKnown
                    status: settings.statusOf(modelData.name)
                    onClicked: dim ? win.notify("Privacy: this car does not report it")
                               : win.settingsSection = modelData.name
                }
            }
        }

        SectionHeader {
            id: header
            visible: settings.shown !== ""
            width: parent.width
            icon: settings.iconOf(settings.shown)
            title: settings.shown
            hint: settings.shown === "Bluetooth" && bluetooth.hostName !== "" ? "Visible as <font color='" + Theme.text + "'>" + bluetooth.hostName + "</font>"
                : settings.shown === "Date & time" ? (dateTime.gps ? "From GPS" : "Set by hand: the car's clock follows")
                : settings.shown === "Display" ? "Driver display: sent to the car when you choose and at every start"
                : settings.shown === "Wi-Fi & SSH" ? "Wi-Fi, hotspot and SSH are undone when nachmi ends"
                : settings.shown === "Cluster diagnostics" ? "In P only · Normal again at every start"
                : settings.shown === "Drive logs" ? "On the eMMC · for fault finding" : ""
            onBack: win.settingsSection = settings.shown === "Wi-Fi & SSH" || settings.shown === "Cluster diagnostics" ? "Developer settings"
                                          : settings.shown === "Drive logs" ? "About" : ""
            HmiButton {
                visible: settings.shown === "Bluetooth"
                width: 240; height: Theme.touchMin; radius: height / 2
                icon: "plus"; text: "Pair a phone"; active: true
                onClicked: btSection.openPairing()
            }
        }

        Item {
            id: pages
            y: header.height + Theme.gap
            width: parent.width
            height: parent.height - y
            visible: settings.shown !== ""
            SettingsBluetooth { id: btSection; anchors.fill: parent; visible: settings.shown === "Bluetooth" }
            SoundTab { anchors.fill: parent; visible: settings.shown === "Sound" }
            SettingsDisplay { anchors.fill: parent; visible: settings.shown === "Display" }
            SettingsDateTime { anchors.fill: parent; visible: settings.shown === "Date & time" }
            SettingsLanguage { anchors.fill: parent; visible: settings.shown === "Language" }
            SettingsPrivacy { anchors.fill: parent; visible: settings.shown === "Privacy" }
            SettingsDeveloper { anchors.fill: parent; visible: settings.shown === "Developer settings" }
            SettingsWifi { anchors.fill: parent; visible: settings.shown === "Wi-Fi & SSH" }
            SettingsCluster { anchors.fill: parent; visible: settings.shown === "Cluster diagnostics" }
            SettingsAbout { anchors.fill: parent; visible: settings.shown === "About" }
            SettingsLogs { anchors.fill: parent; visible: settings.shown === "Drive logs" }
        }
    }

    // a hub <-> section change is a screen change (README Motion, large)
    SequentialAnimation {
        id: swap
        onRunningChanged: win.motion(running)
        NumberAnimation { target: body; property: "opacity"; to: 0; duration: 120; easing.type: Easing.InQuad }
        ScriptAction { script: { settings.show(); shift.y = 24 } }
        ParallelAnimation {
            NumberAnimation { target: body; property: "opacity"; to: 1; duration: 220; easing.type: Easing.OutCubic }
            NumberAnimation { target: shift; property: "y"; to: 0; duration: 220; easing.type: Easing.OutCubic }
        }
    }

    // The 60 Hz test's question (PanelRate): over the page while it counts down. If the panel shows no picture at
    // 60 Hz there is nothing to tap, and it goes back by itself.
    Rectangle {
        anchors.fill: parent
        visible: panelRate.testing
        color: Qt.rgba(0, 0, 0, 0.6)
        MouseArea { anchors.fill: parent }  // nothing under it takes a tap meanwhile
        Card {
            anchors.centerIn: parent
            width: 680; height: 320
            CardTitle { id: rateTitle; height: 40; icon: "display"; text: "Keep 60 Hz?" }
            Text {
                y: rateTitle.height + 24
                width: parent.width; wrapMode: Text.WordWrap
                text: "The screen now refreshes at " + panelRate.hz.toFixed(1) + " Hz. If it looks right, keep it: nachmi "
                      + "then sets it at every start. Otherwise it goes back to 50 Hz in " + panelRate.countdown + " s."
                font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim
            }
            Row {
                anchors { right: parent.right; bottom: parent.bottom }
                spacing: 16
                HmiButton {
                    width: 230; height: Theme.touchMin; radius: height / 2; fill: "transparent"; fontSize: 20
                    text: "Back to 50 Hz"
                    onClicked: panelRate.revert()
                }
                HmiButton {
                    width: 230; height: Theme.touchMin; radius: height / 2; fontSize: 20
                    active: true
                    text: "Keep 60 Hz"
                    onClicked: panelRate.keep()
                }
            }
        }
    }
}
