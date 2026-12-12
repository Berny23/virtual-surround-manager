pragma ComponentBehavior: Bound

import QtQuick
import org.kde.kirigamiaddons.formcard as FormCard

FormCard.FormCardPage {
    id: root
    title: i18nc("@title:window", "Settings")

    FormCard.FormHeader {
        title: i18nc("@title:group", "General")
    }

    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            id: autostartEnabled
            text: i18nc("@label:switch", "Automatically start application on login")
            checkable: true
            checked: frontendManager.autostartEnabled
            onToggled: frontendManager.autostartEnabled = checked
        }

        FormCard.FormSwitchDelegate {
            id: virtualSurroundAutoEnabled
            text: i18nc("@label:switch", "Automatically enable virtual surround sound")
            checkable: true
            checked: frontendManager.virtualSurroundAutoEnabled
            onToggled: frontendManager.virtualSurroundAutoEnabled = checked
        }

        FormCard.FormComboBoxDelegate {
            id: startupUi
            text: i18nc("@label:combobox", "Application behavior")
            description: i18nc("@info:description", "How the application should start and run.<br>Restart the program to apply.")
            displayMode: FormCard.FormComboBoxDelegate.ComboBox
            editable: false
            textRole: "label"
            valueRole: "key"
            model: [
                {
                    label: i18nc("@option", "Show system tray icon"),
                    key: "showTray"
                },
                {
                    label: i18nc("@option", "Show system tray icon & hide window on startup"),
                    key: "showTrayHideWindow"
                },
                {
                    label: i18nc("@option", "Hide system tray icon"),
                    key: "hideTray"
                }
            ]
            Component.onCompleted: currentIndex = indexOfValue(frontendManager.startupUi)
            // Only on user selection, so loading the page doesn't write settings
            onActivated: frontendManager.startupUi = currentValue
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Audio")
    }

    FormCard.FormCard {
        FormCard.FormComboBoxDelegate {
            id: channels
            text: i18nc("@label:combobox", "Virtual channels")
            description: i18nc("@info:description", "Useful for games that only support 5.1 surround sound. Applied instantly.")
            displayMode: FormCard.FormComboBoxDelegate.ComboBox
            model: ["7.1", "5.1"]
            Component.onCompleted: currentIndex = indexOfValue(frontendManager.channels)
            // Only on user selection, so loading the page doesn't rebuild the audio graph
            onActivated: frontendManager.channels = currentValue
        }

        FormCard.FormComboBoxDelegate {
            id: outputDevice
            text: i18nc("@label:combobox", "Output device")
            description: i18nc("@info:description", "Where the virtual surround sound is played. Applied instantly.")
            displayMode: FormCard.FormComboBoxDelegate.ComboBox
            editable: false
            textRole: "label"
            valueRole: "key"
            model: frontendManager.outputDevices
            Component.onCompleted: currentIndex = indexOfValue(frontendManager.outputDevice)
            // Devices can appear or vanish at any time, so restore the selection after the list changed
            onModelChanged: Qt.callLater(() => outputDevice.currentIndex = outputDevice.indexOfValue(frontendManager.outputDevice))
            onActivated: frontendManager.outputDevice = currentValue
        }

        FormCard.FormSpinBoxDelegate {
            label: i18nc("@label:spinbox", "Volume boost")
            description: i18nc("@info:description", "Raises the volume of the virtual surround sound. High values can cause distortion.")
            from: 0
            to: 12
            value: frontendManager.volumeBoost
            textFromValue: (value, locale) => i18nc("@item:valuesuffix volume in decibels", "+%1 dB", value)
            valueFromText: (text, locale) => parseInt(text.replace(/[^0-9]/g, "")) || 0
            onValueModified: frontendManager.volumeBoost = value
        }
    }
}
