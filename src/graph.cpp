#include <titanqueue/graph.hpp>
#include <stack>
#include <limits>
#include <cassert>

namespace titanqueue {

void TaskGraph::ensure_node(TaskId id) const {
    if (nodes_.find(id) == nodes_.end())
        throw TaskNotFoundError(id);
}

TaskId TaskGraph::add_node(const std::string& label) {
    TaskId id = id_gen_.next();
    nodes_[id].label = label;
    return id;
}

TaskId TaskGraph::add_node_with_id(TaskId id, const std::string& label) {
    if (nodes_.find(id) != nodes_.end())
        throw TitanError("Node already exists: " + std::to_string(id));
    nodes_[id].label = label;
    return id;
}

void TaskGraph::remove_node(TaskId id) {
    ensure_node(id);
    for (auto& [succ_id, w] : nodes_[id].outgoing) {
        nodes_[succ_id].incoming.erase(id);
    }
    for (auto pred_id : nodes_[id].incoming) {
        nodes_[pred_id].outgoing.erase(id);
    }
    nodes_.erase(id);
}

bool TaskGraph::has_node(TaskId id) const {
    return nodes_.find(id) != nodes_.end();
}

size_t TaskGraph::node_count() const { return nodes_.size(); }

std::vector<TaskId> TaskGraph::nodes() const {
    std::vector<TaskId> result;
    result.reserve(nodes_.size());
    for (auto& [id, _] : nodes_) result.push_back(id);
    std::sort(result.begin(), result.end());
    return result;
}

const std::string& TaskGraph::node_label(TaskId id) const {
    ensure_node(id);
    return nodes_.at(id).label;
}

void TaskGraph::set_node_label(TaskId id, const std::string& label) {
    ensure_node(id);
    nodes_[id].label = label;
}

void TaskGraph::add_edge(TaskId from, TaskId to, double weight) {
    ensure_node(from);
    ensure_node(to);
    if (from == to)
        throw CycleError(std::to_string(from) + " -> " + std::to_string(from));
    if (nodes_[from].outgoing.count(to))
        throw DuplicateEdgeError(from, to);
    nodes_[from].outgoing[to] = weight;
    nodes_[to].incoming.insert(from);
}

void TaskGraph::remove_edge(TaskId from, TaskId to) {
    ensure_node(from);
    ensure_node(to);
    nodes_[from].outgoing.erase(to);
    nodes_[to].incoming.erase(from);
}

bool TaskGraph::has_edge(TaskId from, TaskId to) const {
    auto it = nodes_.find(from);
    if (it == nodes_.end()) return false;
    return it->second.outgoing.count(to) > 0;
}

size_t TaskGraph::edge_count() const {
    size_t count = 0;
    for (auto& [_, data] : nodes_) count += data.outgoing.size();
    return count;
}

std::vector<EdgeInfo> TaskGraph::edges() const {
    std::vector<EdgeInfo> result;
    for (auto& [from, data] : nodes_) {
        for (auto& [to, w] : data.outgoing) {
            result.push_back({from, to, w});
        }
    }
    return result;
}

double TaskGraph::edge_weight(TaskId from, TaskId to) const {
    ensure_node(from);
    auto it = nodes_.at(from).outgoing.find(to);
    if (it == nodes_.at(from).outgoing.end())
        throw TitanError("No edge: " + std::to_string(from) + " -> " + std::to_string(to));
    return it->second;
}

void TaskGraph::set_edge_weight(TaskId from, TaskId to, double w) {
    ensure_node(from);
    auto it = nodes_[from].outgoing.find(to);
    if (it == nodes_[from].outgoing.end())
        throw TitanError("No edge: " + std::to_string(from) + " -> " + std::to_string(to));
    it->second = w;
}

std::vector<TaskId> TaskGraph::successors(TaskId id) const {
    ensure_node(id);
    std::vector<TaskId> result;
    for (auto& [succ, _] : nodes_.at(id).outgoing)
        result.push_back(succ);
    std::sort(result.begin(), result.end());
    return result;
}

std::vector<TaskId> TaskGraph::predecessors(TaskId id) const {
    ensure_node(id);
    std::vector<TaskId> result(nodes_.at(id).incoming.begin(),
                               nodes_.at(id).incoming.end());
    std::sort(result.begin(), result.end());
    return result;
}

const std::unordered_map<TaskId, double>& TaskGraph::successors_raw(TaskId id) const {
    ensure_node(id);
    return nodes_.at(id).outgoing;
}

const std::unordered_set<TaskId>& TaskGraph::incoming_set(TaskId id) const {
    ensure_node(id);
    return nodes_.at(id).incoming;
}

size_t TaskGraph::in_degree(TaskId id) const {
    ensure_node(id);
    return nodes_.at(id).incoming.size();
}

size_t TaskGraph::out_degree(TaskId id) const {
    ensure_node(id);
    return nodes_.at(id).outgoing.size();
}

std::vector<TaskId> TaskGraph::roots() const {
    std::vector<TaskId> result;
    for (auto& [id, data] : nodes_) {
        if (data.incoming.empty()) result.push_back(id);
    }
    std::sort(result.begin(), result.end());
    return result;
}

std::vector<TaskId> TaskGraph::leaves() const {
    std::vector<TaskId> result;
    for (auto& [id, data] : nodes_) {
        if (data.outgoing.empty()) result.push_back(id);
    }
    std::sort(result.begin(), result.end());
    return result;
}

// Kahn's algorithm — cycle detected inline (no redundant has_cycle() DFS)
std::vector<TaskId> TaskGraph::topological_sort() const {
    std::unordered_map<TaskId, size_t> in_deg;
    for (auto& [id, data] : nodes_) {
        if (in_deg.find(id) == in_deg.end()) in_deg[id] = 0;
        for (auto& [succ, _] : data.outgoing) {
            in_deg[succ]++;
        }
    }

    std::priority_queue<TaskId, std::vector<TaskId>, std::greater<TaskId>> pq;
    for (auto& [id, deg] : in_deg) {
        if (deg == 0) pq.push(id);
    }

    std::vector<TaskId> order;
    order.reserve(nodes_.size());

    while (!pq.empty()) {
        TaskId u = pq.top();
        pq.pop();
        order.push_back(u);

        auto it = nodes_.find(u);
        if (it == nodes_.end()) continue;
        for (auto& [v, _] : it->second.outgoing) {
            if (--in_deg[v] == 0) pq.push(v);
        }
    }

    if (order.size() != nodes_.size()) {
        throw CycleError("graph contains a cycle");
    }

    return order;
}

std::vector<std::vector<TaskId>> TaskGraph::topological_levels() const {
    std::unordered_map<TaskId, size_t> in_deg;
    for (auto& [id, data] : nodes_) {
        if (in_deg.find(id) == in_deg.end()) in_deg[id] = 0;
        for (auto& [succ, _] : data.outgoing) {
            in_deg[succ]++;
        }
    }

    std::vector<TaskId> current_level;
    for (auto& [id, deg] : in_deg) {
        if (deg == 0) current_level.push_back(id);
    }
    std::sort(current_level.begin(), current_level.end());

    std::vector<std::vector<TaskId>> levels;
    while (!current_level.empty()) {
        levels.push_back(current_level);
        std::vector<TaskId> next_level;
        for (TaskId u : current_level) {
            auto it = nodes_.find(u);
            if (it == nodes_.end()) continue;
            for (auto& [v, _] : it->second.outgoing) {
                if (--in_deg[v] == 0) next_level.push_back(v);
            }
        }
        std::sort(next_level.begin(), next_level.end());
        current_level = std::move(next_level);
    }

    // Inline cycle detection: count total nodes across all levels
    size_t total = 0;
    for (auto& lvl : levels) total += lvl.size();
    if (total != nodes_.size()) {
        throw CycleError("graph contains a cycle");
    }

    return levels;
}

bool TaskGraph::has_cycle() const {
    return !find_cycle().empty();
}

// DFS-based cycle detection with white-gray-black coloring
std::vector<TaskId> TaskGraph::find_cycle() const {
    enum Color { WHITE, GRAY, BLACK };
    std::unordered_map<TaskId, Color> color;
    std::unordered_map<TaskId, TaskId> parent;
    for (auto& [id, _] : nodes_) color[id] = WHITE;

    std::vector<TaskId> cycle;

    std::function<bool(TaskId)> dfs = [&](TaskId u) -> bool {
        color[u] = GRAY;
        auto it = nodes_.find(u);
        if (it != nodes_.end()) {
            for (auto& [v, _] : it->second.outgoing) {
                if (color[v] == GRAY) {
                    // Found cycle: trace back from u to v
                    cycle.push_back(v);
                    TaskId cur = u;
                    while (cur != v) {
                        cycle.push_back(cur);
                        cur = parent[cur];
                    }
                    cycle.push_back(v);
                    std::reverse(cycle.begin(), cycle.end());
                    return true;
                }
                if (color[v] == WHITE) {
                    parent[v] = u;
                    if (dfs(v)) return true;
                }
            }
        }
        color[u] = BLACK;
        return false;
    };

    std::vector<TaskId> sorted_nodes;
    for (auto& [id, _] : nodes_) sorted_nodes.push_back(id);
    std::sort(sorted_nodes.begin(), sorted_nodes.end());

    for (TaskId id : sorted_nodes) {
        if (color[id] == WHITE) {
            if (dfs(id)) return cycle;
        }
    }
    return {};
}

// Tarjan's SCC
std::vector<std::vector<TaskId>> TaskGraph::strongly_connected_components() const {
    std::unordered_map<TaskId, int> index_map, lowlink;
    std::unordered_map<TaskId, bool> on_stack;
    std::stack<TaskId> stack;
    int idx = 0;
    std::vector<std::vector<TaskId>> result;

    std::function<void(TaskId)> strongconnect = [&](TaskId v) {
        index_map[v] = lowlink[v] = idx++;
        stack.push(v);
        on_stack[v] = true;

        auto it = nodes_.find(v);
        if (it != nodes_.end()) {
            for (auto& [w, _] : it->second.outgoing) {
                if (index_map.find(w) == index_map.end()) {
                    strongconnect(w);
                    lowlink[v] = std::min(lowlink[v], lowlink[w]);
                } else if (on_stack[w]) {
                    lowlink[v] = std::min(lowlink[v], index_map[w]);
                }
            }
        }

        if (lowlink[v] == index_map[v]) {
            std::vector<TaskId> component;
            TaskId w;
            do {
                w = stack.top();
                stack.pop();
                on_stack[w] = false;
                component.push_back(w);
            } while (w != v);
            std::sort(component.begin(), component.end());
            result.push_back(std::move(component));
        }
    };

    std::vector<TaskId> sorted_nodes;
    for (auto& [id, _] : nodes_) sorted_nodes.push_back(id);
    std::sort(sorted_nodes.begin(), sorted_nodes.end());

    for (TaskId id : sorted_nodes) {
        if (index_map.find(id) == index_map.end()) {
            strongconnect(id);
        }
    }

    std::sort(result.begin(), result.end());
    return result;
}

std::vector<TaskId> TaskGraph::critical_path(
    const std::unordered_map<TaskId, double>& weights) const {
    auto order = topological_sort();
    std::unordered_map<TaskId, double> dist;
    std::unordered_map<TaskId, TaskId> prev;

    for (TaskId id : order) {
        auto wit = weights.find(id);
        double w = (wit != weights.end()) ? wit->second : nodes_.at(id).weight;
        dist[id] = w;
        prev[id] = INVALID_TASK_ID;
    }

    for (TaskId u : order) {
        auto it = nodes_.find(u);
        if (it == nodes_.end()) continue;
        for (auto& [v, _] : it->second.outgoing) {
            auto wvit = weights.find(v);
            double wv = (wvit != weights.end()) ? wvit->second : nodes_.at(v).weight;
            double new_dist = dist[u] + wv;
            if (new_dist < dist[v]) {
                dist[v] = new_dist;
                prev[v] = u;
            }
        }
    }

    TaskId end_node = INVALID_TASK_ID;
    double max_dist = -1;
    for (auto& [id, d] : dist) {
        if (d > max_dist) {
            max_dist = d;
            end_node = id;
        }
    }

    if (end_node == INVALID_TASK_ID) return {};

    std::vector<TaskId> path;
    TaskId cur = end_node;
    while (cur != INVALID_TASK_ID) {
        path.push_back(cur);
        cur = prev[cur];
    }
    std::reverse(path.begin(), path.end());
    return path;
}

double TaskGraph::critical_path_length(
    const std::unordered_map<TaskId, double>& weights) const {
    auto path = critical_path(weights);
    double total = 0;
    for (TaskId id : path) {
        auto it = weights.find(id);
        total += (it != weights.end()) ? it->second : nodes_.at(id).weight;
    }
    return total;
}

TaskGraph TaskGraph::transitive_reduction() const {
    // Inline cycle check via topological_sort (no redundant DFS)
    auto order = topological_sort(); // throws CycleError if cyclic

    TaskGraph result;
    for (auto& [id, data] : nodes_) {
        result.add_node_with_id(id, data.label);
    }

    // For each edge (from, to), check if 'to' is reachable from 'from'
    // through other direct successors (single BFS per edge, early exit)
    for (auto& [from, data] : nodes_) {
        for (auto& [to, w] : data.outgoing) {
            bool redundant = false;
            std::unordered_set<TaskId> visited;
            std::queue<TaskId> bfs;
            for (auto& [mid, _] : data.outgoing) {
                if (mid != to) bfs.push(mid);
            }
            while (!bfs.empty()) {
                TaskId cur = bfs.front();
                bfs.pop();
                if (cur == to) { redundant = true; break; }
                if (!visited.insert(cur).second) continue;
                auto nit = nodes_.find(cur);
                if (nit != nodes_.end()) {
                    for (auto& [succ, _] : nit->second.outgoing)
                        bfs.push(succ);
                }
            }
            if (!redundant) {
                result.add_edge(from, to, w);
            }
        }
    }
    return result;
}

TaskGraph TaskGraph::transitive_closure() const {
    TaskGraph result;
    for (auto& [id, data] : nodes_) {
        result.add_node_with_id(id, data.label);
    }

    // Reverse topological order: propagate reachability sets bottom-up
    auto order = topological_sort();
    std::unordered_map<TaskId, std::unordered_set<TaskId>> reachable;
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        TaskId u = *it;
        auto nit = nodes_.find(u);
        if (nit == nodes_.end()) continue;
        auto& reach_u = reachable[u];
        for (auto& [v, _] : nit->second.outgoing) {
            reach_u.insert(v);
            for (TaskId r : reachable[v]) {
                reach_u.insert(r);
            }
        }
    }

