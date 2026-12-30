#pragma once
// Describes component types at runtime. The scene format, the editor inspector and the Lua functions
// entity:get / set / add all use it, so registering a component once makes it available everywhere.
//
// components.add<Sprite>("Sprite")
//     .field("texture", &Sprite::texture, {.asset_type = "texture"})
//     .field("layer", &Sprite::layer)
//     .enum_field("space", &Sprite::space, {{"world", Space::World}, {"screen", Space::Screen}});
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <typeinfo>
#include <utility>
#include <vector>

#include "maze/core/asset_id.hpp"
#include "maze/core/json.hpp"
#include "maze/ecs/registry.hpp"

namespace maze {

// A scene is either 2D or 3D.
enum class Dimension { Two, Three };

inline constexpr std::size_t kMaxListItems = 256;  // of a ComponentBuilder::list_field

enum class FieldType { Bool, Int, Float, String, Vec2, Vec3, Rect, Color, Asset, Enum, StringList, Json };

struct FieldOptions {
    // For Asset fields: the manifest type that is accepted. A StringList field with a type is a list of asset IDs.
    std::string asset_type = {};
    std::string help = {};             // one sentence, shown in the editor
    std::optional<double> min = {};    // checked for Int and Float
    std::optional<double> max = {};
    // Scene file version that brought the field. A field that is newer than 1 is written only when its value is not
    // the default, and the file then gets that version: files without new features stay readable for older programs.
    int since = 1;
};

struct FieldInfo {
    std::string name;  // JSON and Lua name, snake_case
    FieldType type = FieldType::Json;
    FieldOptions options;
    std::vector<std::string> enum_values;
    bool only_changed = false;  // left out by ComponentRegistry::save while it has its default, whatever `since` says
    std::function<Json(const void* component)> get;
    // Only for fields that hold asset IDs: the same without JSON, for loops over many entities.
    std::function<std::span<const AssetId>(const void* component)> asset_ids;
    // Leaves the component unchanged on error. The message names the field, the problem and allowed values.
    std::function<Result<void>(void* component, const Json& value)> set;
};

struct ComponentInfo {
    std::string name;  // JSON, Lua and editor name, PascalCase
    std::type_index type = typeid(void);
    std::vector<FieldInfo> fields;
    std::optional<Dimension> only_in = {};  // set: a scene of the other kind refuses the component
    int since = 1;  // scene file version that brought the component, as for fields

    std::function<bool(const Registry&, Entity)> has;
    std::function<void(Registry&, Entity)> add_default;  // replaces an existing one
    std::function<void(Registry&, Entity)> remove;
    std::function<void*(Registry&, Entity)> data;  // nullptr when missing
    std::function<const void*(const Registry&, Entity)> const_data;

    // Work on a component outside a registry, so all values can be checked before anything changes.
    std::function<std::shared_ptr<void>(const void* source)> copy;  // nullptr: a new one with defaults
    std::function<void(Registry&, Entity, void* component)> move_in;  // adds or replaces, leaves `component` empty

    const FieldInfo* find_field(std::string_view field) const;
};

template <class T> struct FieldTypeOf;  // no definition: the member type is not supported
template <> struct FieldTypeOf<bool> {
    static constexpr FieldType value = FieldType::Bool;
};
template <> struct FieldTypeOf<int> {
    static constexpr FieldType value = FieldType::Int;
};
template <> struct FieldTypeOf<float> {
    static constexpr FieldType value = FieldType::Float;
};
template <> struct FieldTypeOf<std::string> {
    static constexpr FieldType value = FieldType::String;
};
template <> struct FieldTypeOf<Vec2> {
    static constexpr FieldType value = FieldType::Vec2;
};
template <> struct FieldTypeOf<Vec3> {
    static constexpr FieldType value = FieldType::Vec3;
};
template <> struct FieldTypeOf<Rect> {
    static constexpr FieldType value = FieldType::Rect;
};
template <> struct FieldTypeOf<Color> {
    static constexpr FieldType value = FieldType::Color;
};
template <> struct FieldTypeOf<AssetId> {
    static constexpr FieldType value = FieldType::Asset;
};
template <> struct FieldTypeOf<std::vector<std::string>> {
    static constexpr FieldType value = FieldType::StringList;
};
template <> struct FieldTypeOf<std::vector<AssetId>> {
    static constexpr FieldType value = FieldType::StringList;
};
template <> struct FieldTypeOf<Json> {
    static constexpr FieldType value = FieldType::Json;
};

template <class T> class ComponentBuilder {
public:
    explicit ComponentBuilder(ComponentInfo& info) : info_(&info) {}

    template <class M> ComponentBuilder& field(std::string name, M T::*member, FieldOptions options = {});
    // E must be an enum class.
    template <class E>
    ComponentBuilder& enum_field(std::string name, E T::*member,
                                 std::vector<std::pair<std::string, std::type_identity_t<E>>> values,
                                 FieldOptions options = {});
    // A list of objects. `describe` names the fields of one of them, in the same way as those of a component:
    //     .list_field("layers", &Layers::layers, [](ComponentBuilder<Layer>& layer) {
    //         layer.field("name", &Layer::name).field("weight", &Layer::weight, {.min = 0});
    //     })
    // Setting it replaces the whole list; an error in one object changes nothing. The type is Json. Saved are the
    // first field of each object and those that are not the default, and nothing at all when the list is the default.
    // The objects cannot have fields with asset IDs, because asset_ids could not find them.
    template <class E>
    ComponentBuilder& list_field(std::string name, std::vector<E> T::*member,
                                 const std::function<void(ComponentBuilder<std::type_identity_t<E>>&)>& describe,
                                 FieldOptions options = {});
    ComponentBuilder& only_in(Dimension dimension) {
        info_->only_in = dimension;
        return *this;
    }
    ComponentBuilder& since(int version) {  // needed for every component that Mazedorado 2.0 does not have
        info_->since = version;
        return *this;
    }

private:
    ComponentInfo* info_;
};

class ComponentRegistry {
public:
    ComponentRegistry();
    ~ComponentRegistry();
    ComponentRegistry(const ComponentRegistry&) = delete;
    ComponentRegistry& operator=(const ComponentRegistry&) = delete;

    // T needs a default constructor and must be copyable; its default values are the defaults.
    // A name can be registered once; a second one is ignored with an error in the log.
    template <class T> ComponentBuilder<T> add(std::string name);

    const ComponentInfo* find(std::string_view name) const;
    std::vector<const ComponentInfo*> all() const;  // sorted by name

    // All fields of one component. The entity must have it. A field that came after its component is left out while it
    // has its default, so scripts of older games find what they always found.
    Json save(const Registry& registry, Entity e, const ComponentInfo& info) const;
    // Sets the given fields, adding the component with defaults when missing. Fields not in `fields` keep their
    // value. An unknown field or a wrong type is an error, and then nothing is changed.
    Result<void> apply(Registry& registry, Entity e, const ComponentInfo& info, const Json& fields) const;

private:
    ComponentInfo& insert(std::string name);

    std::vector<std::unique_ptr<ComponentInfo>> infos_;  // sorted by name
    std::vector<std::unique_ptr<ComponentInfo>> rejected_;  // registered twice; keeps their builders valid
};

}  // namespace maze

#include "maze/ecs/component_registry.inl"
