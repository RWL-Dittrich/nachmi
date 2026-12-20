// Station logo or cover art in a rounded tile (design MediaScreen): the image when there is one, else the
// station's initials on `raised`, or an icon (USB / Bluetooth without cover).
import QtQuick 2.5
import ".."

Rectangle {
    id: t
    property string source      // image url, "" for none
    property string name        // station name for the initials
    property string icon        // shown instead of initials when set
    property color ink: Theme.text
    radius: width > 120 ? Theme.radiusMd : 14
    color: Theme.raised
    border.color: Theme.hairlineStrong
    border.width: 1
    // no clip: PreserveAspectCrop already crops, and a clip per list row breaks batching

    // "538" -> 538, "NPO Radio 2" -> NR2, "Qmusic" -> QM
    function initials(n) {
        n = ("" + n).trim()
        if (n.length <= 4)
            return n.toUpperCase()
        var words = n.split(/\s+/)
        if (words.length === 1)
            return n.substring(0, 2).toUpperCase()
        var s = ""
        for (var i = 0; i < words.length && s.length < 3; i++)
            s += words[i].charAt(0).toUpperCase()
        return s
    }

    Image {
        id: img
        anchors.fill: parent
        anchors.margins: 1
        source: t.source
        visible: t.source !== "" && status === Image.Ready
        fillMode: Image.PreserveAspectCrop
        sourceSize: Qt.size(t.width, t.height)
        asynchronous: true
    }
    Text {
        anchors.centerIn: parent
        visible: !img.visible && t.icon === ""
        text: t.initials(t.name)
        font.family: Theme.fontFamily
        font.pixelSize: t.width * 0.28
        font.weight: Font.DemiBold
        color: t.ink
    }
    Icon {
        anchors.centerIn: parent
        visible: !img.visible && t.icon !== ""
        name: t.icon
        size: t.width * 0.45
        color: Theme.textDim
    }
}
