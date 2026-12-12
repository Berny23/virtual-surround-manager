#include "pipewire_manager.h"
#include <KLocalizedString>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <fstream>
#include <span>

string PipeWireManager::parse_default_sink_name(const char *value) {
    if (!value)
        return {};
    const string json(value);
    const size_t key = json.find("\"name\"");
    if (key == string::npos)
        return json;
    const size_t colon = json.find(':', key);
    if (colon == string::npos)
        return {};
    const size_t start = json.find('"', colon);
    if (start == string::npos)
        return {};
    const size_t end = json.find('"', start + 1);
    if (end == string::npos)
        return {};
    return json.substr(start + 1, end - start - 1);
}

string PipeWireManager::resolve_sink_name(const string &key) const {
    if (key.empty())
        return {};
    for (auto it = sinks.cbegin(); it != sinks.cend(); ++it)
        if (it.value().node_name == key || it.value().serial == key)
            return it.value().node_name;
    return {};
}

bool PipeWireManager::stream_follows_default(uint32_t id, const string &props_target) const {
    // The metadata target takes precedence over the node's own props target
    string target = metadata_targets.value(id, string());
    if (target.empty())
        target = props_target;

    if (target.empty())
        return true;

    const string sink = resolve_sink_name(target);
    if (sink.empty())
        return false;
    return sink == default_sink_name;
}

void PipeWireManager::decide_stream(uint32_t id, const string &props_target) {
    if (!metadata || !is_registry_listener_added || decided_streams.contains(id))
        return;

    decided_streams.insert(id);

    if (is_app_excluded(stream_keys.value(id))) {
        qDebug("decide_stream: Node %u left alone (application excluded)", id);
    } else if (stream_follows_default(id, props_target)) {
        pw_metadata_set_property(metadata, id, PW_KEY_TARGET_OBJECT, "Spa:String:JSON", capture_node_name);
        routed_node_ids.insert(id);
        qDebug("decide_stream: Node %u routed to sink '%s'", id, capture_node_name);
    } else {
        qDebug("decide_stream: Node %u left alone (assigned to another device)", id);
    }
}

void PipeWireManager::on_node_info(void *data, const struct pw_node_info *info) {
    NodeBinding *binding = static_cast<NodeBinding *>(data);
    PipeWireManager *manager = binding->manager;

    // State changes come without props, which would clear the target and key
    if (!info || !info->props || !(info->change_mask & PW_NODE_CHANGE_MASK_PROPS))
        return;

    const char *target = spa_dict_lookup(info->props, PW_KEY_TARGET_OBJECT);
    if (!target)
        target = spa_dict_lookup(info->props, "target.node");
    const string props_target = (target && strlen(target) > 0) ? target : "";
    manager->props_targets[binding->id] = props_target;
    manager->stream_keys[binding->id] = read_stream_info(info->props).key;
    manager->decide_stream(binding->id, props_target);
}

