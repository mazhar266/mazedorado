#include "gltf_file.hpp"

#include <meshoptimizer.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <format>
#include <limits>

namespace maze {
namespace {

constexpr std::uint64_t kMegabyte = std::uint64_t{1} << 20;

constexpr std::string_view kExtensions[] = {"KHR_materials_emissive_strength", "KHR_texture_transform",
                                            "KHR_mesh_quantization",           "EXT_meshopt_compression",
                                            "KHR_meshopt_compression",         "EXT_mesh_gpu_instancing"};
// Only in KHR_meshopt_compression, which cgltf does not know yet.
constexpr cgltf_meshopt_compression_filter kColorFilter = cgltf_meshopt_compression_filter_max_enum;

// `count` elements of `size` bytes, `stride` apart, that begin at `offset`: do they fit? Without overflow.
bool fits(std::uint64_t available, std::uint64_t offset, std::uint64_t stride, std::uint64_t size,
          std::uint64_t count) {
    if (count == 0) return offset <= available;
    if (offset > available || size > available - offset) return false;
    return stride == 0 || count - 1 <= (available - offset - size) / stride;
}

std::uint32_t read_unsigned(const std::byte* p, std::size_t size) {
    std::uint32_t value = 0;
    if (size == 1) {
        value = std::to_integer<std::uint32_t>(*p);
    } else if (size == 2) {
        std::uint16_t v = 0;
        std::memcpy(&v, p, 2);
        value = v;
    } else {
        std::memcpy(&value, p, 4);
    }
    return value;
}

float read_number(const std::byte* p, cgltf_component_type type, bool normalized) {
    const auto load = [p]<class T>(T value) {
        std::memcpy(&value, p, sizeof value);
        return static_cast<float>(value);
    };
    switch (type) {
    case cgltf_component_type_r_8: {
        const float v = load(std::int8_t{});
        return normalized ? std::max(v / 127.0f, -1.0f) : v;
    }
    case cgltf_component_type_r_8u: return load(std::uint8_t{}) / (normalized ? 255.0f : 1.0f);
    case cgltf_component_type_r_16: {
        const float v = load(std::int16_t{});
        return normalized ? std::max(v / 32767.0f, -1.0f) : v;
    }
    case cgltf_component_type_r_16u: return load(std::uint16_t{}) / (normalized ? 65535.0f : 1.0f);
    case cgltf_component_type_r_32u: return load(std::uint32_t{});
    default: return load(float{});
    }
}

int base64_digit(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}

Bytes decode_base64(std::string_view text) {
    while (!text.empty() && text.back() == '=')
        text.remove_suffix(1);
    Bytes out;
    out.reserve(text.size() / 4 * 3 + 2);
    std::uint32_t bits = 0;
    int count = 0;
    for (char c : text) {
        const int digit = base64_digit(c);
        if (digit < 0) throw ModelError("wrong base64 data in a data: URI");
        bits = (bits << 6) | static_cast<std::uint32_t>(digit);
        if ((count += 6) >= 8) {
            count -= 8;
            out.push_back(static_cast<std::byte>((bits >> count) & 0xff));
        }
    }
    return out;
}

// cgltf accepts text that is almost JSON, and names must be UTF-8 later: check first.
void check_json(std::span<const std::byte> file) {
    std::string_view text(reinterpret_cast<const char*>(file.data()), file.size());
    if (text.starts_with("glTF")) {
        if (text.size() < 20) throw ModelError("the file is cut off");
        const std::size_t length = read_unsigned(file.data() + 12, 4);
        if (length > text.size() - 20) throw ModelError("the file is cut off");
        text = text.substr(20, length);
        while (text.ends_with('\0'))  // some programs pad with zeros
            text.remove_suffix(1);
    }
    if (Json::accept(text)) return;
    const Result<Json> parsed = parse_json(text, "the JSON part");  // for the message
    std::string problem = parsed ? "the JSON part is wrong" : parsed.error();
    if (problem.size() > 300) problem = problem.substr(0, 300) + " ...";  // it can quote a picture in a data: URI
    throw ModelError(problem);
}

const char* message(cgltf_result result) {
    switch (result) {
    case cgltf_result_data_too_short: return "the file is cut off";
    case cgltf_result_legacy_gltf: return "glTF 1.0 is not supported; export the model as glTF 2.0";
    case cgltf_result_out_of_memory: return "there is not enough memory for the model";
    case cgltf_result_unknown_format: return "this is not a glTF 2.0 file";
    default: return "the file breaks the rules of glTF";
    }
}

}  // namespace

void* GltfFile::allocate(void* user, cgltf_size size) {
    Allocated& allocated = *static_cast<Allocated*>(user);
    if (size > allocated.left) return nullptr;
    allocated.left -= size;
    return std::malloc(size);
}

GltfFile::GltfFile(const AssetSource& source) : source_(source), budget_(256 * kMegabyte, 64) {
    const Bytes& file = source.data;
    if (file.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw ModelError("the file is larger than 2 GB");
    if (file.empty()) throw ModelError("the file is empty");
    check_json(file);
    input_bytes_ = file.size();
    budget_.add_input(file.size());

    allocated_.left = 64 * kMegabyte + file.size() * 100;
    cgltf_options options{};
    options.memory = {allocate, [](void*, void* block) { std::free(block); }, &allocated_};
    cgltf_data* data = nullptr;
    if (const cgltf_result result = cgltf_parse(&options, file.data(), file.size(), &data);
        result != cgltf_result_success)
        throw ModelError(message(result));
    data_.reset(data);

    for (std::size_t i = 0; i < data->extensions_required_count; ++i) {
        const std::string name = text(data->extensions_required[i]);
        if (!supports(name))
            throw ModelError("the model needs the glTF extension " + name +
                             ", which is not supported; export it without that");
    }
}

bool GltfFile::supports(std::string_view extension) {
    return std::find(std::begin(kExtensions), std::end(kExtensions), extension) != std::end(kExtensions);
}

std::string GltfFile::text(const char* raw) {
    if (!raw) return {};
    std::string result = raw;
    if (result.find('\\') == std::string::npos) return result;
    const Json parsed = Json::parse('"' + result + '"', nullptr, false);
    return parsed.is_string() ? parsed.get<std::string>() : result;
}

std::span<const std::byte> GltfFile::read_uri(const std::string& uri) {
    if (const auto it = uris_.find(uri); it != uris_.end()) return it->second;
    Bytes bytes;
    if (uri.starts_with("data:")) {
        constexpr std::string_view kMark = ";base64,";
        const std::size_t mark = uri.substr(0, 200).find(kMark);
        if (mark == std::string::npos) throw ModelError("a data: URI must be base64");
        bytes = decode_base64(std::string_view(uri).substr(mark + kMark.size()));
    } else {
        std::string path = uri;
        path.resize(cgltf_decode_uri(path.data()));
        if (!source_.read_relative) throw ModelError("cannot read '" + path + "' next to the model");
        Result<Bytes> read = source_.read_relative(path);
        if (!read) throw ModelError(read.error());
        bytes = std::move(read).value();
        budget_.add_input(bytes.size());
        input_bytes_ += bytes.size();
    }
    return uris_.emplace(uri, std::move(bytes)).first->second;
}

std::span<const std::byte> GltfFile::buffer(const cgltf_buffer& buffer) {
    std::span<const std::byte> bytes;
    if (buffer.uri)
        bytes = read_uri(text(buffer.uri));
    else if (&buffer == data_->buffers && data_->bin)
        bytes = {static_cast<const std::byte*>(data_->bin), data_->bin_size};
    else
        throw ModelError("a buffer has no data");
    if (bytes.size() < buffer.size) throw ModelError("a buffer is shorter than the file says");
    return bytes.first(buffer.size);
}

std::span<const std::byte> GltfFile::view(const cgltf_buffer_view& view) {
    if (const auto it = unpacked_.find(&view); it != unpacked_.end()) return it->second;
    if (const std::optional<cgltf_meshopt_compression> c = compression(view)) return unpack(view, *c);
    const std::span<const std::byte> bytes = buffer(*view.buffer);
    if (!fits(bytes.size(), view.offset, 0, view.size, 1)) throw ModelError("a buffer view is outside its buffer");
    return bytes.subspan(view.offset, view.size);
}

std::optional<cgltf_meshopt_compression> GltfFile::compression(const cgltf_buffer_view& view) const {
    if (view.has_meshopt_compression) return view.meshopt_compression;
    for (std::size_t i = 0; i < view.extensions_count; ++i) {
        if (text(view.extensions[i].name) != "KHR_meshopt_compression" || !view.extensions[i].data) continue;
        const Json j = Json::parse(view.extensions[i].data, nullptr, false);
        const auto number = [&j](const char* key, std::size_t fallback) {
            const auto it = j.find(key);
            if (it == j.end()) return fallback;
            if (!it->is_number_unsigned()) throw ModelError("a compressed buffer view has wrong settings");
            return it->get<std::size_t>();
        };
        const auto word = [&j](const char* key) {
            const auto it = j.find(key);
            return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
        };
        if (!j.is_object()) throw ModelError("a compressed buffer view has wrong settings");
        const std::size_t buffer = number("buffer", data_->buffers_count);
        if (buffer >= data_->buffers_count) throw ModelError("a compressed buffer view has no buffer");
        cgltf_meshopt_compression c{};
        c.buffer = data_->buffers + buffer;
        c.offset = number("byteOffset", 0);
        c.size = number("byteLength", 0);
        c.stride = number("byteStride", 0);
        c.count = number("count", 0);
        const std::string mode = word("mode"), filter = word("filter");
        c.mode = mode == "ATTRIBUTES"  ? cgltf_meshopt_compression_mode_attributes
                 : mode == "TRIANGLES" ? cgltf_meshopt_compression_mode_triangles
                 : mode == "INDICES"   ? cgltf_meshopt_compression_mode_indices
                                       : cgltf_meshopt_compression_mode_invalid;
        if (filter == "OCTAHEDRAL")
            c.filter = cgltf_meshopt_compression_filter_octahedral;
        else if (filter == "QUATERNION")
            c.filter = cgltf_meshopt_compression_filter_quaternion;
        else if (filter == "EXPONENTIAL")
            c.filter = cgltf_meshopt_compression_filter_exponential;
        else if (filter == "COLOR")
            c.filter = kColorFilter;
        else if (!filter.empty() && filter != "NONE")
            throw ModelError("a compressed buffer view has an unknown filter");
        return c;
    }
    return std::nullopt;
}

std::span<const std::byte> GltfFile::unpack(const cgltf_buffer_view& view, const cgltf_meshopt_compression& c) {
    const std::span<const std::byte> bytes = buffer(*c.buffer);
    if (!fits(bytes.size(), c.offset, 0, c.size, 1)) throw ModelError("a buffer view is outside its buffer");

    const bool attributes = c.mode == cgltf_meshopt_compression_mode_attributes;
    const bool filter_fits = c.filter == cgltf_meshopt_compression_filter_none ||
                             c.filter == cgltf_meshopt_compression_filter_exponential || c.stride == 8 ||
                             (c.filter != cgltf_meshopt_compression_filter_quaternion && c.stride == 4);
    const bool valid = attributes ? c.stride > 0 && c.stride % 4 == 0 && c.stride <= 256 && filter_fits
                                  : (c.stride == 2 || c.stride == 4) &&
                                        (c.mode == cgltf_meshopt_compression_mode_indices ||
                                         (c.mode == cgltf_meshopt_compression_mode_triangles && c.count % 3 == 0));
    if (!valid) throw ModelError("a compressed buffer view has wrong settings");
    budget_.charge(c.count, c.stride);

    Bytes out(c.count * c.stride);
    const auto* source = reinterpret_cast<const unsigned char*>(bytes.data() + c.offset);
    int error = 0;
    if (c.count > 0) {
        if (attributes)
            error = meshopt_decodeVertexBuffer(out.data(), c.count, c.stride, source, c.size);
        else if (c.mode == cgltf_meshopt_compression_mode_triangles)
            error = meshopt_decodeIndexBuffer(out.data(), c.count, c.stride, source, c.size);
        else
            error = meshopt_decodeIndexSequence(out.data(), c.count, c.stride, source, c.size);
    }
    if (error != 0) throw ModelError("compressed data is broken");
    if (attributes && c.filter == cgltf_meshopt_compression_filter_octahedral)
        meshopt_decodeFilterOct(out.data(), c.count, c.stride);
    else if (attributes && c.filter == cgltf_meshopt_compression_filter_quaternion)
        meshopt_decodeFilterQuat(out.data(), c.count, c.stride);
    else if (attributes && c.filter == cgltf_meshopt_compression_filter_exponential)
        meshopt_decodeFilterExp(out.data(), c.count, c.stride);
    else if (attributes && c.filter == kColorFilter)
        meshopt_decodeFilterColor(out.data(), c.count, c.stride);
    return unpacked_.emplace(&view, std::move(out)).first->second;
}

// --- Accessor ---

Accessor::Accessor(GltfFile& file, const cgltf_accessor& accessor, std::string what)
    : accessor_(accessor), what_(std::move(what)) {
    const auto fail = [this](const char* problem) { throw ModelError(what_ + ": " + problem); };
    count_ = accessor.count;
    components_ = cgltf_num_components(accessor.type);
    component_size_ = cgltf_component_size(accessor.component_type);
    if (accessor.type == cgltf_type_invalid || component_size_ == 0) fail("unknown type of numbers");
    // Columns of matrices of small integers begin at multiples of 4 bytes. Nothing we read has them.
    if ((accessor.type == cgltf_type_mat2 || accessor.type == cgltf_type_mat3) && component_size_ != 4)
        fail("unknown type of numbers");
    const std::size_t size = components_ * component_size_;
    if (accessor.buffer_view) {
        const std::span<const std::byte> bytes = file.view(*accessor.buffer_view);
        stride_ = accessor.stride;
        if (stride_ < size) fail("the numbers overlap");
        if (!fits(bytes.size(), accessor.offset, stride_, size, count_)) fail("the data is too short");
        data_ = bytes.data() + accessor.offset;
    }
    if (accessor.is_sparse && accessor.sparse.count > 0) {
        const cgltf_accessor_sparse& sparse = accessor.sparse;
        const std::size_t index_size = cgltf_component_size(sparse.indices_component_type);
        if (sparse.indices_component_type != cgltf_component_type_r_8u &&
            sparse.indices_component_type != cgltf_component_type_r_16u &&
            sparse.indices_component_type != cgltf_component_type_r_32u)
            fail("wrong sparse indices");
        const std::span<const std::byte> indices = file.view(*sparse.indices_buffer_view);
        const std::span<const std::byte> values = file.view(*sparse.values_buffer_view);
        if (!fits(indices.size(), sparse.indices_byte_offset, index_size, index_size, sparse.count) ||
            !fits(values.size(), sparse.values_byte_offset, size, size, sparse.count))
            fail("the sparse data is too short");
        sparse_count_ = sparse.count;
        sparse_indices_ = indices.data() + sparse.indices_byte_offset;
        sparse_values_ = values.data() + sparse.values_byte_offset;
        file.budget().charge(sparse_count_, 1);  // for the time that the loop takes
        for (std::size_t i = 1; i < sparse_count_; ++i)
            if (sparse_index(i) <= sparse_index(i - 1)) fail("the sparse indices do not rise");
        if (sparse_index(sparse_count_ - 1) >= count_) fail("a sparse index is too large");
    }
}

std::uint32_t Accessor::sparse_index(std::size_t i) const {
    const std::size_t size = cgltf_component_size(accessor_.sparse.indices_component_type);
    return read_unsigned(sparse_indices_ + i * size, size);
}

const std::byte* Accessor::element(std::size_t index) const {
    std::size_t begin = 0, end = sparse_count_;
    while (begin < end) {
        const std::size_t middle = begin + (end - begin) / 2;
        if (sparse_index(middle) < index)
            begin = middle + 1;
        else
            end = middle;
    }
    if (begin < sparse_count_ && sparse_index(begin) == index)
        return sparse_values_ + begin * components_ * component_size_;
    return data_ ? data_ + index * stride_ : nullptr;
}

std::array<float, 16> Accessor::read(std::size_t index) const {
    std::array<float, 16> out{};
    if (const std::byte* p = element(index)) {
        for (std::size_t c = 0; c < components_; ++c)
            out[c] = read_number(p + c * component_size_, accessor_.component_type, accessor_.normalized != 0);
    }
    return out;
}

std::uint32_t Accessor::read_integer(std::size_t index) const {
    const std::byte* p = element(index);
    return p ? read_unsigned(p, component_size_) : 0;
}

bool Accessor::has_integers() const {
    return accessor_.component_type == cgltf_component_type_r_8u ||
           accessor_.component_type == cgltf_component_type_r_16u ||
           accessor_.component_type == cgltf_component_type_r_32u;
}

void Accessor::require(std::initializer_list<cgltf_type> types) const {
    if (std::find(types.begin(), types.end(), accessor_.type) == types.end())
        throw ModelError(what_ + ": wrong number of components");
}

}  // namespace maze
