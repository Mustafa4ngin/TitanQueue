#include "test_helpers.hpp"
#include <titanqueue/graph.hpp>
#include <set>
#include <algorithm>

using namespace titanqueue;

// --- Basic node operations ---
TITAN_TEST(Graph, AddNode) {
    TaskGraph g;
    auto a = g.add_node("A");
    TITAN_ASSERT_TRUE(g.has_node(a));
    TITAN_ASSERT_EQ(g.node_count(), 1u);
}

TITAN_TEST(Graph, AddNodeWithId) {
    TaskGraph g;
    g.add_node_with_id(100, "X");
    TITAN_ASSERT_TRUE(g.has_node(100));
    TITAN_ASSERT_EQ(g.node_label(100), std::string("X"));
}

TITAN_TEST(Graph, AddDuplicateNodeThrows) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    TITAN_ASSERT_THROWS(g.add_node_with_id(1, "B"), TitanError);
}

TITAN_TEST(Graph, RemoveNode) {
    TaskGraph g;
    auto a = g.add_node("A");
    auto b = g.add_node("B");
    g.add_edge(a, b);
    g.remove_node(a);
    TITAN_ASSERT_FALSE(g.has_node(a));
    TITAN_ASSERT_EQ(g.in_degree(b), 0u);
}

TITAN_TEST(Graph, RemoveNonexistentThrows) {
    TaskGraph g;
    TITAN_ASSERT_THROWS(g.remove_node(999), TaskNotFoundError);
}

TITAN_TEST(Graph, NodeLabel) {
    TaskGraph g;
    auto a = g.add_node("hello");
    TITAN_ASSERT_EQ(g.node_label(a), std::string("hello"));
    g.set_node_label(a, "world");
    TITAN_ASSERT_EQ(g.node_label(a), std::string("world"));
}

TITAN_TEST(Graph, NodesReturnsAll) {
    TaskGraph g;
    g.add_node_with_id(3, "");
    g.add_node_with_id(1, "");
    g.add_node_with_id(2, "");
    auto ns = g.nodes();
    TITAN_ASSERT_EQ(ns.size(), 3u);
    TITAN_ASSERT_EQ(ns[0], 1u);
    TITAN_ASSERT_EQ(ns[1], 2u);
    TITAN_ASSERT_EQ(ns[2], 3u);
}

// --- Edge operations ---
TITAN_TEST(Graph, AddEdge) {
    TaskGraph g;
    auto a = g.add_node("A");
    auto b = g.add_node("B");
    g.add_edge(a, b, 2.5);
    TITAN_ASSERT_TRUE(g.has_edge(a, b));
    TITAN_ASSERT_FALSE(g.has_edge(b, a));
    TITAN_ASSERT_EQ(g.edge_count(), 1u);
    TITAN_ASSERT_NEAR(g.edge_weight(a, b), 2.5, 0.001);
}

TITAN_TEST(Graph, SelfLoopThrows) {
    TaskGraph g;
    auto a = g.add_node("A");
    TITAN_ASSERT_THROWS(g.add_edge(a, a), CycleError);
}

TITAN_TEST(Graph, DuplicateEdgeThrows) {
    TaskGraph g;
    auto a = g.add_node("A");
    auto b = g.add_node("B");
    g.add_edge(a, b);
    TITAN_ASSERT_THROWS(g.add_edge(a, b), DuplicateEdgeError);
}

TITAN_TEST(Graph, RemoveEdge) {
    TaskGraph g;
    auto a = g.add_node("A");
    auto b = g.add_node("B");
    g.add_edge(a, b);
    g.remove_edge(a, b);
    TITAN_ASSERT_FALSE(g.has_edge(a, b));
    TITAN_ASSERT_EQ(g.edge_count(), 0u);
}