int PipeWireManager::on_metadata_property(void *data,
                                          uint32_t subject, // Node ID
                                          const char *key,
                                          [[maybe_unused]] const char *type,
                                          const char *value) { // nullptr if property removed
    PipeWireManager *manager = static_cast<PipeWireManager *>(data);

    if (!key)
        return 0;

    // The bridge sink must never be the default device, the effect output would play into itself
    if (strcmp(key, "default.configured.audio.sink") == 0) {
        if (parse_default_sink_name(value) == manager->capture_node_name) {
            const string &previous = manager->configured_default_sink;
            pw_metadata_set_property(manager->metadata, subject, key, "Spa:String:JSON", previous.empty() ? nullptr : previous.c_str());
            qInfo("on_metadata_property: Bridge sink selected as default device, restored previous default");
        } else {
            manager->configured_default_sink = value ? value : "";
        }
        return 0;
    }

    // Track the default sink so we know which streams follow it
    if (strcmp(key, "default.audio.sink") == 0) {
        const string new_default = parse_default_sink_name(value);
        if (new_default == manager->capture_node_name)
            return 0;
        if (new_default != manager->default_sink_name) {
            manager->default_sink_name = new_default;
            qDebug("on_metadata_property: Default sink is now '%s'", new_default.c_str());
        }
        return 0;
    }

    if (strcmp(key, PW_KEY_TARGET_OBJECT) != 0 && strcmp(key, "target.node") != 0)
        return 0;
    if (subject == manager->playback_node_id)
        return 0;

    // Ignore the echo of our own routing writes
    if (value && strcmp(value, manager->capture_node_name) == 0)
        return 0;

    // WirePlumber uses "-1" to mean "no explicit target, follow the default sink"
    const bool no_target = !value || strlen(value) == 0 || strcmp(value, "-1") == 0;
    if (no_target)
        manager->metadata_targets.remove(subject);
    else
        manager->metadata_targets[subject] = value;

    if (value == nullptr && manager->routed_node_ids.contains(subject)) {
        // Re-assert routing if a stream we virtualize had its target cleared.
        // Only react to a full removal, re-asserting on "-1" could start a write battle with WirePlumber.
        pw_metadata_set_property(manager->metadata, subject, PW_KEY_TARGET_OBJECT, "Spa:String:JSON", manager->capture_node_name);
        qDebug("on_metadata_property: Node %u re-routed to sink '%s'", subject, manager->capture_node_name);
    } else if (value == nullptr && manager->decided_streams.contains(subject) && !manager->routed_node_ids.contains(subject) &&
               !manager->is_app_excluded(manager->stream_keys.value(subject)) &&
               manager->stream_follows_default(subject, manager->props_targets.value(subject))) {
        // Another app (e.g. EasyEffects) released the stream, so it follows the default device again
        pw_metadata_set_property(manager->metadata, subject, PW_KEY_TARGET_OBJECT, "Spa:String:JSON", manager->capture_node_name);
        manager->routed_node_ids.insert(subject);
        qDebug("on_metadata_property: Node %u released by another app, routed to sink '%s'", subject, manager->capture_node_name);
    } else if (!no_target && manager->routed_node_ids.contains(subject)) {
        // The stream was explicitly moved to another device, so it is no longer ours
        manager->routed_node_ids.remove(subject);
        qDebug("on_metadata_property: Node %u released to target '%s'", subject, value);
    }

    return 0;
}

void PipeWireManager::registry_event_global(void *data,
                                            uint32_t id,
                                            [[maybe_unused]] uint32_t permissions,
                                            const char *type,
                                            [[maybe_unused]] uint32_t version,
                                            const struct spa_dict *props) {
    PipeWireManager *manager = static_cast<PipeWireManager *>(data);

    // Get the default metadata object
    if (strcmp(type, PW_TYPE_INTERFACE_Metadata) == 0) {
        const char *metadata_name = spa_dict_lookup(props, PW_KEY_METADATA_NAME);
        if (metadata_name && strcmp(metadata_name, "default") == 0) {
            // Check if there already is a metadata object
            if (manager->metadata) {
                spa_hook_remove(&manager->metadata_listener);
                pw_proxy_destroy((pw_proxy *)manager->metadata);
                manager->metadata = nullptr;
            }

            // Save the metadata object for reuse later
            manager->metadata = static_cast<pw_metadata *>(
                pw_registry_bind(manager->registry, id, type, PW_VERSION_METADATA, 0));
            // Add listener for changes to node metadata
            spa_zero(manager->metadata_listener);
            pw_metadata_add_listener(manager->metadata, &manager->metadata_listener, &manager->metadata_events, manager);
        }
    }

    // Track links to know when streams have left the bridge sink
    if (strcmp(type, PW_TYPE_INTERFACE_Link) == 0) {
        const char *input_node = spa_dict_lookup(props, PW_KEY_LINK_INPUT_NODE);
        if (input_node)
            manager->link_input_nodes[id] = static_cast<uint32_t>(atoi(input_node));
        return;
    }

    // Check if object is a node
    if (strcmp(type, PW_TYPE_INTERFACE_Node) != 0)
        return;

    // Get node name and media class
    const char *node_name = spa_dict_lookup(props, PW_KEY_NODE_NAME);
    const char *node_media_class = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS);
    const char *node_media_role = spa_dict_lookup(props, PW_KEY_MEDIA_ROLE);

    if (!node_media_class)
        return;

    // Ignore system notification sounds, they are very short and can cause crackling or even a crash
    if (node_name && std::ranges::find(ignored_node_names, node_name) != ignored_node_names.end())
        return;

    // Other sinks are tracked by the device registry
    if (strcmp(node_media_class, "Audio/Sink") == 0 || strcmp(node_media_class, "Audio/Duplex") == 0) {
        if (node_name && strcmp(node_name, manager->capture_node_name) == 0)
            manager->bridge_node_id = id;
        return;
    }

    // Check if object is an audio output stream, but exclude system events and our virtual surround manager source.
    if (strcmp(node_media_class, "Stream/Output/Audio") != 0)
        return;
    if (node_media_role && strcmp(node_media_role, "Notification") == 0)
        return;
    if (node_name && strcmp(node_name, manager->playback_node_name) == 0) {
        manager->playback_node_id = id;
        return;
    }

    if (!manager->is_registry_listener_added || manager->node_bindings.contains(id))
        return;

    // Bind the node to read target.object, which the registry global does not include
    pw_proxy *proxy = static_cast<pw_proxy *>(pw_registry_bind(manager->registry, id, PW_TYPE_INTERFACE_Node, PW_VERSION_NODE, 0));
    if (!proxy) {
        qWarning("registry_event_global: Failed to bind node with ID %u", id);
        return;
    }

    NodeBinding *binding = new NodeBinding{manager, id, proxy, {}};
    spa_zero(binding->listener);
    pw_node_add_listener(reinterpret_cast<pw_node *>(binding->proxy), &binding->listener, &manager->node_events, binding);
    manager->node_bindings.insert(id, binding);

    qDebug("registry_event_global: Tracking output stream '%s' with ID %u", node_name ? node_name : "(null)", id);
}

