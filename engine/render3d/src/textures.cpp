#include "maze/render3d/textures.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <format>
#include <fstream>
#include <mutex>
#include <random>
#include <system_error>

#include "maze/core/log.hpp"
#include "maze/gpu/device.hpp"
#include "scene_pictures.hpp"
#include "texture_levels.hpp"

namespace maze {
namespace {

namespace fs = std::filesystem;

constexpr std::uint32_t kVersion = 1;  // raise it when the same pixels give another result
constexpr const char* kEnding = ".mazetexture";

struct Hash {
    std::uint64_t a = 0x9E3779B97F4A7C15u, b = 0xC2B2AE3D27D4EB4Fu;
    static std::uint64_t mix(std::uint64_t v) {
        v = (v ^ (v >> 32)) * 0xD6E8FEB86659FD93u;
        v = (v ^ (v >> 32)) * 0xD6E8FEB86659FD93u;
        return v ^ (v >> 32);
    }
    void add(std::uint64_t v) {
        a = (a ^ v) * 0x9FB21C651E98DF25u;
        a ^= a >> 29;
        b = (b + v) * 0xA0761D6478BD642Fu;
        b ^= b >> 31;
    }
    void add(std::span<const std::byte> bytes) {
        add(bytes.size());
        for (std::size_t i = 0; i < bytes.size(); i += 8) {
            std::uint64_t v = 0;
            std::memcpy(&v, bytes.data() + i, std::min<std::size_t>(8, bytes.size() - i));
            add(v);
        }
    }
    std::uint64_t first() const { return mix(a); }
    std::uint64_t second() const { return mix(b + 1); }
};

struct Header {
    std::array<char, 8> magic{'M', 'A', 'Z', 'E', 'T', 'E', 'X', 0};
    std::uint32_t version = kVersion;
    std::uint32_t encoding = 0;
    std::uint32_t width = 0, height = 0;
    std::uint64_t size = 0;  // of what follows
    std::uint64_t check[2] = {};
    bool operator==(const Header&) const = default;
};
static_assert(sizeof(Header) == 48);

// Assigning {} would keep the memory.
void free_memory(std::vector<std::byte>& bytes) { std::vector<std::byte>().swap(bytes); }

std::size_t level_size(ImageEncoding encoding, int width, int height) {
    const auto area = [](int w, int h) { return static_cast<std::size_t>(w) * static_cast<std::size_t>(h); };
    switch (encoding) {
    case ImageEncoding::Rgba8: return area(width, height) * 4;
    case ImageEncoding::RgbaHalf: return area(width, height) * 8;
    case ImageEncoding::Bc7:
    case ImageEncoding::Bc5: break;
    }
    return area((width + 3) / 4, (height + 3) / 4) * 16;
}

Header header_for(const PreparedImage& image) {
    Header h;
    h.encoding = static_cast<std::uint32_t>(image.encoding);
    h.width = static_cast<std::uint32_t>(image.width);
    h.height = static_cast<std::uint32_t>(image.height);
    Hash hash;
    for (const std::vector<std::byte>& level : image.levels) {
        h.size += level.size();
        hash.add(level);
    }
    h.check[0] = hash.first();
    h.check[1] = hash.second();
    return h;
}

}  // namespace

// --- the cache -----------------------------------------------------------------------

struct TextureCache::State {
    std::mutex mutex;
    std::uint64_t added = 0;  // since the last clean-up
    std::atomic<bool> complained = false;
    std::atomic<std::uint32_t> counter = 0;
    std::uint32_t run = std::random_device{}();
};

TextureCache::TextureCache(fs::path folder, std::uint64_t limit)
    : folder_(std::move(folder)), limit_(limit), state_(std::make_shared<State>()) {
    std::error_code error;
    fs::create_directories(folder_, error);
    clean_up();
}

std::string TextureCache::key(const ImageData& image) {
    Hash hash;
    for (const std::uint64_t v : {std::uint64_t{kVersion}, static_cast<std::uint64_t>(image.width),
                                  static_cast<std::uint64_t>(image.height), static_cast<std::uint64_t>(image.usage)})
        hash.add(v);
    hash.add(image.pixels);
    return std::format("{:016x}{:016x}", hash.first(), hash.second());
}

// Nothing in the file is trusted: it can be cut off, damaged, or written by another version.
std::optional<PreparedImage> TextureCache::read(const std::string& key, const ImageData& image) const {
    const fs::path path = folder_ / (key + kEnding);
    std::ifstream file(path, std::ios::binary);
    if (!file) return {};
    Header header;
    if (!file.read(reinterpret_cast<char*>(&header), sizeof(header))) return {};
    PreparedImage result;
    result.width = image.width;
    result.height = image.height;
    result.encoding = image.usage == ImageUsage::Normal ? ImageEncoding::Bc5 : ImageEncoding::Bc7;
    std::uint64_t size = 0;
    std::vector<std::size_t> sizes;
    for (int w = image.width, h = image.height;; w = std::max(1, w / 2), h = std::max(1, h / 2)) {
        sizes.push_back(level_size(result.encoding, w, h));
        size += sizes.back();
        if (w == 1 && h == 1) break;
    }
    // Before any memory is taken for what the header says.
    if (header.magic != Header{}.magic || header.version != kVersion || header.size != size) return {};
    for (const std::size_t bytes : sizes) {
        std::vector<std::byte>& level = result.levels.emplace_back(bytes);
        if (!file.read(reinterpret_cast<char*>(level.data()), static_cast<std::streamsize>(bytes))) return {};
    }
    if (file.peek() != std::ifstream::traits_type::eof() || !(header_for(result) == header)) return {};
    file.close();
    std::error_code ignored;  // the clean-up keeps what was used lately
    fs::last_write_time(path, fs::file_time_type::clock::now(), ignored);
    return result;
}

void TextureCache::write(const std::string& key, const PreparedImage& image) {
    const Header header = header_for(image);
    // Another program, or another thread, never sees half a file.
    const fs::path temporary = folder_ / std::format("{}-{:08x}-{}.tmp", key, state_->run, state_->counter++);
    bool good = false;
    {
        std::ofstream file(temporary, std::ios::binary);
        file.write(reinterpret_cast<const char*>(&header), sizeof(header));
        for (const std::vector<std::byte>& level : image.levels)
            file.write(reinterpret_cast<const char*>(level.data()), static_cast<std::streamsize>(level.size()));
        file.close();
        good = file.good();
    }
    std::error_code error;
    if (good) fs::rename(temporary, folder_ / (key + kEnding), error);
    if (!good || error) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        if (!state_->complained.exchange(true))
            log::warn("compressed textures cannot be stored, so the next start is as slow as this one");
        return;
    }
    const std::scoped_lock lock(state_->mutex);
    state_->added += header.size;
    if (state_->added > limit_ / 8) clean_up();
}

