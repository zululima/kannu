pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Kannu.Models

Page {
    id: page

    required property SessionModel session

    signal done()

    header: ToolBar {
        RowLayout {
            anchors.fill: parent

            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 12
                text: qsTr("Your key")
                font.bold: true
            }
            ToolButton {
                text: qsTr("Done")
                onClicked: page.done()
            }
        }
    }

    ScrollView {
        id: scroll

        anchors.fill: parent
        contentWidth: availableWidth

        ColumnLayout {
            x: 16
            width: scroll.availableWidth - 32
            spacing: 8

            Item {
                Layout.preferredHeight: 8
            }
            Label {
                text: qsTr("Name")
                font.bold: true
            }
            Label {
                Layout.fillWidth: true
                Layout.bottomMargin: 8
                text: page.session.displayName
                textFormat: Text.PlainText
                elide: Text.ElideRight
            }
            Label {
                text: qsTr("Public key")
                font.bold: true
            }
            TextArea {
                id: npub

                Layout.fillWidth: true
                text: page.session.npub
                textFormat: TextEdit.PlainText
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.WrapAnywhere
                font.family: "monospace"
            }
            Button {
                text: qsTr("Copy")
                icon.name: "edit-copy"
                onClicked: {
                    npub.selectAll()
                    npub.copy()
                    npub.deselect()
                }
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("Give this key to the people who should be able to invite you. It is safe to share.")
                wrapMode: Text.Wrap
                opacity: 0.7
                font.pointSize: Application.font.pointSize * 0.9
            }
            Label {
                Layout.fillWidth: true
                Layout.topMargin: 8
                visible: page.session.pendingSetup !== Kannu.SetupState.None
                text: Texts.setup(page.session.pendingSetup)
                wrapMode: Text.Wrap
                opacity: 0.7
            }
        }
    }
}