void PipeWireManager::registry_event_global_remove(void *data, uint32_t id) {
    PipeWireManager *manager = static_cast<PipeWireManager *>(data);

    manager->metadata_targets.remove(id);
    manager->routed_node_ids.remove(id);
    manager->decided_streams.remove(id);
    manager->props_targets.remove(id);
    manager->stream_keys.remove(id);
    if (id == manager->bridge_node_id)
        manager->bridge_node_id = SPA_ID_INVALID;
    if (manager->link_input_nodes.remove(id))
        pw_thread_loop_signal(manager->thread_loop, false);

    auto binding = manager->node_bindings.find(id);
    if (binding != manager->node_bindings.end()) {
        manager->destroy_binding(binding.value());
        manager->node_bindings.erase(binding);
    }
}

void PipeWireManager::device_registry_event_global(void *data,
                                                   uint32_t id,
                                                   [[maybe_unused]] uint32_t permissions,
                                                   const char *type,
                                                   [[maybe_unused]] uint32_t version,
                                                   const struct spa_dict *props) {
    PipeWireManager *manager = static_cast<PipeWireManager *>(data);

    if (strcmp(type, PW_TYPE_INTERFACE_Node) != 0 || !props)
        return;

    const char *node_name = spa_dict_lookup(props, PW_KEY_NODE_NAME);
    const char *node_media_class = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS);
    if (!node_media_class)
        return;

    // Output streams are listed for the application filter, with the same exceptions as routing
    if (strcmp(node_media_class, "Stream/Output/Audio") == 0) {
        const char *node_media_role = spa_dict_lookup(props, PW_KEY_MEDIA_ROLE);
        if ((node_media_role && strcmp(node_media_role, "Notification") == 0) || manager->stream_bindings.contains(id))
            return;
        if (node_name && (strcmp(node_name, manager->playback_node_name) == 0 || std::ranges::find(ignored_node_names, node_name) != ignored_node_names.end()))
            return;

        // The registry global lacks the binary and media name, so bind the node for its full props
        pw_proxy *proxy = static_cast<pw_proxy *>(pw_registry_bind(manager->device_registry, id, PW_TYPE_INTERFACE_Node, PW_VERSION_NODE, 0));
        if (!proxy)
            return;
        NodeBinding *binding = new NodeBinding{manager, id, proxy, {}};
        spa_zero(binding->listener);
        pw_node_add_listener(reinterpret_cast<pw_node *>(binding->proxy), &binding->listener, &manager->stream_node_events, binding);
        manager->stream_bindings.insert(id, binding);
        return;
    }

    if (!node_name)
        return;
    if (strcmp(node_media_class, "Audio/Sink") != 0 && strcmp(node_media_class, "Audio/Duplex") != 0)
        return;
    // The bridge sink must never be an output, that would create a loop
    if (strcmp(node_name, manager->capture_node_name) == 0)
        return;

    const char *serial = spa_dict_lookup(props, PW_KEY_OBJECT_SERIAL);
    const char *description = spa_dict_lookup(props, PW_KEY_NODE_DESCRIPTION);
    manager->sinks[id] = SinkInfo{node_name, serial ? serial : "", description ? description : node_name};
    manager->notify_output_devices();
}