TITAN_TEST(Graph, EdgeWeight) {
    TaskGraph g;
    auto a = g.add_node("A");
    auto b = g.add_node("B");
    g.add_edge(a, b, 3.14);
    TITAN_ASSERT_NEAR(g.edge_weight(a, b), 3.14, 0.001);
    g.set_edge_weight(a, b, 2.71);
    TITAN_ASSERT_NEAR(g.edge_weight(a, b), 2.71, 0.001);
}

TITAN_TEST(Graph, Edges) {
    TaskGraph g;
    auto a = g.add_node("A");
    auto b = g.add_node("B");
    auto c = g.add_node("C");
    g.add_edge(a, b);
    g.add_edge(b, c);
    auto edges = g.edges();
    TITAN_ASSERT_EQ(edges.size(), 2u);
}

// --- Degree and neighbors ---
TITAN_TEST(Graph, InOutDegree) {
    TaskGraph g;
    auto a = g.add_node("A");
    auto b = g.add_node("B");
    auto c = g.add_node("C");
    g.add_edge(a, b);
    g.add_edge(a, c);
    g.add_edge(c, b);
    TITAN_ASSERT_EQ(g.out_degree(a), 2u);
    TITAN_ASSERT_EQ(g.in_degree(b), 2u);
    TITAN_ASSERT_EQ(g.in_degree(a), 0u);
    TITAN_ASSERT_EQ(g.out_degree(b), 0u);
}

TITAN_TEST(Graph, SuccessorsPredecessors) {
    TaskGraph g;
    auto a = g.add_node("A");
    auto b = g.add_node("B");
    auto c = g.add_node("C");
    g.add_edge(a, b);
    g.add_edge(a, c);
    auto succ = g.successors(a);
    TITAN_ASSERT_EQ(succ.size(), 2u);
    auto pred = g.predecessors(b);
    TITAN_ASSERT_EQ(pred.size(), 1u);
    TITAN_ASSERT_EQ(pred[0], a);
}

TITAN_TEST(Graph, RootsAndLeaves) {
    TaskGraph g;
    auto a = g.add_node("A");
    auto b = g.add_node("B");
    auto c = g.add_node("C");
    g.add_edge(a, b);
    g.add_edge(b, c);
    auto roots = g.roots();
    TITAN_ASSERT_EQ(roots.size(), 1u);
    TITAN_ASSERT_EQ(roots[0], a);
    auto leaves = g.leaves();
    TITAN_ASSERT_EQ(leaves.size(), 1u);
    TITAN_ASSERT_EQ(leaves[0], c);
}

// --- Topological sort ---
TITAN_TEST(Graph, TopoSortLinear) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_edge(1, 2);
    g.add_edge(2, 3);
    auto order = g.topological_sort();
    TITAN_ASSERT_EQ(order.size(), 3u);
    TITAN_ASSERT_EQ(order[0], 1u);
    TITAN_ASSERT_EQ(order[1], 2u);
    TITAN_ASSERT_EQ(order[2], 3u);
}

TITAN_TEST(Graph, TopoSortDiamond) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_node_with_id(4, "D");
    g.add_edge(1, 2);
    g.add_edge(1, 3);
    g.add_edge(2, 4);
    g.add_edge(3, 4);
    auto order = g.topological_sort();
    TITAN_ASSERT_EQ(order.size(), 4u);
    TITAN_ASSERT_EQ(order[0], 1u);
    TITAN_ASSERT_EQ(order[3], 4u);
}

TITAN_TEST(Graph, TopoSortEmpty) {
    TaskGraph g;
    auto order = g.topological_sort();
    TITAN_ASSERT_EQ(order.size(), 0u);
}

TITAN_TEST(Graph, TopoSortSingleNode) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    auto order = g.topological_sort();
    TITAN_ASSERT_EQ(order.size(), 1u);
}

TITAN_TEST(Graph, TopoSortDisconnected) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    auto order = g.topological_sort();
    TITAN_ASSERT_EQ(order.size(), 3u);
}

