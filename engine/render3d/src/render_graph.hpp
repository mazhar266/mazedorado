#pragma once
// One frame as a list of passes. Each pass says which textures and buffers it reads and writes, and in which state. From
// that the graph finds the order, the barriers, which passes nobody needs, and the memory of short-lived textures.
//
//   RenderGraph graph;
//   const GraphTexture hdr = graph.create({.format = Format::RGBA16Float, .width = w, .height = h, .name = "hdr"});
//   graph.add_pass("sky").write(hdr, State::ColorTarget).run([=](PassContext& pass) { ...pass.view(hdr)... });
//   graph.add_pass("show").read(hdr, State::ShaderReadGraphics).write(screen, State::ColorTarget).run(...);
//   Result<void> result = graph.compile();   // no graphics card needed
//   if (result) result = pool.execute(graph, device, commands);
//
// Rules:
//   - A pass that reads a resource sees what the passes added before it have written. So passes that depend on each other
//     are added in the order of the work; independent ones may run in another order, to need fewer barriers.
//   - A pass runs only if its result reaches an imported resource, or if it is marked with keep().
//   - A pass uses each resource in one state. Reading and writing at once: only write().
//   - The usage flags of created textures come from the states.
//   - A resource has one state as a whole. A pass that works level by level inside of one texture uses
//     CommandList::barrier itself, and leaves the whole texture in the state that it declared.
#include <functional>
#include <string>
#include <vector>

#include "maze/gpu/device.hpp"

namespace maze {

class RenderGraph;
class RenderGraphPool;

std::uint64_t texture_bytes(const gpu::TextureDesc& desc);
std::uint64_t texture_bytes(const gpu::Device& device, gpu::Texture texture);  // 0: no such texture

struct GraphTexture {
    std::uint32_t index = 0;
    std::uint32_t graph = 0;  // 0: none
    explicit operator bool() const { return graph != 0; }
    bool operator==(const GraphTexture&) const = default;
};
struct GraphBuffer {
    std::uint32_t index = 0;
    std::uint32_t graph = 0;
    explicit operator bool() const { return graph != 0; }
    bool operator==(const GraphBuffer&) const = default;
};

// What a running pass gets. Only resources that the pass has declared are accessible.
class PassContext {
public:
    gpu::Device& device;
    gpu::CommandList& commands;
    gpu::Texture texture(GraphTexture t) const;
    gpu::TextureView view(GraphTexture t) const { return {.texture = texture(t)}; }
    gpu::Buffer buffer(GraphBuffer b) const;

private:
    friend class RenderGraphPool;
    PassContext(gpu::Device& d, gpu::CommandList& c, const RenderGraph& graph,
                const std::vector<gpu::Texture>& textures, std::size_t pass)
        : device(d), commands(c), graph_(graph), textures_(textures), pass_(pass) {}
    const RenderGraph& graph_;
    const std::vector<gpu::Texture>& textures_;
    std::size_t pass_;
};

class RenderGraph {
public:
    using Run = std::function<void(PassContext&)>;

    class PassBuilder {
    public:
        PassBuilder& read(GraphTexture t, gpu::State state) { return use(t, state, false); }
        PassBuilder& read(GraphBuffer b, gpu::State state) { return use(b, state, false); }
        PassBuilder& write(GraphTexture t, gpu::State state) { return use(t, state, true); }
        PassBuilder& write(GraphBuffer b, gpu::State state) { return use(b, state, true); }
        PassBuilder& keep();  // has an effect that the graph does not see
        void run(Run run);

    private:
        friend class RenderGraph;
        PassBuilder(RenderGraph& graph, std::size_t pass) : graph_(graph), pass_(pass) {}
        PassBuilder& use(GraphTexture t, gpu::State state, bool write);
        PassBuilder& use(GraphBuffer b, gpu::State state, bool write);
        RenderGraph& graph_;
        std::size_t pass_;
    };

    RenderGraph();

    // Lives only between its first and its last use in this frame. `usage` is ignored: it follows from the states.
    GraphTexture create(gpu::TextureDesc desc);
    // Belongs to the caller. Its contents count as valid, unless `undefined`: then a pass must write it first.
    GraphTexture import(std::string name, gpu::Texture texture, bool undefined = false);
    GraphBuffer import(std::string name, gpu::Buffer buffer, bool undefined = false);
    PassBuilder add_pass(std::string name);

    // Finds mistakes and makes the plan. The errors name the pass and the resource.
    Result<void> compile();

    // The plan, valid after compile.
    struct Barrier {
        bool is_buffer = false;
        std::uint32_t resource = 0;
        // Unknown for the first use in a frame: what the last frame left. Then `first` is set.
        gpu::State before = gpu::State::Undefined;
        gpu::State after = gpu::State::Undefined;
        bool first = false;
        bool operator==(const Barrier&) const = default;
    };
    struct PlannedPass {
        std::size_t pass = 0;  // in the order of add_pass
        std::vector<Barrier> barriers;  // before it
    };
    const std::vector<PlannedPass>& plan() const { return plan_; }
    std::vector<std::string> pass_names() const;  // that run, in order
    // Created textures that share a slot use the same memory. -1: imported or not used.
    int memory_slot(GraphTexture t) const { return textures_[t.index].slot; }
    const gpu::TextureDesc& desc(GraphTexture t) const { return textures_[t.index].desc; }
    const std::string& name(GraphTexture t) const { return textures_[t.index].name; }

private:
    friend class RenderGraphPool;
    friend class PassContext;
    struct Resource {
        std::string name;
        bool imported = false;
        bool undefined = false;
        gpu::TextureDesc desc;
        gpu::Texture texture;
        gpu::Buffer buffer;
        int slot = -1;
    };
    struct Use {
        bool is_buffer = false;
        std::uint32_t resource = 0;
        gpu::State state = gpu::State::Undefined;
        bool write = false;
    };
    struct Pass {
        std::string name;
        std::vector<Use> uses;
        Run run;
        bool keep = false;
    };
    void add_use(std::size_t pass, const Use& use, std::uint32_t graph);
    const Resource& resource(const Use& use) const {
        return use.is_buffer ? buffers_[use.resource] : textures_[use.resource];
    }
    void share_memory();

    std::uint32_t id_ = 0;
    std::vector<Resource> textures_;
    std::vector<Resource> buffers_;
    std::vector<Pass> passes_;
    std::string error_;  // the first mistake made while adding
    bool compiled_ = false;
    std::vector<PlannedPass> plan_;
    std::vector<gpu::TextureDesc> slots_;
};

// Runs graphs and keeps the short-lived textures for the next frames.
class RenderGraphPool {
public:
    RenderGraphPool() = default;
    RenderGraphPool(const RenderGraphPool&) = delete;
    RenderGraphPool& operator=(const RenderGraphPool&) = delete;

    // After compile. Each pass gets a label for debuggers and timings.
    Result<void> execute(const RenderGraph& graph, gpu::Device& device, gpu::CommandList& commands);
    void clear(gpu::Device& device);  // before the end of the device
    std::size_t size() const { return entries_.size(); }
    std::uint64_t memory() const;  // bytes, of the textures that the last graph used

private:
    static constexpr int kFramesUnused = 8;  // then a texture is freed
    struct Entry {
        gpu::TextureDesc desc;
        gpu::Texture texture;
        int unused = 0;
        bool taken = false;
    };
    std::vector<Entry> entries_;
};

}  // namespace maze
