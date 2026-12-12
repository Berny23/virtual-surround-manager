#pragma once

#include "pipewire/context.h"
#include "pipewire/impl-module.h"
#include "pipewire/thread-loop.h"
#include <QDebug>
#include <QMap>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <pipewire/context.h>
#include <pipewire/core.h>
#include <pipewire/extensions/metadata.h>
#include <pipewire/filter.h>
#include <pipewire/impl-module.h>
#include <pipewire/impl-node.h>
#include <pipewire/keys.h>
#include <pipewire/main-loop.h>
#include <pipewire/node.h>
#include <pipewire/pipewire.h>
#include <pipewire/properties.h>
#include <qcontainerfwd.h>
#include <qdebug.h>
#include <qhashfunctions.h>
#include <qlogging.h>
#include <qthread.h>
#include <qtmetamacros.h>
#include <set>
#include <string>

using std::string;

class PipeWireManager : public QObject {
    Q_OBJECT

  public:
    PipeWireManager();
    ~PipeWireManager();

    //
    // Creates the bridge sink and the effect graph, or replaces only the effect graph if the bridge exists.
    // Changing channels recreates both. Call this before enable_routing().
    // An empty output device follows the default sink. Volume boost is in dB.
    //
    bool create_virtual_surround_module(const string &hrir_wav_path, const string &channels, const string &output_device, int volume_boost);

    //
    // Removes the effect graph and the bridge sink.
    //
    void remove_virtual_surround_module();

    //
    // Starts the PipeWire loop, enabling routing of audio data through the virtual surround node.
    //
    void enable_routing();

    //
    // Stops the PipeWire loop, disabling routing of audio data through the virtual surround node.
    //
    void disable_routing();

    //
    // Returns false if the connection to PipeWire failed on startup.
    //
    bool is_connected() const {
        return core != nullptr;
    }

    //
    // Emits output_devices_changed with the current sinks, e.g. after connecting to the signal.
    //
    void request_output_devices();

    //
    // Emits streams_changed with the current output streams.
    //
    void request_streams();

    //
    // Sets which applications are virtualized: only the listed ones (allow mode) or all others.
    // Already playing streams are routed or released at once.
    //
    void set_app_filter(bool allow_mode, const QStringList &apps);

    Q_SIGNAL void error_occurred(const QString &message);
    // Node names and descriptions of all sinks except the bridge sink, emitted from the PipeWire thread
    Q_SIGNAL void output_devices_changed(const QStringList &names, const QStringList &descriptions);
    // Output streams as {key, binary, mediaName} entries, emitted from the PipeWire thread
    Q_SIGNAL void streams_changed(const QVariantList &streams);

  private:
    struct pw_thread_loop *thread_loop = nullptr;
    struct pw_context *context = nullptr;
    struct pw_core *core = nullptr;
    struct pw_registry *registry = nullptr;
    struct pw_metadata *metadata = nullptr;
    struct spa_hook registry_listener;
    // Always active, tracks sinks for the output device list
    struct pw_registry *device_registry = nullptr;
    struct spa_hook device_registry_listener;
    struct spa_hook metadata_listener;
    struct spa_hook core_listener;

    const char *capture_node_name = "effect_input.virtual-surround-manager";
    const char *effect_capture_node_name = "effect_capture.virtual-surround-manager";
    const char *playback_node_name = "effect_output.virtual-surround-manager";
    // Thanks to EasyEffects for the list
    constexpr static auto ignored_node_names = std::to_array<std::string_view>({"libcanberra", "org.gnome.VolumeControl", "GNOME Shell", "Mutter", "gsd-media-keys"});

    bool is_registry_listener_added = false;
    QSet<uint32_t> routed_node_ids;
    QSet<uint32_t> decided_streams;
    uint32_t playback_node_id = SPA_ID_INVALID;
    // Effect graph, rebuilt on every change
    pw_impl_module *module = nullptr;
    // Stable sink that apps play into, so rebuilding the effect graph does not move their streams
    pw_proxy *bridge = nullptr;
    string bridge_channels;

    string default_sink_name;
    // Raw value of default.configured.audio.sink, restored if someone selects the bridge sink as default
    string configured_default_sink;

    QMap<uint32_t, string> metadata_targets;
    // Target from each stream's own props, needed to re-decide when a metadata target is removed
    QMap<uint32_t, string> props_targets;
    // Input node of every link, to see if streams are still linked to the bridge sink
    QMap<uint32_t, uint32_t> link_input_nodes;
    uint32_t bridge_node_id = SPA_ID_INVALID;