    for (auto& [id, reach] : reachable) {
        for (TaskId d : reach) {
            result.add_edge(id, d);
        }
    }
    return result;
}

std::vector<TaskId> TaskGraph::ancestors(TaskId id) const {
    ensure_node(id);
    std::unordered_set<TaskId> visited;
    std::queue<TaskId> bfs;
    for (auto pred : nodes_.at(id).incoming) bfs.push(pred);

    while (!bfs.empty()) {
        TaskId cur = bfs.front();
        bfs.pop();
        if (visited.count(cur)) continue;
        visited.insert(cur);
        auto it = nodes_.find(cur);
        if (it != nodes_.end()) {
            for (auto p : it->second.incoming) bfs.push(p);
        }
    }

    std::vector<TaskId> result(visited.begin(), visited.end());
    std::sort(result.begin(), result.end());
    return result;
}

std::vector<TaskId> TaskGraph::descendants(TaskId id) const {
    ensure_node(id);
    std::unordered_set<TaskId> visited;
    std::queue<TaskId> bfs;
    for (auto& [succ, _] : nodes_.at(id).outgoing) bfs.push(succ);

    while (!bfs.empty()) {
        TaskId cur = bfs.front();
        bfs.pop();
        if (visited.count(cur)) continue;
        visited.insert(cur);
        auto it = nodes_.find(cur);
        if (it != nodes_.end()) {
            for (auto& [s, _] : it->second.outgoing) bfs.push(s);
        }
    }

    std::vector<TaskId> result(visited.begin(), visited.end());
    std::sort(result.begin(), result.end());
    return result;
}

