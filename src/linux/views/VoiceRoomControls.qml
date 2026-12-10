import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Kannu.Models

// Mute and leave, wherever the room the device is in is shown. This device shares no screen, so
// there is no share button.
RowLayout {
    id: controls

    required property VoiceRoomModel voice

    ToolButton {
        text: controls.voice.isMuted ? qsTr("Unmute") : qsTr("Mute")
        display: AbstractButton.IconOnly
        icon.name: controls.voice.isMuted ? "microphone-sensitivity-muted"
                                          : "audio-input-microphone"
        icon.color: controls.voice.isMuted ? "#da4453" : "transparent"
        ToolTip.visible: hovered
        ToolTip.text: text
        onClicked: controls.voice.setMuted(!controls.voice.isMuted)
    }
    Button {
        text: qsTr("Leave")
        icon.name: "call-stop"
        onClicked: controls.voice.leave()
    }
}
