#include "test_helpers.hpp"
#include <titanqueue/pipeline.hpp>

using namespace titanqueue;

static TaskFunction noop = [] { return std::any{}; };

TITAN_TEST(Pipeline, AddStage) {
    PipelineBuilder pb;
    pb.add_stage("a", noop);
    TITAN_ASSERT_TRUE(pb.has_stage("a"));
    TITAN_ASSERT_EQ(pb.stage_count(), 1u);
}

TITAN_TEST(Pipeline, AddStageAfter) {
    PipelineBuilder pb;
    pb.add_stage("a", noop);
    pb.add_stage_after("b", "a", noop);
    TITAN_ASSERT_EQ(pb.stage_count(), 2u);
    TITAN_ASSERT_EQ(pb.dependencies().size(), 1u);
}

TITAN_TEST(Pipeline, AddStageAfterAll) {
    PipelineBuilder pb;
    pb.add_stage("a", noop);
    pb.add_stage("b", noop);
    pb.add_stage_after_all("c", {"a", "b"}, noop);
    TITAN_ASSERT_EQ(pb.dependencies().size(), 2u);
}

TITAN_TEST(Pipeline, Chain) {
    PipelineBuilder pb;
    pb.chain({"a", "b", "c", "d"},
             {noop, noop, noop, noop});
    TITAN_ASSERT_EQ(pb.stage_count(), 4u);
    TITAN_ASSERT_EQ(pb.dependencies().size(), 3u);
}

TITAN_TEST(Pipeline, FanOut) {
    PipelineBuilder pb;
    pb.add_stage("root", noop);
    pb.fan_out("root", {"a", "b", "c"}, {noop, noop, noop});
    TITAN_ASSERT_EQ(pb.stage_count(), 4u);
    TITAN_ASSERT_EQ(pb.dependencies().size(), 3u);
}

TITAN_TEST(Pipeline, FanIn) {
    PipelineBuilder pb;
    pb.add_stage("a", noop);
    pb.add_stage("b", noop);
    pb.add_stage("c", noop);
    pb.fan_in({"a", "b", "c"}, "sink", noop);
    TITAN_ASSERT_EQ(pb.stage_count(), 4u);
    TITAN_ASSERT_EQ(pb.dependencies().size(), 3u);
}

TITAN_TEST(Pipeline, Diamond) {
    PipelineBuilder pb;
    pb.diamond("start", noop,
               {"m1", "m2", "m3"},
               {noop, noop, noop},
               "end", noop);
    TITAN_ASSERT_EQ(pb.stage_count(), 5u);
    // 3 edges start->middle + 3 edges middle->end = 6
    TITAN_ASSERT_EQ(pb.dependencies().size(), 6u);
}

TITAN_TEST(Pipeline, MapReduce) {
    PipelineBuilder pb;
    pb.map_reduce("mr", 4, noop, noop);
    // scatter + 4 mappers + gather = 6
    TITAN_ASSERT_EQ(pb.stage_count(), 6u);
    // 4 scatter->mapper + 4 mapper->gather = 8
    TITAN_ASSERT_EQ(pb.dependencies().size(), 8u);
}

TITAN_TEST(Pipeline, BuildGraph) {
    PipelineBuilder pb;
    pb.chain({"a", "b", "c"}, {noop, noop, noop});
    auto g = pb.build_graph();
    TITAN_ASSERT_EQ(g.node_count(), 3u);
    TITAN_ASSERT_EQ(g.edge_count(), 2u);
    TITAN_ASSERT_FALSE(g.has_cycle());
}

TITAN_TEST(Pipeline, BuildTasks) {
    PipelineBuilder pb;
    pb.add_stage("x", [] { return std::any(42); }, TaskPriority::High);
    auto tasks = pb.build_tasks();
    TITAN_ASSERT_EQ(tasks.size(), 1u);
    TITAN_ASSERT_EQ(tasks["x"].name, std::string("x"));
    TITAN_ASSERT_EQ(static_cast<int>(tasks["x"].priority),
                    static_cast<int>(TaskPriority::High));
}

TITAN_TEST(Pipeline, StageId) {
    PipelineBuilder pb;
    pb.add_stage("test", noop);
    auto id = pb.stage_id("test");
    TITAN_ASSERT_NE(id, INVALID_TASK_ID);
}

TITAN_TEST(Pipeline, DuplicateStageThrows) {
    PipelineBuilder pb;
    pb.add_stage("a", noop);
    TITAN_ASSERT_THROWS(pb.add_stage("a", noop), TitanError);
}

TITAN_TEST(Pipeline, NonexistentDependencyThrows) {
    PipelineBuilder pb;
    TITAN_ASSERT_THROWS(pb.add_stage_after("b", "a", noop), TitanError);
}

TITAN_TEST(Pipeline, Clear) {
    PipelineBuilder pb;
    pb.add_stage("a", noop);
    pb.clear();
    TITAN_ASSERT_EQ(pb.stage_count(), 0u);
    TITAN_ASSERT_FALSE(pb.has_stage("a"));
}

TITAN_TEST(Pipeline, ChainMismatchThrows) {
    PipelineBuilder pb;
    TITAN_ASSERT_THROWS(
        pb.chain({"a", "b"}, {noop}),
        TitanError);
}

TITAN_TEST(Pipeline, FanOutMismatchThrows) {
    PipelineBuilder pb;
    pb.add_stage("root", noop);
    TITAN_ASSERT_THROWS(
        pb.fan_out("root", {"a", "b"}, {noop}),
        TitanError);
}

TITAN_TEST(Pipeline, ComplexPipeline) {
    PipelineBuilder pb;
    pb.add_stage("fetch", noop);
    pb.fan_out("fetch", {"parse_a", "parse_b"}, {noop, noop});
    pb.fan_in({"parse_a", "parse_b"}, "merge", noop);
    pb.add_stage_after("store", "merge", noop);

    auto g = pb.build_graph();
    TITAN_ASSERT_EQ(g.node_count(), 5u);
    TITAN_ASSERT_FALSE(g.has_cycle());

    auto order = g.topological_sort();
    TITAN_ASSERT_EQ(order.size(), 5u);
}

TITAN_TEST(Pipeline, MapReduceGraph) {
    PipelineBuilder pb;
    pb.map_reduce("job", 3, noop, noop);
    auto g = pb.build_graph();
    TITAN_ASSERT_FALSE(g.has_cycle());
    auto levels = g.topological_levels();
    TITAN_ASSERT_EQ(levels.size(), 3u); // scatter, mappers, gather
}
