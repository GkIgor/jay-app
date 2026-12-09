import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Jay.App

RowLayout {
    id: panel
    required property ConnectionModel connection
    readonly property bool offline: connection.state === ConnectionModel.Unavailable
    spacing: Theme.spacing

    Rectangle {
        implicitWidth: 8
        implicitHeight: 8
        radius: 4
        color: panel.connection.state === ConnectionModel.Connected ? Theme.success : Theme.accent
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.mutedText
        text: {
            switch (panel.connection.state) {
            case ConnectionModel.Connected:
                return qsTr("Core online")
            case ConnectionModel.Unavailable:
                return qsTr("Core offline")
            case ConnectionModel.Registering:
                return qsTr("Registering…")
            default:
                return qsTr("Connecting…")
            }
        }
    }
    ModeButton {
        visible: panel.offline
        primary: true
        text: qsTr("Retry connection")
        onClicked: panel.connection.reconnect()
    }
}