// --- Topological levels ---
TITAN_TEST(Graph, TopoLevelsDiamond) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_node_with_id(4, "D");
    g.add_edge(1, 2);
    g.add_edge(1, 3);
    g.add_edge(2, 4);
    g.add_edge(3, 4);
    auto levels = g.topological_levels();
    TITAN_ASSERT_EQ(levels.size(), 3u);
    TITAN_ASSERT_EQ(levels[0].size(), 1u);
    TITAN_ASSERT_EQ(levels[1].size(), 2u);
    TITAN_ASSERT_EQ(levels[2].size(), 1u);
}

TITAN_TEST(Graph, TopoLevelsWide) {
    TaskGraph g;
    g.add_node_with_id(1, "root");
    for (int i = 2; i <= 6; ++i) {
        g.add_node_with_id(i, "child_" + std::to_string(i));
        g.add_edge(1, i);
    }
    auto levels = g.topological_levels();
    TITAN_ASSERT_EQ(levels.size(), 2u);
    TITAN_ASSERT_EQ(levels[0].size(), 1u);
    TITAN_ASSERT_EQ(levels[1].size(), 5u);
}

// --- Cycle detection ---
TITAN_TEST(Graph, NoCycle) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_edge(1, 2);
    TITAN_ASSERT_FALSE(g.has_cycle());
}

TITAN_TEST(Graph, SimpleCycle) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_edge(1, 2);
    g.add_edge(2, 3);
    g.add_edge(3, 1);
    TITAN_ASSERT_TRUE(g.has_cycle());
    auto cycle = g.find_cycle();
    TITAN_ASSERT_GE(cycle.size(), 3u);
}

TITAN_TEST(Graph, TopoSortWithCycleThrows) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_edge(1, 2);
    g.add_edge(2, 1);
    TITAN_ASSERT_THROWS(g.topological_sort(), CycleError);
}

// --- SCC ---
TITAN_TEST(Graph, SCCNoCycle) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_edge(1, 2);
    g.add_edge(2, 3);
    auto sccs = g.strongly_connected_components();
    TITAN_ASSERT_EQ(sccs.size(), 3u);
    for (auto& scc : sccs) TITAN_ASSERT_EQ(scc.size(), 1u);
}

TITAN_TEST(Graph, SCCWithCycle) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_node_with_id(4, "D");
    g.add_edge(1, 2);
    g.add_edge(2, 3);
    g.add_edge(3, 1);
    g.add_edge(3, 4);
    auto sccs = g.strongly_connected_components();
    bool found_big = false;
    for (auto& scc : sccs) {
        if (scc.size() == 3) found_big = true;
    }
    TITAN_ASSERT_TRUE(found_big);
}

// --- Critical path ---
TITAN_TEST(Graph, CriticalPathLinear) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_edge(1, 2);
    g.add_edge(2, 3);
    std::unordered_map<TaskId, double> w = {{1, 3.0}, {2, 5.0}, {3, 2.0}};
    auto path = g.critical_path(w);
    TITAN_ASSERT_EQ(path.size(), 3u);
    TITAN_ASSERT_NEAR(g.critical_path_length(w), 10.0, 0.001);
}

TITAN_TEST(Graph, CriticalPathDiamond) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_node_with_id(4, "D");
    g.add_edge(1, 2);
    g.add_edge(1, 3);
    g.add_edge(2, 4);
    g.add_edge(3, 4);
    std::unordered_map<TaskId, double> w = {{1, 1.0}, {2, 10.0}, {3, 2.0}, {4, 1.0}};
    auto path = g.critical_path(w);
    TITAN_ASSERT_EQ(path.size(), 3u);
    // Critical path: 1 -> 2 -> 4 = 12
    bool has_2 = std::find(path.begin(), path.end(), 2u) != path.end();
    TITAN_ASSERT_TRUE(has_2);
    TITAN_ASSERT_NEAR(g.critical_path_length(w), 12.0, 0.001);
}

