pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Kannu.Models

Page {
    id: page

    required property SessionModel session
    property bool showsSignIn: false

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(page.width - 48, 420)
        spacing: 16

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: "Kannu"
            font.pointSize: Application.font.pointSize * 2.4
            font.bold: true
        }
        Label {
            Layout.fillWidth: true
            Layout.bottomMargin: 24
            text: qsTr("Private chat for a small group. Your identity is a Nostr key that stays on this device.")
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            opacity: 0.7
        }

        Button {
            Layout.fillWidth: true
            visible: !page.showsSignIn
            text: qsTr("Create a new key")
            highlighted: true
            enabled: !page.session.isWorking
            onClicked: page.session.createAccount()
        }
        Button {
            Layout.fillWidth: true
            visible: !page.showsSignIn
            text: qsTr("Sign in with an existing key")
            enabled: !page.session.isWorking
            onClicked: page.showsSignIn = true
        }

        TextField {
            id: secretKey
            Layout.fillWidth: true
            visible: page.showsSignIn
            echoMode: TextInput.Password
            placeholderText: qsTr("Secret key (nsec1...)")
            onAccepted: signIn.clicked()
        }
        Button {
            id: signIn
            Layout.fillWidth: true
            visible: page.showsSignIn
            text: qsTr("Sign in")
            highlighted: true
            enabled: secretKey.text.length > 0 && !page.session.isWorking
            onClicked: {
                page.session.signInWithKey(secretKey.text)
                secretKey.clear()
            }
        }
        Button {
            Layout.fillWidth: true
            visible: page.showsSignIn
            text: qsTr("Back")
            onClicked: {
                secretKey.clear()
                page.showsSignIn = false
            }
        }

        BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: page.session.isWorking
            running: visible
        }
    }
}