    // Application filter, see set_app_filter()
    bool app_allow_mode = false;
    std::set<string> app_list;
    // Application key of each routing-tracked stream
    QMap<uint32_t, string> stream_keys;

    struct StreamInfo {
        string key;
        string binary;
        string media_name;
        bool operator==(const StreamInfo &) const = default;
    };
    // Output streams seen by the device registry, also while routing is off
    QMap<uint32_t, StreamInfo> streams;

    struct SinkInfo {
        string node_name;
        string serial;
        string description;
    };
    QMap<uint32_t, SinkInfo> sinks;

    struct NodeBinding {
        PipeWireManager *manager;
        uint32_t id;
        struct pw_proxy *proxy;
        struct spa_hook listener;
    };
    QMap<uint32_t, NodeBinding *> node_bindings;
    // Bindings of the device registry, to read the full props of output streams
    QMap<uint32_t, NodeBinding *> stream_bindings;

    //
    // Reads the application key (application.name, else binary, else node name) and details from stream props.
    //
    static StreamInfo read_stream_info(const struct spa_dict *props);

    //
    // Returns true if the application filter excludes the key from virtualization.
    //
    bool is_app_excluded(const string &key) const;

    //
    // Emits streams_changed, call only on the PipeWire thread or with the loop locked.
    //
    void notify_streams();

    //
    // Parses the node name out of the default.audio.sink metadata value, e.g. {"name":"alsa_output..."}.
    //
    static string parse_default_sink_name(const char *value);

    //
    // Stops the loop and destroys all PipeWire objects that were created.
    //
    void release();

    //
    // Returns true if any stream is still linked to the bridge sink.
    //
    bool bridge_has_input_links() const;

    //
    // Emits output_devices_changed, call only on the PipeWire thread or with the loop locked.
    //
    void notify_output_devices();

    //
    // Removes a node binding's listener and destroys its proxy.
    //
    void destroy_binding(NodeBinding *binding);

    //
    // Resolves a target (node name or object serial) to a known sink's node name.
    //
    string resolve_sink_name(const string &key) const;

    //
    // Returns true if a stream has no explicit target or targets the default sink.
    //
    bool stream_follows_default(uint32_t id, const string &props_target) const;

    //
    // Decides once whether to virtualize a stream, then routes it if so.
    // Deciding only once avoids fighting with apps that toggle their own target repeatedly.
    //
    void decide_stream(uint32_t id, const string &props_target);

    //
    // Called when a metadata property of a node changes.
    // This is required for compatibility with EasyEffects etc.
    //
    static int on_metadata_property(void *data,
                                    uint32_t subject, // Node ID
                                    const char *key,
                                    [[maybe_unused]] const char *type,
                                    const char *value);

    const struct pw_metadata_events metadata_events = {
        .version = PW_VERSION_METADATA_EVENTS,
        .property = on_metadata_property,
    };

    //
    // Called when a new object (node) is created in the PipeWire registry.
    //
    static void registry_event_global(void *data,
                                      uint32_t id,
                                      [[maybe_unused]] uint32_t permissions,
                                      const char *type,
                                      [[maybe_unused]] uint32_t version,
                                      const struct spa_dict *props);

    static void registry_event_global_remove(void *data, uint32_t id);

    const struct pw_registry_events registry_events = {
        .version = PW_VERSION_REGISTRY_EVENTS,
        .global = registry_event_global,
        .global_remove = registry_event_global_remove,
    };

    //
    // Tracks sinks for the output device list and for resolving stream targets.
    //
    static void device_registry_event_global(void *data,
                                             uint32_t id,
                                             [[maybe_unused]] uint32_t permissions,
                                             const char *type,
                                             [[maybe_unused]] uint32_t version,
                                             const struct spa_dict *props);

    static void device_registry_event_global_remove(void *data, uint32_t id);

    const struct pw_registry_events device_registry_events = {
        .version = PW_VERSION_REGISTRY_EVENTS,
        .global = device_registry_event_global,
        .global_remove = device_registry_event_global_remove,
    };

    //
    // Called with a bound output node's info; reads target.object from its full props.
    //
    static void on_node_info(void *data, const struct pw_node_info *info);

    const struct pw_node_events node_events = {
        .version = PW_VERSION_NODE_EVENTS,
        .info = on_node_info,
        .param = nullptr,
    };

    //
    // Called with an output stream's info from the device registry; updates the stream list.
    //
    static void on_stream_info(void *data, const struct pw_node_info *info);

    const struct pw_node_events stream_node_events = {
        .version = PW_VERSION_NODE_EVENTS,
        .info = on_stream_info,
        .param = nullptr,
    };
};
