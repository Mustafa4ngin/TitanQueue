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
        std::string graph_name = "TaskGraph";
        std::string rankdir = "TB";
        bool show_weights = false;
        bool show_labels = true;
        std::string node_shape = "box";
        std::string node_style = "filled";
        std::string completed_color = "#90EE90";
        std::string failed_color = "#FF6B6B";
        std::string pending_color = "#87CEEB";
        std::string running_color = "#FFD700";
        std::string cancelled_color = "#D3D3D3";
    };

    explicit DotExporter(DotConfig config = {});

    std::string export_graph(const TaskGraph& graph) const;
    std::string export_graph_with_state(
        const TaskGraph& graph,
        const std::unordered_map<TaskId, TaskState>& states) const;
    std::string export_graph_with_timing(
        const TaskGraph& graph,
        const ExecutionMonitor& monitor) const;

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
    static std::string escape_json(const std::string& s);
};

} // namespace titanqueue
