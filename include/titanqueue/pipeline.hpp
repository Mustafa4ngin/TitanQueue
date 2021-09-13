#pragma once
#include "common.hpp"
#include "graph.hpp"
#include "task.hpp"
#include <string>
#include <vector>
#include <functional>
#include <unordered_map>

namespace titanqueue {

class PipelineBuilder {
public:
    PipelineBuilder();

    PipelineBuilder& add_stage(const std::string& name, TaskFunction work,
                                TaskPriority priority = TaskPriority::Normal);
    PipelineBuilder& add_stage_after(const std::string& name,
                                      const std::string& dependency,
                                      TaskFunction work,
                                      TaskPriority priority = TaskPriority::Normal);
    PipelineBuilder& add_stage_after_all(const std::string& name,
                                          const std::vector<std::string>& dependencies,
                                          TaskFunction work,
                                          TaskPriority priority = TaskPriority::Normal);

    PipelineBuilder& chain(const std::vector<std::string>& stage_names,
                            const std::vector<TaskFunction>& works);

    PipelineBuilder& fan_out(const std::string& source,
                              const std::vector<std::string>& targets,
                              const std::vector<TaskFunction>& works);

    PipelineBuilder& fan_in(const std::vector<std::string>& sources,
                             const std::string& target,
                             TaskFunction work);

    PipelineBuilder& diamond(const std::string& start_name, TaskFunction start_work,
                              const std::vector<std::string>& middle_names,
                              const std::vector<TaskFunction>& middle_works,
                              const std::string& end_name, TaskFunction end_work);

    PipelineBuilder& map_reduce(const std::string& prefix,
                                 int num_mappers,
                                 TaskFunction mapper,
                                 TaskFunction reducer);

    struct StageInfo {
        TaskId id;
        std::string name;
        TaskPriority priority;
        TaskFunction work;
    };

    struct EdgePair {
        std::string from;
        std::string to;
    };

    const std::vector<StageInfo>& stages() const { return stages_; }
    const std::vector<EdgePair>& dependencies() const { return edges_; }

    TaskGraph build_graph() const;
    std::unordered_map<std::string, TaskDescriptor> build_tasks() const;

    size_t stage_count() const { return stages_.size(); }
    bool has_stage(const std::string& name) const;
    TaskId stage_id(const std::string& name) const;

    void clear();
    std::vector<std::string> stage_names() const;

private:
    TaskId add_internal(const std::string& name, TaskFunction work,
                         TaskPriority priority);

    std::vector<StageInfo> stages_;
    std::vector<EdgePair> edges_;
    std::unordered_map<std::string, size_t> name_index_;
    IdGenerator id_gen_;
};

} // namespace titanqueue
