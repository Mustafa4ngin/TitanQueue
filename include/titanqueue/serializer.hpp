#pragma once
#include "common.hpp"
#include "graph.hpp"
#include "monitor.hpp"
#include "histogram.hpp"
#include <string>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace titanqueue {

/// Serializes task graph state and execution data to JSON for
/// persistence, debugging, or inter-process communication.
class StateSerializer {
public:
    StateSerializer() = default;

    /// Serialize the graph structure to JSON.
    std::string serialize_graph(const TaskGraph& graph) const;

    /// Serialize task states to JSON.
    std::string serialize_task_states(
        const std::unordered_map<TaskId, TaskState>& states) const;

    /// Serialize execution monitor summary to JSON.
    std::string serialize_summary(const ExecutionMonitor::Summary& summary) const;

    /// Serialize histogram data to JSON.
    std::string serialize_histogram(const Histogram& hist) const;

    /// Serialize a complete execution snapshot (graph + states + timing).
    std::string serialize_snapshot(
        const TaskGraph& graph,
        const std::unordered_map<TaskId, TaskState>& states,
        const ExecutionMonitor& monitor) const;

    /// Pretty-print JSON (add indentation).
    static std::string prettify(const std::string& json, int indent = 2);

private:
    static std::string escape(const std::string& s);
};

/// Deserializes task graph from JSON.
class StateDeserializer {
public:
    StateDeserializer() = default;

    /// Parse a simple JSON key-value string and return the graph structure.
    /// Supports the format produced by StateSerializer::serialize_graph.
    struct ParsedGraph {
        std::vector<std::pair<TaskId, std::string>> nodes; // id, label
        std::vector<std::pair<TaskId, TaskId>> edges;       // from, to
    };

    ParsedGraph parse_graph(const std::string& json) const;

    /// Reconstruct a TaskGraph from parsed data.
    TaskGraph build_graph(const ParsedGraph& parsed) const;
};

} // namespace titanqueue
