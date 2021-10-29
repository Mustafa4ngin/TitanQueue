#include <titanqueue/exporter.hpp>
#include <iomanip>
#include <chrono>

namespace titanqueue {

// --- DotExporter ---

DotExporter::DotExporter() : config_() {}
DotExporter::DotExporter(DotConfig config) : config_(std::move(config)) {}

std::string DotExporter::export_graph(const TaskGraph& graph) const {
    std::ostringstream ss;
    ss << "digraph " << config_.graph_name << " {\n";
    ss << "  rankdir=" << config_.rankdir << ";\n";
    ss << "  node [shape=" << config_.node_shape;
    if (!config_.node_style.empty())
        ss << ", style=" << config_.node_style;
    ss << "];\n\n";

    for (TaskId id : graph.nodes()) {
        ss << "  n" << id << " [label=\"";
        if (config_.show_labels && !graph.node_label(id).empty())
            ss << graph.node_label(id);
        else
            ss << id;
        ss << "\"];\n";
    }

    ss << "\n";
    for (auto& edge : graph.edges()) {
        ss << "  n" << edge.from << " -> n" << edge.to;
        if (config_.show_weights) {
            ss << " [label=\"" << edge.weight << "\"]";
        }
        ss << ";\n";
    }

    ss << "}\n";
    return ss.str();
}

std::string DotExporter::export_graph_with_state(
    const TaskGraph& graph,
    const std::unordered_map<TaskId, TaskState>& states) const {
    std::ostringstream ss;
    ss << "digraph " << config_.graph_name << " {\n";
    ss << "  rankdir=" << config_.rankdir << ";\n";
    ss << "  node [shape=" << config_.node_shape
       << ", style=" << config_.node_style << "];\n\n";

    for (TaskId id : graph.nodes()) {
        ss << "  n" << id << " [label=\"";
        if (config_.show_labels && !graph.node_label(id).empty())
            ss << graph.node_label(id);
        else
            ss << id;
        ss << "\"";

        auto sit = states.find(id);
        if (sit != states.end()) {
            ss << ", fillcolor=\"" << state_color(sit->second) << "\"";
        }
        ss << "];\n";
    }

    ss << "\n";
    for (auto& edge : graph.edges()) {
        ss << "  n" << edge.from << " -> n" << edge.to << ";\n";
    }
    ss << "}\n";
    return ss.str();
}

std::string DotExporter::export_graph_with_timing(
    const TaskGraph& graph,
    const ExecutionMonitor& monitor) const {
    std::ostringstream ss;
    ss << "digraph " << config_.graph_name << " {\n";
    ss << "  rankdir=" << config_.rankdir << ";\n";
    ss << "  node [shape=" << config_.node_shape
       << ", style=" << config_.node_style << "];\n\n";

    for (TaskId id : graph.nodes()) {
        ss << "  n" << id << " [label=\"";
        try {
            auto& t = monitor.timing(id);
            auto ms = std::chrono::duration<double, std::milli>(
                t.exec_duration()).count();
            ss << t.name << "\\n" << std::fixed << std::setprecision(1) << ms << "ms";
            ss << "\", fillcolor=\"" << state_color(t.final_state) << "\"";
        } catch (...) {
            ss << graph.node_label(id) << "\"";
        }
        ss << "];\n";
    }

    ss << "\n";
    for (auto& edge : graph.edges()) {
        ss << "  n" << edge.from << " -> n" << edge.to << ";\n";
    }
    ss << "}\n";
    return ss.str();
}

std::string DotExporter::mermaid_export(const TaskGraph& graph) const {
    std::ostringstream ss;
    ss << "graph " << config_.rankdir << "\n";

    for (TaskId id : graph.nodes()) {
        ss << "    n" << id;
        const auto& label = graph.node_label(id);
        if (config_.show_labels && !label.empty()) {
            ss << "[\"" << label << "\"]";
        } else {
            ss << "[\"" << id << "\"]";
        }
        ss << "\n";
    }

    for (auto& edge : graph.edges()) {
        ss << "    n" << edge.from << " --> n" << edge.to;
        if (config_.show_weights && edge.weight != 1.0) {
            ss << " -- \"" << edge.weight << "\"";
        }
        ss << "\n";
    }

    return ss.str();
}

std::string DotExporter::mermaid_export_with_state(
    const TaskGraph& graph,
    const std::unordered_map<TaskId, TaskState>& states) const {
    std::ostringstream ss;
    ss << "graph " << config_.rankdir << "\n";

    for (TaskId id : graph.nodes()) {
        ss << "    n" << id;
        const auto& label = graph.node_label(id);
        if (config_.show_labels && !label.empty()) {
            ss << "[\"" << label << "\"]";
        } else {
            ss << "[\"" << id << "\"]";
        }
        ss << "\n";

        // Add style class based on state
        auto sit = states.find(id);
        if (sit != states.end()) {
            ss << "    style n" << id << " fill:";
            ss << state_color(sit->second) << "\n";
        }
    }

    for (auto& edge : graph.edges()) {
        ss << "    n" << edge.from << " --> n" << edge.to << "\n";
    }

    return ss.str();
}

void DotExporter::set_config(DotConfig config) {
    config_ = std::move(config);
}

std::string DotExporter::state_color(TaskState state) const {
    switch (state) {
        case TaskState::Completed: return config_.completed_color;
        case TaskState::Failed:    return config_.failed_color;
        case TaskState::Running:   return config_.running_color;
        case TaskState::Cancelled: return config_.cancelled_color;
        default:                   return config_.pending_color;
    }
}

// --- JsonExporter ---

std::string JsonExporter::export_graph(const TaskGraph& graph) const {
    std::ostringstream ss;
    ss << "{\n  \"nodes\": [\n";

    auto nodes = graph.nodes();
    for (size_t i = 0; i < nodes.size(); ++i) {
        ss << "    {\"id\": " << nodes[i]
           << ", \"label\": \"" << escape_json(graph.node_label(nodes[i])) << "\"}";
        if (i + 1 < nodes.size()) ss << ",";
        ss << "\n";
    }

    ss << "  ],\n  \"edges\": [\n";
    auto edges = graph.edges();
    for (size_t i = 0; i < edges.size(); ++i) {
        ss << "    {\"from\": " << edges[i].from
           << ", \"to\": " << edges[i].to
           << ", \"weight\": " << edges[i].weight << "}";
        if (i + 1 < edges.size()) ss << ",";
        ss << "\n";
    }

    ss << "  ]\n}";
    return ss.str();
}

std::string JsonExporter::export_graph_with_state(
    const TaskGraph& graph,
    const std::unordered_map<TaskId, TaskState>& states) const {
    std::ostringstream ss;
    ss << "{\n  \"nodes\": [\n";

    auto nodes = graph.nodes();
    for (size_t i = 0; i < nodes.size(); ++i) {
        ss << "    {\"id\": " << nodes[i]
           << ", \"label\": \"" << escape_json(graph.node_label(nodes[i])) << "\"";
        auto sit = states.find(nodes[i]);
        if (sit != states.end()) {
            ss << ", \"state\": \"" << task_state_str(sit->second) << "\"";
        }
        ss << "}";
        if (i + 1 < nodes.size()) ss << ",";
        ss << "\n";
    }

    ss << "  ],\n  \"edges\": [\n";
    auto edges = graph.edges();
    for (size_t i = 0; i < edges.size(); ++i) {
        ss << "    {\"from\": " << edges[i].from
           << ", \"to\": " << edges[i].to << "}";
        if (i + 1 < edges.size()) ss << ",";
        ss << "\n";
    }

    ss << "  ]\n}";
    return ss.str();
}

std::string JsonExporter::export_monitor_summary(
    const ExecutionMonitor& monitor) const {
    auto s = monitor.summary();
    std::ostringstream ss;
    ss << "{\n";
    ss << "  \"total_tasks\": " << s.total_tasks << ",\n";
    ss << "  \"completed\": " << s.completed << ",\n";
    ss << "  \"failed\": " << s.failed << ",\n";
    ss << "  \"cancelled\": " << s.cancelled << ",\n";
    ss << std::fixed << std::setprecision(2);
    ss << "  \"makespan_ms\": " << s.makespan_ms << ",\n";
    ss << "  \"total_execution_ms\": " << s.total_execution_ms << ",\n";
    ss << "  \"avg_execution_ms\": " << s.avg_execution_ms << ",\n";
    ss << "  \"max_execution_ms\": " << s.max_execution_ms << ",\n";
    ss << "  \"min_execution_ms\": " << s.min_execution_ms << ",\n";
    ss << "  \"parallelism_factor\": " << s.parallelism_factor << "\n";
    ss << "}";
    return ss.str();
}

std::string JsonExporter::export_gantt(const ExecutionMonitor& monitor) const {
    auto entries = monitor.gantt_data();
    std::ostringstream ss;
    ss << "[\n";
    for (size_t i = 0; i < entries.size(); ++i) {
        ss << "  {\"id\": " << entries[i].id
           << ", \"name\": \"" << escape_json(entries[i].name) << "\""
           << ", \"start_ms\": " << std::fixed << std::setprecision(2)
           << entries[i].start_offset_ms
           << ", \"duration_ms\": " << entries[i].duration_ms
           << ", \"state\": \"" << task_state_str(entries[i].state) << "\"}";
        if (i + 1 < entries.size()) ss << ",";
        ss << "\n";
    }
    ss << "]";
    return ss.str();
}

std::string JsonExporter::export_timings(const ExecutionMonitor& monitor) const {
    auto timings = monitor.all_timings();
    std::ostringstream ss;
    ss << "[\n";
    for (size_t i = 0; i < timings.size(); ++i) {
        auto& t = timings[i];
        double exec_ms = std::chrono::duration<double, std::milli>(t.exec_duration()).count();
        double wait_ms = std::chrono::duration<double, std::milli>(t.wait_duration()).count();
        ss << "  {\"id\": " << t.id
           << ", \"name\": \"" << escape_json(t.name) << "\""
           << ", \"state\": \"" << task_state_str(t.final_state) << "\""
           << std::fixed << std::setprecision(2)
           << ", \"exec_ms\": " << exec_ms
           << ", \"wait_ms\": " << wait_ms << "}";
        if (i + 1 < timings.size()) ss << ",";
        ss << "\n";
    }
    ss << "]";
    return ss.str();
}

std::string JsonExporter::escape_json(const std::string& s) {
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

} // namespace titanqueue
