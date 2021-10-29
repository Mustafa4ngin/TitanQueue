#include "test_helpers.hpp"
#include <titanqueue/exporter.hpp>

using namespace titanqueue;

TITAN_TEST(DotExporter, BasicGraph) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_edge(1, 2);

    DotExporter exp;
    auto dot = exp.export_graph(g);
    TITAN_ASSERT(dot.find("digraph") != std::string::npos);
    TITAN_ASSERT(dot.find("n1") != std::string::npos);
    TITAN_ASSERT(dot.find("n2") != std::string::npos);
    TITAN_ASSERT(dot.find("->") != std::string::npos);
}

TITAN_TEST(DotExporter, WithState) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_edge(1, 2);

    std::unordered_map<TaskId, TaskState> states = {
        {1, TaskState::Completed},
        {2, TaskState::Failed}
    };

    DotExporter exp;
    auto dot = exp.export_graph_with_state(g, states);
    TITAN_ASSERT(dot.find("#90EE90") != std::string::npos); // completed color
    TITAN_ASSERT(dot.find("#FF6B6B") != std::string::npos); // failed color
}

TITAN_TEST(DotExporter, WithWeights) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_edge(1, 2, 5.0);

    DotExporter::DotConfig cfg;
    cfg.show_weights = true;
    DotExporter exp(cfg);
    auto dot = exp.export_graph(g);
    TITAN_ASSERT(dot.find("5") != std::string::npos);
}

TITAN_TEST(DotExporter, EmptyGraph) {
    TaskGraph g;
    DotExporter exp;
    auto dot = exp.export_graph(g);
    TITAN_ASSERT(dot.find("digraph") != std::string::npos);
}

TITAN_TEST(DotExporter, ConfigChange) {
    DotExporter exp;
    DotExporter::DotConfig cfg;
    cfg.graph_name = "MyDAG";
    cfg.rankdir = "LR";
    exp.set_config(cfg);
    TITAN_ASSERT_EQ(exp.config().graph_name, std::string("MyDAG"));
}

TITAN_TEST(JsonExporter, BasicGraph) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_edge(1, 2);

    JsonExporter exp;
    auto json = exp.export_graph(g);
    TITAN_ASSERT(json.find("\"nodes\"") != std::string::npos);
    TITAN_ASSERT(json.find("\"edges\"") != std::string::npos);
    TITAN_ASSERT(json.find("\"id\": 1") != std::string::npos);
}

TITAN_TEST(JsonExporter, WithState) {
    TaskGraph g;
    g.add_node_with_id(1, "X");
    std::unordered_map<TaskId, TaskState> states = {{1, TaskState::Completed}};

    JsonExporter exp;
    auto json = exp.export_graph_with_state(g, states);
    TITAN_ASSERT(json.find("Completed") != std::string::npos);
}

TITAN_TEST(JsonExporter, MonitorSummary) {
    ExecutionMonitor mon;
    mon.record_enqueue(1, "a");
    mon.record_start(1);
    mon.record_finish(1, TaskState::Completed);

    JsonExporter exp;
    auto json = exp.export_monitor_summary(mon);
    TITAN_ASSERT(json.find("\"total_tasks\": 1") != std::string::npos);
    TITAN_ASSERT(json.find("\"completed\": 1") != std::string::npos);
}

TITAN_TEST(JsonExporter, GanttExport) {
    ExecutionMonitor mon;
    mon.record_enqueue(1, "task_a");
    mon.record_start(1);
    mon.record_finish(1, TaskState::Completed);

    JsonExporter exp;
    auto json = exp.export_gantt(mon);
    TITAN_ASSERT(json.find("task_a") != std::string::npos);
    TITAN_ASSERT(json.find("start_ms") != std::string::npos);
}

TITAN_TEST(JsonExporter, EscapeJson) {
    TaskGraph g;
    g.add_node_with_id(1, "hello \"world\"");

    JsonExporter exp;
    auto json = exp.export_graph(g);
    TITAN_ASSERT(json.find("\\\"world\\\"") != std::string::npos);
}

