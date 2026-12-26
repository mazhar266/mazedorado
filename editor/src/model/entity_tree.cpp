#include "model/entity_tree.hpp"

#include <algorithm>

#include "maze/ecs/registry.hpp"

namespace maze::editor {

namespace {

struct Walk {
    const Registry& registry;
    const std::function<bool(Entity)>& open;
    const std::function<bool(Entity)>& matches;
    std::vector<TreeRow> rows;

    // Returns whether the entity or something below it is shown.
    bool add(Entity e, int depth) {
        const std::vector<Entity>& children = registry.children(e);
        const std::size_t place = rows.size();
        const bool is_open = !children.empty() && (matches || open(e));
        rows.push_back({e, depth, !children.empty(), is_open});
        bool found = !matches || matches(e);
        if (is_open)
            for (const Entity child : children)
                found = add(child, depth + 1) || found;
        if (!found) rows.resize(place);
        return found;
    }
};

}  // namespace

std::vector<TreeRow> tree_rows(const Registry& registry, const std::function<bool(Entity)>& open,
                               const std::function<bool(Entity)>& matches) {
    Walk walk{registry, open, matches, {}};
    for (const Entity e : registry.entities())
        if (!registry.parent(e)) walk.add(e, 0);
    // A match below a parent that does not match: the parent was kept, but its arrow should fit what is shown.
    for (std::size_t i = 0; i < walk.rows.size(); ++i)
        if (matches && i + 1 < walk.rows.size()) walk.rows[i].open = walk.rows[i + 1].depth > walk.rows[i].depth;
    return std::move(walk.rows);
}

}  // namespace maze::editor