// --- Transitive operations ---
TITAN_TEST(Graph, TransitiveReduction) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_edge(1, 2);
    g.add_edge(2, 3);
    g.add_edge(1, 3); // redundant: 1->2->3
    auto reduced = g.transitive_reduction();
    TITAN_ASSERT_EQ(reduced.edge_count(), 2u);
    TITAN_ASSERT_TRUE(reduced.has_edge(1, 2));
    TITAN_ASSERT_TRUE(reduced.has_edge(2, 3));
    TITAN_ASSERT_FALSE(reduced.has_edge(1, 3));
}

TITAN_TEST(Graph, TransitiveClosure) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_edge(1, 2);
    g.add_edge(2, 3);
    auto closure = g.transitive_closure();
    TITAN_ASSERT_TRUE(closure.has_edge(1, 2));
    TITAN_ASSERT_TRUE(closure.has_edge(2, 3));
    TITAN_ASSERT_TRUE(closure.has_edge(1, 3));
}

// --- Ancestors/Descendants ---
TITAN_TEST(Graph, Ancestors) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_edge(1, 2);
    g.add_edge(2, 3);
    auto anc = g.ancestors(3);
    TITAN_ASSERT_EQ(anc.size(), 2u);
}

TITAN_TEST(Graph, Descendants) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_edge(1, 2);
    g.add_edge(2, 3);
    auto desc = g.descendants(1);
    TITAN_ASSERT_EQ(desc.size(), 2u);
}

TITAN_TEST(Graph, IsAncestor) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_edge(1, 2);
    g.add_edge(2, 3);
    TITAN_ASSERT_TRUE(g.is_ancestor(1, 3));
    TITAN_ASSERT_FALSE(g.is_ancestor(3, 1));
    TITAN_ASSERT_FALSE(g.is_ancestor(1, 1));
}

// --- Subgraph and merge ---
TITAN_TEST(Graph, Subgraph) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_edge(1, 2);
    g.add_edge(2, 3);
    g.add_edge(1, 3);
    auto sub = g.subgraph({1, 3});
    TITAN_ASSERT_EQ(sub.node_count(), 2u);
    TITAN_ASSERT_TRUE(sub.has_edge(1, 3));
    TITAN_ASSERT_FALSE(sub.has_node(2));
}

TITAN_TEST(Graph, Merge) {
    TaskGraph g1, g2;
    g1.add_node_with_id(1, "A");
    g1.add_node_with_id(2, "B");
    g1.add_edge(1, 2);
    g2.add_node_with_id(3, "C");
    g2.add_node_with_id(2, "B");
    g2.add_edge(2, 3);
    g1.merge(g2);
    TITAN_ASSERT_EQ(g1.node_count(), 3u);
    TITAN_ASSERT_TRUE(g1.has_edge(1, 2));
    TITAN_ASSERT_TRUE(g1.has_edge(2, 3));
}

// --- Node weight ---
TITAN_TEST(Graph, NodeWeight) {
    TaskGraph g;
    auto a = g.add_node("A");
    g.set_node_weight(a, 5.0);
    TITAN_ASSERT_NEAR(g.node_weight(a), 5.0, 0.001);
}

TITAN_TEST(Graph, DefaultNodeWeight) {
    TaskGraph g;
    auto a = g.add_node("A");
    TITAN_ASSERT_NEAR(g.node_weight(a), 1.0, 0.001);
}

// --- Large graph ---
TITAN_TEST(Graph, LargeLinearChain) {
    TaskGraph g;
    constexpr int N = 200;
    for (int i = 1; i <= N; ++i) g.add_node_with_id(i, "n" + std::to_string(i));
    for (int i = 1; i < N; ++i) g.add_edge(i, i + 1);
    auto order = g.topological_sort();
    TITAN_ASSERT_EQ(order.size(), static_cast<size_t>(N));
    for (int i = 0; i < N; ++i) TITAN_ASSERT_EQ(order[i], static_cast<TaskId>(i + 1));
}

