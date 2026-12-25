#pragma once
// Tiled maps (.tmj), manifest type "tilemap". Orthogonal maps only. Data only, also used by physics2d.
// Tilesets may be embedded or external (.tsj); their images must be in the asset manifest.
// Tile data must be CSV (JSON array) or uncompressed base64. Group layers are flattened. Infinite maps, image
// layers and .tsx tilesets are errors with a message that says what to change in Tiled.
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "maze/core/asset_id.hpp"
#include "maze/core/json.hpp"

namespace maze {

struct AssetSlot;
struct AssetSource;

// Global tile ID with Tiled's flip bits removed. id 0: no tile.
struct Tile {
    std::uint32_t id = 0;
    bool flip_x = false;
    bool flip_y = false;
    bool flip_diagonal = false;
};

struct Tileset {
    std::uint32_t first_id = 1;
    int tile_count = 0;
    int columns = 1;
    Vec2 tile_size;
    float margin = 0.0f;
    float spacing = 0.0f;
    AssetId texture;
    std::shared_ptr<const AssetSlot> texture_slot;   // keeps the texture loaded; set by the asset loader
    std::vector<bool> solid;               // per tile: custom property "solid" = true

    Rect region(std::uint32_t id) const;   // pixels in the texture
};

struct TileLayer {
    std::string name;
    std::vector<Tile> tiles;               // width * height, by row
    Vec2 offset;
    float opacity = 1.0f;
    bool visible = true;
    bool collision = false;                // custom property "collision" = true: every tile is solid
    int layer = 0;                         // custom property "layer": added to Tilemap::layer
};

struct MapObject {
    int id = 0;
    std::string name;
    std::string type;                      // "class" in newer Tiled versions
    Vec2 position;                         // centre, relative to the map
    Vec2 size;                             // 0 for points
    float rotation = 0.0f;                 // degrees
    Json properties = Json::object();
};

struct ObjectLayer {
    std::string name;
    std::vector<MapObject> objects;
};

struct TilemapData {
    int width = 0;                         // tiles
    int height = 0;
    Vec2 tile_size;
    std::vector<Tileset> tilesets;
    std::vector<TileLayer> layers;         // bottom to top
    std::vector<ObjectLayer> object_layers;
    Json properties = Json::object();

    Vec2 size() const { return {static_cast<float>(width) * tile_size.x, static_cast<float>(height) * tile_size.y}; }
    const TileLayer* find_layer(std::string_view name) const;
    const ObjectLayer* find_objects(std::string_view name) const;
    const Tileset* tileset_for(std::uint32_t id) const;
    Tile tile(const TileLayer& layer, int column, int row) const;      // empty outside the map
    bool solid(int column, int row) const;                             // in any layer; false outside the map
};

Result<TilemapData> parse_tilemap(const AssetSource& source);

}  // namespace maze