void PipeWireManager::device_registry_event_global_remove(void *data, uint32_t id) {
    PipeWireManager *manager = static_cast<PipeWireManager *>(data);
    if (manager->sinks.remove(id))
        manager->notify_output_devices();

    auto binding = manager->stream_bindings.find(id);
    if (binding != manager->stream_bindings.end()) {
        manager->destroy_binding(binding.value());
        manager->stream_bindings.erase(binding);
    }
    if (manager->streams.remove(id))
        manager->notify_streams();
}

PipeWireManager::StreamInfo PipeWireManager::read_stream_info(const struct spa_dict *props) {
    const auto lookup = [props](const char *key) -> string {
        const char *value = spa_dict_lookup(props, key);
        return value ? value : "";
    };

    StreamInfo stream{lookup(PW_KEY_APP_NAME), lookup(PW_KEY_APP_PROCESS_BINARY), lookup(PW_KEY_MEDIA_NAME)};
    if (stream.key.empty())
        stream.key = stream.binary;
    if (stream.key.empty())
        stream.key = lookup(PW_KEY_NODE_NAME);
    return stream;
}

bool PipeWireManager::is_app_excluded(const string &key) const {
    return app_list.contains(key) != app_allow_mode;
}

void PipeWireManager::on_stream_info(void *data, const struct pw_node_info *info) {
    NodeBinding *binding = static_cast<NodeBinding *>(data);
    PipeWireManager *manager = binding->manager;

    // State changes are frequent, only props matter here
    if (!info || !info->props || !(info->change_mask & PW_NODE_CHANGE_MASK_PROPS))
        return;

    const StreamInfo stream = read_stream_info(info->props);
    auto existing = manager->streams.constFind(binding->id);
    if (existing != manager->streams.cend() && existing.value() == stream)
        return;
    manager->streams[binding->id] = stream;
    manager->notify_streams();
}

void PipeWireManager::notify_streams() {
    QVariantList list;
    for (const StreamInfo &stream : std::as_const(streams))
        list.append(QVariantMap{{QStringLiteral("key"), QString::fromStdString(stream.key)},
                                {QStringLiteral("binary"), QString::fromStdString(stream.binary)},
                                {QStringLiteral("mediaName"), QString::fromStdString(stream.media_name)}});
    Q_EMIT streams_changed(list);
}

void PipeWireManager::request_streams() {
    if (!thread_loop)
        return;
    pw_thread_loop_lock(thread_loop);
    notify_streams();
    pw_thread_loop_unlock(thread_loop);
}

void PipeWireManager::set_app_filter(bool allow_mode, const QStringList &apps) {
    if (thread_loop)
        pw_thread_loop_lock(thread_loop);

    app_allow_mode = allow_mode;
    app_list.clear();
    for (const QString &app : apps)
        app_list.insert(app.toStdString());

    // Apply to streams that are already playing
    if (metadata && is_registry_listener_added) {
        for (const uint32_t id : std::as_const(decided_streams)) {
            const bool excluded = is_app_excluded(stream_keys.value(id));
            if (excluded && routed_node_ids.contains(id)) {
                routed_node_ids.remove(id);
                pw_metadata_set_property(metadata, id, PW_KEY_TARGET_OBJECT, "Spa:String:JSON", nullptr);
                qDebug("set_app_filter: Node %u released (application excluded)", id);
            } else if (!excluded && !routed_node_ids.contains(id) && stream_follows_default(id, props_targets.value(id))) {
                routed_node_ids.insert(id);
                pw_metadata_set_property(metadata, id, PW_KEY_TARGET_OBJECT, "Spa:String:JSON", capture_node_name);
                qDebug("set_app_filter: Node %u routed to sink '%s'", id, capture_node_name);
            }
        }
    }

    if (thread_loop)
        pw_thread_loop_unlock(thread_loop);
}

