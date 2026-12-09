import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Jay.App

ScrollView {
    id: page
    required property ConnectionModel connection
    signal openChats()
    readonly property bool wide: width >= 760
    readonly property bool offline: connection.state === ConnectionModel.Unavailable
    readonly property bool online: connection.state === ConnectionModel.Connected

    contentWidth: availableWidth
    clip: true

    GridLayout {
        width: page.availableWidth
        columns: page.wide ? 2 : 1
        rowSpacing: 0
        columnSpacing: 0

        AvatarStage {
            Layout.preferredWidth: page.wide ? page.availableWidth * 7 / 12 : page.availableWidth
            Layout.fillWidth: true
            Layout.preferredHeight: page.wide ? Math.max(420, page.availableHeight) : Math.min(480, page.width + 105)
        }

        Rectangle {
            Layout.preferredWidth: page.wide ? page.availableWidth * 5 / 12 : page.availableWidth
            Layout.fillWidth: true
            Layout.fillHeight: true
            implicitHeight: details.implicitHeight + 2 * Theme.margin
            color: Theme.background
            Rectangle {
                visible: page.wide
                width: 1
                height: parent.height
                color: Theme.border
            }

            ColumnLayout {
                id: details
                anchors.fill: parent
                anchors.margins: Theme.margin
                spacing: 16
                ContextCard {
                    heading: qsTr("Jay")
                    bodyText: page.online ? qsTr("Your desktop session is connected.") :
                              page.offline ? qsTr("Waiting for the local daemon.") : qsTr("Opening your desktop session…")
                }

                ContextCard {
                    emphasized: true
                    heading: qsTr("Session connection")
                    bodyText: page.online ? qsTr("Registered with Jay Core.") :
                              page.offline ? qsTr("Start the daemon, then retry the connection.") : qsTr("Connecting to Jay Core…")
                    canRetry: page.offline
                    onRetryRequested: page.connection.reconnect()
                }
                Item {
                    Layout.fillHeight: true
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: Theme.border
                }
                ModeButton {
                    Layout.alignment: Qt.AlignRight
                    primary: true
                    text: qsTr("Open chats  →")
                    onClicked: page.openChats()
                }
            }
        }
    }
}
