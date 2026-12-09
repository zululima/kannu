pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Kannu.Models

Page {
    id: page

    required property InviteModel model

    signal closed()

    header: ToolBar {
        RowLayout {
            anchors.fill: parent

            ToolButton {
                text: qsTr("Close")
                onClicked: page.closed()
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("Invite")
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
            }
            ToolButton {
                text: qsTr("Invite")
                enabled: page.model.canInvite
                onClicked: page.model.invite()
            }
        }
    }

    ScrollView {
        id: scroll

        anchors.fill: parent
        contentWidth: availableWidth
        enabled: !page.model.isInviting

        ColumnLayout {
            x: 16
            width: scroll.availableWidth - 32
            spacing: 16

            Item {
                Layout.preferredHeight: 0
            }
            MemberEntrySection {
                Layout.fillWidth: true
                entry: page.model.entry
            }
            NotAddedSection {
                Layout.fillWidth: true
                outcomes: page.model.notAdded
            }
            BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                visible: page.model.isInviting
                running: visible
            }
        }
    }

    Connections {
        target: page.model
        function onStateChanged() {
            if (page.model.isDone) page.closed()
        }
    }

    ErrorDialog {
        model: page.model
    }
}