TITAN_TEST(JsonExporter, EscapeJsonSpecialChars) {
    TaskGraph g;
    g.add_node_with_id(1, "line1\nline2\ttab\\backslash\rreturn");
    JsonExporter exp;
    auto json = exp.export_graph(g);
    TITAN_ASSERT(json.find("\\n") != std::string::npos);
    TITAN_ASSERT(json.find("\\t") != std::string::npos);
    TITAN_ASSERT(json.find("\\\\") != std::string::npos);
    TITAN_ASSERT(json.find("\\r") != std::string::npos);
}

// ---- Mermaid Export Tests ----

TITAN_TEST(DotExporter, MermaidBasicGraph) {
    TaskGraph g;
    g.add_node_with_id(1, "Fetch");
    g.add_node_with_id(2, "Process");
    g.add_node_with_id(3, "Store");
    g.add_edge(1, 2);
    g.add_edge(2, 3);

    DotExporter exp;
    auto mermaid = exp.mermaid_export(g);
    TITAN_ASSERT(mermaid.find("graph") != std::string::npos);
    TITAN_ASSERT(mermaid.find("n1") != std::string::npos);
    TITAN_ASSERT(mermaid.find("-->") != std::string::npos);
    TITAN_ASSERT(mermaid.find("Fetch") != std::string::npos);
    TITAN_ASSERT(mermaid.find("Process") != std::string::npos);
    TITAN_ASSERT(mermaid.find("Store") != std::string::npos);
}

TITAN_TEST(DotExporter, MermaidWithState) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_node_with_id(3, "C");
    g.add_edge(1, 2);
    g.add_edge(2, 3);

    std::unordered_map<TaskId, TaskState> states = {
        {1, TaskState::Completed},
        {2, TaskState::Running},
        {3, TaskState::Pending}
    };

    DotExporter exp;
    auto mermaid = exp.mermaid_export_with_state(g, states);
    TITAN_ASSERT(mermaid.find("style n1") != std::string::npos);
    TITAN_ASSERT(mermaid.find("#90EE90") != std::string::npos); // completed color
    TITAN_ASSERT(mermaid.find("#FFD700") != std::string::npos); // running color
    TITAN_ASSERT(mermaid.find("#87CEEB") != std::string::npos); // pending color
}

TITAN_TEST(DotExporter, MermaidDiamondPattern) {
    TaskGraph g;
    g.add_node_with_id(1, "Source");
    g.add_node_with_id(2, "PathA");
    g.add_node_with_id(3, "PathB");
    g.add_node_with_id(4, "Sink");
    g.add_edge(1, 2);
    g.add_edge(1, 3);
    g.add_edge(2, 4);
    g.add_edge(3, 4);

    DotExporter exp;
    auto mermaid = exp.mermaid_export(g);

    // Count arrow occurrences
    size_t arrow_count = 0;
    size_t pos = 0;
    while ((pos = mermaid.find("-->", pos)) != std::string::npos) {
        ++arrow_count;
        pos += 3;
    }
    TITAN_ASSERT_EQ(arrow_count, 4u);
}

TITAN_TEST(DotExporter, MermaidCustomDirection) {
    DotExporter::DotConfig cfg;
    cfg.rankdir = "LR";
    DotExporter exp(cfg);

    TaskGraph g;
    g.add_node_with_id(1, "Start");
    g.add_node_with_id(2, "End");
    g.add_edge(1, 2);

    auto mermaid = exp.mermaid_export(g);
    TITAN_ASSERT(mermaid.find("graph LR") != std::string::npos);
}

TITAN_TEST(DotExporter, MermaidEmptyGraph) {
    TaskGraph g;
    DotExporter exp;
    auto mermaid = exp.mermaid_export(g);
    TITAN_ASSERT(mermaid.find("graph") != std::string::npos);
    TITAN_ASSERT(mermaid.find("-->") == std::string::npos);
}
