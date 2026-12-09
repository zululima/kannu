pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Kannu.Models

ColumnLayout {
    id: section

    required property MemberEntry entry

    spacing: 8

    Label {
        text: qsTr("People")
        font.bold: true
    }
    Repeater {
        model: section.entry.members
        delegate: RowLayout {
            id: member

            required property string memberId
            required property string npub

            Layout.fillWidth: true

            Label {
                Layout.fillWidth: true
                text: member.npub
                textFormat: Text.PlainText
                font.family: "monospace"
                elide: Text.ElideMiddle
            }
            ToolButton {
                text: qsTr("Remove")
                icon.name: "list-remove"
                onClicked: section.entry.remove(member.memberId)
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true

        TextField {
            Layout.fillWidth: true
            placeholderText: qsTr("Public key (npub1...)")
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            text: section.entry.reference
            onTextEdited: section.entry.reference = text
            onAccepted: section.entry.add()
        }
        Button {
            text: qsTr("Add")
            enabled: section.entry.hasPendingReference
            onClicked: section.entry.add()
        }
    }
    Label {
        Layout.fillWidth: true
        visible: section.entry.problem !== Kannu.MemberProblem.None
        text: Texts.memberProblem(section.entry.problem)
        color: "#da4453"
        wrapMode: Text.Wrap
    }
    Label {
        Layout.fillWidth: true
        text: qsTr("Ask each person for their public key. They find it under Your key.")
        wrapMode: Text.Wrap
        opacity: 0.7
        font.pointSize: Application.font.pointSize * 0.9
    }
}
