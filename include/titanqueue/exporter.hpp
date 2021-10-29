#pragma once
#include "common.hpp"
#include "graph.hpp"
#include "monitor.hpp"
#include <string>
#include <sstream>
#include <unordered_map>
#include <functional>

namespace titanqueue {

class DotExporter {
public:
    struct DotConfig {
        std::string graph_name;
        std::string rankdir;
        bool show_weights;
        bool show_labels;
        std::string node_shape;
        std::string node_style;
        std::string completed_color;
        std::string failed_color;
        std::string pending_color;
        std::string running_color;
        std::string cancelled_color;
        DotConfig()
            : graph_name("TaskGraph"), rankdir("TB"), show_weights(false),
              show_labels(true), node_shape("box"), node_style("filled"),
              completed_color("#90EE90"), failed_color("#FF6B6B"),
              pending_color("#87CEEB"), running_color("#FFD700"),
              cancelled_color("#D3D3D3") {}
    };

    DotExporter();
    explicit DotExporter(DotConfig config);

    std::string export_graph(const TaskGraph& graph) const;
    std::string export_graph_with_state(
        const TaskGraph& graph,
        const std::unordered_map<TaskId, TaskState>& states) const;
    std::string export_graph_with_timing(
        const TaskGraph& graph,
        const ExecutionMonitor& monitor) const;

    /// Export graph as Mermaid diagram syntax for GitHub rendering.
    std::string mermaid_export(const TaskGraph& graph) const;

    /// Export graph with state as Mermaid diagram.
    std::string mermaid_export_with_state(
        const TaskGraph& graph,
        const std::unordered_map<TaskId, TaskState>& states) const;

    void set_config(DotConfig config);
    const DotConfig& config() const { return config_; }

private:
    std::string state_color(TaskState state) const;
    DotConfig config_;
};

class JsonExporter {
public:
    std::string export_graph(const TaskGraph& graph) const;
    std::string export_graph_with_state(
        const TaskGraph& graph,
        const std::unordered_map<TaskId, TaskState>& states) const;
    std::string export_monitor_summary(const ExecutionMonitor& monitor) const;
    std::string export_gantt(const ExecutionMonitor& monitor) const;

private:
    std::string export_timings(const ExecutionMonitor& monitor) const;

    static std::string escape_json(const std::string& s);
};

} // namespace titanqueue
