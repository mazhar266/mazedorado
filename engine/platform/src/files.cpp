#include "maze/platform/files.hpp"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <format>
#include <fstream>
#include <random>
#include <system_error>

namespace maze {
namespace {

namespace fs = std::filesystem;

// Paths in JSON and from SDL are UTF-8 on every system.
fs::path from_utf8(std::string_view text) { return fs::path(std::u8string(text.begin(), text.end())); }
std::string to_utf8(const fs::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

std::string last_error() { return errno != 0 ? std::generic_category().message(errno) : "unknown error"; }

template <class Container> Result<Container> read_file(const fs::path& path) {
    std::error_code error;
    if (fs::is_directory(path, error)) return Error{std::format("cannot read {}: it is a folder", to_utf8(path))};
    errno = 0;
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return Error{std::format("cannot open {}: {}", to_utf8(path), last_error())};
    const std::streamoff size = file.tellg();
    file.seekg(0);
    Container data;
    data.resize(size > 0 ? static_cast<std::size_t>(size) : 0);
    file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!file) return Error{std::format("cannot read {}: {}", to_utf8(path), last_error())};
    return data;
}

fs::path temporary_name(const fs::path& path) {
    static const std::uint32_t run = std::random_device{}();
    static std::atomic<unsigned> counter{0};
    fs::path name = path;
    name += std::format(".{:08x}-{}.tmp", run, counter++);
    return name;
}

bool is_plain_name(std::string_view name) {
    return !name.empty() && name != "." && name != ".." && name.find_first_of("/\\:") == std::string_view::npos;
}

}  // namespace

Result<std::string> read_text(const fs::path& path) { return read_file<std::string>(path); }
Result<Bytes> read_bytes(const fs::path& path) { return read_file<Bytes>(path); }

Result<void> write_bytes(const fs::path& path, std::span<const std::byte> data) {
    std::error_code error;
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), error);
        if (error)
            return Error{std::format("cannot create folder {}: {}", to_utf8(path.parent_path()), error.message())};
    }
    const fs::path temporary = temporary_name(path);
    errno = 0;
    std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
    if (file) file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (file) file.close();
    if (!file) {
        const std::string reason = last_error();
        file.close();
        fs::remove(temporary, error);
        return Error{std::format("cannot write {}: {}", to_utf8(path), reason)};
    }
    fs::rename(temporary, path, error);
    if (error) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        return Error{std::format("cannot write {}: {}", to_utf8(path), error.message())};
    }
    return {};
}

Result<void> write_text(const fs::path& path, std::string_view text) {
    return write_bytes(path, std::as_bytes(std::span(text.data(), text.size())));
}

Result<fs::path> join_inside(const fs::path& root, std::string_view relative) {
    const auto refuse = [&](std::string_view why) { return Error{std::format("path \"{}\" {}", relative, why)}; };
    if (relative.empty()) return refuse("is empty");
    if (relative.find('\\') != std::string_view::npos) return refuse("must use / and not \\");
    if (relative.find('\0') != std::string_view::npos) return refuse("contains a zero character");
    const fs::path tail = from_utf8(relative);
    if (tail.is_absolute() || tail.has_root_path()) return refuse("must be relative");

    std::error_code error;
    const fs::path real_root = fs::weakly_canonical(fs::absolute(root, error), error);
    if (error) return refuse("cannot be resolved: " + error.message());
    const fs::path joined = root / tail;
    const fs::path real = fs::weakly_canonical(real_root / tail, error);
    if (error) return refuse("cannot be resolved: " + error.message());

    // Compare part by part: "/game-data" is not inside "/game".
    auto part = real.begin();
    for (const fs::path& expected : real_root) {
        if (expected.empty()) continue;  // a trailing separator
        if (part == real.end() || *part != expected) return refuse("leaves its folder");
        ++part;
    }
    return joined;
}

fs::path executable_dir() {
    const char* base = SDL_GetBasePath();
    return base ? from_utf8(base) : fs::current_path();
}

Result<fs::path> preference_dir(std::string_view organization, std::string_view app) {
    if (!is_plain_name(organization) || !is_plain_name(app))
        return Error{std::format("\"{}\" and \"{}\" cannot be used as folder names", organization, app)};
    if (const char* replaced = SDL_getenv("MAZE_PREF_DIR"); replaced && *replaced) {
        const fs::path dir = from_utf8(replaced) / from_utf8(organization) / from_utf8(app);
        std::error_code error;
        fs::create_directories(dir, error);
        if (error) return Error{std::format("cannot create folder {}: {}", to_utf8(dir), error.message())};
        return dir;
    }
    char* path = SDL_GetPrefPath(std::string(organization).c_str(), std::string(app).c_str());
    if (!path) return Error{std::format("there is no preference folder: {}", SDL_GetError())};
    fs::path dir = from_utf8(path);
    SDL_free(path);
    return dir;
}

}  // namespace maze
