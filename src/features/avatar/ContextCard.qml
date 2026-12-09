import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Jay.App

Pane {
    id: card
    required property string heading
    required property string bodyText
    property bool emphasized: false
    property bool canRetry: false
    signal retryRequested()
    Layout.fillWidth: true
    padding: 20

    background: Rectangle {
        radius: Theme.radius
        color: card.emphasized ? Theme.raisedSurface : Theme.surface
        border.color: card.emphasized ? Theme.orbit : Theme.border
    }

    contentItem: ColumnLayout {
        spacing: 10
        Label {
            Layout.fillWidth: true
            text: card.heading
            color: card.emphasized ? Theme.text : Theme.accent
            font.pixelSize: card.emphasized ? 20 : 15
            font.weight: Font.DemiBold
            wrapMode: Text.WordWrap
        }
        Label {
            Layout.fillWidth: true
            text: card.bodyText
            color: Theme.mutedText
            font.pixelSize: 16
            wrapMode: Text.WordWrap
        }
        ModeButton {
            visible: card.canRetry
            primary: true
            text: qsTr("Retry")
            onClicked: card.retryRequested()
        }
    }
}
