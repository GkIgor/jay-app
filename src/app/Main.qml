import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Jay.App

ApplicationWindow {
    id: window
    required property ConnectionModel connection
    property int currentPage: 0
    visible: true
    title: qsTr("Jay")
    color: Theme.background
    width: 1080
    height: 720
    minimumWidth: 360
    minimumHeight: 360

    palette.window: Theme.background
    palette.windowText: Theme.text
    palette.base: Theme.stage
    palette.text: Theme.text
    palette.button: Theme.raisedSurface
    palette.buttonText: Theme.text
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.accentText

    header: Rectangle {
        height: 62
        color: Theme.stage
        Row {
            anchors.left: parent.left
            anchors.leftMargin: Theme.margin
            anchors.verticalCenter: parent.verticalCenter
            spacing: 9
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 10
                height: 10
                radius: 5
                color: Theme.accent
            }
            Label {
                text: "Jay"
                color: Theme.text
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }
        }

        Rectangle {
            anchors.centerIn: parent
            implicitWidth: modes.width + 8
            implicitHeight: modes.height + 8
            radius: 10
            color: Theme.surface
            border.color: Theme.border
            Row {
                id: modes
                anchors.centerIn: parent
                ModeButton {
                    text: qsTr("Presence")
                    selected: window.currentPage === 0
                    onClicked: window.currentPage = 0
                }
                ModeButton {
                    text: qsTr("Chat")
                    selected: window.currentPage === 1
                    onClicked: window.currentPage = 1
                }
            }
        }

        Label {
            anchors.right: parent.right
            anchors.rightMargin: Theme.margin
            anchors.verticalCenter: parent.verticalCenter
            visible: window.width > 640
            color: connection.state === ConnectionModel.Connected ? Theme.success : Theme.mutedText
            text: connection.state === ConnectionModel.Connected ? qsTr("●  Core online") :
                  connection.state === ConnectionModel.Unavailable ? qsTr("○  Core offline") : qsTr("◌  Connecting")
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Theme.border
        }
    }

    NumberAnimation {
        id: reveal
        target: pages
        property: "opacity"
        from: 0.72
        to: 1
        duration: 145
        easing.type: Easing.OutCubic
    }
    onCurrentPageChanged: reveal.restart()

    StackLayout {
        id: pages
        anchors.fill: parent
        currentIndex: window.currentPage
        AvatarPage {
            connection: window.connection
            onOpenChats: window.currentPage = 1
        }
        Pane {
            padding: Theme.margin
            background: Rectangle {
                color: Theme.background
            }
            ColumnLayout {
                anchors.fill: parent
                ConnectionPanel {
                    Layout.fillWidth: true
                    visible: window.width <= 640 || window.connection.state !== ConnectionModel.Connected
                    connection: window.connection
                }
                ChatPage {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    connection: window.connection
                }
            }
        }
    }
}
