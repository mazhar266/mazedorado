#pragma once
// The structure of a glTF file from cgltf, and checked access to its binary data. Functions throw ModelError.
#include <cgltf.h>

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "budget.hpp"
#include "maze/assets/asset_manager.hpp"

namespace maze {

class GltfFile {
public:
    explicit GltfFile(const AssetSource& source);  // the source must outlive this object
    GltfFile(const GltfFile&) = delete;
    GltfFile& operator=(const GltfFile&) = delete;

    const cgltf_data& data() const { return *data_; }
    Budget& budget() { return budget_; }              // for geometry and animation
    std::uint64_t input_bytes() const { return input_bytes_; }  // of all files that were read so far

    // The content of a buffer view, unpacked when it is compressed. Valid as long as this object.
    std::span<const std::byte> view(const cgltf_buffer_view& view);
    // A data: URI, or a file next to this one. Valid as long as this object.
    std::span<const std::byte> read_uri(const std::string& uri);
    // A string of the JSON text; cgltf leaves escapes such as \n in them.
    static std::string text(const char* raw);
    static bool supports(std::string_view extension);

private:
    std::span<const std::byte> buffer(const cgltf_buffer& buffer);
    std::optional<cgltf_meshopt_compression> compression(const cgltf_buffer_view& view) const;
    std::span<const std::byte> unpack(const cgltf_buffer_view& view, const cgltf_meshopt_compression& c);

    // For cgltf: memory for a JSON text may not grow far beyond its size.
    struct Allocated {
        std::size_t left = 0;
    };
    static void* allocate(void* user, cgltf_size size);

    const AssetSource& source_;
    Budget budget_;
    std::uint64_t input_bytes_ = 0;
    Allocated allocated_;
    std::unique_ptr<cgltf_data, void (*)(cgltf_data*)> data_{nullptr, cgltf_free};
    std::map<std::string, Bytes> uris_;
    std::unordered_map<const cgltf_buffer_view*, Bytes> unpacked_;
};

// Numbers of an accessor. All sizes are checked by the constructor, so reading is safe for each index below count().
class Accessor {
public:
    // `what` is for error messages, such as "POSITION".
    Accessor(GltfFile& file, const cgltf_accessor& accessor, std::string what);

    std::size_t count() const { return count_; }
    cgltf_type type() const { return accessor_.type; }
    std::array<float, 16> read(std::size_t index) const;  // unused ones are 0
    std::uint32_t read_integer(std::size_t index) const;  // first component; only for unsigned integers
    bool has_integers() const;                            // unsigned ones
    void require(std::initializer_list<cgltf_type> types) const;

private:
    const std::byte* element(std::size_t index) const;  // nullptr: all zero
    std::uint32_t sparse_index(std::size_t i) const;

    const cgltf_accessor& accessor_;
    std::string what_;
    std::size_t count_ = 0;
    std::size_t components_ = 0;
    std::size_t component_size_ = 0;
    std::size_t stride_ = 0;
    const std::byte* data_ = nullptr;
    // Sparse accessors replace some of the elements. The indices rise, so they can be searched.
    std::size_t sparse_count_ = 0;
    const std::byte* sparse_indices_ = nullptr;
    const std::byte* sparse_values_ = nullptr;
};

}  // namespace maze