void PipeWireManager::notify_output_devices() {
    QList<SinkInfo> list = sinks.values();
    std::ranges::sort(list, {}, &SinkInfo::description);

    QStringList names, descriptions;
    for (const SinkInfo &sink : std::as_const(list)) {
        names.append(QString::fromStdString(sink.node_name));
        descriptions.append(QString::fromStdString(sink.description));
    }
    Q_EMIT output_devices_changed(names, descriptions);
}

void PipeWireManager::request_output_devices() {
    if (!thread_loop)
        return;
    pw_thread_loop_lock(thread_loop);
    notify_output_devices();
    pw_thread_loop_unlock(thread_loop);
}

void PipeWireManager::destroy_binding(NodeBinding *binding) {
    spa_hook_remove(&binding->listener);
    pw_proxy_destroy(binding->proxy);
    delete binding;
}

namespace {

// HRIR channels (left ear, right ear) used for one virtual speaker
struct Speaker {
    std::string_view name;
    int left;
    int right;
};

// HeSuVi 14-channel layout: separate responses for every speaker
constexpr std::array<Speaker, 8> hesuvi_14_channels = {{
    {"FL", 0, 1},
    {"FR", 8, 7},
    {"FC", 6, 13},
    {"LFE", 6, 13},
    {"RL", 4, 5},
    {"RR", 12, 11},
    {"SL", 2, 3},
    {"SR", 10, 9},
}};

// HeSuVi 7-channel layout: left side only, mirrored for the right side
constexpr std::array<Speaker, 8> hesuvi_7_channels = {{
    {"FL", 0, 1},
    {"FR", 1, 0},
    {"FC", 6, 6},
    {"LFE", 6, 6},
    {"RL", 4, 5},
    {"RR", 5, 4},
    {"SL", 2, 3},
    {"SR", 3, 2},
}};

// Input channel order of the virtual sink
constexpr std::array<std::string_view, 8> positions_7_1 = {"FL", "FR", "FC", "LFE", "RL", "RR", "SL", "SR"};
constexpr std::array<std::string_view, 6> positions_5_1 = {"FL", "FR", "FC", "LFE", "SL", "SR"};

//
// Returns the channel count from a WAV file's header, or 0 if it cannot be read.
//
uint16_t read_wav_channels(const string &path) {
    std::ifstream file(path, std::ios::binary);
    unsigned char header[12];
    if (!file.read(reinterpret_cast<char *>(header), 12) || memcmp(header, "RIFF", 4) != 0 || memcmp(header + 8, "WAVE", 4) != 0)
        return 0;

    // Skip chunks until the format chunk is found
    unsigned char chunk[8];
    while (file.read(reinterpret_cast<char *>(chunk), 8)) {
        const uint32_t size = chunk[4] | (chunk[5] << 8) | (chunk[6] << 16) | (static_cast<uint32_t>(chunk[7]) << 24);
        if (memcmp(chunk, "fmt ", 4) == 0) {
            unsigned char format[4];
            if (size < 16 || !file.read(reinterpret_cast<char *>(format), 4))
                return 0;
            return format[2] | (format[3] << 8);
        }
        // Chunks are padded to an even size
        file.seekg(size + (size & 1), std::ios::cur);
    }
    return 0;
}

//
// Returns the value as a quoted SPA JSON string.
//
string quote_json(const string &value) {
    string quoted = "\"";
    for (const char c : value) {
        if (c == '"' || c == '\\')
            quoted += '\\';
        quoted += c;
    }
    return quoted + "\"";
}

//
// Builds the filter graph: each input is convolved once per ear, then mixed to stereo.
//
string build_filter_graph(const string &hrir_wav_path, std::span<const std::string_view> positions, const std::array<Speaker, 8> &layout, int volume_boost) {
    const string filename = quote_json(hrir_wav_path);
    // std::format is locale independent, a decimal comma would break the config
    const string gain = std::format("{}", std::pow(10.0, volume_boost / 20.0));
    string nodes, links, inputs;
    int mixer_input = 1;

    for (const std::string_view position : positions) {
        const Speaker &speaker = *std::ranges::find(layout, position, &Speaker::name);
        const string name(position);
        const string mixer_port = std::to_string(mixer_input++);

        nodes += "{ type = builtin label = copy name = copy" + name + " }\n";
        nodes += "{ type = builtin label = convolver name = conv" + name + "_L config = { filename = " + filename + " channel = " + std::to_string(speaker.left) + " gain = " + gain + " } }\n";
        nodes += "{ type = builtin label = convolver name = conv" + name + "_R config = { filename = " + filename + " channel = " + std::to_string(speaker.right) + " gain = " + gain + " } }\n";

        links += "{ output = \"copy" + name + ":Out\" input = \"conv" + name + "_L:In\" }\n";
        links += "{ output = \"copy" + name + ":Out\" input = \"conv" + name + "_R:In\" }\n";
        links += "{ output = \"conv" + name + "_L:Out\" input = \"mixL:In " + mixer_port + "\" }\n";
        links += "{ output = \"conv" + name + "_R:Out\" input = \"mixR:In " + mixer_port + "\" }\n";

        inputs += " \"copy" + name + ":In\"";
    }

    nodes += "{ type = builtin label = mixer name = mixL }\n";
    nodes += "{ type = builtin label = mixer name = mixR }\n";

    return "{\nnodes = [\n" + nodes + "]\nlinks = [\n" + links + "]\ninputs = [" + inputs + " ]\noutputs = [ \"mixL:Out\" \"mixR:Out\" ]\n}";
}

} // namespace

