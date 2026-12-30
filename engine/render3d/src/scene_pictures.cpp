#include "scene_pictures.hpp"

#include <algorithm>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "maze/core/log.hpp"
#include "texture_levels.hpp"

namespace maze::scene {
namespace {

// How many of the largest levels stay away. Small pictures and skies are always complete.
std::size_t left_out(const ImageData& data, const PreparedImage& image, float detail) {
    constexpr int kSmall = 512;
    if (data.usage == ImageUsage::Hdr) return 0;
    const bool blocks = image.encoding == ImageEncoding::Bc7 || image.encoding == ImageEncoding::Bc5;
    std::size_t count = 0;
    int width = image.width, height = image.height;
    for (; detail < 0.71f && std::max(width, height) > kSmall; detail *= 2, ++count) {
        width = std::max(1, width / 2);
        height = std::max(1, height / 2);
        if (blocks && (width % 4 != 0 || height % 4 != 0)) break;  // Direct3D 12 wants whole blocks
    }
    return count;
}

}  // namespace

std::shared_ptr<const PreparedImage> small_levels(const PreparedImage& image) {
    auto result = std::make_shared<PreparedImage>();
    result->encoding = image.encoding;
    result->width = image.width;
    result->height = image.height;
    int size = std::max(image.width, image.height);
    for (const std::vector<std::byte>& level : image.levels) {
        result->levels.push_back(size <= kKeptLevel ? level : std::vector<std::byte>());
        size = std::max(1, size / 2);
    }
    return result;
}

std::shared_ptr<Pictures> Pictures::of(gpu::Device& device) {
    static std::vector<std::pair<const gpu::Device*, std::weak_ptr<Pictures>>> stores;
    std::erase_if(stores, [](const auto& store) { return store.second.expired(); });
    for (const auto& [owner, store] : stores)
        if (owner == &device) return store.lock();
    auto store = std::make_shared<Pictures>(device);
    stores.emplace_back(&device, store);
    return store;
}

Pictures::~Pictures() {
    for (const auto& [key, entry] : entries_)
        destroy(entry);
}

void Pictures::destroy(const Entry& entry) {
    if (entry.texture) device_.destroy(entry.texture);
    bytes_ -= entry.bytes;
}

void Pictures::clean_up() {
    std::erase_if(entries_, [&](const auto& item) {
        if (!item.second.source.expired()) return false;
        destroy(item.second);
        return true;
    });
}

const Pictures::Entry* Pictures::find(const ImageData* image) const {
    const auto known = entries_.find(image);
    return known == entries_.end() || known->second.source.expired() ? nullptr : &known->second;
}

gpu::Texture Pictures::upload(const std::shared_ptr<const ImageData>& data) {
    if (const auto old = entries_.find(data.get()); old != entries_.end()) {
        destroy(old->second);
        entries_.erase(old);
    }
    Entry& entry = entries_[data.get()];
    entry.source = data;
    // Without an ImagePrepare the levels are made here.
    const PreparedImage* image = data->prepared.get();
    std::optional<PreparedImage> made;
    if (!image) image = &made.emplace(make_levels(*data));
    const std::size_t first = left_out(*data, *image, detail());
    const std::vector<std::span<const std::byte>> levels(image->levels.begin() + static_cast<std::ptrdiff_t>(first),
                                                         image->levels.end());
    const bool srgb = data->usage == ImageUsage::Color;
    gpu::TextureDesc desc{.width = std::max(1, image->width >> first),
                          .height = std::max(1, image->height >> first),
                          .mips = static_cast<int>(levels.size()),
                          .name = "picture"};
    switch (image->encoding) {
    case ImageEncoding::Rgba8: desc.format = srgb ? gpu::Format::RGBA8Srgb : gpu::Format::RGBA8Unorm; break;
    case ImageEncoding::RgbaHalf: desc.format = gpu::Format::RGBA16Float; break;
    case ImageEncoding::Bc7: desc.format = srgb ? gpu::Format::BC7Srgb : gpu::Format::BC7Unorm; break;
    case ImageEncoding::Bc5: desc.format = gpu::Format::BC5Unorm; break;
    }
    const Result<gpu::Texture> created = device_.create_texture(desc, levels);
    if (!created) {
        log::error("cannot use a picture: {}", created.error());
        return {};
    }
    for (const std::span<const std::byte> level : levels)
        entry.bytes += level.size();
    bytes_ += entry.bytes;
    return entry.texture = created.value();
}

float Pictures::detail() const {
    float finest = 0.0f;
    for (const auto& [user, detail] : wanted_)
        finest = std::max(finest, detail);
    return wanted_.empty() ? 1.0f : finest;
}

bool Pictures::set_detail(const void* user, float value) {
    const float before = detail();
    wanted_[user] = value;
    return detail() != before;
}

}  // namespace maze::scene