// Deletes the files that were not used for the longest time, until there is some room again, and files that a program
// left behind when it was stopped.
void TextureCache::clean_up() {
    struct File {
        fs::path path;
        fs::file_time_type time;
        std::uint64_t size;
    };
    std::vector<File> files;
    std::uint64_t size = 0;
    std::error_code error;
    const auto now = fs::file_time_type::clock::now();
    for (fs::directory_iterator it(folder_, error), end; !error && it != end; it.increment(error)) {
        std::error_code problem;
        const fs::path& path = it->path();
        const fs::path ending = path.extension();
        if ((ending != kEnding && ending != ".tmp") || !it->is_regular_file(problem)) continue;
        File file{path, it->last_write_time(problem), it->file_size(problem)};
        if (problem) continue;
        if (ending == ".tmp") {
            if (now - file.time > std::chrono::hours(1)) fs::remove(path, problem);
            continue;
        }
        size += file.size;
        files.push_back(std::move(file));
    }
    state_->added = 0;
    if (size <= limit_) return;
    std::ranges::sort(files, {}, &File::time);
    for (const File& file : files) {
        if (size <= limit_ / 4 * 3) break;
        std::error_code problem;
        if (fs::remove(file.path, problem)) size -= file.size;
    }
}

// --- the public part -----------------------------------------------------------------