bool PipeWireManager::create_virtual_surround_module(const string &hrir_wav_path, const string &channels, const string &output_device, int volume_boost) {
    if (!core) {
        qWarning("create_virtual_surround_module: Not connected to PipeWire");
        Q_EMIT error_occurred(i18nc("@info", "Failed to connect to the PipeWire audio service."));
        return false;
    }
    if (hrir_wav_path.empty()) {
        qWarning("create_virtual_surround_module: No HRIR file provided");
        return false;
    }

    // Pick the channel mapping matching the HRIR file
    const uint16_t wav_channels = read_wav_channels(hrir_wav_path);
    const std::array<Speaker, 8> *layout = nullptr;
    if (wav_channels == 14)
        layout = &hesuvi_14_channels;
    else if (wav_channels == 7)
        layout = &hesuvi_7_channels;
    else {
        qWarning("create_virtual_surround_module: Unsupported HRIR file with %u channels", wav_channels);
        Q_EMIT error_occurred(i18nc("@info", "Unsupported HRIR file. Only HeSuVi WAV files with 14 or 7 channels are supported."));
        return false;
    }

    std::span<const std::string_view> positions;
    if (channels == "7.1")
        positions = positions_7_1;
    else if (channels == "5.1")
        positions = positions_5_1;
    else {
        qWarning("create_virtual_surround_module: Invalid channels");
        Q_EMIT error_occurred(i18nc("@info", "Error creating virtual surround device. Invalid channels."));
        return false;
    }

    // Apps must see the new channel layout, so the bridge sink has to be recreated
    if (bridge && bridge_channels != channels) {
        disable_routing();
        remove_virtual_surround_module();
    }

    qInfo("create_virtual_surround_module: Creating module with %s channels, %d dB boost, output '%s' and %u-channel WAV file '%s'",
          channels.c_str(), volume_boost, output_device.empty() ? "default" : output_device.c_str(), wav_channels, hrir_wav_path.c_str());

    string sink_positions;
    for (const std::string_view position : positions)
        sink_positions += string(position) + " ";

    string args = "{\n";
    args += "node.description = \"Virtual Surround Manager\"\n";
    args += "media.name = \"Virtual Surround Manager\"\n";
    args += "filter.graph = " + build_filter_graph(hrir_wav_path, positions, *layout, volume_boost) + "\n";
    // Capture node records the bridge sink's monitor, never anything else
    args += "capture.props = { node.name = " + string(effect_capture_node_name) + " stream.capture.sink = true target.object = " + string(capture_node_name) + " node.dont-fallback = true node.passive = true state.restore-props = false audio.channels = " + std::to_string(positions.size()) + " audio.position = [ " + sink_positions + "] }\n";
    // Playback node sends the stereo result to the selected device, WirePlumber falls back to the default one if it is missing
    const string target = output_device.empty() ? "" : " target.object = " + quote_json(output_device);
    args += "playback.props = { node.name = " + string(playback_node_name) + target + " node.passive = true state.restore-props = false audio.channels = 2 audio.position = [ FL FR ] }\n";
    args += "}";

    pw_thread_loop_lock(thread_loop);

    // Only the effect graph is replaced, streams stay linked to the bridge sink
    if (module) {
        pw_impl_module_destroy(module);
        module = nullptr;
    }

    if (!bridge) {
        string bridge_positions;
        for (const std::string_view position : positions)
            bridge_positions += (bridge_positions.empty() ? "" : ",") + string(position);

        pw_properties *props = pw_properties_new(
            PW_KEY_FACTORY_NAME, "support.null-audio-sink",
            PW_KEY_NODE_NAME, capture_node_name,
            PW_KEY_NODE_DESCRIPTION, "Virtual Surround Manager",
            PW_KEY_MEDIA_CLASS, "Audio/Sink",
            "audio.position", bridge_positions.c_str(),
            "monitor.channel-volumes", "true",
            PW_KEY_NODE_VIRTUAL, "true",
            // Otherwise WirePlumber restores an old mute or volume, silencing virtual surround with no visible reason
            "state.restore-props", "false",
            nullptr);
        pw_properties_setf(props, PW_KEY_AUDIO_CHANNELS, "%zu", positions.size());

        bridge = static_cast<pw_proxy *>(pw_core_create_object(core, "adapter", PW_TYPE_INTERFACE_Node, PW_VERSION_NODE, &props->dict, 0));
        pw_properties_free(props);
        if (!bridge) {
            pw_thread_loop_unlock(thread_loop);
            qWarning("create_virtual_surround_module: Failed to create bridge sink");
            Q_EMIT error_occurred(i18nc("@info", "Error creating virtual surround device."));
            return false;
        }
        bridge_channels = channels;
    }

    // Actually load the module
    module = pw_context_load_module(
        context,
        "libpipewire-module-filter-chain",
        args.c_str(),
        nullptr);
    if (!module) {
        pw_thread_loop_unlock(thread_loop);
        qWarning("create_virtual_surround_module: Failed to load module into PipeWire context");
        Q_EMIT error_occurred(i18nc("@info", "Error creating virtual surround device."));
        return false;
    }

    pw_thread_loop_unlock(thread_loop);

    qInfo("create_virtual_surround_module: Successfully created module");

    return true;
}

