pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Kannu.Models

ListView {
    id: view

    required property SessionModel session
    required property ChatListModel listModel
    property string currentChatId: ""

    signal chatSelected(string chatId)

    clip: true
    model: listModel.chats
    ScrollBar.vertical: ScrollBar {}

    header: ColumnLayout {
        width: view.width
        spacing: 0

        Label {
            Layout.fillWidth: true
            Layout.margins: 10
            visible: view.session.pendingSetup !== Kannu.SetupState.None
            text: Texts.setup(view.session.pendingSetup)
            wrapMode: Text.Wrap
            opacity: 0.7
            font.pointSize: Application.font.pointSize * 0.9
        }

        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.topMargin: 8
            visible: view.listModel.invitations.count > 0
            text: qsTr("Invitations")
            font.bold: true
        }
        Repeater {
            model: view.listModel.invitations
            delegate: Pane {
                id: invitation

                required property string chatId
                required property int titleKind
                required property string titleName
                required property int titleMemberCount

                Layout.fillWidth: true
                horizontalPadding: 10

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 6
                    Label {
                        Layout.fillWidth: true
                        text: Texts.title(invitation.titleKind, invitation.titleName,
                                          invitation.titleMemberCount)
                        textFormat: Text.PlainText
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    RowLayout {
                        spacing: 8
                        Button {
                            text: qsTr("Accept")
                            highlighted: true
                            enabled: view.listModel.answering === ""
                            onClicked: view.listModel.accept(invitation.chatId)
                        }
                        Button {
                            text: qsTr("Decline")
                            enabled: view.listModel.answering === ""
                            onClicked: view.listModel.decline(invitation.chatId)
                        }
                        BusyIndicator {
                            Layout.preferredWidth: 24
                            Layout.preferredHeight: 24
                            visible: view.listModel.answering === invitation.chatId
                            running: visible
                        }
                    }
                }
            }
        }
        MenuSeparator {
            Layout.fillWidth: true
            visible: view.listModel.invitations.count > 0
        }
    }

    delegate: ItemDelegate {
        id: row

        required property string chatId
        required property int titleKind
        required property string titleName
        required property int titleMemberCount
        required property bool hasPreview
        required property int previewContentKind
        required property string previewText
        required property int previewSystemKind
        required property string previewActorName
        required property string previewSubjectName
        required property string previewGroupName
        required property string previewSenderName
        required property bool previewIsOwn
        required property var previewSentAt
        required property int unreadCount

        width: view.width
        highlighted: chatId === view.currentChatId
        onClicked: view.chatSelected(chatId)

        contentItem: ColumnLayout {
            spacing: 2
            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: Texts.title(row.titleKind, row.titleName, row.titleMemberCount)
                    textFormat: Text.PlainText
                    font.bold: row.unreadCount > 0
                    elide: Text.ElideRight
                }
                Label {
                    visible: row.hasPreview
                    text: row.hasPreview ? Texts.day(row.previewSentAt) : ""
                    opacity: 0.6
                    font.pointSize: Application.font.pointSize * 0.85
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    visible: row.hasPreview
                    text: Texts.preview(row.previewContentKind, row.previewText,
                                        row.previewSystemKind, row.previewActorName,
                                        row.previewSubjectName, row.previewGroupName,
                                        row.previewSenderName, row.previewIsOwn)
                    textFormat: Text.PlainText
                    maximumLineCount: 1
                    elide: Text.ElideRight
                    opacity: 0.7
                }
                Label {
                    visible: row.unreadCount > 0
                    text: row.unreadCount
                    color: row.palette.highlightedText
                    leftPadding: 6
                    rightPadding: 6
                    font.bold: true
                    font.pointSize: Application.font.pointSize * 0.85
                    background: Rectangle {
                        radius: height / 2
                        color: row.palette.highlight
                    }
                }
            }
        }
    }

    BusyIndicator {
        anchors.centerIn: parent
        visible: !view.listModel.isLoaded
        running: visible
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(view.width - 32, 300)
        visible: view.listModel.isLoaded && view.count === 0
                 && view.listModel.invitations.count === 0
        spacing: 8
        Label {
            Layout.fillWidth: true
            text: qsTr("No chats yet")
            font.bold: true
            horizontalAlignment: Text.AlignHCenter
        }
        Label {
            Layout.fillWidth: true
            text: qsTr("Create a group, or give someone your public key so they can invite you.")
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            opacity: 0.7
        }
    }
}
