pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Kannu.Models

// Shows a view model's error until the user closes it.
Dialog {
    id: dialog

    // Any view model: it has error, errorDetail and clearError().
    required property var model

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - 48 : 360, 400)
    modal: true
    title: "Kannu"
    standardButtons: Dialog.Ok
    visible: dialog.model !== null && dialog.model.error !== Kannu.ErrorCode.None

    Label {
        width: parent.width
        text: dialog.model ? Texts.error(dialog.model.error, dialog.model.errorDetail) : ""
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }

    onClosed: if (dialog.model) dialog.model.clearError()
}
