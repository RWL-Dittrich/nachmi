// Small uppercase label (design token "label").
import QtQuick 2.5
import ".."

Text {
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontLabel
    font.weight: Font.DemiBold
    font.letterSpacing: 2.5
    font.capitalization: Font.AllUppercase
    color: Theme.textDim
}
