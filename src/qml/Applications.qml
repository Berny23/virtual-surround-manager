pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

FormCard.FormCardPage {
    id: root
    title: i18nc("@title:window", "Applications")

    header: Kirigami.InlineMessage {
        position: Kirigami.InlineMessage.Position.Header
        type: Kirigami.MessageType.Warning
        text: i18nc("@info", "Virtual surround is disabled. These rules apply once it is enabled on the main page.")
        visible: !frontendManager.virtualSurroundEnabled
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Mode")
    }

    FormCard.FormCard {
        FormCard.FormComboBoxDelegate {
            id: mode
            text: i18nc("@label:combobox", "Virtualized applications")
            description: i18nc("@info:description", "Applied instantly.")
            displayMode: FormCard.FormComboBoxDelegate.ComboBox
            editable: false
            textRole: "label"
            valueRole: "key"
            model: [
                {
                    label: i18nc("@option", "All except disabled ones"),
                    key: "block"
                },
                {
                    label: i18nc("@option", "Only enabled ones"),
                    key: "allow"
                }
            ]
            Component.onCompleted: currentIndex = indexOfValue(frontendManager.appFilterMode)
            onActivated: frontendManager.appFilterMode = currentValue
        }
    }

    readonly property var runningApplications: frontendManager.applications.filter(application => application.playing)
    readonly property var otherApplications: frontendManager.applications.filter(application => !application.playing)

    // Switch for one application, with a remove button for rules of applications that are not running
    component ApplicationDelegate: FormCard.FormSwitchDelegate {
        id: application
        required property var modelData

        text: modelData.key
        description: modelData.subtitle
        checked: modelData.enabled
        onToggled: {
            frontendManager.set_application_enabled(modelData.key, checked);
            // Clicking overrides the binding, restore it
            checked = Qt.binding(() => application.modelData.enabled);
        }
        trailing: Controls.ToolButton {
            visible: !application.modelData.playing
            icon.name: "list-remove"
            text: i18nc("@action:button", "Remove")
            display: Controls.AbstractButton.IconOnly
            Controls.ToolTip.text: text
            Controls.ToolTip.visible: hovered
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: frontendManager.remove_application(application.modelData.key)
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Running applications")
    }

    FormCard.FormCard {
        FormCard.FormTextDelegate {
            visible: root.runningApplications.length === 0
            text: i18nc("@info", "Applications appear here while they play audio.")
        }

        Repeater {
            model: root.runningApplications
            delegate: ApplicationDelegate {}
        }
    }

    FormCard.FormHeader {
        visible: root.otherApplications.length > 0
        title: i18nc("@title:group", "Rules for other applications")
    }

    FormCard.FormCard {
        visible: root.otherApplications.length > 0

        Repeater {
            model: root.otherApplications
            delegate: ApplicationDelegate {}
        }
    }
}
