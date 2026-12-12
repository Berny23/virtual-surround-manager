#include "frontend_manager.h"
#include <KLocalizedString>
#include <qhashfunctions.h>

// Readable name of a bundled HeSuVi file, empty for unknown files
static QString bundled_hrir_wav_file_description(const QString &file_name) {
    if (file_name == QStringLiteral("atmos.wav"))
        return QStringLiteral("Dolby Atmos for Headphones");
    if (file_name == QStringLiteral("dtshx.wav"))
        return QStringLiteral("DTS Headphone:X");
    if (file_name == QStringLiteral("oal_dflt.wav"))
        return i18nc("@label profile name", "OpenAL Soft default");
    if (file_name == QStringLiteral("sbx33.wav"))
        return QStringLiteral("Creative SBX 33%");
    if (file_name == QStringLiteral("sbx100.wav"))
        return QStringLiteral("Creative SBX 100%");
    if (file_name == QStringLiteral("sonic.wav"))
        return QStringLiteral("Windows Sonic");
    return QString();
}

FrontendManager::FrontendManager(PipeWireManager *pipewire_manager, KConfig *config, QObject *parent) : QObject(parent) {
    m_pipewire_manager = pipewire_manager;
    m_config = config;
    m_config_settings = m_config->group(QStringLiteral("Settings"));
    m_config_applications = m_config->group(QStringLiteral("Applications"));
    connect(m_pipewire_manager, &PipeWireManager::error_occurred, this, &FrontendManager::set_error_message);
    if (!m_pipewire_manager->is_connected())
        set_error_message(i18nc("@info", "Failed to connect to the PipeWire audio service."));

    // Initialize UI values

    load_hrir_wav_files();

    m_channels = m_config_settings.readEntry("channels", QString());
    // Fallback for malformed config value
    QStringList allowed_channels_values = {QStringLiteral("5.1"), QStringLiteral("7.1")};
    if (!allowed_channels_values.contains(m_channels)) {
        m_channels = QStringLiteral("7.1");
        m_config_settings.writeEntry("channels", m_channels);
        m_config->sync();
    }

    m_output_device = m_config_settings.readEntry("output_device", QString());
    m_volume_boost = std::clamp(m_config_settings.readEntry("volume_boost", 0), 0, max_volume_boost);

    connect(m_pipewire_manager, &PipeWireManager::output_devices_changed, this, &FrontendManager::update_output_devices);
    m_pipewire_manager->request_output_devices();

    m_app_filter_mode = m_config_applications.readEntry("mode", QString());
    if (m_app_filter_mode != QStringLiteral("allow"))
        m_app_filter_mode = QStringLiteral("block");
    m_blocked_apps = m_config_applications.readEntry("blocked", QStringList());
    m_allowed_apps = m_config_applications.readEntry("allowed", QStringList());
    m_pipewire_manager->set_app_filter(m_app_filter_mode == QStringLiteral("allow"), current_app_list());

    connect(m_pipewire_manager, &PipeWireManager::streams_changed, this, &FrontendManager::update_streams);
    m_pipewire_manager->request_streams();

    m_startup_ui = m_config_settings.readEntry("startup_ui", QString());
    // Fallback for malformed config value
    QStringList allowed_startup_ui_values = {QStringLiteral("showTray"), QStringLiteral("showTrayHideWindow"), QStringLiteral("hideTray")};
    if (!allowed_startup_ui_values.contains(m_startup_ui)) {
        m_startup_ui = QStringLiteral("hideTray"); // Hide by default because not all desktop environments support tray icons out of the box
        m_config_settings.writeEntry("startup_ui", m_startup_ui);
        m_config->sync();
    }

    m_autostart_enabled = m_config_settings.readEntry("autostart_enabled", bool());

    m_virtual_surround_auto_enabled = m_config_settings.readEntry("virtual_surround_auto_enabled", bool());
    if (m_virtual_surround_auto_enabled) {
        // This line gets intentionally skipped if auto-enabling is disabled
        set_virtual_surround_enabled(true);
    }
}

bool FrontendManager::does_hrir_wav_file_exist(const QString &file_path) {
    if (!QFile(file_path).exists()) {
        qWarning("does_hrir_wav_file_exist: HRIR file does not exist: %s", file_path.toStdString().c_str());
        set_error_message(i18nc("@info", "Selected HRIR file does not exist in your filesystem."));
        return false;
    }
    return true;
}