ImagePrepare make_texture_preparer(const gpu::Device& device, fs::path cache, std::uint64_t limit) {
    const bool possible = !cache.empty() && device.capabilities().texture_compression_bc &&
                          device.supports(gpu::Format::BC7Srgb, gpu::TextureUsage::ShaderRead) &&
                          device.supports(gpu::Format::BC5Unorm, gpu::TextureUsage::ShaderRead);
    const std::shared_ptr<TextureCache> files =
        possible ? std::make_shared<TextureCache>(std::move(cache), limit) : nullptr;
    return [files](ImageData& image) -> Result<void> {
        std::string key;
        const bool small = files && can_compress(image);
        if (small) {
            key = TextureCache::key(image);
            if (std::optional<PreparedImage> known = files->read(key, image)) {
                image.prepared = std::make_shared<const PreparedImage>(std::move(*known));
                free_memory(image.pixels);
                return {};
            }
        }
        PreparedImage levels = make_levels(std::move(image));
        free_memory(image.pixels);
        if (small) {
            levels = compress(levels, image.usage);
            files->write(key, levels);
        }
        image.prepared = std::make_shared<const PreparedImage>(std::move(levels));
        return {};
    };
}

ImageFinish make_texture_uploader(gpu::Device& device) {
    return [pictures = scene::Pictures::of(device)](const std::shared_ptr<ImageData>& image) {
        pictures->clean_up();  // also while nothing is drawn, as when scenes follow each other
        if (!image->prepared || !pictures->upload(image)) return;
        image->prepared = scene::small_levels(*image->prepared);
    };
}

ImageData small_picture(const ImageData& image, int size) {
    ImageData result;
    result.usage = image.usage;
    result.is_float = image.is_float;
    if (const PreparedImage* levels = image.prepared.get()) {
        std::size_t level = 0;
        result.width = levels->width;
        result.height = levels->height;
        while (level + 1 < levels->levels.size() &&
               (levels->levels[level].empty() || std::max(result.width, result.height) > size)) {
            result.width = std::max(1, result.width / 2);
            result.height = std::max(1, result.height / 2);
            ++level;
        }
        result.pixels = decode_level(*levels, level);
        return result;
    }
    // Each pixel is one of the picture.
    const float step = std::max(1.0f, static_cast<float>(std::max(image.width, image.height)) /
                                          static_cast<float>(std::max(size, 1)));
    result.width = std::max(1, static_cast<int>(static_cast<float>(image.width) / step));
    result.height = std::max(1, static_cast<int>(static_cast<float>(image.height) / step));
    const std::size_t bytes = image.is_float ? 16 : 4;
    for (int y = 0; y < result.height; ++y) {
        for (int x = 0; x < result.width; ++x) {
            const auto from =
                static_cast<std::size_t>(static_cast<float>(y) * step) * static_cast<std::size_t>(image.width) +
                static_cast<std::size_t>(static_cast<float>(x) * step);
            const auto begin = image.pixels.begin() + static_cast<std::ptrdiff_t>(from * bytes);
            result.pixels.insert(result.pixels.end(), begin, begin + static_cast<std::ptrdiff_t>(bytes));
        }
    }
    return result;
}

fs::path default_texture_cache() {
    const auto folder = [](const char* name) {
        const char* value = std::getenv(name);
        return value ? fs::path(value) : fs::path();
    };
#if defined(_WIN32)
    fs::path base = folder("LOCALAPPDATA");
#elif defined(__APPLE__)
    fs::path base = folder("HOME");
    if (!base.empty()) base = base / "Library" / "Caches";
#else
    fs::path base = folder("XDG_CACHE_HOME");
    if (!base.is_absolute()) {
        base = folder("HOME");
        if (!base.empty()) base /= ".cache";
    }
#endif
    return base.is_absolute() ? base / "mazedorado" / "textures" : fs::path();
}

}  // namespace maze
