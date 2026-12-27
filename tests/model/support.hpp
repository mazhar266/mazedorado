#pragma once
#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "../support/glb_writer.hpp"
#include "maze/model/model.hpp"

inline maze::Result<maze::ModelData> read_model(maze::Bytes file, maze::Json options = maze::Json::object()) {
    maze::AssetSource source;
    source.info = {maze::AssetId("models/test"), "model", "test.glb", std::move(options)};
    source.data = std::move(file);
    source.read_relative = [](std::string_view name) -> maze::Result<maze::Bytes> {
        return maze::Error{"no file " + std::string(name)};
    };
    return maze::parse_model(source);
}
inline maze::ModelData good_model(const GlbWriter& writer, maze::Json options = maze::Json::object()) {
    maze::Result<maze::ModelData> model = read_model(writer.glb(), std::move(options));
    REQUIRE_MESSAGE(model.ok(), (model.ok() ? "" : model.error()));
    return std::move(model).value();
}

inline bool near(maze::Vec3 a, maze::Vec3 b, float limit = 1e-4f) { return length(a - b) <= limit; }

// PNG with 8 bit per channel (3 or 4 channels). The checksums are missing: the decoder does not look at them.
maze::Bytes make_png(int width, int height, const std::vector<std::uint8_t>& pixels);
maze::Bytes make_hdr(int width, int height, const std::vector<std::uint8_t>& rgbe);

// A square in the xy plane from 0 to 1 that faces +z, with an upright picture. Returns the attributes; `indices` gets
// the accessor.
maze::Json add_square(GlbWriter& w, int& indices);
// A bumpy square grid with n * n * 2 triangles.
maze::Json add_grid(GlbWriter& w, int n, int& indices);
// Everything that the importer reads in one small file: meshes, skin, animations, materials, pictures.
GlbWriter rich_model();
// What every loaded model must fulfil, whatever the file was.
void check_model(const maze::ModelData& model);
bool same_model(const maze::ModelData& a, const maze::ModelData& b);