void PipeWireManager::remove_virtual_surround_module() {
    if (!module && !bridge)
        return;

    pw_thread_loop_lock(thread_loop);
    if (module) {
        pw_impl_module_destroy(module);
        module = nullptr;
    }
    if (bridge) {
        pw_core_destroy(core, bridge);
        pw_proxy_destroy(bridge);
        bridge = nullptr;
        bridge_channels.clear();
    }
    pw_thread_loop_unlock(thread_loop);

    qInfo("Removed virtual surround module");
}

void PipeWireManager::enable_routing() {
    // Do nothing if registry listener already exists
    if (is_registry_listener_added || !core)
        return;

    pw_thread_loop_lock(thread_loop);

    if (registry)
        pw_proxy_destroy((pw_proxy *)registry);

    registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);

    spa_zero(registry_listener);
    // Route all new audio output streams to the filter chain, only active while the loop runs
    pw_registry_add_listener(registry, &registry_listener, &registry_events, this);

    is_registry_listener_added = true;

    pw_thread_loop_unlock(thread_loop);

    qInfo("Enabled routing");
}

bool PipeWireManager::bridge_has_input_links() const {
    if (bridge_node_id == SPA_ID_INVALID)
        return false;
    for (const uint32_t input_node : link_input_nodes)
        if (input_node == bridge_node_id)
            return true;
    return false;
}

