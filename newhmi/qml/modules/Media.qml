// Media: one screen for everything that plays (design MediaScreen, MediaStations, MediaUsb). Now playing on the left,
// favourites or a list on the right, the source bar below. Radio through `win.tuner` (src/media/RadioTuner, the car's
// radio core), USB and Bluetooth through `win.media` (src/media/MediaPlayer, the car's media service), the source
// that plays through `win.route` (src/media/AudioRoute). Element -> car mapping: the design system's READMEs.
import QtQuick 2.5
import QtGraphicalEffects 1.0
import ".."
import "../components"

Item {
    id: m
    readonly property real leftW: Math.round((width - Theme.gap) * 1.1 / 2.1)
    readonly property real barH: 112
    readonly property real cardH: height - barH - Theme.gap

    readonly property var tuner: win.tuner
    readonly property var media: win.media

    // The page follows the source that plays; a tap on the source bar picks one before the car switches.
    function pageFor(src, band) {
        return src === 48 ? "USB" : src === 50 ? "Bluetooth" : src === 39 ? "Android Auto" : src === 35 ? "CarPlay"
             : band !== "" ? band : "DAB"
    }
    readonly property string routePage: pageFor(win.route.source, tuner.band)
    property string page: routePage
    onRoutePageChanged: page = routePage
    readonly property bool radioPage: page === "FM" || page === "DAB" || page === "AM"
    readonly property bool playerPage: page === "USB" || page === "Bluetooth"
    // Android Auto / CarPlay: what the phone plays (src/projection: nachmi-aa, mms), shown here, controlled on the phone
    readonly property bool phonePage: page === "Android Auto" || page === "CarPlay"
    readonly property var phone: win.phone
    readonly property int position: phonePage ? phone.position : media.position
    readonly property int duration: phonePage ? phone.duration : media.duration
    readonly property bool radioPlays: win.route.source === 1

    // AM only where the car has it: the vendor HMI shows it only when its radio config enables AM, and this car's
    // never offered it (radiorec 2026-10-31). shortcut: hidden here until a car with AM shows how brsCore says so.
    readonly property var sources: [
        { name: "FM", icon: "radio" }, { name: "DAB", icon: "dab" },
        { name: "USB", icon: "usb" }, { name: "Bluetooth", icon: "bluetooth" },
        { name: "Android Auto", icon: "android-auto" }, { name: "CarPlay", icon: "carplay" } ]
    function sourceAvailable(name) {
        return name === "USB" ? media.usb !== "" : name === "Bluetooth" ? media.bluetooth !== ""
             : name === "Android Auto" ? win.phone.androidAuto === "connected"
             : name === "CarPlay" ? win.phone.carPlay === true : true
    }
    function choose(name) {
        if (name === "FM" || name === "DAB" || name === "AM") {
            page = name
            tuner.setBand(name)
            win.route.select(1)
        } else if (name === "USB" || name === "Bluetooth") {
            if (!sourceAvailable(name)) {
                win.notify(name === "USB" ? "No USB stick" : "No phone on Bluetooth")
                return
            }
            page = name
            media.select(name === "USB" ? "usb" : "bt")
        } else if (sourceAvailable(name)) {
            win.phone.show()
        } else {
            win.notify(name + ": no phone connected")
        }
    }
    function clock(ms) {
        var s = Math.floor(ms / 1000)
        return Math.floor(s / 60) + ":" + (s % 60 < 10 ? "0" : "") + s % 60
    }

    // ------------------------------------------------------------------------------------------- now playing
    Card {
        id: now
        width: m.leftW
        height: m.cardH
        // soft accent-glow from the top-left corner (design: the Home range card's glow), static
        Item {
            x: -Theme.gutter + 1; y: -Theme.gutter + 1
            width: now.width - 2; height: now.height - 2
            z: -1
            Rectangle { id: nowShape; anchors.fill: parent; radius: Theme.radiusLg - 1; visible: false }
            RadialGradient {
                id: nowGlow
                anchors.fill: parent
                visible: false
                horizontalOffset: -width / 2; verticalOffset: -height / 2
                horizontalRadius: width * 1.1; verticalRadius: height * 0.8
                gradient: Gradient {
                    GradientStop { position: 0; color: Theme.accentGlow }
                    GradientStop { position: 0.55; color: Qt.rgba(Theme.accentGlow.r, Theme.accentGlow.g, Theme.accentGlow.b, 0) }
                }
            }
            OpacityMask { anchors.fill: parent; source: nowGlow; maskSource: nowShape }
        }

        Label {
            id: head
            text: m.radioPage ? (m.page === "DAB" ? "DAB+" : m.page) + (m.radioPlays ? " · Now playing" : " · Not playing")
                  : m.page === "USB" ? "USB · " + media.usb : m.page === "Bluetooth" ? "Bluetooth · " + media.bluetooth : m.page
        }
        Row {  // reception: 4 bars from the station status' signal quality (FM 47-98 seen, DAB 100 or 0)
            id: bars
            visible: m.radioPage && tuner.signal >= 0
            anchors { right: meta.left; rightMargin: visible ? 14 : 0; bottom: meta.baseline }
            spacing: 4
            Repeater {
                model: 4
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: 4; height: 6 + index * 4; radius: 2
                    color: tuner.signal > index * 25 ? Theme.textDim : Theme.raised
                }
            }
        }
        Text {
            id: meta
            anchors { right: parent.right; baseline: head.baseline }
            text: m.radioPage ? (tuner.ensemble !== "" ? tuner.ensemble : tuner.frequency > 0 ? (tuner.frequency / 1000).toFixed(1) + " MHz" : "")
                  : (m.playerPage || m.phonePage) && m.duration > 0 ? m.clock(m.duration) : ""
            font.family: Theme.fontFamily; font.pixelSize: 20; font.letterSpacing: 1.2; color: Theme.textDim
        }

        LogoTile {
            id: art
            y: 60
            width: 216; height: 216
            source: m.radioPage ? tuner.logo : m.playerPage ? media.cover : m.phonePage ? phone.cover : ""
            name: m.radioPage ? tuner.name : ""
            icon: m.radioPage ? (tuner.name === "" ? "radio" : "") : m.page === "USB" ? "note" : m.page === "Bluetooth" ? "bluetooth"
                  : m.page === "CarPlay" ? "carplay" : "android-auto"
            RectangularGlow { anchors.fill: parent; z: -1; glowRadius: 20; spread: 0.1; color: Theme.accentGlow; cornerRadius: parent.radius + glowRadius }
        }
        Column {
            anchors { left: art.right; leftMargin: 32; right: parent.right; verticalCenter: art.verticalCenter }
            spacing: 10
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: m.radioPage ? (tuner.seeking ? "Searching…" : tuner.name !== "" ? tuner.name
                                     : tuner.frequency > 0 ? (tuner.frequency / 1000).toFixed(1) + " MHz" : "Radio")
                      : m.playerPage ? (media.title !== "" ? media.title : m.page === "USB" ? "USB" : "Bluetooth")
                      : phone.title !== "" ? phone.title : m.page
                font.family: Theme.fontFamily; font.pixelSize: 56; font.weight: Font.Light; color: Theme.text
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                lineHeight: 1.2
                text: m.radioPage ? tuner.text
                      : m.playerPage ? media.artist + (media.album !== "" ? "\n" + media.album : "")
                      : phone.title !== "" ? phone.artist + (phone.album !== "" ? "\n" + phone.album : "")
                      : "Plays on the phone · tap the source again to open it"
                font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl; color: Theme.textDim
            }
            Row {
                visible: m.radioPage && tuner.programme !== ""
                Rectangle {
                    width: pty.implicitWidth + 24; height: 32; radius: 16
                    color: "transparent"; border.color: Theme.hairlineStrong; border.width: 1
                    Text { id: pty; anchors.centerIn: parent; text: tuner.programme; font.family: Theme.fontFamily; font.pixelSize: 16
                           font.weight: Font.DemiBold; font.letterSpacing: 2; font.capitalization: Font.AllUppercase; color: Theme.textDim }
                }
            }
        }

        // USB / Bluetooth / the phone's song: elapsed, bar, total
        Item {
            visible: m.playerPage || (m.phonePage && m.duration > 0)
            anchors { left: parent.left; right: parent.right; bottom: controls.top; bottomMargin: 20 }
            height: 30
            Text { id: elapsed; anchors.verticalCenter: parent.verticalCenter; text: m.clock(m.position)
                   font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim }
            Text { id: total; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: m.duration > 0 ? m.clock(m.duration) : "--:--"
                   font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim }
            Rectangle {
                id: track
                anchors { left: elapsed.right; leftMargin: 18; right: total.left; rightMargin: 18; verticalCenter: parent.verticalCenter }
                height: 8; radius: 4; color: Theme.raised
                Rectangle {
                    height: parent.height; radius: 4; color: Theme.accent
                    width: m.duration > 0 ? parent.width * Math.min(1, m.position / m.duration) : 0
                }
                MouseArea {  // tap or drag to a position
                    anchors.fill: parent; anchors.margins: -24
                    enabled: m.playerPage && media.duration > 0
                    onReleased: media.seekTo(Math.max(0, Math.min(1, (mouse.x - 24) / track.width)) * media.duration)
                }
            }
        }

        Item {
            id: controls
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: Theme.stepperSize
            // radio: seek - · play/pause · seek + ... favourite star
            Row {
                visible: m.radioPage
                spacing: 24
                HmiButton { width: Theme.stepperSize; height: width; radius: width / 2; icon: "seek-back"; iconSize: 36; onClicked: tuner.seek(-1) }
                HmiButton {
                    width: Theme.stepperSize; height: width; radius: width / 2; iconSize: 40
                    icon: m.radioPlays && !win.route.paused ? "pause" : "play"; active: true
                    onClicked: !m.radioPlays ? m.choose(m.page) : win.route.paused ? win.route.resume() : win.route.pause()
                }
                HmiButton { width: Theme.stepperSize; height: width; radius: width / 2; icon: "seek-forward"; iconSize: 36; onClicked: tuner.seek(1) }
            }
            HmiButton {
                visible: m.radioPage
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                width: Theme.touchMin; height: width; radius: width / 2
                icon: tuner.favourite ? "star-filled" : "star"; iconSize: 32
                onClicked: {
                    if (tuner.favourite)
                        win.notify(tuner.removeFavourite() >= 0 ? "Removed from favourites" : "Not a favourite")
                    else
                        win.notify(tuner.addFavourite() >= 0 ? "Saved to favourites" : "Favourites full: hold a tile to replace it")
                }
            }
            // USB / Bluetooth: shuffle · previous · play/pause · next · repeat
            Item {
                visible: m.playerPage
                anchors.fill: parent
                HmiButton { anchors.verticalCenter: parent.verticalCenter; width: Theme.touchMin; height: width; radius: width / 2
                            icon: "shuffle"; iconSize: 30; active: media.shuffle; visible: m.page === "USB"; onClicked: media.toggleShuffle() }
                Row {
                    anchors.centerIn: parent
                    spacing: 24
                    HmiButton { width: Theme.stepperSize; height: width; radius: width / 2; icon: "previous"; iconSize: 36; onClicked: media.previous() }
                    HmiButton { width: Theme.stepperSize; height: width; radius: width / 2; iconSize: 40; active: true
                                icon: media.playing ? "pause" : "play"; onClicked: media.playing ? media.pause() : media.play() }
                    HmiButton { width: Theme.stepperSize; height: width; radius: width / 2; icon: "next"; iconSize: 36; onClicked: media.next() }
                }
                HmiButton { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; width: Theme.touchMin; height: width; radius: width / 2
                            icon: media.repeat === 2 ? "repeat-one" : "repeat"; iconSize: 30; active: media.repeat > 1; visible: m.page === "USB"
                            onClicked: media.cycleRepeat() }
            }
            // Android Auto / CarPlay play on the phone
            HmiButton {
                visible: !m.radioPage && !m.playerPage
                width: 280; height: Theme.touchMin; radius: height / 2
                icon: m.page === "CarPlay" ? "carplay" : "android-auto"; text: "Open " + m.page
                onClicked: m.choose(m.page)
            }
        }
    }

    // ---------------------------------------------------------------------------------------- list card
    Card {
        id: list
        x: m.leftW + Theme.gap
        width: m.width - x
        height: m.cardH

        // Segmented switch (design: pills on raised, the active one accent)
        property string radioTab: "Favourites"
        property string usbTab: "Artists"
        // USB browsing: a stack of levels {view, key, title}; rows of the top one
        property var stack: []
        property var rows: []
        function level() { return stack.length > 0 ? stack[stack.length - 1] : { view: usbTab.toLowerCase(), key: "", title: "" } }
        function reload() {
            rows = m.page === "USB" ? media.browse(level().view, level().key) : []
            for (var i = 0; i < rows.length; i++)
                if (rows[i].kind === "track" && rows[i].title === media.title) {
                    usbList.positionViewAtIndex(i, ListView.Center)
                    break
                }
        }
        function open(row) {
            if (row.kind === "track") {
                if (!media.playTrack(row.trackId))  // false: no stick; mms refusing it comes as trackRefused
                    win.notify("No USB stick")
                return
            }
            var s = stack.slice()
            s.push({ view: row.kind, key: row.key, title: row.title })
            stack = s
            reload()
        }
        function back() { var s = stack.slice(); s.pop(); stack = s; reload() }
        Connections { target: m; onPageChanged: { list.stack = []; list.reload() } }
        Connections { target: m.media; ignoreUnknownSignals: true; onTrackRefused: win.notify("Playing a chosen song: not decoded yet") }
        Component.onCompleted: reload()
        onVisibleChanged: if (visible && win.warming !== "Media") reload()  // kept alive (main.qml page): fresh library on each visit

        Row {
            id: tabs
            visible: !(m.radioPage && tuner.updating) && (m.radioPage || m.page === "USB")
            height: 72
            Rectangle {
                height: 72; width: seg.width + 12; radius: 36; color: Theme.raised
                Row {
                    id: seg
                    x: 6; anchors.verticalCenter: parent.verticalCenter
                    spacing: 6
                    Repeater {
                        model: m.radioPage ? ["Favourites", "Stations"] : ["Folders", "Artists", "Albums", "Songs"]
                        Rectangle {
                            readonly property bool on: modelData === (m.radioPage ? list.radioTab : list.usbTab)
                            width: tabText.implicitWidth + 28; height: 60; radius: 30
                            color: on ? Theme.accent : "transparent"
                            Text { id: tabText; anchors.centerIn: parent; text: modelData; font.family: Theme.fontFamily
                                   font.pixelSize: 18; font.weight: Font.DemiBold; font.letterSpacing: 2
                                   font.capitalization: Font.AllUppercase; color: parent.on ? Theme.onAccent : Theme.textDim }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    if (m.radioPage) {
                                        list.radioTab = modelData
                                    } else {
                                        list.usbTab = modelData
                                        list.stack = []
                                        list.reload()
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        HmiButton {
            visible: tabs.visible && m.radioPage && m.page !== "AM"
            anchors.right: parent.right
            width: 196; height: 72; radius: 36
            icon: "refresh"; text: "Update list"; fontSize: 18
            onClicked: { tuner.updateList(); list.radioTab = "Stations" }
        }

        // DAB / FM station search (design MediaStations): count found, Cancel, a bar
        Item {
            visible: m.radioPage && tuner.updating
            width: parent.width; height: 72
            Text {
                text: "Searching " + m.page + "…  "
                font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl; color: Theme.text
                Text { anchors.left: parent.right; anchors.baseline: parent.baseline
                       text: tuner.updateCount + " found" + (tuner.updateProgress > 0 ? " · " + tuner.updateProgress + " %" : "")
                       font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl; color: Theme.textDim }
            }
            Rectangle {
                y: 50; width: parent.width - cancel.width - 24; height: 8; radius: 4; color: Theme.raised
                Rectangle {
                    height: parent.height; radius: 4; color: Theme.accent
                    width: parent.width * Math.min(1, tuner.updateProgress / 100)  // brsCore's progress (e0 22)
                    Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }  // small motion
                }
            }
            HmiButton { id: cancel; anchors.right: parent.right; width: 150; height: 72; radius: 36; text: "Cancel"; fontSize: 20
                        onClicked: tuner.cancelUpdate() }
        }

        // Favourites: 4 x 2 logo tiles; tap = recall, hold = save the playing station here
        Grid {
            id: favGrid
            visible: m.radioPage && list.radioTab === "Favourites" && !tuner.updating
            y: 72 + 20
            columns: 4
            spacing: 14
            readonly property real tileW: (parent.width - 3 * spacing) / 4
            readonly property real tileH: (parent.height - y - spacing) / 2
            Repeater {
                model: tuner.presets
                Rectangle {
                    readonly property bool cur: !modelData.empty && modelData.current && m.radioPlays
                    width: favGrid.tileW; height: favGrid.tileH  // by id: a tile being replaced has no parent for a moment
                    radius: Theme.radiusMd
                    color: modelData.empty ? "transparent" : cur ? Theme.accent : Theme.raised
                    border.color: Theme.hairlineStrong; border.width: modelData.empty ? 2 : 1
                    opacity: hold.pressed ? 0.7 : 1
                    Column {
                        visible: !modelData.empty
                        anchors.centerIn: parent
                        spacing: 14
                        LogoTile {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 104; height: 104
                            source: modelData.logo || ""; name: modelData.name || ""
                            color: cur ? Theme.background : Theme.surface; ink: cur ? Theme.accent : Theme.text
                        }
                        Text {
                            width: parent.parent.width - 24
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: modelData.name || ""
                            font.family: Theme.fontFamily; font.pixelSize: 20; font.weight: cur ? Font.DemiBold : Font.Normal
                            color: cur ? Theme.onAccent : Theme.text
                        }
                    }
                    Column {
                        visible: modelData.empty
                        anchors.centerIn: parent
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: "+"; font.family: Theme.fontFamily; font.pixelSize: 48
                               font.weight: Font.Light; color: Theme.textDim }
                        Text { horizontalAlignment: Text.AlignHCenter; text: "Hold a station\nto save it"; font.family: Theme.fontFamily
                               font.pixelSize: 18; color: Theme.textDim }
                    }
                    MouseArea {
                        id: hold
                        anchors.fill: parent
                        onClicked: modelData.empty ? win.notify("Hold to save the playing station here") : tuner.recall(modelData.slot)
                        onPressAndHold: { tuner.store(modelData.slot); win.notify("Saved to favourite " + (modelData.slot + 1)) }
                    }
                }
            }
        }

        // Stations of the band (design MediaStations rows)
        ListView {
            id: stationList
            ScrollFrames { view: stationList }
            visible: m.radioPage && (list.radioTab === "Stations" || tuner.updating)
            y: 72 + 20
            width: parent.width; height: parent.height - y + Theme.gutter
            clip: true
            model: tuner.stations
            boundsBehavior: Flickable.StopAtBounds
            delegate: MediaRow {
                width: stationList.width
                divider: index > 0
                title: modelData.name; sub: modelData.sub; logo: modelData.logo
                current: modelData.current && m.radioPlays
                star: modelData.favourite ? 1 : 0
                onClicked: tuner.tune(modelData.uid)
                onStarClicked: modelData.favourite
                               ? win.notify(tuner.removeFavourite(modelData.uid) >= 0 ? "Removed from favourites" : "Not a favourite")
                               : win.notify(tuner.addFavourite(modelData.uid) >= 0 ? "Saved to favourites" : "Favourites full")
            }
            Text {
                visible: stationList.count === 0
                anchors.centerIn: parent
                text: m.page === "AM" ? "No AM list · use seek" : "No stations yet · Update list"
                font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl; color: Theme.textDim
            }
        }

        // USB library (design MediaUsb)
        Item {
            visible: m.page === "USB"
            y: 72 + 16
            width: parent.width; height: parent.height - y + Theme.gutter
            Item {  // back row: one level up
                id: backRow
                visible: list.stack.length > 0
                width: parent.width; height: visible ? 72 : 0
                Text { id: backArrow; x: 16; anchors.verticalCenter: parent.verticalCenter; text: "‹"; font.family: Theme.fontFamily
                       font.pixelSize: 44; font.weight: Font.Light; color: Theme.accent }
                Column {
                    anchors { left: backArrow.right; leftMargin: 18; right: parent.right; verticalCenter: parent.verticalCenter }
                    Text { width: parent.width; elide: Text.ElideRight; text: list.stack.length > 0 ? list.level().title : ""
                           font.family: Theme.fontFamily; font.pixelSize: 22; font.weight: Font.DemiBold; color: Theme.text }
                    Text { text: list.rows.length + (list.level().view === "artist" ? " albums" : " songs")
                           font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; color: Theme.textDim }
                }
                MouseArea { anchors.fill: parent; onClicked: list.back() }
            }
            ListView {
                id: usbList
                ScrollFrames { view: usbList }
                y: backRow.height
                width: parent.width; height: parent.height - y
                clip: true
                model: list.rows
                boundsBehavior: Flickable.StopAtBounds
                delegate: MediaRow {
                    width: usbList.width
                    divider: index > 0
                    title: modelData.title; sub: modelData.sub || ""
                    showTile: modelData.kind !== "artist"
                    tile: modelData.kind === "track" ? (modelData.number > 0 ? "" + modelData.number : "" + (index + 1)) : ""
                    tileIcon: modelData.kind === "folder" ? "folder" : modelData.kind === "album" ? "note" : ""
                    trailing: modelData.kind === "track" ? modelData.duration : ""
                    chevron: modelData.kind !== "track"
                    current: modelData.kind === "track" && modelData.title === media.title
                    onClicked: list.open(modelData)
                }
            }
            Text {
                visible: list.rows.length === 0
                anchors.centerIn: parent
                text: media.usb === "" ? "No USB stick" : media.usbSync < 11 ? "Reading USB…" : "No music found"
                font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl; color: Theme.textDim
            }
        }

        // Bluetooth: the phone chooses the music (AVRCP browsing is not used)
        Text {
            visible: m.page === "Bluetooth"
            anchors.centerIn: parent
            horizontalAlignment: Text.AlignHCenter
            text: "Choose music on the phone\n" + media.bluetooth
            lineHeight: 1.3
            font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl; color: Theme.textDim
        }
        Text {
            visible: !m.radioPage && !m.playerPage
            anchors.centerIn: parent
            text: "Choose music on the phone"
            font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl; color: Theme.textDim
        }
    }

    // ---------------------------------------------------------------------------------------- source bar
    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: m.barH
        radius: height / 2
        color: Theme.surface
        border.color: Theme.hairline
        Row {
            id: bar
            anchors.centerIn: parent
            readonly property real itemW: (parent.width - 24 - (m.sources.length - 1) * 22) / m.sources.length
            spacing: 8
            Repeater {
                model: m.sources
                Row {
                    spacing: 8
                    Rectangle { visible: index > 0; width: 6; height: 6; radius: 3; color: Theme.accent; opacity: 0.7
                                anchors.verticalCenter: parent.verticalCenter }
                    HmiButton {
                        width: bar.itemW; height: Theme.touchMin; radius: height / 2
                        icon: modelData.icon; text: modelData.name; fontSize: 22; flat: true
                        active: m.page === modelData.name
                        opacity: m.sourceAvailable(modelData.name) ? 1 : 0.55
                        onClicked: m.choose(modelData.name)
                    }
                }
            }
        }
    }
}
