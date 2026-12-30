#include "render_graph.hpp"

#include <algorithm>
#include <atomic>
#include <format>

#include "maze/core/log.hpp"

namespace maze {

using gpu::State;
using gpu::TextureUsage;

namespace {

bool writes(State state) {
    return state == State::ShaderWriteGraphics || state == State::ShaderWriteCompute || state == State::ColorTarget ||
           state == State::DepthWrite || state == State::CopyDestination || state == State::ResolveTarget;
}

TextureUsage usage_for(State state) {
    switch (state) {
    case State::ColorTarget:
    case State::ResolveTarget: return TextureUsage::ColorTarget;
    case State::DepthWrite: return TextureUsage::DepthTarget;
    case State::DepthRead: return TextureUsage::DepthTarget | TextureUsage::ShaderRead;
    case State::ShaderWriteGraphics:
    case State::ShaderWriteCompute: return TextureUsage::ShaderWrite;
    case State::ShaderRead:
    case State::ShaderReadGraphics:
    case State::ShaderReadCompute: return TextureUsage::ShaderRead;
    default: return TextureUsage::None;
    }
}

bool fits_texture(State state) {
    return usage_for(state) != TextureUsage::None || state == State::CopySource || state == State::CopyDestination ||
           state == State::Present;
}

// Everything but the name.
bool same_memory(const gpu::TextureDesc& a, const gpu::TextureDesc& b) {
    return a.type == b.type && a.format == b.format && a.width == b.width && a.height == b.height &&
           a.depth == b.depth && a.layers == b.layers && a.mips == b.mips && a.samples == b.samples &&
           a.usage == b.usage;
}

std::uint32_t next_id() {
    static std::atomic<std::uint32_t> last = 0;
    std::uint32_t id = ++last;
    return id == 0 ? ++last : id;  // 0 is "no graph"
}

}  // namespace

// --- building ----------------------------------------------------------------------

RenderGraph::RenderGraph() : id_(next_id()) {}

GraphTexture RenderGraph::create(gpu::TextureDesc desc) {
    Resource r;
    r.name = desc.name;
    // Only what the states of the passes ask for; the default of TextureDesc would add reading.
    desc.usage = TextureUsage::None;
    r.desc = std::move(desc);
    textures_.push_back(std::move(r));
    return {static_cast<std::uint32_t>(textures_.size() - 1), id_};
}

GraphTexture RenderGraph::import(std::string name, gpu::Texture texture, bool undefined) {
    if (!texture && error_.empty()) error_ = std::format("import: the texture '{}' does not exist", name);
    Resource r;
    r.name = std::move(name);
    r.imported = true;
    r.undefined = undefined;
    r.texture = texture;
    textures_.push_back(std::move(r));
    return {static_cast<std::uint32_t>(textures_.size() - 1), id_};
}

GraphBuffer RenderGraph::import(std::string name, gpu::Buffer buffer, bool undefined) {
    if (!buffer && error_.empty()) error_ = std::format("import: the buffer '{}' does not exist", name);
    Resource r;
    r.name = std::move(name);
    r.imported = true;
    r.undefined = undefined;
    r.buffer = buffer;
    buffers_.push_back(std::move(r));
    return {static_cast<std::uint32_t>(buffers_.size() - 1), id_};
}

RenderGraph::PassBuilder RenderGraph::add_pass(std::string name) {
    if (compiled_ && error_.empty()) error_ = std::format("pass '{}' was added after compile", name);
    passes_.push_back({.name = std::move(name), .uses = {}, .run = {}, .keep = false});
    return PassBuilder(*this, passes_.size() - 1);
}

RenderGraph::PassBuilder& RenderGraph::PassBuilder::keep() {
    graph_.passes_[pass_].keep = true;
    return *this;
}
void RenderGraph::PassBuilder::run(Run run) { graph_.passes_[pass_].run = std::move(run); }
RenderGraph::PassBuilder& RenderGraph::PassBuilder::use(GraphTexture t, State state, bool write) {
    graph_.add_use(pass_, {.is_buffer = false, .resource = t.index, .state = state, .write = write}, t.graph);
    return *this;
}
RenderGraph::PassBuilder& RenderGraph::PassBuilder::use(GraphBuffer b, State state, bool write) {
    graph_.add_use(pass_, {.is_buffer = true, .resource = b.index, .state = state, .write = write}, b.graph);
    return *this;
}

void RenderGraph::add_use(std::size_t index, const Use& use, std::uint32_t graph) {
    if (!error_.empty()) return;
    Pass& pass = passes_[index];
    const std::size_t count = use.is_buffer ? buffers_.size() : textures_.size();
    if (graph != id_ || use.resource >= count) {
        error_ = std::format("pass '{}' uses a {} that is not part of this graph", pass.name,
                             use.is_buffer ? "buffer" : "texture");
        return;
    }
    Resource& r = use.is_buffer ? buffers_[use.resource] : textures_[use.resource];
    const auto wrong = [&](std::string_view what) {
        error_ = std::format("pass '{}', '{}': {}", pass.name, r.name, what);
    };
    if (use.write && !writes(use.state)) return wrong("write() needs a state that writes");
    if (!use.write && (writes(use.state) || use.state == State::Undefined))
        return wrong("read() needs a state that reads");
    if (!use.is_buffer && !fits_texture(use.state)) return wrong("this state is only for buffers");
    for (const Use& other : pass.uses) {
        if (other.is_buffer == use.is_buffer && other.resource == use.resource)
            return wrong("is used twice; a pass has one state for each resource");
    }
    if (!use.is_buffer) r.desc.usage |= usage_for(use.state);
    pass.uses.push_back(use);
}

// --- the plan ----------------------------------------------------------------------

Result<void> RenderGraph::compile() {
    if (compiled_ && error_.empty()) error_ = "compile was called twice";
    if (!error_.empty()) return Error{"render graph: " + error_};
    compiled_ = true;
    const auto wrong = [](const std::string& what) { return Error{"render graph: " + what}; };

    // Dependencies. A write waits for the writer and all readers before it, a read for the last writer.
    struct History {
        int writer = -1;
        std::vector<std::size_t> readers;
    };
    std::vector<History> texture_history(textures_.size());
    std::vector<History> buffer_history(buffers_.size());
    std::vector<std::vector<std::size_t>> needs(passes_.size());  // results that the pass uses
    std::vector<std::vector<std::size_t>> after(passes_.size());  // must be finished, whether used or not
    for (std::size_t i = 0; i < passes_.size(); ++i) {
        const Pass& pass = passes_[i];
        if (!pass.run) return wrong(std::format("pass '{}' has no function to run", pass.name));
        for (const Use& use : pass.uses) {
            History& history = (use.is_buffer ? buffer_history : texture_history)[use.resource];
            const Resource& r = resource(use);
            if (history.writer >= 0) {
                const auto writer = static_cast<std::size_t>(history.writer);
                // A later write may keep a part of the old contents (blending, one of several layers).
                needs[i].push_back(writer);
                after[i].push_back(writer);
            } else if (!use.write && (!r.imported || r.undefined)) {
                return wrong(
                    std::format("pass '{}' reads '{}', which no pass before it has written", pass.name, r.name));
            }
            if (use.write) {
                after[i].insert(after[i].end(), history.readers.begin(), history.readers.end());
                history.readers.clear();
                history.writer = static_cast<int>(i);
            } else {
                history.readers.push_back(i);
            }
        }
    }

    // Which passes have an effect. Dependencies point backwards, so one round from the end is enough.
    std::vector<bool> used(passes_.size(), false);
    for (std::size_t i = passes_.size(); i-- > 0;) {
        const Pass& pass = passes_[i];
        used[i] = used[i] || pass.keep ||
                  std::ranges::any_of(pass.uses, [&](const Use& u) { return u.write && resource(u).imported; });
        if (!used[i]) continue;
        for (const std::size_t need : needs[i])
            used[need] = true;
    }

    // Passes of the same level do not depend on each other, so their barriers can be made at once.
    std::vector<int> level(passes_.size(), 0);
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < passes_.size(); ++i) {
        if (!used[i]) continue;
        for (const std::size_t other : after[i]) {
            if (used[other]) level[i] = std::max(level[i], level[other] + 1);
        }
        order.push_back(i);
    }
    std::ranges::stable_sort(order, {}, [&](std::size_t i) { return level[i]; });

