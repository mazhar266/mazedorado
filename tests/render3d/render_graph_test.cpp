// The plan of the render graph needs no graphics card.
#include "render_graph.hpp"

#include <doctest/doctest.h>

using namespace maze;
using gpu::State;

namespace {

gpu::TextureDesc picture(const char* name, int size = 64, gpu::Format format = gpu::Format::RGBA8Unorm) {
    return {.format = format, .width = size, .height = size, .name = name};
}
const RenderGraph::Run nothing = [](PassContext&) {};
const gpu::Texture some_texture{.index = 1, .generation = 1};
const gpu::Buffer some_buffer{.index = 1, .generation = 1};
using Names = std::vector<std::string>;
using Barrier = RenderGraph::Barrier;

std::string error_of(RenderGraph& graph) {
    const Result<void> result = graph.compile();
    return result ? "" : result.error();
}

}  // namespace

TEST_CASE("passes run after what they read, and independent ones are brought together") {
    RenderGraph graph;
    const GraphTexture screen = graph.import("screen", some_texture);
    const GraphTexture shadow = graph.create(picture("shadow", 64, gpu::Format::Depth32Float));
    const GraphTexture lit = graph.create(picture("lit"));
    const GraphTexture depth = graph.create(picture("depth", 64, gpu::Format::Depth32Float));
    const GraphTexture small = graph.create(picture("small", 32));
    graph.add_pass("shadow").write(shadow, State::DepthWrite).run(nothing);
    graph.add_pass("depth").write(depth, State::DepthWrite).run(nothing);
    graph.add_pass("light")
        .read(shadow, State::ShaderReadGraphics)
        .read(depth, State::DepthRead)
        .write(lit, State::ColorTarget)
        .run(nothing);
    graph.add_pass("small").read(lit, State::ShaderReadGraphics).write(small, State::ColorTarget).run(nothing);
    graph.add_pass("show")
        .read(lit, State::ShaderReadGraphics)
        .read(small, State::ShaderReadGraphics)
        .write(screen, State::ColorTarget)
        .run(nothing);
    REQUIRE(graph.compile().ok());
    CHECK(graph.pass_names() == Names{"shadow", "depth", "light", "small", "show"});

    // Both maps are prepared at once, before the first pass.
    const auto& plan = graph.plan();
    REQUIRE(plan[0].barriers.size() == 2);
    CHECK(plan[0].barriers[0] ==
          Barrier{.resource = shadow.index, .before = State::Undefined, .after = State::DepthWrite, .first = true});
    CHECK(plan[1].barriers.empty());
    REQUIRE(plan[2].barriers.size() == 3);
    CHECK(plan[2].barriers[0] ==
          Barrier{.resource = shadow.index, .before = State::DepthWrite, .after = State::ShaderReadGraphics});
    CHECK(plan[2].barriers[1] ==
          Barrier{.resource = depth.index, .before = State::DepthWrite, .after = State::DepthRead});
    CHECK(plan[3].barriers.size() == 2);
    // `lit` is read twice in the same state: one barrier.
    REQUIRE(plan[4].barriers.size() == 2);
    CHECK(plan[4].barriers[0].resource == small.index);
    CHECK(plan[4].barriers[1].resource == screen.index);
    CHECK(gpu::has(graph.desc(depth).usage, gpu::TextureUsage::DepthTarget | gpu::TextureUsage::ShaderRead));
    CHECK_FALSE(gpu::has(graph.desc(depth).usage, gpu::TextureUsage::ColorTarget));
}

TEST_CASE("a pass without use for the result does not run") {
    RenderGraph graph;
    const GraphTexture screen = graph.import("screen", some_texture);
    const GraphTexture a = graph.create(picture("a")), b = graph.create(picture("b")), c = graph.create(picture("c"));
    graph.add_pass("first").write(a, State::ColorTarget).run(nothing);
    graph.add_pass("unused 1").read(a, State::ShaderRead).write(b, State::ColorTarget).run(nothing);
    graph.add_pass("unused 2").read(b, State::ShaderRead).write(c, State::ColorTarget).run(nothing);
    graph.add_pass("last").read(a, State::ShaderRead).write(screen, State::ColorTarget).run(nothing);
    graph.add_pass("measure").read(a, State::ShaderRead).keep().run(nothing);
    REQUIRE(graph.compile().ok());
    CHECK(graph.pass_names() == Names{"first", "last", "measure"});
    CHECK(graph.memory_slot(a) == 0);
    CHECK(graph.memory_slot(b) == -1);
    CHECK(graph.memory_slot(screen) == -1);
}

TEST_CASE("writes keep their order, also after reads") {
    RenderGraph graph;
    const GraphTexture screen = graph.import("screen", some_texture);
    const GraphBuffer list = graph.import("list", some_buffer, true);
    graph.add_pass("fill").write(list, State::ShaderWriteCompute).run(nothing);
    graph.add_pass("add").write(list, State::ShaderWriteCompute).run(nothing);
    graph.add_pass("draw").read(list, State::IndirectBuffer).write(screen, State::ColorTarget).run(nothing);
    graph.add_pass("draw more").read(list, State::ShaderReadGraphics).write(screen, State::ColorTarget).run(nothing);
    graph.add_pass("empty").write(list, State::CopyDestination).run(nothing);
    REQUIRE(graph.compile().ok());
    CHECK(graph.pass_names() == Names{"fill", "add", "draw", "draw more", "empty"});
    const auto& plan = graph.plan();
    // A barrier also between two writes in the same state.
    CHECK(plan[1].barriers == std::vector{Barrier{.is_buffer = true,
                                                  .resource = 0,
                                                  .before = State::ShaderWriteCompute,
                                                  .after = State::ShaderWriteCompute}});
    // The two ways of reading share one barrier.
    CHECK(plan[2].barriers[0].after == (State::IndirectBuffer | State::ShaderReadGraphics));
    REQUIRE(plan[3].barriers.size() == 1);  // the screen
    CHECK_FALSE(plan[3].barriers[0].is_buffer);
    CHECK(plan[4].barriers[0].before == (State::IndirectBuffer | State::ShaderReadGraphics));
}