QString FrontendManager::get_channels() const {
    return m_channels;
}

void FrontendManager::apply_virtual_surround() {
    if (m_virtual_surround_enabled) {
        // Streams stay on the bridge sink while the effect graph is replaced
        const QString path = m_hrir_wav_file_paths.value(m_hrir_wav_file_name_index);
        if (does_hrir_wav_file_exist(path) && m_pipewire_manager->create_virtual_surround_module(path.toStdString(), m_channels.toStdString(), m_output_device.toStdString(), m_volume_boost)) {
            m_pipewire_manager->enable_routing();
            return;
        }
    }

    // Disable routing first to prevent disruption of playing audio
    m_pipewire_manager->disable_routing();
    m_pipewire_manager->remove_virtual_surround_module();

    if (!m_virtual_surround_enabled)
        return;

    // Turn off on error, so the UI shows the actual state
    m_virtual_surround_enabled = false;
    Q_EMIT virtual_surround_enabled_changed();
}

void FrontendManager::set_channels(const QString &value) {
    if (m_channels == value || (value != QStringLiteral("5.1") && value != QStringLiteral("7.1")))
        return;
    m_channels = value;

    apply_virtual_surround();

    // Write to config file
    m_config_settings.writeEntry("channels", m_channels);
    m_config->sync();

    Q_EMIT channels_changed();
}

bool FrontendManager::get_virtual_surround_enabled() {
    return m_virtual_surround_enabled;
}

void FrontendManager::set_virtual_surround_enabled(bool value) {
    if (m_virtual_surround_enabled == value)
        return;
    m_virtual_surround_enabled = value;

    apply_virtual_surround();

    // On error, apply_virtual_surround() has already turned it off and notified
    if (m_virtual_surround_enabled == value)
        Q_EMIT virtual_surround_enabled_changed();
}

QString FrontendManager::get_error_message() const {
    return m_error_message;
}

void FrontendManager::set_error_message(const QString &message) {
    m_error_message = message;
    Q_EMIT error_message_changed();
}

QStringList FrontendManager::get_hrir_wav_file_names() const {
    return m_hrir_wav_file_names;
}

QStringList FrontendManager::get_hrir_wav_file_descriptions() const {
    return m_hrir_wav_file_descriptions;
}

int FrontendManager::get_hrir_wav_file_name_index() const {
    return m_hrir_wav_file_name_index;
}

void FrontendManager::set_hrir_wav_file_name_index(int index) {
    qDebug("set_hrir_wav_file_name_index: %d", index);

    // Check if the index is valid
    if (index < 0 || index >= m_hrir_wav_file_names.size())
        return;
    if (m_hrir_wav_file_name_index == index)
        return;

    m_hrir_wav_file_name_index = index;

    apply_virtual_surround();

    // Write to config file
    m_config_settings.writeEntry("hrir_wav_file_path", m_hrir_wav_file_paths.value(m_hrir_wav_file_name_index));
    m_config->sync();

    Q_EMIT hrir_wav_file_name_index_changed();
}