void PipeWireManager::disable_routing() {
    // Do nothing if registry listener does not exist
    if (!is_registry_listener_added)
        return;

    pw_thread_loop_lock(thread_loop);

    // Stop routing decisions first, so our own target removals are not answered by re-routing
    is_registry_listener_added = false;

    // Iterate over all nodes with our node name set as target.object, then disconnect them from the filter chain
    for (uint32_t id : routed_node_ids) {
        if (metadata) {
            // Remove the target object property from the node
            pw_metadata_set_property(metadata, id, PW_KEY_TARGET_OBJECT, "Spa:String:JSON", nullptr);
            qDebug("disable_routing: Removed target.object property from node with ID %u", id);
        }
    }

    routed_node_ids.clear();
    decided_streams.clear();
    metadata_targets.clear();
    props_targets.clear();
    stream_keys.clear();

    for (auto it = node_bindings.begin(); it != node_bindings.end(); ++it)
        destroy_binding(it.value());
    node_bindings.clear();

    // Wait until WirePlumber has moved the streams away, removing the bridge sink while they are linked can stall them
    const bool had_links = bridge_has_input_links();
    timespec deadline;
    pw_thread_loop_get_time(thread_loop, &deadline, 1000 * SPA_NSEC_PER_MSEC);
    while (bridge_has_input_links()) {
        if (pw_thread_loop_timed_wait_full(thread_loop, &deadline) != 0) {
            qWarning("disable_routing: Streams did not leave the virtual sink in time");
            break;
        }
    }

    spa_hook_remove(&registry_listener);
    link_input_nodes.clear();
    bridge_node_id = SPA_ID_INVALID;

    pw_thread_loop_unlock(thread_loop);

    // WirePlumber updates its link state with a delay and pauses MPRIS players if it still sees them linked to a removed sink
    if (had_links)
        QThread::msleep(250);

    qDebug("Disabled routing");
}

PipeWireManager::PipeWireManager() {
    // Initialize PipeWire library
    pw_init(nullptr, nullptr);

    // Debug: Output current version of PipeWire library
    qInfo("Compiled with libpipewire %s\n"
          "Linked with libpipewire %s\n",
          pw_get_headers_version(), pw_get_library_version());

    // Create some initial stuff for PipeWire to work
    thread_loop = pw_thread_loop_new("main", nullptr);
    if (!thread_loop) {
        qWarning("Failed to create PipeWire thread loop");
        return;
    }

    pw_properties *props = pw_properties_new(nullptr, nullptr);
    pw_properties_set(props, PW_KEY_MEDIA_TYPE, "Audio");
    pw_properties_set(props, PW_KEY_MEDIA_ROLE, "Music");

    // Required for Flatpak, otherwise it cannot write PipeWire metadata! Also nice to have for native packaging
    pw_properties_set(props, PW_KEY_MEDIA_CATEGORY, "Manager");

    // Takes ownership of props
    context = pw_context_new(pw_thread_loop_get_loop(thread_loop), props, 0);
    if (!context) {
        qWarning("Failed to create PipeWire context");
        release();
        return;
    }

    // Always lock before touching loop objects from outside the thread, then unlock!
    pw_thread_loop_lock(thread_loop);

    core = pw_context_connect(context, nullptr, 0);
    if (!core) {
        pw_thread_loop_unlock(thread_loop);
        qWarning("Failed to connect to PipeWire daemon");
        release();
        return;
    }

    device_registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
    spa_zero(device_registry_listener);
    pw_registry_add_listener(device_registry, &device_registry_listener, &device_registry_events, this);

    if (pw_thread_loop_start(thread_loop) < 0) {
        pw_thread_loop_unlock(thread_loop);
        qWarning("Failed to start the thread loop");
        release();
        return;
    }

    pw_thread_loop_unlock(thread_loop);
}

void PipeWireManager::release() {
    if (thread_loop)
        pw_thread_loop_stop(thread_loop);
    for (NodeBinding *binding : std::as_const(stream_bindings))
        destroy_binding(binding);
    stream_bindings.clear();
    if (core) {
        pw_core_disconnect(core);
        core = nullptr;
        registry = nullptr;
        device_registry = nullptr;
        metadata = nullptr;
    }
    if (context) {
        pw_context_destroy(context);
        context = nullptr;
    }
    if (thread_loop) {
        pw_thread_loop_destroy(thread_loop);
        thread_loop = nullptr;
    }
}

PipeWireManager::~PipeWireManager() {
    disable_routing();
    remove_virtual_surround_module();
    release();
    pw_deinit();
}
