#include "maze/render2d/tilemap.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <format>
#include <stdexcept>

#include "affine.hpp"
#include "maze/assets/asset_manager.hpp"
#include "maze/core/log.hpp"

namespace maze {

// --- Queries -----------------------------------------------------------------

Rect Tileset::region(std::uint32_t id) const {
    if (id < first_id || id - first_id >= static_cast<std::uint32_t>(tile_count) || columns < 1) return {};
    const int local = static_cast<int>(id - first_id);
    return {margin + static_cast<float>(local % columns) * (tile_size.x + spacing),
            margin + static_cast<float>(local / columns) * (tile_size.y + spacing), tile_size.x, tile_size.y};
}

const TileLayer* TilemapData::find_layer(std::string_view name) const {
    const auto it = std::find_if(layers.begin(), layers.end(), [&](const TileLayer& l) { return l.name == name; });
    return it == layers.end() ? nullptr : &*it;
}

const ObjectLayer* TilemapData::find_objects(std::string_view name) const {
    const auto it =
        std::find_if(object_layers.begin(), object_layers.end(), [&](const ObjectLayer& l) { return l.name == name; });
    return it == object_layers.end() ? nullptr : &*it;
}

const Tileset* TilemapData::tileset_for(std::uint32_t id) const {
    for (const Tileset& t : tilesets) {
        if (id >= t.first_id && id - t.first_id < static_cast<std::uint32_t>(t.tile_count)) return &t;
    }
    return nullptr;
}

Tile TilemapData::tile(const TileLayer& layer, int column, int row) const {
    if (column < 0 || row < 0 || column >= width || row >= height) return {};
    const std::size_t index =
        static_cast<std::size_t>(row) * static_cast<std::size_t>(width) + static_cast<std::size_t>(column);
    return index < layer.tiles.size() ? layer.tiles[index] : Tile{};
}

bool TilemapData::solid(int column, int row) const {
    for (const TileLayer& layer : layers) {
        const Tile t = tile(layer, column, row);
        if (t.id == 0) continue;
        if (layer.collision) return true;
        const Tileset* set = tileset_for(t.id);
        if (!set) continue;
        const std::size_t local = t.id - set->first_id;
        if (local < set->solid.size() && set->solid[local]) return true;
    }
    return false;
}

// --- Reading -----------------------------------------------------------------

namespace {

constexpr std::size_t kMostTiles = 4'000'000;    // of a map, and of all its layers together
constexpr int kMostNestedGroups = 32;

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }

std::string_view as_text(const Bytes& data) { return {reinterpret_cast<const char*>(data.data()), data.size()}; }

// "maps/a/" + "../tiles.png" = "maps/tiles.png". Tiled writes paths relative to the file that names them.
std::string join_path(std::string_view folder, std::string_view file) {
    std::string whole = folder.empty() ? std::string(file) : std::string(folder) + "/" + std::string(file);
    std::replace(whole.begin(), whole.end(), '\\', '/');
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= whole.size()) {
        const std::size_t end = std::min(whole.find('/', start), whole.size());
        std::string part = whole.substr(start, end - start);
        start = end + 1;
        if (part.empty() || part == ".") continue;
        if (part == ".." && !parts.empty() && parts.back() != "..")
            parts.pop_back();
        else
            parts.push_back(std::move(part));
    }
    std::string out;
    for (const std::string& part : parts)
        out += (out.empty() ? "" : "/") + part;
    return out;
}

std::string folder_of(std::string_view file) {
    const std::size_t slash = file.find_last_of("/\\");
    return slash == std::string_view::npos ? std::string() : std::string(file.substr(0, slash));
}

template <class T> T get(const Json& j, const char* key, T fallback) {
    const auto it = j.find(key);
    return it == j.end() ? fallback : it->get<T>();
}

int positive(const Json& j, const char* key, const std::string& where) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_number()) fail(std::format("{}: \"{}\" is missing", where, key));
    const double value = it->get<double>();
    if (!(value >= 1.0 && value <= 1'000'000.0)) fail(std::format("{}: \"{}\" must be positive", where, key));
    return static_cast<int>(value);
}

