import QtQuick
import QtQuick.Controls
import Jay.App

Button {
    id: button
    property bool selected: false
    property bool primary: false

    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1 : 0.45
    scale: down ? 0.97 : 1
    Behavior on scale {
        NumberAnimation {
            duration: 95
            easing.type: Easing.OutCubic
        }
    }
    horizontalPadding: 16
    verticalPadding: 8
    hoverEnabled: true

    contentItem: Text {
        text: button.text
        textFormat: Text.PlainText
        elide: Text.ElideRight
        font.pixelSize: 14
        font.weight: Font.Medium
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        color: button.primary ? Theme.accentText : button.selected ? Theme.text : Theme.mutedText
    }

    background: Rectangle {
        radius: 7
        color: button.primary ? (button.hovered ? Qt.lighter(Theme.accent, 1.12) : Theme.accent)
                              : button.selected ? Theme.accentShade : button.hovered ? Theme.raisedSurface : "transparent"
        Behavior on color {
            ColorAnimation {
                duration: 100
            }
        }
        border.width: button.visualFocus ? 2 : 1
        border.color: button.visualFocus ? Theme.accent : button.selected ? Theme.orbit : "transparent"
    }
}
