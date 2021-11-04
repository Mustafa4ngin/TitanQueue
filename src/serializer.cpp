#include <titanqueue/serializer.hpp>
#include <iomanip>
#include <regex>

namespace titanqueue {

std::string StateSerializer::escape(const std::string& s) {
    std::string result;
    result.reserve(s.size() + s.size() / 8);
    for (char c : s) {
        switch (c) {
            case '"':  result += "\\\""; break;
            case '\\': result += "\\\\"; break;
            case '\n': result += "\\n"; break;
            case '\t': result += "\\t"; break;
            case '\r': result += "\\r"; break;
            default:   result += c; break;
        }
    }
    return result;
}

std::string StateSerializer::serialize_graph(const TaskGraph& graph) const {
    std::ostringstream ss;
    ss << "{\"nodes\":[";

    auto nodes = graph.nodes();
    for (size_t i = 0; i < nodes.size(); ++i) {
        ss << "{\"id\":" << nodes[i]
           << ",\"label\":\"" << escape(graph.node_label(nodes[i])) << "\""
           << ",\"weight\":" << graph.node_weight(nodes[i]) << "}";
        if (i + 1 < nodes.size()) ss << ",";
    }

    ss << "],\"edges\":[";
    auto edges = graph.edges();
    for (size_t i = 0; i < edges.size(); ++i) {
        ss << "{\"from\":" << edges[i].from
           << ",\"to\":" << edges[i].to
           << ",\"weight\":" << edges[i].weight << "}";
        if (i + 1 < edges.size()) ss << ",";
    }
    ss << "]}";
    return ss.str();
}

std::string StateSerializer::serialize_task_states(
    const std::unordered_map<TaskId, TaskState>& states) const {
    std::ostringstream ss;
    ss << "{\"states\":[";
    size_t i = 0;
    for (auto& [id, state] : states) {
        ss << "{\"id\":" << id
           << ",\"state\":\"" << task_state_str(state) << "\"}";
        if (++i < states.size()) ss << ",";
    }
    ss << "]}";
    return ss.str();
}

std::string StateSerializer::serialize_summary(
    const ExecutionMonitor::Summary& s) const {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(3);
    ss << "{\"total_tasks\":" << s.total_tasks
       << ",\"completed\":" << s.completed
       << ",\"failed\":" << s.failed
       << ",\"cancelled\":" << s.cancelled
       << ",\"makespan_ms\":" << s.makespan_ms
       << ",\"total_execution_ms\":" << s.total_execution_ms
       << ",\"avg_execution_ms\":" << s.avg_execution_ms
       << ",\"max_execution_ms\":" << s.max_execution_ms
       << ",\"min_execution_ms\":" << s.min_execution_ms
       << ",\"parallelism_factor\":" << s.parallelism_factor
       << "}";
    return ss.str();
}

std::string StateSerializer::serialize_histogram(const Histogram& hist) const {
    auto bounds = hist.boundaries();
    auto counts = hist.counts();
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(3);
    ss << "{\"total\":" << hist.total_count()
       << ",\"sum\":" << hist.sum()
       << ",\"min\":" << hist.min()
       << ",\"max\":" << hist.max()
       << ",\"mean\":" << hist.mean()
       << ",\"p50\":" << hist.p50()
       << ",\"p90\":" << hist.p90()
       << ",\"p95\":" << hist.p95()
       << ",\"p99\":" << hist.p99()
       << ",\"stddev\":" << hist.stddev()
       << ",\"buckets\":[";

    for (size_t i = 0; i < counts.size(); ++i) {
        ss << counts[i];
        if (i + 1 < counts.size()) ss << ",";
    }
    ss << "],\"boundaries\":[";
    for (size_t i = 0; i < bounds.size(); ++i) {
        ss << bounds[i];
        if (i + 1 < bounds.size()) ss << ",";
    }
    ss << "]}";
    return ss.str();
}

std::string StateSerializer::serialize_snapshot(
    const TaskGraph& graph,
    const std::unordered_map<TaskId, TaskState>& states,
    const ExecutionMonitor& monitor) const {
    auto summary = monitor.summary();
    std::ostringstream ss;
    ss << "{\"graph\":" << serialize_graph(graph)
       << ",\"states\":" << serialize_task_states(states)
       << ",\"summary\":" << serialize_summary(summary)
       << "}";
    return ss.str();
}

std::string StateSerializer::prettify(const std::string& json, int indent) {
    std::string result;
    result.reserve(json.size() * 2);
    int level = 0;
    bool in_string = false;
    std::string indent_str(indent, ' ');

    // Pre-compute indent strings for common levels to avoid repeated concatenation
    constexpr int kMaxCachedLevel = 16;
    std::vector<std::string> indent_cache(kMaxCachedLevel);
    for (int i = 0; i < kMaxCachedLevel; ++i) {
        indent_cache[i].reserve(i * indent);
        for (int j = 0; j < i; ++j) indent_cache[i] += indent_str;
    }

    auto append_indent = [&](int lvl) {
        if (lvl < kMaxCachedLevel) {
            result += indent_cache[lvl];
        } else {
            for (int j = 0; j < lvl; ++j) result += indent_str;
        }
    };

    for (size_t i = 0; i < json.size(); ++i) {
        char c = json[i];

        if (c == '"' && (i == 0 || json[i - 1] != '\\')) {
            in_string = !in_string;
            result += c;
            continue;
        }

        if (in_string) {
            result += c;
            continue;
        }

        switch (c) {
            case '{':
            case '[':
                result += c;
                result += '\n';
                level++;
                append_indent(level);
                break;
            case '}':
            case ']':
                result += '\n';
                level--;
                append_indent(level);
                result += c;
                break;
            case ',':
                result += c;
                result += '\n';
                append_indent(level);
                break;
            case ':':
                result += ": ";
                break;
            default:
                result += c;
                break;
        }
    }
    return result;
}

// --- StateDeserializer ---

StateDeserializer::ParsedGraph StateDeserializer::parse_graph(
    const std::string& json) const {
    ParsedGraph result;

    // Simple JSON parser for the format: {"nodes":[{"id":N,"label":"X"},...], "edges":[...]}
    // Find nodes array
    auto extract_int = [](const std::string& s, const std::string& key, size_t start) -> int64_t {
        auto pos = s.find("\"" + key + "\":", start);
        if (pos == std::string::npos) return -1;
        pos += key.size() + 3;
        while (pos < s.size() && s[pos] == ' ') pos++;
        std::string num;
        while (pos < s.size() && (std::isdigit(s[pos]) || s[pos] == '-')) {
            num += s[pos++];
        }
        return num.empty() ? -1 : std::stoll(num);
    };

    auto extract_string = [](const std::string& s, const std::string& key, size_t start) -> std::string {
        auto pos = s.find("\"" + key + "\":\"", start);
        if (pos == std::string::npos) return "";
        pos += key.size() + 4;
        std::string val;
        while (pos < s.size() && s[pos] != '"') {
            if (s[pos] == '\\' && pos + 1 < s.size()) {
                pos++;
            }
            val += s[pos++];
        }
        return val;
    };

    // Parse nodes
    size_t nodes_start = json.find("\"nodes\"");
    if (nodes_start != std::string::npos) {
        size_t pos = json.find('[', nodes_start);
        size_t end = json.find(']', pos);
        if (pos != std::string::npos && end != std::string::npos) {
            std::string nodes_str = json.substr(pos, end - pos + 1);
            size_t obj_start = 0;
            while ((obj_start = nodes_str.find('{', obj_start)) != std::string::npos) {
                size_t obj_end = nodes_str.find('}', obj_start);
                if (obj_end == std::string::npos) break;
                std::string obj = nodes_str.substr(obj_start, obj_end - obj_start + 1);

                auto id = extract_int(obj, "id", 0);
                auto label = extract_string(obj, "label", 0);
                if (id >= 0) {
                    result.nodes.emplace_back(static_cast<TaskId>(id), label);
                }
                obj_start = obj_end + 1;
            }
        }
    }

    // Parse edges
    size_t edges_start = json.find("\"edges\"");
    if (edges_start != std::string::npos) {
        size_t pos = json.find('[', edges_start);
        size_t end = json.find(']', pos);
        if (pos != std::string::npos && end != std::string::npos) {
            std::string edges_str = json.substr(pos, end - pos + 1);
            size_t obj_start = 0;
            while ((obj_start = edges_str.find('{', obj_start)) != std::string::npos) {
                size_t obj_end = edges_str.find('}', obj_start);
                if (obj_end == std::string::npos) break;
                std::string obj = edges_str.substr(obj_start, obj_end - obj_start + 1);

                auto from = extract_int(obj, "from", 0);
                auto to = extract_int(obj, "to", 0);
                if (from >= 0 && to >= 0) {
                    result.edges.emplace_back(
                        static_cast<TaskId>(from), static_cast<TaskId>(to));
                }
                obj_start = obj_end + 1;
            }
        }
    }

    return result;
}

TaskGraph StateDeserializer::build_graph(const ParsedGraph& parsed) const {
    TaskGraph g;
    for (auto& [id, label] : parsed.nodes) {
        g.add_node_with_id(id, label);
    }
    for (auto& [from, to] : parsed.edges) {
        g.add_edge(from, to);
    }
    return g;
}

} // namespace titanqueue
