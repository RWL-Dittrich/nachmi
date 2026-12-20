// "NOT IMPLEMENTED" caption for controls and groups that have no function yet. Wraps when narrow.
import QtQuick 2.5
import ".."

Text {
    text: "NOT IMPLEMENTED"
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontCaption
    font.letterSpacing: 1.5
    color: Theme.textDim
    horizontalAlignment: Text.AlignHCenter
    wrapMode: Text.WordWrap
}
