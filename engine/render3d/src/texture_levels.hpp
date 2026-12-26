#pragma once
// The work behind textures.hpp. Any thread.
#include <optional>

#include "maze/model/model.hpp"

namespace maze {

// Every level, from the full size to 1 x 1. Colours are mixed as light, and by their alpha; normals keep their length.
PreparedImage make_levels(const ImageData& image);

bool can_compress(const ImageData& image);
PreparedImage compress(const PreparedImage& levels, ImageUsage usage);  // only if can_compress

// Files of prepared pictures. The key is made of the pixels and everything else that changes the result.
class TextureCache {
public:
    TextureCache(std::filesystem::path folder, std::uint64_t limit);
    static std::string key(const ImageData& image);
    std::optional<PreparedImage> read(const std::string& key, const ImageData& image) const;
    void write(const std::string& key, const PreparedImage& image);

private:
    void clean_up();
    std::filesystem::path folder_;
    std::uint64_t limit_;
    struct State;
    std::shared_ptr<State> state_;
};

}  // namespace maze