    // Barriers: at the start of a level, for everything that the level uses. Several reads in one level, or in levels
    // without a write in between, get one barrier with all of their states.
    struct Current {
        State state = State::Undefined;
        bool known = false;
        std::size_t barrier_pass = 0;  // place in plan_ and in its list, to add more reading states later
        std::size_t barrier_index = 0;
        std::size_t last_use = 0;  // place in plan_
        bool reading = false;
    };
    std::vector<Current> texture_state(textures_.size());
    std::vector<Current> buffer_state(buffers_.size());
    plan_.clear();
    std::size_t level_start = 0;
    for (std::size_t n = 0; n < order.size(); ++n) {
        plan_.push_back({.pass = order[n], .barriers = {}});
        if (n > 0 && level[order[n]] != level[order[n - 1]]) level_start = n;
        for (const Use& use : passes_[order[n]].uses) {
            Current& current = (use.is_buffer ? buffer_state : texture_state)[use.resource];
            const std::size_t last_use = current.last_use;
            current.last_use = n;
            const bool depth_read = use.state == State::DepthRead || current.state == State::DepthRead;
            if (!use.write && current.reading) {
                if (gpu::has(current.state, use.state)) continue;
                // DepthRead includes reading in shaders. Its layout differs from that of shader reading on some systems,
                // so the two are not mixed: DepthRead wins if it came first.
                if (current.state == State::DepthRead && gpu::has(State::ShaderRead, use.state)) continue;
                if (!depth_read && gpu::has(State::ShaderRead, use.state) &&
                    gpu::has(State::ShaderRead, current.state)) {
                    current.state |= use.state;
                    plan_[current.barrier_pass].barriers[current.barrier_index].after = current.state;
                    continue;
                }
                if (use.is_buffer && current.state != State::CopySource && use.state != State::CopySource) {
                    current.state |= use.state;
                    plan_[current.barrier_pass].barriers[current.barrier_index].after = current.state;
                    continue;
                }
            }
            // Two passes of one level can read a texture in states that do not go together: then the second gets its own.
            current.barrier_pass = current.known && last_use >= level_start ? n : level_start;
            std::vector<Barrier>& target = plan_[current.barrier_pass].barriers;
            target.push_back({.is_buffer = use.is_buffer,
                              .resource = use.resource,
                              .before = current.state,
                              .after = use.state,
                              .first = !current.known});
            current.barrier_index = target.size() - 1;
            current.state = use.state;
            current.known = true;
            current.reading = !use.write;
        }
    }
    share_memory();
    return {};
}

