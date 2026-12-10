pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Kannu.Models

// The group's voice room, above its messages.
ToolBar {
    id: bar

    required property VoiceRoomModel voice
    required property string groupId
    readonly property bool isHere: voice.joinedGroupId === groupId
    readonly property var seen: voice.seen[groupId] ?? []

    position: ToolBar.Header
    // The desktop style gives a tool bar room for a 40 px row; this one is as tall as its lines.
    implicitHeight: implicitContentHeight + topPadding + bottomPadding
    padding: 8
    leftPadding: 12
    rightPadding: 12

    ColumnLayout {
        anchors.left: parent.left
        anchors.right: parent.right
        spacing: 4

        RowLayout {
            Label {
                Layout.fillWidth: true
                text: qsTr("Voice room")
                font.bold: true
            }
            VoiceRoomControls {
                visible: bar.isHere
                voice: bar.voice
            }
            Button {
                visible: !bar.isHere
                text: qsTr("Join")
                icon.name: "call-start"
                highlighted: true
                enabled: !bar.voice.isJoining
                onClicked: bar.voice.join(bar.groupId)
            }
        }

        Label {
            visible: bar.isHere && bar.voice.participants.count === 0
            text: qsTr("Nobody else is here yet.")
            opacity: 0.6
            font.pointSize: Application.font.pointSize * 0.9
        }
        Repeater {
            model: bar.isHere ? bar.voice.participants : null

            delegate: RowLayout {
                id: participant

                required property string name
                required property bool isOwnAccount
                required property int link

                Layout.fillWidth: true

                Label {
                    id: name

                    Layout.fillWidth: true
                    text: Texts.participant(participant.name, participant.isOwnAccount)
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                }
                Label {
                    text: Texts.link(participant.link)
                    color: participant.link === Kannu.LinkState.Failed ? "#da4453" : name.color
                    opacity: participant.link === Kannu.LinkState.Failed ? 1 : 0.6
                    font.pointSize: Application.font.pointSize * 0.9
                }
            }
        }
        Label {
            Layout.fillWidth: true
            visible: !bar.isHere && bar.seen.length > 0
            text: Texts.inTheRoom(bar.seen)
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            opacity: 0.6
            font.pointSize: Application.font.pointSize * 0.9
        }
        Label {
            Layout.fillWidth: true
            visible: !bar.isHere && bar.voice.joinedGroupId !== ""
            text: qsTr("Joining here leaves the voice room you are in.")
            wrapMode: Text.Wrap
            opacity: 0.6
            font.pointSize: Application.font.pointSize * 0.9
        }
    }
}