TITAN_TEST(Graph, LargeFanOut) {
    TaskGraph g;
    g.add_node_with_id(1, "root");
    for (int i = 2; i <= 101; ++i) {
        g.add_node_with_id(i, "leaf_" + std::to_string(i));
        g.add_edge(1, i);
    }
    auto levels = g.topological_levels();
    TITAN_ASSERT_EQ(levels.size(), 2u);
    TITAN_ASSERT_EQ(levels[0].size(), 1u);
    TITAN_ASSERT_EQ(levels[1].size(), 100u);
}

TITAN_TEST(Graph, ComplexDAGTopoSort) {
    // 6-node DAG with multiple paths
    TaskGraph g;
    for (int i = 1; i <= 6; ++i) g.add_node_with_id(i, "");
    g.add_edge(1, 2);
    g.add_edge(1, 3);
    g.add_edge(2, 4);
    g.add_edge(3, 4);
    g.add_edge(3, 5);
    g.add_edge(4, 6);
    g.add_edge(5, 6);
    auto order = g.topological_sort();
    TITAN_ASSERT_EQ(order.size(), 6u);
    // Verify ordering constraints
    auto pos = [&](TaskId id) {
        return std::find(order.begin(), order.end(), id) - order.begin();
    };
    TITAN_ASSERT_LT(pos(1), pos(2));
    TITAN_ASSERT_LT(pos(1), pos(3));
    TITAN_ASSERT_LT(pos(2), pos(4));
    TITAN_ASSERT_LT(pos(3), pos(4));
    TITAN_ASSERT_LT(pos(4), pos(6));
    TITAN_ASSERT_LT(pos(5), pos(6));
}

TITAN_TEST(Graph, EmptyGraphOperations) {
    TaskGraph g;
    TITAN_ASSERT_EQ(g.node_count(), 0u);
    TITAN_ASSERT_EQ(g.edge_count(), 0u);
    TITAN_ASSERT_FALSE(g.has_cycle());
    TITAN_ASSERT_EQ(g.roots().size(), 0u);
    TITAN_ASSERT_EQ(g.leaves().size(), 0u);
}

TITAN_TEST(Graph, TransitiveReductionComplex) {
    TaskGraph g;
    for (int i = 1; i <= 4; ++i) g.add_node_with_id(i, "");
    g.add_edge(1, 2);
    g.add_edge(2, 3);
    g.add_edge(3, 4);
    g.add_edge(1, 3); // redundant
    g.add_edge(1, 4); // redundant
    g.add_edge(2, 4); // redundant
    auto reduced = g.transitive_reduction();
    TITAN_ASSERT_EQ(reduced.edge_count(), 3u);
    TITAN_ASSERT_TRUE(reduced.has_edge(1, 2));
    TITAN_ASSERT_TRUE(reduced.has_edge(2, 3));
    TITAN_ASSERT_TRUE(reduced.has_edge(3, 4));
}

TITAN_TEST(Graph, IsolatedNodes) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    auto roots = g.roots();
    auto leaves = g.leaves();
    TITAN_ASSERT_EQ(roots.size(), 3u);
    TITAN_ASSERT_EQ(leaves.size(), 3u);
}

TITAN_TEST(Graph, EdgeToNonexistentThrows) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    TITAN_ASSERT_THROWS(g.add_edge(1, 999), TaskNotFoundError);
}

// --- Optimization validation tests ---

TITAN_TEST(Graph, TopoSortInlineCycleDetect) {
    // Verifies that topological_sort detects cycles via Kahn's output size
    // rather than a redundant has_cycle() pre-check
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_edge(1, 2);
    g.add_edge(2, 3);
    g.add_edge(3, 1); // cycle
    TITAN_ASSERT_THROWS(g.topological_sort(), CycleError);
}

TITAN_TEST(Graph, TopoLevelsInlineCycleDetect) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_edge(1, 2);
    g.add_edge(2, 1);
    TITAN_ASSERT_THROWS(g.topological_levels(), CycleError);
}