void FrontendManager::load_hrir_wav_files() {
    // Check first if a path has already been selected by the user
    QString old_path = m_hrir_wav_file_paths.value(m_hrir_wav_file_name_index);

    // Read from config file if nothing has been selected in current session
    if (old_path.isEmpty()) {
        old_path = m_config_settings.readEntry("hrir_wav_file_path", QString());
    }

    // Get all data directories, ordered by priority, first "~/.local/share/virtual-surround-manager", then "/usr/share/virtual-surround-manager"
    // In Flatpak: "~/.var/app/de.berny23.virtual_surround_manager/data/virtual-surround-manager", then (the PipeWire-unusable) "/app/share/virtual-surround-manager"
    QStringList data_dirs = QStandardPaths::standardLocations(QStandardPaths::AppDataLocation);

#ifdef IS_FLATPAK
    QDir internal_path(QStringLiteral("/app/share/virtual-surround-manager") + hrir_wav_subpath);
#endif

#ifdef IS_APPIMAGE
    // Read path from data_dirs variable because files are in a random folder inside /tmp
    QDir internal_path(data_dirs.value(1) + hrir_wav_subpath);
#endif

#if defined(IS_FLATPAK) || defined(IS_APPIMAGE)
    // PipeWire requires an absolut path on the host for loading filter chains!
    // The user-writable path is OK, since Qt already returns the full path, e. g. "/home/berny23/.var/app/de.berny23.virtual_surround_manager/data/virtual-surround-manager"
    // However, internal AppImage or Flatpak data folders like "/app/share/virtual-surround-manager" either cannot be used here at all or are temporary.
    // Because a Flatpak can be installed either in system or user mode, we don't know the exact host path. AppImages generally use temporary folders.
    // So we copy the files to the user-writable folder instead, without overwriting.
    if (internal_path.exists()) {
        QString writable_path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + hrir_wav_subpath;

        QDir dir(writable_path);
        if (!dir.exists())
            dir.mkpath(QStringLiteral("."));

        internal_path.setNameFilters(QStringList({QStringLiteral("*.wav")}));
        for (const QFileInfo &file : internal_path.entryInfoList(QDir::Files)) {
            if (QFile(writable_path + QStringLiteral("/") + file.fileName()).exists())
                continue;

            QFile::copy(file.absoluteFilePath(), writable_path + QStringLiteral("/") + file.fileName());
        }
        qDebug("load_hrir_wav_files: Copied files from '%s' to '%s'", internal_path.absolutePath().toStdString().c_str(), writable_path.toStdString().c_str());
    }
#endif

    QStringList names;
    QStringList paths;
    QStringList descriptions;

    for (const QString &path : data_dirs) {
        QDir dir(path + hrir_wav_subpath);
        if (!dir.exists())
            continue;

        // Get all .wav files in the directory, skip duplicates because the priority is user-first
        dir.setNameFilters(QStringList({QStringLiteral("*.wav")}));
        for (const QFileInfo &file : dir.entryInfoList(QDir::Files)) {
            if (names.contains(file.fileName()))
                continue;

            names.append(file.fileName());
            paths.append(file.absoluteFilePath());
        }
    }

    // A text file with the same base name overrides the description, user directory first
    for (const QString &name : std::as_const(names)) {
        const QString txt_name = QFileInfo(name).completeBaseName() + QStringLiteral(".txt");
        QString description = bundled_hrir_wav_file_description(name);
        for (const QString &path : data_dirs) {
            QFile txt_file(path + hrir_wav_subpath + QStringLiteral("/") + txt_name);
            if (txt_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
                description = QString::fromUtf8(txt_file.readLine()).trimmed();
                break;
            }
        }
        descriptions.append(description);
    }

    m_hrir_wav_file_names = names;
    m_hrir_wav_file_paths = paths;
    m_hrir_wav_file_descriptions = descriptions;

    // Keep the previous selection if it still exists, otherwise select the first file
    m_hrir_wav_file_name_index = std::max(0, static_cast<int>(m_hrir_wav_file_paths.indexOf(old_path)));

    Q_EMIT hrir_wav_file_names_changed();
    Q_EMIT hrir_wav_file_name_index_changed();

    // The previously selected file is gone, so switch to the new selection
    if (m_virtual_surround_enabled && m_hrir_wav_file_paths.value(m_hrir_wav_file_name_index) != old_path)
        apply_virtual_surround();
}

