#pragma once
// The rows of the entity list: a tree of parents and children, in the order of the scene.
#include <cstddef>
#include <functional>
#include <vector>

#include "maze/ecs/entity.hpp"

namespace maze {
class Registry;
}

namespace maze::editor {

struct TreeRow {
    Entity entity;
    int depth = 0;
    bool has_children = false;
    bool open = false;
};

// `open`: are the children of this entity shown? `matches`: with a search, only these are shown, and everything that is
// above them; what is closed is opened then. Empty: no search.
std::vector<TreeRow> tree_rows(const Registry& registry, const std::function<bool(Entity)>& open,
                               const std::function<bool(Entity)>& matches = {});

}  // namespace maze::editor