TITAN_TEST(Graph, IsAncestorEarlyTermination) {
    // Large chain: is_ancestor should find target via early-exit BFS
    TaskGraph g;
    constexpr int N = 100;
    for (int i = 1; i <= N; ++i) g.add_node_with_id(i, "");
    for (int i = 1; i < N; ++i) g.add_edge(i, i + 1);

    TITAN_ASSERT_TRUE(g.is_ancestor(1, N));
    TITAN_ASSERT_TRUE(g.is_ancestor(1, 50));
    TITAN_ASSERT_FALSE(g.is_ancestor(50, 1)); // reverse is not ancestor
    TITAN_ASSERT_FALSE(g.is_ancestor(1, 1));  // self is not ancestor
}

TITAN_TEST(Graph, TransitiveReductionOptimized) {
    // Diamond: A->B, A->C, B->D, C->D, A->D
    // A->D is redundant (reachable through B and C)
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_node_with_id(4, "D");
    g.add_edge(1, 2);
    g.add_edge(1, 3);
    g.add_edge(2, 4);
    g.add_edge(3, 4);
    g.add_edge(1, 4); // redundant

    auto reduced = g.transitive_reduction();
    TITAN_ASSERT_EQ(reduced.edge_count(), 4u); // A->D removed
    TITAN_ASSERT_FALSE(reduced.has_edge(1, 4));
    TITAN_ASSERT_TRUE(reduced.has_edge(1, 2));
    TITAN_ASSERT_TRUE(reduced.has_edge(1, 3));
    TITAN_ASSERT_TRUE(reduced.has_edge(2, 4));
    TITAN_ASSERT_TRUE(reduced.has_edge(3, 4));
}

TITAN_TEST(Graph, DepthWithCycle) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_edge(1, 2);
    g.add_edge(2, 1);
    TITAN_ASSERT_EQ(g.depth(), 0u);
}

TITAN_TEST(Graph, DepthLinearChain) {
    TaskGraph g;
    for (int i = 1; i <= 5; ++i) g.add_node_with_id(i, "");
    for (int i = 1; i < 5; ++i) g.add_edge(i, i + 1);
    TITAN_ASSERT_EQ(g.depth(), 5u);
}

TITAN_TEST(Graph, SuccessorsRawZeroAlloc) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_edge(1, 2);
    g.add_edge(1, 3);
    const auto& raw = g.successors_raw(1);
    TITAN_ASSERT_EQ(raw.size(), 2u);
    TITAN_ASSERT(raw.count(2) > 0);
    TITAN_ASSERT(raw.count(3) > 0);
}

TITAN_TEST(Graph, IncomingSetZeroAlloc) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_edge(1, 3);
    g.add_edge(2, 3);
    const auto& incoming = g.incoming_set(3);
    TITAN_ASSERT_EQ(incoming.size(), 2u);
    TITAN_ASSERT(incoming.count(1) > 0);
    TITAN_ASSERT(incoming.count(2) > 0);
}

TITAN_TEST(Graph, TransitiveClosureOptimized) {
    // Chain: 1->2->3->4
    TaskGraph g;
    for (int i = 1; i <= 4; ++i) g.add_node_with_id(i, "");
    g.add_edge(1, 2);
    g.add_edge(2, 3);
    g.add_edge(3, 4);
    auto tc = g.transitive_closure();
    // All transitive edges should exist
    TITAN_ASSERT_TRUE(tc.has_edge(1, 2));
    TITAN_ASSERT_TRUE(tc.has_edge(1, 3));
    TITAN_ASSERT_TRUE(tc.has_edge(1, 4));
    TITAN_ASSERT_TRUE(tc.has_edge(2, 3));
    TITAN_ASSERT_TRUE(tc.has_edge(2, 4));
    TITAN_ASSERT_TRUE(tc.has_edge(3, 4));
    TITAN_ASSERT_EQ(tc.edge_count(), 6u);
}