// Tiled's list of { name, type, value } as one object.
Json read_properties(const Json& owner) {
    Json out = Json::object();
    const auto it = owner.find("properties");
    if (it == owner.end()) return out;
    for (const Json& p : *it)
        out[p.at("name").get<std::string>()] = p.contains("value") ? p.at("value") : Json();
    return out;
}

bool bool_property(const Json& properties, const char* key, const std::string& where) {
    const auto it = properties.find(key);
    if (it == properties.end()) return false;
    if (!it->is_boolean()) fail(std::format("{}: the property \"{}\" must be of type bool", where, key));
    return it->get<bool>();
}

std::vector<std::uint8_t> decode_base64(std::string_view text) {
    static constexpr std::string_view kLetters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::array<int, 256> values;
    values.fill(-1);
    for (std::size_t i = 0; i < kLetters.size(); ++i) {
        values[static_cast<unsigned char>(kLetters[i])] = static_cast<int>(i);
    }
    std::vector<std::uint8_t> out;
    std::uint32_t bits = 0;
    int count = 0;
    for (const char ch : text) {
        if (ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t') continue;
        if (ch == '=') break;
        const int value = values[static_cast<unsigned char>(ch)];
        if (value < 0) fail("the base64 tile data has a wrong character");
        bits = (bits << 6) | static_cast<std::uint32_t>(value);
        count += 6;
        if (count >= 8) {
            count -= 8;
            out.push_back(static_cast<std::uint8_t>(bits >> count));
        }
    }
    return out;
}

class Reader {
public:
    explicit Reader(const AssetSource& source) : source_(source) {}

    TilemapData read() {
        const Result<Json> parsed = parse_json(as_text(source_.data), source_.info.path);
        if (!parsed) fail(parsed.error());
        const Json& j = parsed.value();
        if (!j.is_object() || !j.contains("layers")) fail("this is not a Tiled map");
        const std::string orientation = get<std::string>(j, "orientation", "orthogonal");
        if (orientation != "orthogonal") {
            fail("the map orientation is '" + orientation + "'; set Map > Map Properties > Orientation to Orthogonal");
        }
        if (get(j, "infinite", false)) {
            fail("infinite maps are not supported; turn off Map > Map Properties > Infinite");
        }
        map_.width = positive(j, "width", "map");
        map_.height = positive(j, "height", "map");
        count_tiles();                          // also a map without layers has this many cells
        tiles_ = 0;
        map_.tile_size = {static_cast<float>(positive(j, "tilewidth", "map")),
                          static_cast<float>(positive(j, "tileheight", "map"))};
        map_.properties = read_properties(j);
        if (j.contains("tilesets")) {
            for (const Json& t : j.at("tilesets"))
                read_tileset(t);
        }
        read_layers(j.at("layers"), {{}, 1.0f, true}, 0);
        warn_unread();
        return std::move(map_);
    }

private:
    struct Group {
        Vec2 offset;
        float opacity = 1.0f;
        bool visible = true;
    };

    void count_tiles() {
        tiles_ += static_cast<std::size_t>(map_.width) * static_cast<std::size_t>(map_.height);
        if (tiles_ > kMostTiles) {
            fail(std::format("the map is too large: {} x {} makes more than {} tiles in all layers together",
                             map_.width, map_.height, kMostTiles));
        }
    }

    void unread(const char* feature) {
        if (std::find(unread_.begin(), unread_.end(), feature) == unread_.end()) unread_.emplace_back(feature);
    }
    void warn_unread() const {
        if (unread_.empty()) return;
        std::string list;
        for (const std::string& feature : unread_)
            list += (list.empty() ? "" : ", ") + feature;
        log::warn("{}: the map uses features that are not supported and are ignored: {}", source_.info.path, list);
    }

    void read_tileset(const Json& entry) {
        const int first_id = positive(entry, "firstgid", "tileset");
        if (!entry.contains("source")) return add_tileset(entry, first_id, "", get<std::string>(entry, "name", ""));

        const std::string file = entry.at("source").get<std::string>();
        if (file.ends_with(".tsx")) {
            fail("the tileset '" + file + "' is an XML file; export it in Tiled as .tsj, or embed it in the map");
        }
        const Result<Bytes> data = source_.read_relative(file);
        if (!data) fail("tileset '" + file + "': " + data.error());
        const Result<Json> parsed = parse_json(as_text(data.value()), file);
        if (!parsed) fail(parsed.error());
        add_tileset(parsed.value(), first_id, folder_of(file), file);
    }

    void add_tileset(const Json& j, int first_id, const std::string& folder, const std::string& name) {
        const std::string where = "tileset '" + name + "'";
        if (!j.contains("image")) { fail(where + " is a collection of images; use a tileset based on one image"); }
        Tileset t;
        t.first_id = static_cast<std::uint32_t>(first_id);
        t.tile_count = positive(j, "tilecount", where);
        t.columns = positive(j, "columns", where);
        t.tile_size = {static_cast<float>(positive(j, "tilewidth", where)),
                       static_cast<float>(positive(j, "tileheight", where))};
        t.margin = get(j, "margin", 0.0f);
        t.spacing = get(j, "spacing", 0.0f);
        if (const auto it = j.find("tileoffset"); it != j.end() && it->is_object()) {
            if (get(*it, "x", 0.0f) != 0.0f || get(*it, "y", 0.0f) != 0.0f) unread("tileset drawing offset");
        }
        const std::string image = join_path(folder, j.at("image").get<std::string>());
        const std::optional<AssetId> texture = source_.find_relative(image);
        if (!texture) {
            fail(where + ": its image '" + image + "' is not in the asset manifest; add it with the type \"texture\"");
        }
        t.texture = *texture;
        t.solid.assign(static_cast<std::size_t>(t.tile_count), false);
        if (j.contains("tiles")) {
            for (const Json& tile : j.at("tiles")) {
                if (tile.contains("animation")) unread("animated tiles");
                if (tile.contains("objectgroup")) unread("collision shapes of tiles");
                const int id = tile.at("id").get<int>();
                if (id < 0 || id >= t.tile_count) continue;
                t.solid[static_cast<std::size_t>(id)] =
                    bool_property(read_properties(tile), "solid", std::format("{}, tile {}", where, id));
            }
        }
        map_.tilesets.push_back(std::move(t));
    }

    void read_layers(const Json& layers, const Group& group, int depth) {
        for (const Json& j : layers) {
            const std::string name = get<std::string>(j, "name", "");
            const std::string type = get<std::string>(j, "type", "");
            const std::string where = "layer '" + name + "'";
            Group inner;
            inner.offset = group.offset + Vec2{get(j, "offsetx", 0.0f), get(j, "offsety", 0.0f)};
            inner.opacity = group.opacity * std::clamp(get(j, "opacity", 1.0f), 0.0f, 1.0f);
            inner.visible = group.visible && get(j, "visible", true);
            if (type == "group") {
                if (depth >= kMostNestedGroups) {
                    fail(std::format("{} is inside more than {} groups", where, kMostNestedGroups));
                }
                read_layers(j.at("layers"), inner, depth + 1);
            } else if (type == "tilelayer") {
                read_tile_layer(j, name, where, inner);
            } else if (type == "objectgroup") {
                read_object_layer(j, name, where, inner);
            } else if (type == "imagelayer") {
                fail(where + " is an image layer, which is not supported; use a Sprite entity for the picture");
            } else {
                fail(where + " has the unknown type '" + type + "'");
            }
        }
    }

    void read_tile_layer(const Json& j, const std::string& name, const std::string& where, const Group& group) {
        TileLayer layer;
        layer.name = name;
        layer.offset = group.offset;
        layer.opacity = group.opacity;
        layer.visible = group.visible;
        const Json properties = read_properties(j);
        layer.collision = bool_property(properties, "collision", where);
        if (const auto it = properties.find("layer"); it != properties.end()) {
            if (!it->is_number_integer()) fail(where + ": the property \"layer\" must be of type int");
            layer.layer = it->get<int>();
        }
        count_tiles();
        if (!j.contains("data")) fail(where + " has no tile data");
        const std::string help = "; set Map > Map Properties > Tile Layer Format to CSV";
        const std::size_t count = static_cast<std::size_t>(map_.width) * static_cast<std::size_t>(map_.height);
        std::vector<std::uint32_t> raw;
        const Json& data = j.at("data");
        if (data.is_array()) {
            raw.reserve(data.size());
            for (const Json& v : data) {
                if (!v.is_number_unsigned()) fail(where + " has a tile that is not a number from 0");
                raw.push_back(v.get<std::uint32_t>());
            }
        } else {
            if (!get<std::string>(j, "compression", "").empty()) fail(where + " is compressed" + help);
            if (!data.is_string() || get<std::string>(j, "encoding", "") != "base64") {
                fail(where + " has an unknown tile format" + help);
            }
            const std::vector<std::uint8_t> bytes = decode_base64(data.get_ref<const std::string&>());
            for (std::size_t i = 0; i + 3 < bytes.size(); i += 4) {
                raw.push_back(static_cast<std::uint32_t>(bytes[i]) | static_cast<std::uint32_t>(bytes[i + 1]) << 8 |
                              static_cast<std::uint32_t>(bytes[i + 2]) << 16 |
                              static_cast<std::uint32_t>(bytes[i + 3]) << 24);
            }
        }
        if (raw.size() != count) {
            fail(std::format("{} has {} tiles, but the map has {} x {}", where, raw.size(), map_.width, map_.height));
        }
        layer.tiles.reserve(count);
        for (const std::uint32_t value : raw) {
            Tile tile;
            tile.id = value & 0x0FFFFFFFu;
            tile.flip_x = (value & 0x80000000u) != 0;
            tile.flip_y = (value & 0x40000000u) != 0;
            tile.flip_diagonal = (value & 0x20000000u) != 0;
            if (tile.id != 0 && !map_.tileset_for(tile.id)) {
                fail(std::format("{} uses tile {}, which is in no tileset", where, tile.id));
            }
            if (tile.id == 0) tile = {};
            layer.tiles.push_back(tile);
        }
        if (layer.offset != Vec2{} && has_solid_tiles(layer)) {
            log::warn("{}: {} is moved by an offset, but its colliders are not", source_.info.path, where);
        }
        map_.layers.push_back(std::move(layer));
    }

    bool has_solid_tiles(const TileLayer& layer) const {
        return std::any_of(layer.tiles.begin(), layer.tiles.end(), [&](const Tile& t) {
            if (t.id == 0) return false;
            if (layer.collision) return true;
            const Tileset* set = map_.tileset_for(t.id);
            return static_cast<bool>(set->solid[t.id - set->first_id]);
        });
    }

    void read_object_layer(const Json& j, const std::string& name, const std::string& where, const Group& group) {
        ObjectLayer layer;
        layer.name = name;
        for (const Json& o : j.at("objects")) {
            if (o.contains("template")) { fail(where + " has an object made from a template; use Detach in Tiled"); }
            if (o.contains("polygon") || o.contains("polyline")) unread("points of polygons and polylines");
            MapObject object;
            object.id = get(o, "id", 0);
            object.name = get<std::string>(o, "name", "");
            object.type = get<std::string>(o, "class", get<std::string>(o, "type", ""));
            object.size = {get(o, "width", 0.0f), get(o, "height", 0.0f)};
            object.rotation = get(o, "rotation", 0.0f);
            object.properties = read_properties(o);
            // Tiled turns objects about x, y: the top left corner, or the bottom left one of a tile object.
            Vec2 to_center = object.size * 0.5f;
            if (o.contains("gid")) to_center.y = -to_center.y;
            object.position =
                Vec2{get(o, "x", 0.0f), get(o, "y", 0.0f)} + turn(to_center, sin_cos(object.rotation)) + group.offset;
            layer.objects.push_back(std::move(object));
        }
        map_.object_layers.push_back(std::move(layer));
    }

    const AssetSource& source_;
    TilemapData map_;
    std::size_t tiles_ = 0;
    std::vector<std::string> unread_;
};

}  // namespace

Result<TilemapData> parse_tilemap(const AssetSource& source) {
    try {
        return Reader(source).read();
    } catch (const std::exception& e) { return Error{e.what()}; }
}

}  // namespace maze
