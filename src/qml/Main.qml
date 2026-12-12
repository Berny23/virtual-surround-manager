pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigami.delegates as KD

import de.berny23.virtual_surround_manager

// Provides basic features needed for all kirigami applications
Kirigami.ApplicationWindow {
    id: root
    width: 550
    height: 570
    title: i18nc("@title:window", "Manager")

    // Intercept close event to minimize to tray instead of quitting
    onClosing: event => {
        // Only intercept if tray icon is visible, to prevent being unable to close app after changing tray icon setting from hidden to visible
        if (trayIcon && trayIcon.is_visible()) {
            event.accepted = false;
            trayIcon.hide_main_window();
        }
    }

    // Load the additional pages
    Component {
        id: settingsPage
        Settings {}
    }
    Component {
        id: applicationsPage
        Applications {}
    }
    Component {
        id: aboutPage
        Kirigami.AboutPage {
            aboutData: About
        }
    }

    // Opens a page on top of the main page, replacing any other open page
    function openPage(page: Component) {
        pageStack.layers.clear();
        pageStack.layers.push(page);
    }

    Connections {
        target: trayIcon
        function onPage_requested(page: string) {
            root.openPage(page === "applications" ? applicationsPage : settingsPage);
        }
    }

    globalDrawer: Kirigami.GlobalDrawer {
        isMenu: true
        actions: [
            Kirigami.Action {
                text: i18nc("@title:window", "Settings")
                icon.name: "preferences-other"
                onTriggered: root.openPage(settingsPage)
            },
            Kirigami.Action {
                text: i18nc("@title:window", "Applications")
                icon.name: "applications-multimedia"
                onTriggered: root.openPage(applicationsPage)
            },
            Kirigami.Action {
                text: i18nc("@action", "About Virtual Surround")
                icon.name: "help-about"
                onTriggered: root.openPage(aboutPage)
            }
        ]
    }

    pageStack.initialPage: Kirigami.Page {
        id: mainPage
        title: i18nc("@page:title", "Quick Settings")
        actions: [
            // Global toggle for enabling or disabling the virtual surround routing
            Kirigami.Action {
                id: toggleVirtualSurroundAction
                text: i18nc("@action:switch", "Enabled")
                checkable: true
                checked: frontendManager.virtualSurroundEnabled
                enabled: frontendManager.hrirWavFileNames.length > 0
                onToggled: {
                    frontendManager.virtualSurroundEnabled = checked;
                    // Clicking overrides the binding, restore it to show the actual state (e.g. after an error)
                    checked = Qt.binding(() => frontendManager.virtualSurroundEnabled);
                }
                displayComponent: Controls.Switch {
                    action: toggleVirtualSurroundAction
                }
            }
        ]

        ColumnLayout {
            anchors.fill: parent

            // This shows error messages, normally hidden
            Kirigami.InlineMessage {
                id: errorMessage
                Layout.fillWidth: true
                type: Kirigami.MessageType.Error
                text: i18nc("@label", "An error occurred: %1", frontendManager.errorMessage)
                visible: frontendManager.errorMessage.length > 0
                showCloseButton: true
            }

            Kirigami.Card {
                actions: [
                    Kirigami.Action {
                        text: i18nc("@action", "Open folder")
                        icon.name: "folder-open"
                        onTriggered: frontendManager.open_hrir_wav_folder()
                    },
                    Kirigami.Action {
                        text: i18nc("@action", "Reload")
                        icon.name: "view-refresh"
                        onTriggered: frontendManager.load_hrir_wav_files()
                    }
                ]
                Layout.fillHeight: true
                Layout.fillWidth: true
                header: Kirigami.Heading {
                    text: i18nc("@header", "Virtualization Profiles")
                    level: 2
                }
                contentItem: ListView {
                    id: profileList
                    // Keeps scrolled rows inside the card
                    clip: true
                    model: frontendManager.hrirWavFileNames
                    delegate: KD.RadioSubtitleDelegate {
                        id: profileDelegate
                        required property string modelData
                        required property int index

                        width: profileList.width
                        topPadding: Kirigami.Units.mediumSpacing
                        // No icon, so drop the space reserved for it
                        icon.width: 0
                        // The style extends the highlight left by (leftPadding - leftInset), so this aligns it with the list's edge.
                        // Set once, because a binding causes a loop through the indicator's size.
                        Component.onCompleted: leftInset = leftPadding / 2
                        text: modelData
                        subtitle: frontendManager.hrirWavFileDescriptions[index] ?? ""
                        // Selection is handled by the binding, not by sibling radio buttons
                        autoExclusive: false
                        checked: index == frontendManager.hrirWavFileNameIndex
                        onClicked: {
                            frontendManager.hrirWavFileNameIndex = index;
                            // Clicking overrides the binding, restore it
                            checked = Qt.binding(() => index == frontendManager.hrirWavFileNameIndex);
                        }
                    }
                }
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                text: i18nc("@message", "<b>Adding more profiles</b><br>Just open the folder and place your WAV files there. You can find hundreds of these files in the <a href=\"https://airtable.com/appayGNkn3nSuXkaz/shruimhjdSakUPg2m/tbloLjoZKWJDnLtTc\">HRTF Database</a>.")
                onLinkActivated: function (link) {
                    Qt.openUrlExternally(link);
                }
                visible: true
                showCloseButton: true
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                text: i18nc("@message", "<b>Using with EasyEffects</b><br>Exclude applications in EasyEffects that use surround sound. Apply your effects on this program instead.")
                visible: true
                showCloseButton: true
            }
        }
    }
}
