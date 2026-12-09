import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Jay.App

Rectangle {
    id: stage
    property bool closeUp: false
    property bool idleMotion: true
    color: Theme.surface

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.margin
        spacing: 16
        Label {
            text: qsTr("●   Presence")
            color: Theme.accent
            font.pixelSize: 14
            padding: 8
            background: Rectangle {
                color: Theme.raisedSurface
                radius: 16
                border.color: Theme.border
            }
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width, parent.height, 512)
                height: width
                clip: true
                color: Theme.stage
                Image {
                    id: portrait
                    anchors.fill: parent
                    source: "portrait.jpg"
                    fillMode: Image.PreserveAspectCrop
                    scale: stage.closeUp ? 1.35 : 1
                    transformOrigin: Item.Top
                    Behavior on scale {
                        NumberAnimation {
                            duration: 220
                            easing.type: Easing.OutCubic
                        }
                    }
                    transform: Scale {
                        id: ambient
                        objectName: "avatarAmbient"
                        origin.x: portrait.width / 2
                        origin.y: portrait.height / 2
                        xScale: 1
                        yScale: xScale
                    }
                    Accessible.name: qsTr("Jay's portrait")
                }
            }
        }

        SequentialAnimation {
            running: stage.visible && stage.idleMotion
            loops: Animation.Infinite
            NumberAnimation {
                target: ambient
                property: "xScale"
                from: 1
                to: 1.018
                duration: 2100
                easing.type: Easing.InOutSine
            }
            NumberAnimation {
                target: ambient
                property: "xScale"
                from: 1.018
                to: 1
                duration: 2100
                easing.type: Easing.InOutSine
            }
            onStopped: ambient.xScale = 1
        }

        Label {
            text: qsTr("Avatar view")
            color: Theme.mutedText
            font.pixelSize: 13
        }
        Flow {
            Layout.fillWidth: true
            spacing: 4
            ModeButton {
                text: qsTr("Portrait")
                selected: !stage.closeUp
                onClicked: stage.closeUp = false
            }
            ModeButton {
                text: qsTr("Close-up")
                selected: stage.closeUp
                onClicked: stage.closeUp = true
            }
            ModeButton {
                text: stage.idleMotion ? qsTr("Pause motion") : qsTr("Play motion")
                onClicked: stage.idleMotion = !stage.idleMotion
            }
        }
    }
}