// Textures whose lives do not overlap share memory if they are alike.
void RenderGraph::share_memory() {
    struct Life {
        std::size_t first = 0, last = 0;
        bool used = false;
    };
    std::vector<Life> lives(textures_.size());
    for (std::size_t n = 0; n < plan_.size(); ++n) {
        for (const Use& use : passes_[plan_[n].pass].uses) {
            if (use.is_buffer) continue;
            Life& life = lives[use.resource];
            if (!life.used) life.first = n;
            life.used = true;
            life.last = n;
        }
    }
    // Barriers are made at the start of a level, before the passes of the level run. A texture is there from then on.
    for (std::size_t n = 0; n < plan_.size(); ++n) {
        for (const Barrier& b : plan_[n].barriers) {
            if (!b.is_buffer) lives[b.resource].first = std::min(lives[b.resource].first, n);
        }
    }
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < textures_.size(); ++i) {
        if (lives[i].used && !textures_[i].imported) order.push_back(i);
    }
    std::ranges::stable_sort(order, {}, [&](std::size_t i) { return lives[i].first; });
    std::vector<std::size_t> free_from;  // per slot: the last pass that uses it
    slots_.clear();
    for (const std::size_t i : order) {
        Resource& r = textures_[i];
        for (std::size_t s = 0; s < slots_.size() && r.slot < 0; ++s) {
            if (free_from[s] < lives[i].first && same_memory(slots_[s], r.desc)) r.slot = static_cast<int>(s);
        }
        if (r.slot < 0) {
            r.slot = static_cast<int>(slots_.size());
            slots_.push_back(r.desc);
            free_from.push_back(0);
        }
        free_from[static_cast<std::size_t>(r.slot)] = lives[i].last;
    }
}

std::vector<std::string> RenderGraph::pass_names() const {
    std::vector<std::string> names;
    for (const PlannedPass& p : plan_)
        names.push_back(passes_[p.pass].name);
    return names;
}

// --- running -----------------------------------------------------------------------

gpu::Texture PassContext::texture(GraphTexture t) const {
    const RenderGraph::Pass& pass = graph_.passes_[pass_];
    const bool declared = t.graph == graph_.id_ && std::ranges::any_of(pass.uses, [&](const RenderGraph::Use& u) {
                              return !u.is_buffer && u.resource == t.index;
                          });
    if (!declared) {
        log::error("render graph: pass '{}' uses a texture that it has not declared", pass.name);
        return {};
    }
    return textures_[t.index];
}

