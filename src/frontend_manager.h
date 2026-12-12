#pragma once

#include "pipewire_manager.h"
#include <KConfig>
#include <KConfigGroup>
#include <QDesktopServices>
#include <QObject>
#include <QVariantList>
#include <qcontainerfwd.h>
#include <qdebug.h>
#include <qdir.h>
#include <qhashfunctions.h>
#include <qlogging.h>
#include <qstandardpaths.h>
#include <qthread.h>
#include <qtmetamacros.h>
#include <qurl.h>

#ifdef IS_FLATPAK
#include <glib.h>
#include <glibconfig.h>
#include <libportal-qt6/portal-qt6.h>
#include <libportal/background.h>
#endif

class FrontendManager : public QObject {
    Q_OBJECT
    // The amount of channels to create
    Q_PROPERTY(QString channels READ get_channels WRITE set_channels NOTIFY channels_changed)
    // Whether virtual surround sound is enabled or not
    Q_PROPERTY(bool virtualSurroundEnabled READ get_virtual_surround_enabled WRITE set_virtual_surround_enabled NOTIFY virtual_surround_enabled_changed)
    // The error message to show in the UI
    Q_PROPERTY(QString errorMessage READ get_error_message WRITE set_error_message NOTIFY error_message_changed)
    // The list of HRIR WAV file names found in the directory
    Q_PROPERTY(QStringList hrirWavFileNames READ get_hrir_wav_file_names NOTIFY hrir_wav_file_names_changed)
    // Readable names of the bundled HRIR WAV files, same order as hrirWavFileNames, empty for unknown files
    Q_PROPERTY(QStringList hrirWavFileDescriptions READ get_hrir_wav_file_descriptions NOTIFY hrir_wav_file_names_changed)
    // The user-selected index of the HRIR WAV file list
    Q_PROPERTY(int hrirWavFileNameIndex READ get_hrir_wav_file_name_index WRITE set_hrir_wav_file_name_index NOTIFY hrir_wav_file_name_index_changed)

    // Node name of the sink the virtual surround output plays to, empty for the default device
    Q_PROPERTY(QString outputDevice READ get_output_device WRITE set_output_device NOTIFY output_device_changed)
    // Selectable output devices as {key, label} entries, the default device first
    Q_PROPERTY(QVariantList outputDevices READ get_output_devices NOTIFY output_devices_changed)
    // Gain added to the virtual surround output in dB
    Q_PROPERTY(int volumeBoost READ get_volume_boost WRITE set_volume_boost NOTIFY volume_boost_changed)

    // "block" virtualizes all applications except the listed ones, "allow" only the listed ones
    Q_PROPERTY(QString appFilterMode READ get_app_filter_mode WRITE set_app_filter_mode NOTIFY app_filter_mode_changed)
    // Playing and listed applications as {key, subtitle, playing, enabled} entries
    Q_PROPERTY(QVariantList applications READ get_applications NOTIFY applications_changed)

    // The selected startup setting
    Q_PROPERTY(QString startupUi READ get_startup_ui WRITE set_startup_ui NOTIFY startup_ui_changed)
    // Whether autostart is enabled or not
    Q_PROPERTY(bool autostartEnabled READ get_autostart_enabled WRITE set_autostart_enabled NOTIFY autostart_enabled_changed)
    // Whether virtual surround sound is enabled automatically or not
    Q_PROPERTY(bool virtualSurroundAutoEnabled READ get_virtual_surround_auto_enabled WRITE set_virtual_surround_auto_enabled NOTIFY virtual_surround_auto_enabled_changed)

  public:
    explicit FrontendManager(PipeWireManager *pipewire_manager, KConfig *config, QObject *parent = nullptr);

    QString get_channels() const;
    void set_channels(const QString &value);
    Q_SIGNAL void channels_changed();

    bool get_virtual_surround_enabled();
    void set_virtual_surround_enabled(bool value);
    Q_SIGNAL void virtual_surround_enabled_changed();

    QString get_error_message() const;
    void set_error_message(const QString &value);
    Q_SIGNAL void error_message_changed();

    QStringList get_hrir_wav_file_names() const;
    QStringList get_hrir_wav_file_descriptions() const;
    Q_SIGNAL void hrir_wav_file_names_changed();

    int get_hrir_wav_file_name_index() const;
    void set_hrir_wav_file_name_index(int index);
    Q_SIGNAL void hrir_wav_file_name_index_changed();

    // Load HRIR WAV files from data directory
    Q_INVOKABLE void load_hrir_wav_files();

    // Open folder in default file explorer
    Q_INVOKABLE void open_hrir_wav_folder();

    QString get_output_device() const;
    void set_output_device(const QString &value);
    Q_SIGNAL void output_device_changed();

    QVariantList get_output_devices() const;
    Q_SIGNAL void output_devices_changed();

    int get_volume_boost() const;
    void set_volume_boost(int value);
    Q_SIGNAL void volume_boost_changed();

    QString get_app_filter_mode() const;
    void set_app_filter_mode(const QString &value);
    Q_SIGNAL void app_filter_mode_changed();

    QVariantList get_applications() const;
    Q_SIGNAL void applications_changed();

    // Enables or disables virtual surround for an application, applied instantly
    Q_INVOKABLE void set_application_enabled(const QString &key, bool enabled);

    // Removes an application from the list of the current mode
    Q_INVOKABLE void remove_application(const QString &key);

    QString get_startup_ui() const;
    void set_startup_ui(const QString &value);
    Q_SIGNAL void startup_ui_changed();

    bool get_autostart_enabled();
    void set_autostart_enabled(bool value);
    Q_SIGNAL void autostart_enabled_changed();

    bool get_virtual_surround_auto_enabled();
    void set_virtual_surround_auto_enabled(bool value);
    Q_SIGNAL void virtual_surround_auto_enabled_changed();

  private:
    bool m_virtual_surround_enabled = false;
    QString m_channels;
    QString m_error_message;
    QStringList m_hrir_wav_file_names;
    QStringList m_hrir_wav_file_paths;
    QStringList m_hrir_wav_file_descriptions;
    int m_hrir_wav_file_name_index = 0;
    QString m_output_device;
    QStringList m_output_device_names;
    QStringList m_output_device_descriptions;
    int m_volume_boost = 0;
    QString m_app_filter_mode;
    QStringList m_blocked_apps;
    QStringList m_allowed_apps;
    QVariantList m_streams;
    QString m_startup_ui;
    bool m_autostart_enabled = false;
    bool m_virtual_surround_auto_enabled = false;

    PipeWireManager *m_pipewire_manager;
    KConfig *m_config;
    KConfigGroup m_config_settings;
    KConfigGroup m_config_applications;

    static constexpr int max_volume_boost = 12;

    QString hrir_wav_subpath = QStringLiteral("/hrir_wav");

    void update_output_devices(const QStringList &names, const QStringList &descriptions);

    void update_streams(const QVariantList &streams);

    // The list the current mode uses
    QStringList &current_app_list();

    // Passes the filter to PipeWire and saves it
    void apply_app_filter();

    bool does_hrir_wav_file_exist(const QString &file_path);

    // Recreates the module with the selected profile and channels while enabled, removes it otherwise.
    // Turns virtual surround off if that fails.
    void apply_virtual_surround();
};
