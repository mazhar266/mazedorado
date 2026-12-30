#pragma once
// The pictures of materials, skies and particles on a graphics card. One store for each device, so that several scene
// renderers, as in the editor, share them. Main thread.
#include <cstdint>
#include <map>
#include <memory>
#include <unordered_map>

#include "maze/gpu/device.hpp"
#include "maze/model/model.hpp"

namespace maze::scene {

// Without its large levels, which are empty then. What stays is enough for a list in the editor.
inline constexpr int kKeptLevel = 128;  // pixels in the larger direction
std::shared_ptr<const PreparedImage> small_levels(const PreparedImage& image);

class Pictures {
public:
    // The store of this device. It exists as long as somebody has it, which must end before the device does.
    static std::shared_ptr<Pictures> of(gpu::Device& device);

    explicit Pictures(gpu::Device& device) : device_(device) {}
    ~Pictures();
    Pictures(const Pictures&) = delete;
    Pictures& operator=(const Pictures&) = delete;

    // The keys are the objects of the AssetManager: hot reload makes a new object, and the old texture ends with it.
    struct Entry {
        std::weak_ptr<const ImageData> source;
        gpu::Texture texture;  // empty: it could not be made
        std::uint64_t bytes = 0;
    };
    const Entry* find(const ImageData* image) const;  // nullptr: never uploaded
    gpu::Texture upload(const std::shared_ptr<const ImageData>& image);  // empty: failed, with one error in the log
    void clean_up();  // frees the textures whose picture nobody has any more

    // RenderSettings3D::texture_detail for the next uploads. Several users can want something else: the finest counts.
    // True if that changes the result.
    bool set_detail(const void* user, float detail);
    void forget(const void* user) { wanted_.erase(user); }

    std::uint64_t bytes() const { return bytes_; }

private:
    float detail() const;
    void destroy(const Entry& entry);
    gpu::Device& device_;
    std::unordered_map<const ImageData*, Entry> entries_;
    std::map<const void*, float> wanted_;
    std::uint64_t bytes_ = 0;
};

}  // namespace maze::scene