bool TaskGraph::is_ancestor(TaskId ancestor, TaskId descendant) const {
    if (!has_node(ancestor) || !has_node(descendant)) return false;
    if (ancestor == descendant) return false;
    // Early-termination BFS: stop as soon as target is found
    std::unordered_set<TaskId> visited;
    std::queue<TaskId> bfs;
    auto it = nodes_.find(ancestor);
    if (it == nodes_.end()) return false;
    for (auto& [s, _] : it->second.outgoing) bfs.push(s);
    while (!bfs.empty()) {
        TaskId cur = bfs.front();
        bfs.pop();
        if (cur == descendant) return true;
        if (!visited.insert(cur).second) continue;
        auto nit = nodes_.find(cur);
        if (nit != nodes_.end()) {
            for (auto& [s, _] : nit->second.outgoing) bfs.push(s);
        }
    }
    return false;
}

TaskGraph TaskGraph::subgraph(const std::vector<TaskId>& node_ids) const {
    std::unordered_set<TaskId> keep(node_ids.begin(), node_ids.end());
    TaskGraph result;
    for (TaskId id : node_ids) {
        ensure_node(id);
        result.add_node_with_id(id, nodes_.at(id).label);
    }
    for (TaskId id : node_ids) {
        for (auto& [succ, w] : nodes_.at(id).outgoing) {
            if (keep.count(succ)) {
                result.add_edge(id, succ, w);
            }
        }
    }
    return result;
}

void TaskGraph::merge(const TaskGraph& other) {
    for (auto& [id, data] : other.nodes_) {
        if (!has_node(id)) {
            add_node_with_id(id, data.label);
            nodes_[id].weight = data.weight;
        }
    }
    for (auto& [id, data] : other.nodes_) {
        for (auto& [succ, w] : data.outgoing) {
            if (!has_edge(id, succ)) {
                add_edge(id, succ, w);
            }
        }
    }
}

void TaskGraph::set_node_weight(TaskId id, double w) {
    ensure_node(id);
    nodes_[id].weight = w;
}

double TaskGraph::node_weight(TaskId id) const {
    ensure_node(id);
    return nodes_.at(id).weight;
}

bool TaskGraph::is_dag() const {
    return !has_cycle();
}

size_t TaskGraph::depth() const {
    try {
        auto levels = topological_levels();
        return levels.size();
    } catch (const CycleError&) {
        return 0;
    }
}

} // namespace titanqueue
