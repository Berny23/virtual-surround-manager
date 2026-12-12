#include "frontend_manager.h"
#include "pipewire_manager.h"
#include "tray_icon.h"
#include <KAboutData>
#include <KIconLoader>
#include <KIconTheme>
#include <KLocalizedQmlContext>
#include <KLocalizedString>
#include <QApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QUrl>
#include <QtQml>
#include <kaboutdata.h>
#include <qapplication.h>
#include <qhashfunctions.h>
#include <qjsengine.h>
#include <qjsvalue.h>
#include <qqml.h>
#include <qqmlengine.h>
#include <qstringview.h>

//
// This checks for an already running application.
// Adapted from EasyEffects: https://github.com/wwmm/easyeffects/blob/master/src/util.cpp
//
static std::unique_ptr<QLockFile> get_lock_file() {
    auto sys_path = std::filesystem::exists("/.flatpak-info") ? QStandardPaths::TempLocation : QStandardPaths::RuntimeLocation;

    auto lock_file = std::make_unique<QLockFile>(QString::fromStdString(QStandardPaths::writableLocation(sys_path).toStdString() + "/virtual-surround-manager.lock"));

    lock_file->setStaleLockTime(0);

    bool status = lock_file->tryLock(100);

    if (!status) {
        qDebug("get_lock_file: Could not lock the file: %s", lock_file->fileName().toStdString().c_str());

        switch (lock_file->error()) {
        case QLockFile::NoError:
            break;
        case QLockFile::LockFailedError: {
            qDebug("get_lock_file: Another instance already has the lock");
            break;
        }
        case QLockFile::PermissionError: {
            qDebug("get_lock_file: No permission to create the lock file");
            break;
        }
        case QLockFile::UnknownError: {
            qDebug("get_lock_file: Unknown error");
            break;
        }
        }
    }

    return lock_file;
}

int main(int argc, char *argv[]) {
#ifdef IS_FLATPAK
    // Qt picks its portal theme in a sandbox, which ignores the Plasma icon theme.
    // The KDE theme reads it through the settings portal instead.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORMTHEME") && qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QStringLiteral("KDE"))) {
        qputenv("QT_QPA_PLATFORMTHEME", "kde");
    }
#endif

    // Initialize GUI
    KIconTheme::initTheme();
    QApplication app(argc, argv);

    // App information
    KLocalizedString::setApplicationDomain("virtual-surround-manager");
    QApplication::setOrganizationDomain(QStringLiteral("berny23.de"));
    QApplication::setApplicationName(QStringLiteral("virtual-surround-manager"));
    QApplication::setDesktopFileName(QStringLiteral(APPLICATION_ID));
#ifdef IS_FLATPAK
    // KIconTheme caches the theme before the KDE platform theme reports it, so it falls back to Breeze. Re-read it.
    KIconTheme::reconfigure();
    KIconLoader::global()->reconfigure(QString());
#endif
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral(APPLICATION_ID)));

    // Set theme
    QApplication::setStyle(QStringLiteral("breeze"));
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    }

    // Credits
    KAboutData aboutData(QStringLiteral("virtual-surround-manager"),
                         i18nc("@title", "Virtual Surround"),
                         QStringLiteral(APP_VERSION),
                         i18nc("@subtitle", "3D sound for headphones"),
                         KAboutLicense::MIT,
                         QStringLiteral("© 2026, Berny23"));
    aboutData.setOrganizationDomain("berny23.de");
    aboutData.setDesktopFileName(QStringLiteral(APPLICATION_ID));
    aboutData.setProgramLogo(QStringLiteral(APPLICATION_ID));
    aboutData.setBugAddress("https://github.com/Berny23/virtual-surround-manager/issues");
    aboutData.addComponent(KAboutComponent(
        i18nc("@component", "Contains HRIR WAV files from HeSuVi. © 2021, Matt Gore. See: hesuvi_license.txt"),
        QStringLiteral(""),
        QStringLiteral(""),
        QStringLiteral("https://hesuvi.net"),
        KAboutLicense::MIT));
    aboutData.addAuthor(
        QStringLiteral("Berny23"),
        i18nc("@info:credit", "Developer"),
        QStringLiteral(""),
        QStringLiteral("https://berny23.de"));
    KAboutData::setApplicationData(aboutData);

    // Add about page
    qmlRegisterSingletonType("de.berny23.virtual_surround_manager",
                             1,
                             1,
                             "About",
                             [](QQmlEngine *engine, QJSEngine *) -> QJSValue {
                                 return engine->toScriptValue(KAboutData::applicationData());
                             });

    // Force single instance
    auto lockFile = get_lock_file();
    if (!lockFile->isLocked()) {
        qDebug("Another instance of this application is already running");
        return 0;
    }

    // Create PipeWire and frontend manager
    PipeWireManager pipewire_manager;
    KConfig config(QStringLiteral("virtual-surround-manager"));
    KConfigGroup config_settings = config.group(QStringLiteral("Settings"));
    FrontendManager *frontend_manager = new FrontendManager(&pipewire_manager, &config);

    // Create TrayIcon and expose to QML
    auto tray_icon = new TrayIcon(&app);
    tray_icon->set_frontend_manager(frontend_manager);
    tray_icon->setup(QStringLiteral(APPLICATION_ID));
    // Update state in case the user set up auto-enabling virtual surround sound on startup
    tray_icon->update_toggle_action_state();

    // Set tray icon visibility depending on user setting
    tray_icon->set_visibility(config_settings.readEntry("startup_ui", QString()) != QStringLiteral("hideTray"));

    // Connect some frontend manager signals for updating the tray icon ui state
    QObject::connect(frontend_manager, &FrontendManager::virtual_surround_enabled_changed, tray_icon, &TrayIcon::update_toggle_action_state);
    QObject::connect(frontend_manager, &FrontendManager::hrir_wav_file_names_changed, tray_icon, &TrayIcon::update_profile_menu);
    QObject::connect(frontend_manager, &FrontendManager::hrir_wav_file_name_index_changed, tray_icon, &TrayIcon::update_profile_selection);
    QObject::connect(frontend_manager, &FrontendManager::startup_ui_changed, tray_icon, [frontend_manager, tray_icon]() {
        tray_icon->set_visibility(frontend_manager->get_startup_ui() != QStringLiteral("hideTray"));
    });

    // Add main page and supply context
    QQmlApplicationEngine engine;
    KLocalization::setupLocalizedContext(&engine);
    engine.rootContext()->setContextProperty(QStringLiteral("frontendManager"), frontend_manager);
    engine.rootContext()->setContextProperty(QStringLiteral("trayIcon"), tray_icon);
    engine.loadFromModule("de.berny23.virtual_surround_manager", "Main");

    if (engine.rootObjects().isEmpty()) {
        return -1;
    }

    // Set the main QML window pointer to the TrayIcon
    auto *root_object = engine.rootObjects().value(0);
    if (auto *main_window = qobject_cast<QQuickWindow *>(root_object)) {
        tray_icon->set_main_window(main_window);
    }

    if (config_settings.readEntry("startup_ui", QString()) == QStringLiteral("showTrayHideWindow"))
        tray_icon->hide_main_window();

    // Show GUI
    return app.exec();
}
