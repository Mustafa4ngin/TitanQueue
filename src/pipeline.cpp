#include <titanqueue/pipeline.hpp>
#include <stdexcept>

namespace titanqueue {

PipelineBuilder::PipelineBuilder() = default;

TaskId PipelineBuilder::add_internal(const std::string& name, TaskFunction work,
                                      TaskPriority priority) {
    if (name_index_.count(name))
        throw TitanError("Duplicate stage name: " + name);
    TaskId id = id_gen_.next();
    stages_.push_back({id, name, priority, std::move(work)});
    name_index_[name] = stages_.size() - 1;
    return id;
}

PipelineBuilder& PipelineBuilder::add_stage(const std::string& name,
                                             TaskFunction work,
                                             TaskPriority priority) {
    add_internal(name, std::move(work), priority);
    return *this;
}

PipelineBuilder& PipelineBuilder::add_stage_after(
    const std::string& name, const std::string& dependency,
    TaskFunction work, TaskPriority priority) {
    if (!name_index_.count(dependency))
        throw TitanError("Dependency not found: " + dependency);
    add_internal(name, std::move(work), priority);
    edges_.push_back({dependency, name});
    return *this;
}

PipelineBuilder& PipelineBuilder::add_stage_after_all(
    const std::string& name, const std::vector<std::string>& dependencies,
    TaskFunction work, TaskPriority priority) {
    for (auto& dep : dependencies) {
        if (!name_index_.count(dep))
            throw TitanError("Dependency not found: " + dep);
    }
    add_internal(name, std::move(work), priority);
    for (auto& dep : dependencies) {
        edges_.push_back({dep, name});
    }
    return *this;
}

PipelineBuilder& PipelineBuilder::chain(
    const std::vector<std::string>& stage_names,
    const std::vector<TaskFunction>& works) {
    if (stage_names.size() != works.size())
        throw TitanError("chain: names and works must have same size");
    if (stage_names.empty()) return *this;

    add_internal(stage_names[0], works[0], TaskPriority::Normal);
    for (size_t i = 1; i < stage_names.size(); ++i) {
        add_internal(stage_names[i], works[i], TaskPriority::Normal);
        edges_.push_back({stage_names[i - 1], stage_names[i]});
    }
    return *this;
}

PipelineBuilder& PipelineBuilder::fan_out(
    const std::string& source,
    const std::vector<std::string>& targets,
    const std::vector<TaskFunction>& works) {
    if (targets.size() != works.size())
        throw TitanError("fan_out: targets and works must have same size");
    if (!name_index_.count(source))
        throw TitanError("fan_out source not found: " + source);

    for (size_t i = 0; i < targets.size(); ++i) {
        add_internal(targets[i], works[i], TaskPriority::Normal);
        edges_.push_back({source, targets[i]});
    }
    return *this;
}

PipelineBuilder& PipelineBuilder::fan_in(
    const std::vector<std::string>& sources,
    const std::string& target,
    TaskFunction work) {
    for (auto& src : sources) {
        if (!name_index_.count(src))
            throw TitanError("fan_in source not found: " + src);
    }
    add_internal(target, std::move(work), TaskPriority::Normal);
    for (auto& src : sources) {
        edges_.push_back({src, target});
    }
    return *this;
}

PipelineBuilder& PipelineBuilder::diamond(
    const std::string& start_name, TaskFunction start_work,
    const std::vector<std::string>& middle_names,
    const std::vector<TaskFunction>& middle_works,
    const std::string& end_name, TaskFunction end_work) {
    if (middle_names.size() != middle_works.size())
        throw TitanError("diamond: middle names and works must match");

    add_internal(start_name, std::move(start_work), TaskPriority::Normal);
    for (size_t i = 0; i < middle_names.size(); ++i) {
        add_internal(middle_names[i], middle_works[i], TaskPriority::Normal);
        edges_.push_back({start_name, middle_names[i]});
    }
    add_internal(end_name, std::move(end_work), TaskPriority::Normal);
    for (auto& mid : middle_names) {
        edges_.push_back({mid, end_name});
    }
    return *this;
}

PipelineBuilder& PipelineBuilder::map_reduce(
    const std::string& prefix, int num_mappers,
    TaskFunction mapper, TaskFunction reducer) {
    std::string scatter_name = prefix + "_scatter";
    std::string gather_name = prefix + "_gather";

    add_internal(scatter_name, [] { return std::any{}; }, TaskPriority::Normal);

    std::vector<std::string> mapper_names;
    for (int i = 0; i < num_mappers; ++i) {
        std::string name = prefix + "_map_" + std::to_string(i);
        add_internal(name, mapper, TaskPriority::Normal);
        edges_.push_back({scatter_name, name});
        mapper_names.push_back(name);
    }

    add_internal(gather_name, std::move(reducer), TaskPriority::Normal);
    for (auto& mn : mapper_names) {
        edges_.push_back({mn, gather_name});
    }

    return *this;
}

TaskGraph PipelineBuilder::build_graph() const {
    TaskGraph g;
    for (auto& stage : stages_) {
        g.add_node_with_id(stage.id, stage.name);
    }
    for (auto& edge : edges_) {
        auto from_it = name_index_.find(edge.from);
        auto to_it = name_index_.find(edge.to);
        if (from_it != name_index_.end() && to_it != name_index_.end()) {
            g.add_edge(stages_[from_it->second].id,
                       stages_[to_it->second].id);
        }
    }
    return g;
}

std::unordered_map<std::string, TaskDescriptor> PipelineBuilder::build_tasks() const {
    std::unordered_map<std::string, TaskDescriptor> result;
    for (auto& stage : stages_) {
        TaskDescriptor desc;
        desc.id = stage.id;
        desc.name = stage.name;
        desc.priority = stage.priority;
        desc.work = stage.work;
        result[stage.name] = std::move(desc);
    }
    return result;
}

bool PipelineBuilder::has_stage(const std::string& name) const {
    return name_index_.count(name) > 0;
}

TaskId PipelineBuilder::stage_id(const std::string& name) const {
    auto it = name_index_.find(name);
    if (it == name_index_.end())
        throw TitanError("Stage not found: " + name);
    return stages_[it->second].id;
}

void PipelineBuilder::clear() {
    stages_.clear();
    edges_.clear();
    name_index_.clear();
}

std::vector<std::string> PipelineBuilder::stage_names() const {
    std::vector<std::string> names;
    names.reserve(stages_.size());
    for (auto& s : stages_) names.push_back(s.name);
    return names;
}

} // namespace titanqueue