TEST_CASE("states of reading that do not go together get their own barriers") {
    RenderGraph graph;
    const GraphTexture screen = graph.import("screen", some_texture);
    const GraphTexture other = graph.import("other", some_texture);
    const GraphTexture a = graph.create(picture("a"));
    graph.add_pass("make").write(a, State::ColorTarget).run(nothing);
    graph.add_pass("read").read(a, State::ShaderReadGraphics).write(screen, State::ColorTarget).run(nothing);
    graph.add_pass("copy").read(a, State::CopySource).write(other, State::CopyDestination).run(nothing);
    REQUIRE(graph.compile().ok());
    const auto& plan = graph.plan();
    CHECK(plan[1].barriers.front().after == State::ShaderReadGraphics);
    REQUIRE_FALSE(plan[2].barriers.empty());
    CHECK(plan[2].barriers.front() ==
          Barrier{.resource = a.index, .before = State::ShaderReadGraphics, .after = State::CopySource});
}

TEST_CASE("textures that are alike share memory when they do not live at the same time") {
    RenderGraph graph;
    const GraphTexture screen = graph.import("screen", some_texture);
    std::vector<GraphTexture> chain;
    for (int i = 0; i < 4; ++i) {
        chain.push_back(graph.create(picture("step")));
        auto pass = graph.add_pass("step");
        if (i > 0) pass.read(chain[static_cast<std::size_t>(i - 1)], State::ShaderRead);
        pass.write(chain.back(), State::ColorTarget).run(nothing);
    }
    const GraphTexture large = graph.create(picture("large", 128));
    graph.add_pass("large").read(chain.back(), State::ShaderRead).write(large, State::ColorTarget).run(nothing);
    graph.add_pass("show").read(large, State::ShaderRead).write(screen, State::ColorTarget).run(nothing);
    REQUIRE(graph.compile().ok());
    CHECK(graph.memory_slot(chain[0]) == 0);
    CHECK(graph.memory_slot(chain[1]) == 1);  // both are needed in the second pass
    CHECK(graph.memory_slot(chain[2]) == 0);
    CHECK(graph.memory_slot(chain[3]) == 1);
    CHECK(graph.memory_slot(large) == 2);
}

TEST_CASE("mistakes are named") {
    RenderGraph graph;
    const GraphTexture screen = graph.import("screen", some_texture);
    const GraphTexture a = graph.create(picture("a"));
    SUBCASE("reading before writing") {
        graph.add_pass("show").read(a, State::ShaderRead).write(screen, State::ColorTarget).run(nothing);
        CHECK(error_of(graph) == "render graph: pass 'show' reads 'a', which no pass before it has written");
    }
    SUBCASE("an imported texture without contents") {
        const GraphTexture empty = graph.import("empty", some_texture, true);
        graph.add_pass("show").read(empty, State::ShaderRead).write(screen, State::ColorTarget).run(nothing);
        CHECK(error_of(graph) == "render graph: pass 'show' reads 'empty', which no pass before it has written");
    }
    SUBCASE("reading and writing at once") {
        graph.add_pass("blur").write(a, State::ColorTarget).read(a, State::ShaderRead).run(nothing);
        CHECK(error_of(graph) ==
              "render graph: pass 'blur', 'a': is used twice; a pass has one state for each resource");
    }
    SUBCASE("wrong state") {
        graph.add_pass("draw").write(a, State::ShaderRead).run(nothing);
        CHECK(error_of(graph) == "render graph: pass 'draw', 'a': write() needs a state that writes");
    }
    SUBCASE("wrong state for reading") {
        graph.add_pass("draw").read(screen, State::ColorTarget).run(nothing);
        CHECK(error_of(graph) == "render graph: pass 'draw', 'screen': read() needs a state that reads");
    }
    SUBCASE("a state of buffers") {
        graph.add_pass("draw").read(screen, State::IndexBuffer).run(nothing);
        CHECK(error_of(graph) == "render graph: pass 'draw', 'screen': this state is only for buffers");
    }
    SUBCASE("another graph") {
        RenderGraph other;
        const GraphTexture b = other.create(picture("b"));
        graph.add_pass("draw").write(b, State::ColorTarget).run(nothing);
        CHECK(error_of(graph) == "render graph: pass 'draw' uses a texture that is not part of this graph");
    }
    SUBCASE("no texture at all") {
        graph.add_pass("draw").write(GraphTexture{}, State::ColorTarget).run(nothing);
        CHECK(error_of(graph) == "render graph: pass 'draw' uses a texture that is not part of this graph");
    }
    SUBCASE("nothing to run") {
        graph.add_pass("draw").write(screen, State::ColorTarget);
        CHECK(error_of(graph) == "render graph: pass 'draw' has no function to run");
    }
    SUBCASE("a missing texture") {
        graph.import("gone", gpu::Texture{});
        CHECK(error_of(graph) == "render graph: import: the texture 'gone' does not exist");
    }
    SUBCASE("compile twice") {
        CHECK(graph.compile().ok());
        CHECK(error_of(graph) == "render graph: compile was called twice");
    }
}
