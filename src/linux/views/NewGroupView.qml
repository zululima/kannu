pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Kannu.Models

Page {
    id: page

    required property NewGroupModel model

    signal cancelled()
    signal finished(string groupId)

    header: ToolBar {
        RowLayout {
            anchors.fill: parent

            ToolButton {
                text: qsTr("Cancel")
                enabled: !page.model.isCreating
                onClicked: page.cancelled()
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("New group")
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
            }
            ToolButton {
                visible: page.model.createdGroupId === ""
                text: qsTr("Create")
                enabled: page.model.canCreate
                onClicked: page.model.create()
            }
            ToolButton {
                visible: page.model.createdGroupId !== ""
                text: qsTr("Done")
                onClicked: page.finished(page.model.createdGroupId)
            }
        }
    }

    ScrollView {
        id: scroll

        anchors.fill: parent
        contentWidth: availableWidth
        enabled: !page.model.isCreating

        ColumnLayout {
            x: 16
            width: scroll.availableWidth - 32
            spacing: 16

            Item {
                Layout.preferredHeight: 0
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8
                Label {
                    text: qsTr("Name")
                    font.bold: true
                }
                TextField {
                    Layout.fillWidth: true
                    placeholderText: qsTr("Group name")
                    enabled: page.model.createdGroupId === ""
                    text: page.model.name
                    onTextEdited: page.model.name = text
                }
            }
            MemberEntrySection {
                Layout.fillWidth: true
                entry: page.model.entry
                enabled: page.model.createdGroupId === ""
            }
            NotAddedSection {
                Layout.fillWidth: true
                outcomes: page.model.notAdded
            }
            BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                visible: page.model.isCreating
                running: visible
            }
        }
    }

    // With everyone added there is nothing left to read on the screen.
    Connections {
        target: page.model
        function onStateChanged() {
            if (page.model.isDone) page.finished(page.model.createdGroupId)
        }
    }

    ErrorDialog {
        model: page.model
    }
}
