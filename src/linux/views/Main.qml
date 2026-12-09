pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Kannu.Models

ApplicationWindow {
    id: window

    required property SessionModel session

    width: 960
    height: 640
    minimumWidth: 560
    minimumHeight: 400
    visible: true
    title: "Kannu"

    Loader {
        anchors.fill: parent
        sourceComponent: {
            switch (window.session.phase) {
            case Kannu.Phase.Unavailable:
                return unavailable
            case Kannu.Phase.Welcome:
                return welcome
            case Kannu.Phase.SigningIn:
                return signingIn
            case Kannu.Phase.Ready:
                return chats
            }
            return loading
        }
    }

    Component {
        id: loading
        Item {
            BusyIndicator {
                anchors.centerIn: parent
                running: true
            }
        }
    }

    Component {
        id: unavailable
        Pane {
            Column {
                anchors.centerIn: parent
                width: Math.min(parent.width, 420)
                spacing: 12
                Label {
                    width: parent.width
                    text: qsTr("Kannu could not open its storage")
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                }
                Label {
                    width: parent.width
                    text: Texts.error(window.session.unavailableError, window.session.unavailableDetail)
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                }
            }
        }
    }

    Component {
        id: welcome
        WelcomeView {
            session: window.session
        }
    }

    Component {
        id: signingIn
        SignInView {
            model: window.session.signIn
        }
    }

    Component {
        id: chats
        ChatsView {
            session: window.session
        }
    }

    ErrorDialog {
        model: window.session
    }

    onActiveChanged: if (active) session.becameActive()
    Component.onCompleted: session.load()
}