gpu::Buffer PassContext::buffer(GraphBuffer b) const {
    const RenderGraph::Pass& pass = graph_.passes_[pass_];
    const bool declared = b.graph == graph_.id_ && std::ranges::any_of(pass.uses, [&](const RenderGraph::Use& u) {
                              return u.is_buffer && u.resource == b.index;
                          });
    if (!declared) {
        log::error("render graph: pass '{}' uses a buffer that it has not declared", pass.name);
        return {};
    }
    return graph_.buffers_[b.index].buffer;
}

Result<void> RenderGraphPool::execute(const RenderGraph& graph, gpu::Device& device, gpu::CommandList& commands) {
    if (!graph.compiled_ || !graph.error_.empty()) return Error{"render graph: execute without a successful compile"};
    for (Entry& entry : entries_)
        entry.taken = false;
    std::vector<gpu::Texture> slots;
    for (const gpu::TextureDesc& desc : graph.slots_) {
        const auto found =
            std::ranges::find_if(entries_, [&](const Entry& e) { return !e.taken && same_memory(e.desc, desc); });
        if (found != entries_.end()) {
            found->taken = true;
            found->unused = 0;
            slots.push_back(found->texture);
            continue;
        }
        const Result<gpu::Texture> texture = device.create_texture(desc);
        if (!texture) return Error{"render graph: " + texture.error()};
        entries_.push_back({.desc = desc, .texture = texture.value(), .unused = 0, .taken = true});
        slots.push_back(texture.value());
    }
    std::erase_if(entries_, [&](Entry& e) {
        if (e.taken || ++e.unused <= kFramesUnused) return false;
        device.destroy(e.texture);
        return true;
    });

    std::vector<gpu::Texture> textures(graph.textures_.size());
    for (std::size_t i = 0; i < textures.size(); ++i) {
        const RenderGraph::Resource& r = graph.textures_[i];
        if (r.imported) {
            textures[i] = r.texture;
        } else if (r.slot >= 0) {
            textures[i] = slots[static_cast<std::size_t>(r.slot)];
        }
    }
    std::vector<gpu::TextureBarrier> batch;
    for (const RenderGraph::PlannedPass& planned : graph.plan_) {
        batch.clear();
        for (const RenderGraph::Barrier& b : planned.barriers) {
            // The device knows the state that the last frame, or another texture in the same memory, has left.
            if (b.is_buffer) {
                commands.transition(graph.buffers_[b.resource].buffer, b.after);
            } else if (b.first) {
                commands.transition(textures[b.resource], b.after);
            } else {
                batch.push_back({.texture = textures[b.resource], .before = b.before, .after = b.after});
            }
        }
        if (!batch.empty()) commands.barrier(batch);
        const RenderGraph::Pass& pass = graph.passes_[planned.pass];
        commands.begin_label(pass.name.c_str());
        PassContext context(device, commands, graph, textures, planned.pass);
        pass.run(context);
        commands.end_label();
    }
    return {};
}

std::uint64_t texture_bytes(const gpu::TextureDesc& desc) {
    const gpu::FormatInfo info = gpu::format_info(desc.format);
    std::uint64_t sum = 0;
    for (int mip = 0; mip < std::max(desc.mips, 1); ++mip) {
        const auto blocks = [&](int size) {
            return (static_cast<std::uint64_t>(std::max(size >> mip, 1)) + info.block_size - 1) / info.block_size;
        };
        sum += blocks(desc.width) * blocks(desc.height) * static_cast<std::uint64_t>(std::max(desc.depth >> mip, 1)) *
               info.block_bytes;
    }
    return sum * static_cast<std::uint64_t>(desc.layers) * static_cast<std::uint64_t>(desc.samples);
}
std::uint64_t texture_bytes(const gpu::Device& device, gpu::Texture texture) {
    const gpu::TextureDesc* desc = texture ? device.describe(texture) : nullptr;
    return desc ? texture_bytes(*desc) : 0;
}

std::uint64_t RenderGraphPool::memory() const {
    std::uint64_t sum = 0;
    for (const Entry& entry : entries_)
        if (entry.taken) sum += texture_bytes(entry.desc);
    return sum;
}

void RenderGraphPool::clear(gpu::Device& device) {
    for (const Entry& entry : entries_)
        device.destroy(entry.texture);
    entries_.clear();
}

}  // namespace maze
