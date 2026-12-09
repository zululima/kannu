pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: section

    // Maps with memberId, npub and status, as the group models give them.
    required property var outcomes

    visible: outcomes.length > 0
    spacing: 6

    Label {
        text: qsTr("Not added")
        font.bold: true
    }
    Repeater {
        model: section.outcomes
        delegate: ColumnLayout {
            id: outcome

            required property var modelData

            Layout.fillWidth: true
            spacing: 0

            Label {
                Layout.fillWidth: true
                text: outcome.modelData.npub
                textFormat: Text.PlainText
                font.family: "monospace"
                elide: Text.ElideMiddle
            }
            Label {
                Layout.fillWidth: true
                text: Texts.outcome(outcome.modelData.status)
                wrapMode: Text.Wrap
                opacity: 0.7
                font.pointSize: Application.font.pointSize * 0.9
            }
        }
    }
}
