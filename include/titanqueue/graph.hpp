#pragma once
#include "common.hpp"
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <set>
#include <queue>
#include <algorithm>
#include <functional>

namespace titanqueue {

struct EdgeInfo {
    TaskId from;
    TaskId to;
    double weight = 1.0;
};

class TaskGraph {
public:
    TaskGraph() = default;

    TaskId add_node(const std::string& label = "");
    TaskId add_node_with_id(TaskId id, const std::string& label = "");
    void remove_node(TaskId id);
    bool has_node(TaskId id) const;
    size_t node_count() const;
    std::vector<TaskId> nodes() const;
    const std::string& node_label(TaskId id) const;
    void set_node_label(TaskId id, const std::string& label);

    void add_edge(TaskId from, TaskId to, double weight = 1.0);
    void remove_edge(TaskId from, TaskId to);
    bool has_edge(TaskId from, TaskId to) const;
    size_t edge_count() const;
    std::vector<EdgeInfo> edges() const;
    double edge_weight(TaskId from, TaskId to) const;
    void set_edge_weight(TaskId from, TaskId to, double w);

    std::vector<TaskId> successors(TaskId id) const;
    std::vector<TaskId> predecessors(TaskId id) const;
    // Zero-allocation accessors returning const references to internal sets
    const std::unordered_map<TaskId, double>& successors_raw(TaskId id) const;
    const std::unordered_set<TaskId>& incoming_set(TaskId id) const;
    size_t in_degree(TaskId id) const;
    size_t out_degree(TaskId id) const;
    std::vector<TaskId> roots() const;
    std::vector<TaskId> leaves() const;

    std::vector<TaskId> topological_sort() const;
    std::vector<std::vector<TaskId>> topological_levels() const;
    bool has_cycle() const;
    std::vector<TaskId> find_cycle() const;
    std::vector<std::vector<TaskId>> strongly_connected_components() const;

    std::vector<TaskId> critical_path(
        const std::unordered_map<TaskId, double>& weights) const;
    double critical_path_length(
        const std::unordered_map<TaskId, double>& weights) const;

    TaskGraph transitive_reduction() const;
    TaskGraph transitive_closure() const;

    std::vector<TaskId> ancestors(TaskId id) const;
    std::vector<TaskId> descendants(TaskId id) const;
    bool is_ancestor(TaskId ancestor, TaskId descendant) const;

    TaskGraph subgraph(const std::vector<TaskId>& node_ids) const;
    void merge(const TaskGraph& other);

    void set_node_weight(TaskId id, double w);
    double node_weight(TaskId id) const;
    bool is_dag() const;
    size_t depth() const;

private:
    struct NodeData {
        std::string label;
        double weight = 1.0;
        std::unordered_map<TaskId, double> outgoing;
        std::unordered_set<TaskId> incoming;
    };

    void ensure_node(TaskId id) const;

    std::unordered_map<TaskId, NodeData> nodes_;
    IdGenerator id_gen_;
};

} // namespace titanqueue