void FrontendManager::open_hrir_wav_folder() {
    QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + hrir_wav_subpath;

    // Create user data path if not exists
    QDir dir(path);
    if (!dir.exists())
        dir.mkpath(QStringLiteral("."));

    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

QString FrontendManager::get_output_device() const {
    return m_output_device;
}

void FrontendManager::set_output_device(const QString &value) {
    if (m_output_device == value)
        return;
    m_output_device = value;

    apply_virtual_surround();

    // Write to config file
    m_config_settings.writeEntry("output_device", m_output_device);
    m_config->sync();

    Q_EMIT output_device_changed();
    // The list keeps a disconnected selection, so it may change too
    Q_EMIT output_devices_changed();
}

QVariantList FrontendManager::get_output_devices() const {
    QVariantList list;
    list.append(QVariantMap{{QStringLiteral("key"), QString()}, {QStringLiteral("label"), i18nc("@item:inlistbox", "Default device")}});
    for (qsizetype i = 0; i < m_output_device_names.size(); ++i)
        list.append(QVariantMap{{QStringLiteral("key"), m_output_device_names.at(i)}, {QStringLiteral("label"), m_output_device_descriptions.at(i)}});

    // Keep the selection visible while its device is not connected
    if (!m_output_device.isEmpty() && !m_output_device_names.contains(m_output_device))
        list.append(QVariantMap{{QStringLiteral("key"), m_output_device},
                                {QStringLiteral("label"), i18nc("@item:inlistbox %1 is a device name", "%1 (disconnected)", m_output_device)}});
    return list;
}

void FrontendManager::update_output_devices(const QStringList &names, const QStringList &descriptions) {
    if (m_output_device_names == names && m_output_device_descriptions == descriptions)
        return;
    m_output_device_names = names;
    m_output_device_descriptions = descriptions;
    Q_EMIT output_devices_changed();
}

int FrontendManager::get_volume_boost() const {
    return m_volume_boost;
}

void FrontendManager::set_volume_boost(int value) {
    value = std::clamp(value, 0, max_volume_boost);
    if (m_volume_boost == value)
        return;
    m_volume_boost = value;

    apply_virtual_surround();

    // Write to config file
    m_config_settings.writeEntry("volume_boost", m_volume_boost);
    m_config->sync();

    Q_EMIT volume_boost_changed();
}

QStringList &FrontendManager::current_app_list() {
    return m_app_filter_mode == QStringLiteral("allow") ? m_allowed_apps : m_blocked_apps;
}

void FrontendManager::apply_app_filter() {
    m_pipewire_manager->set_app_filter(m_app_filter_mode == QStringLiteral("allow"), current_app_list());

    // Write to config file
    m_config_applications.writeEntry("mode", m_app_filter_mode);
    m_config_applications.writeEntry("blocked", m_blocked_apps);
    m_config_applications.writeEntry("allowed", m_allowed_apps);
    m_config->sync();

    Q_EMIT applications_changed();
}

QString FrontendManager::get_app_filter_mode() const {
    return m_app_filter_mode;
}

void FrontendManager::set_app_filter_mode(const QString &value) {
    if (m_app_filter_mode == value || (value != QStringLiteral("block") && value != QStringLiteral("allow")))
        return;
    m_app_filter_mode = value;

    apply_app_filter();

    Q_EMIT app_filter_mode_changed();
}

QVariantList FrontendManager::get_applications() const {
    const bool allow_mode = m_app_filter_mode == QStringLiteral("allow");
    const QStringList &list = allow_mode ? m_allowed_apps : m_blocked_apps;

    QVariantList applications;
    QStringList keys;
    for (const QVariant &stream : m_streams) {
        const QVariantMap map = stream.toMap();
        const QString key = map.value(QStringLiteral("key")).toString();
        if (key.isEmpty() || keys.contains(key))
            continue;
        keys.append(key);

        // The binary tells generic names apart, e.g. of Wine games
        QString subtitle = map.value(QStringLiteral("binary")).toString();
        if (subtitle.isEmpty() || subtitle == key)
            subtitle = map.value(QStringLiteral("mediaName")).toString();

        applications.append(QVariantMap{{QStringLiteral("key"), key},
                                        {QStringLiteral("subtitle"), subtitle},
                                        {QStringLiteral("playing"), true},
                                        {QStringLiteral("enabled"), list.contains(key) == allow_mode}});
    }

    // Listed applications that are not playing right now
    for (const QString &key : list) {
        if (keys.contains(key))
            continue;
        applications.append(QVariantMap{{QStringLiteral("key"), key},
                                        {QStringLiteral("subtitle"), QString()},
                                        {QStringLiteral("playing"), false},
                                        {QStringLiteral("enabled"), allow_mode}});
    }
    return applications;
}

void FrontendManager::update_streams(const QVariantList &streams) {
    m_streams = streams;
    Q_EMIT applications_changed();
}

void FrontendManager::set_application_enabled(const QString &key, bool enabled) {
    if (key.isEmpty())
        return;

    // Allow mode lists enabled applications, block mode lists disabled ones
    QStringList &list = current_app_list();
    const bool listed = enabled == (m_app_filter_mode == QStringLiteral("allow"));
    if (list.contains(key) == listed)
        return;
    if (listed)
        list.append(key);
    else
        list.removeAll(key);

    apply_app_filter();
}

void FrontendManager::remove_application(const QString &key) {
    if (current_app_list().removeAll(key) > 0)
        apply_app_filter();
}

QString FrontendManager::get_startup_ui() const {
    return m_startup_ui;
}

void FrontendManager::set_startup_ui(const QString &value) {
    if (m_startup_ui == value)
        return;
    m_startup_ui = value;

    // Write to config file
    m_config_settings.writeEntry("startup_ui", m_startup_ui);
    m_config->sync();

    Q_EMIT startup_ui_changed();
}

bool FrontendManager::get_autostart_enabled() {
    return m_autostart_enabled;
}

void FrontendManager::set_autostart_enabled(bool value) {
    if (m_autostart_enabled == value)
        return;
    m_autostart_enabled = value;

#ifdef IS_FLATPAK
    // Use libportal to request Flatpak autostart
    g_autoptr(GPtrArray) cmd = nullptr;
    XdpBackgroundFlags flags = value ? XDP_BACKGROUND_FLAG_AUTOSTART : XDP_BACKGROUND_FLAG_NONE;
    xdp_portal_request_background(XdpQt::globalPortalObject(), nullptr, const_cast<char *>("Autostart"), cmd, flags, nullptr, nullptr, this);
#endif

#if !defined(IS_FLATPAK)
    // Get destination path for desktop file (only used for native installation and AppImage)
    const QString destination = QStandardPaths::standardLocations(QStandardPaths::ConfigLocation).value(0) + QStringLiteral("/autostart/de.berny23.virtual_surround_manager.desktop");
#endif

    if (m_autostart_enabled) {
        // Get source path for desktop file (only used for native installation and AppImage)
        // Source can either be /usr/share/applications or ~/.local/share/applications, when installed natively
        QString source = QStringLiteral("/usr/share/applications/de.berny23.virtual_surround_manager.desktop");
        if (!QFile::exists(source))
            source = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation).value(0) + QStringLiteral("/de.berny23.virtual_surround_manager.desktop");

#ifdef IS_APPIMAGE
        // Copy desktop file from extraced AppImage folder that is automatically created under /tmp and randomly named. The APPDIR variable contains the path.
        source = qEnvironmentVariable("APPDIR") + QStringLiteral("/de.berny23.virtual_surround_manager.desktop");
#endif

#if !defined(IS_FLATPAK)
        // Native or AppImage: Just copy the desktop file to the user's autostart folder (e. g. ~/.config/autostart)
        // Creates directory with all parents, mkpath skips existing folders
        QDir().mkpath(QFileInfo(destination).path());
        QFile::copy(source, destination);
        qDebug("set_autostart_enabled: Copied desktop file from '%s' to '%s'", source.toStdString().c_str(), destination.toStdString().c_str());
#endif
#ifdef IS_APPIMAGE
        // Replace "Exec=virtual-surround-manager" with full path to AppImage
        QFile file(destination);
        if (file.open(QIODevice::ReadWrite | QIODevice::Text)) {
            // Quote the path as one argument, backslashes are doubled once more because Exec is also an escaped string
            QString exec = QStringLiteral("\"");
            for (const QChar c : qEnvironmentVariable("APPIMAGE")) {
                if (c == u'\\')
                    exec += QStringLiteral("\\\\\\\\");
                else if (c == u'"' || c == u'`' || c == u'$')
                    exec += QStringLiteral("\\\\") + c;
                else if (c == u'%')
                    exec += QStringLiteral("%%");
                else
                    exec += c;
            }
            exec += u'"';

            QString content = QTextStream(&file).readAll();
            content.replace(QStringLiteral("Exec=virtual-surround-manager"), QStringLiteral("Exec=") + exec);
            file.seek(0);
            file.resize(0);
            QTextStream(&file) << content;
        }
#endif
    } else {
#if !defined(IS_FLATPAK)
        // Native or AppImage: Remove the desktop file from the user's autostart folder (e. g. ~/.config/autostart)
        QFile::remove(destination);
        qDebug("set_autostart_enabled: Removed desktop file from '%s'", destination.toStdString().c_str());
#endif
    }

    // Write to config file
    m_config_settings.writeEntry("autostart_enabled", m_autostart_enabled);
    m_config->sync();

    Q_EMIT autostart_enabled_changed();
}

bool FrontendManager::get_virtual_surround_auto_enabled() {
    return m_virtual_surround_auto_enabled;
}

void FrontendManager::set_virtual_surround_auto_enabled(bool value) {
    if (m_virtual_surround_auto_enabled == value)
        return;
    m_virtual_surround_auto_enabled = value;

    // Write to config file
    m_config_settings.writeEntry("virtual_surround_auto_enabled", m_virtual_surround_auto_enabled);
    m_config->sync();

    Q_EMIT virtual_surround_auto_enabled_changed();
}
