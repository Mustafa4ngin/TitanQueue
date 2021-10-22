#include "test_helpers.hpp"
#include <titanqueue/serializer.hpp>

using namespace titanqueue;

TITAN_TEST(Serializer, SerializeGraph) {
    TaskGraph g;
    g.add_node_with_id(1, "A");
    g.add_node_with_id(2, "B");
    g.add_edge(1, 2);

    StateSerializer ser;
    auto json = ser.serialize_graph(g);

    TITAN_ASSERT(json.find("\"id\":1") != std::string::npos);
    TITAN_ASSERT(json.find("\"label\":\"A\"") != std::string::npos);
    TITAN_ASSERT(json.find("\"from\":1") != std::string::npos);
    TITAN_ASSERT(json.find("\"to\":2") != std::string::npos);
}

TITAN_TEST(Serializer, SerializeStates) {
    std::unordered_map<TaskId, TaskState> states;
    states[1] = TaskState::Completed;
    states[2] = TaskState::Failed;

    StateSerializer ser;
    auto json = ser.serialize_task_states(states);
    TITAN_ASSERT(json.find("Completed") != std::string::npos);
    TITAN_ASSERT(json.find("Failed") != std::string::npos);
}

TITAN_TEST(Serializer, SerializeSummary) {
    ExecutionMonitor::Summary s;
    s.total_tasks = 10;
    s.completed = 8;
    s.failed = 2;
    s.makespan_ms = 100.5;

    StateSerializer ser;
    auto json = ser.serialize_summary(s);
    TITAN_ASSERT(json.find("\"total_tasks\":10") != std::string::npos);
    TITAN_ASSERT(json.find("\"completed\":8") != std::string::npos);
}

TITAN_TEST(Serializer, SerializeHistogram) {
    Histogram h(0, 100, 10);
    h.record(50);
    h.record(75);

    StateSerializer ser;
    auto json = ser.serialize_histogram(h);
    TITAN_ASSERT(json.find("\"total\":2") != std::string::npos);
    TITAN_ASSERT(json.find("\"buckets\":[") != std::string::npos);
}

TITAN_TEST(Serializer, Prettify) {
    std::string json = "{\"a\":1,\"b\":[1,2]}";
    auto pretty = StateSerializer::prettify(json);
    TITAN_ASSERT(pretty.find('\n') != std::string::npos);
    TITAN_ASSERT(pretty.size() > json.size());
}

TITAN_TEST(Serializer, SerializeSnapshot) {
    TaskGraph g;
    g.add_node_with_id(1, "task1");
    g.add_node_with_id(2, "task2");
    g.add_edge(1, 2);

    std::unordered_map<TaskId, TaskState> states;
    states[1] = TaskState::Completed;
    states[2] = TaskState::Running;

    ExecutionMonitor monitor;
    monitor.record_enqueue(1, "task1");
    monitor.record_start(1);
    monitor.record_finish(1, TaskState::Completed);

    StateSerializer ser;
    auto json = ser.serialize_snapshot(g, states, monitor);
    TITAN_ASSERT(json.find("\"graph\":{") != std::string::npos);
    TITAN_ASSERT(json.find("\"states\":{") != std::string::npos);
    TITAN_ASSERT(json.find("\"summary\":{") != std::string::npos);
}

TITAN_TEST(Deserializer, ParseGraph) {
    StateSerializer ser;
    TaskGraph g;
    g.add_node_with_id(1, "X");
    g.add_node_with_id(2, "Y");
    g.add_edge(1, 2);
    auto json = ser.serialize_graph(g);

    StateDeserializer deser;
    auto parsed = deser.parse_graph(json);
    TITAN_ASSERT_EQ(parsed.nodes.size(), 2u);
    TITAN_ASSERT_EQ(parsed.edges.size(), 1u);
    TITAN_ASSERT_EQ(parsed.edges[0].first, 1u);
    TITAN_ASSERT_EQ(parsed.edges[0].second, 2u);
}

TITAN_TEST(Deserializer, BuildGraph) {
    StateDeserializer::ParsedGraph parsed;
    parsed.nodes = {{1, "A"}, {2, "B"}, {3, "C"}};
    parsed.edges = {{1, 2}, {2, 3}};

    StateDeserializer deser;
    auto g = deser.build_graph(parsed);

    TITAN_ASSERT_EQ(g.node_count(), 3u);
    TITAN_ASSERT_EQ(g.edge_count(), 2u);
    TITAN_ASSERT_TRUE(g.has_edge(1, 2));
    TITAN_ASSERT_TRUE(g.has_edge(2, 3));
}

TITAN_TEST(Deserializer, RoundTrip) {
    TaskGraph original;
    original.add_node_with_id(10, "fetch");
    original.add_node_with_id(20, "process");
    original.add_node_with_id(30, "store");
    original.add_edge(10, 20);
    original.add_edge(20, 30);

    StateSerializer ser;
    auto json = ser.serialize_graph(original);

    StateDeserializer deser;
    auto parsed = deser.parse_graph(json);
    auto rebuilt = deser.build_graph(parsed);

    TITAN_ASSERT_EQ(rebuilt.node_count(), 3u);
    TITAN_ASSERT_EQ(rebuilt.edge_count(), 2u);
    TITAN_ASSERT_TRUE(rebuilt.has_edge(10, 20));
    TITAN_ASSERT_TRUE(rebuilt.has_edge(20, 30));
    TITAN_ASSERT_EQ(rebuilt.node_label(10), std::string("fetch"));
}

TITAN_TEST(Serializer, EscapeSpecialChars) {
    TaskGraph g;
    g.add_node_with_id(1, "hello \"world\"\nnewline");

    StateSerializer ser;
    auto json = ser.serialize_graph(g);
    TITAN_ASSERT(json.find("\\\"world\\\"") != std::string::npos);
    TITAN_ASSERT(json.find("\\n") != std::string::npos);
}
