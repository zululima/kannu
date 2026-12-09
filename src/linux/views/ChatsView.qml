pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Kannu.Models

Page {
    id: page

    required property SessionModel session
    property string selectedChatId: ""
    readonly property ChatListModel list: session.chatList()

    SplitView {
        anchors.fill: parent

        Page {
            SplitView.preferredWidth: 320
            SplitView.minimumWidth: 240

            header: ToolBar {
                RowLayout {
                    anchors.fill: parent
                    Label {
                        Layout.fillWidth: true
                        Layout.leftMargin: 12
                        text: qsTr("Chats")
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    ToolButton {
                        text: qsTr("Your key")
                        icon.name: "user-identity"
                        onClicked: profileDialog.open()
                    }
                    ToolButton {
                        text: qsTr("New group")
                        icon.name: "document-new"
                        onClicked: newGroupDialog.open()
                    }
                }
            }

            ChatListView {
                anchors.fill: parent
                session: page.session
                listModel: page.list
                currentChatId: page.selectedChatId
                onChatSelected: chatId => page.selectedChatId = chatId
            }
        }

        Item {
            SplitView.fillWidth: true
            SplitView.minimumWidth: 280

            // One view and one model per chat: picking another chat makes both anew.
            Repeater {
                model: page.selectedChatId === "" ? [] : [page.selectedChatId]
                // The wrapper keeps the view's own model property apart from the one a
                // Repeater gives its delegate.
                delegate: Item {
                    id: chat

                    required property string modelData

                    anchors.fill: parent

                    ConversationView {
                        anchors.fill: parent
                        session: page.session
                        model: page.session.conversation(chat.modelData)
                    }
                }
            }
            Label {
                anchors.centerIn: parent
                visible: page.selectedChatId === ""
                text: qsTr("Pick a chat")
                opacity: 0.6
            }
        }
    }

    Dialog {
        id: newGroupDialog

        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 480)
        height: Math.min(parent.height - 48, 560)
        modal: true
        padding: 0

        contentItem: Loader {
            active: newGroupDialog.visible
            sourceComponent: NewGroupView {
                model: page.session.newGroup()
                onCancelled: newGroupDialog.close()
                onFinished: groupId => {
                    page.selectedChatId = groupId
                    newGroupDialog.close()
                }
            }
        }
    }

    Dialog {
        id: profileDialog

        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 440)
        height: Math.min(parent.height - 48, 400)
        modal: true
        padding: 0

        contentItem: Loader {
            active: profileDialog.visible
            sourceComponent: ProfileView {
                session: page.session
                onDone: profileDialog.close()
            }
        }
    }

    ErrorDialog {
        model: page.list
    }

    Component.onCompleted: page.list.observe()
}
