pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Kannu.Models

Page {
    id: page

    required property SignInModel model

    header: ToolBar {
        RowLayout {
            anchors.fill: parent
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 12
                text: qsTr("Sign in")
                font.bold: true
            }
            ToolButton {
                text: qsTr("Cancel")
                enabled: !page.model.isWorking
                onClicked: page.model.cancel()
            }
        }
    }

    ScrollView {
        id: scroll
        anchors.fill: parent
        contentWidth: availableWidth

        ColumnLayout {
            width: scroll.availableWidth
            spacing: 16

            GroupBox {
                Layout.fillWidth: true
                Layout.margins: 16
                Layout.bottomMargin: 0
                title: qsTr("Checking your key")

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 12

                    Repeater {
                        model: page.model.steps
                        delegate: ColumnLayout {
                            id: step

                            required property var modelData

                            Layout.fillWidth: true
                            spacing: 4

                            RowLayout {
                                Layout.fillWidth: true
                                Label {
                                    Layout.fillWidth: true
                                    text: Texts.step(step.modelData.kind)
                                }
                                BusyIndicator {
                                    Layout.preferredWidth: 20
                                    Layout.preferredHeight: 20
                                    visible: step.modelData.status === Kannu.SignInStatus.Checking
                                    running: visible
                                }
                                Label {
                                    text: Texts.status(step.modelData.status)
                                    opacity: 0.7
                                    font.bold: step.modelData.needsAnswer
                                }
                            }
                            Repeater {
                                model: step.modelData.problems
                                delegate: Label {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    text: Texts.signInProblem(modelData)
                                    wrapMode: Text.Wrap
                                    opacity: 0.7
                                    font.pointSize: Application.font.pointSize * 0.9
                                }
                            }
                            Flow {
                                Layout.fillWidth: true
                                visible: step.modelData.needsAnswer
                                spacing: 8
                                Repeater {
                                    model: step.modelData.actions
                                    delegate: Button {
                                        required property var modelData
                                        text: Texts.action(modelData)
                                        enabled: !page.model.isWorking
                                        onClicked: page.model.performAction(modelData, step.modelData.kind)
                                    }
                                }
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Kannu publishes nothing for this key before you approve it.")
                        wrapMode: Text.Wrap
                        opacity: 0.7
                    }
                }
            }

            GroupBox {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                visible: page.model.hasProposal
                enabled: !page.model.isWorking
                title: page.model.proposalStep === Kannu.SignInStep.InboxRelays
                       ? qsTr("Proposed inbox relays") : qsTr("Proposed relays")

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8

                    Repeater {
                        model: page.model.proposalRelays
                        delegate: Label {
                            required property string modelData
                            Layout.fillWidth: true
                            text: modelData
                            textFormat: Text.PlainText
                            font.family: "monospace"
                            elide: Text.ElideMiddle
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: page.model.proposalIsInconclusive
                        text: qsTr("Not every relay answered, so a newer list of yours may exist somewhere. Approving replaces it at your own risk.")
                        wrapMode: Text.Wrap
                        font.bold: true
                    }
                    RowLayout {
                        Button {
                            text: qsTr("Publish this list")
                            highlighted: true
                            onClicked: page.model.perform(Kannu.SignInCommand.ApproveProposal)
                        }
                        Button {
                            text: qsTr("Discard")
                            onClicked: page.model.perform(Kannu.SignInCommand.DiscardProposal)
                        }
                    }
                }
            }

            GroupBox {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.bottomMargin: 16
                visible: page.model.showsDeviceNotice
                title: qsTr("Chats on this device")

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Signing in alone does not restore your existing chats or messages. If you use another device, keep its app and data until you have checked your chats here.")
                        wrapMode: Text.Wrap
                    }
                    Label {
                        Layout.fillWidth: true
                        text: Texts.otherDevices(page.model.otherDevices)
                        wrapMode: Text.Wrap
                        opacity: 0.7
                    }
                }
            }
        }
    }

    ErrorDialog {
        model: page.model
    }

    Component.onCompleted: page.model.run()
}
