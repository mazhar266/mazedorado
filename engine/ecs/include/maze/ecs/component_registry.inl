// Function bodies of component_registry.hpp. Included there; do not include it directly.
#pragma once
#include <algorithm>
#include <cassert>

#include "maze/ecs/component_registry.hpp"

namespace maze {

namespace detail {
// Is `value` acceptable for this field? Checks the type, the limits and the enum values.
Result<void> check_field(const FieldInfo& field, const Json& value);
std::string describe_json(const Json& value);  // for messages: 'string "abc"'
}  // namespace detail

template <class T>
template <class M>
ComponentBuilder<T>& ComponentBuilder<T>::field(std::string name, M T::*member, FieldOptions options) {
    FieldInfo field;
    field.name = std::move(name);
    field.type = FieldTypeOf<M>::value;
    field.options = std::move(options);

    field.get = [member](const void* component) -> Json {
        const M& value = static_cast<const T*>(component)->*member;
        if constexpr (std::is_same_v<M, float>) {
            return shortest_double(value);
        } else {
            return value;
        }
    };
    if constexpr (std::is_same_v<M, AssetId> || std::is_same_v<M, std::vector<AssetId>>) {
        field.asset_ids = [member](const void* component) -> std::span<const AssetId> {
            const M& value = static_cast<const T*>(component)->*member;
            if constexpr (std::is_same_v<M, AssetId>) {
                return {&value, 1};
            } else {
                return value;
            }
        };
    }

    FieldInfo description = field;
    description.get = nullptr;
    field.set = [member, description = std::move(description)](void* component, const Json& value) -> Result<void> {
        if (Result<void> checked = detail::check_field(description, value); !checked) return checked;
        M& target = static_cast<T*>(component)->*member;
        if constexpr (std::is_same_v<M, Json>) {
            // A field that is an object by default stays one. An empty Lua table can arrive as a list.
            if ((T{}.*member).is_object() && !value.is_object()) {
                if (!value.is_array() || !value.empty()) {
                    return Error{description.name + ": expected an object, got " + detail::describe_json(value)};
                }
                target = Json::object();
                return {};
            }
            target = value;
        } else if constexpr (std::is_same_v<M, std::vector<std::string>> || std::is_same_v<M, std::vector<AssetId>>) {
            target = value.empty() ? M{} : value.template get<M>();
        } else if constexpr (std::is_same_v<M, int>) {
            target = static_cast<int>(value.template get<double>());
        } else if constexpr (std::is_same_v<M, bool> || std::is_same_v<M, float> || std::is_same_v<M, std::string>) {
            target = value.template get<M>();
        } else {
            // Start from the current value: a short Vec3 leaves parts of it unchanged.
            M parsed = target;
            from_json(value, parsed);
            target = parsed;
        }
        return {};
    };
    info_->fields.push_back(std::move(field));
    return *this;
}

template <class T>
template <class E>
ComponentBuilder<T>&
ComponentBuilder<T>::enum_field(std::string name, E T::*member,
                                std::vector<std::pair<std::string, std::type_identity_t<E>>> values,
                                FieldOptions options) {
    static_assert(std::is_enum_v<E>, "enum_field needs an enum class");
    FieldInfo field;
    field.name = std::move(name);
    field.type = FieldType::Enum;
    field.options = std::move(options);
    for (const auto& [text, value] : values)
        field.enum_values.push_back(text);

    field.get = [member, values](const void* component) -> Json {
        for (const auto& [text, value] : values)
            if (value == static_cast<const T*>(component)->*member) return text;
        assert(false && "enum value without a name");
        return "";
    };

    FieldInfo description = field;
    description.get = nullptr;
    field.set = [member, values = std::move(values),
                 description = std::move(description)](void* component, const Json& value) -> Result<void> {
        if (Result<void> checked = detail::check_field(description, value); !checked) return checked;
        for (const auto& [text, e] : values)
            if (text == value.template get_ref<const std::string&>()) static_cast<T*>(component)->*member = e;
        return {};
    };
    info_->fields.push_back(std::move(field));
    return *this;
}

template <class T> ComponentBuilder<T> ComponentRegistry::add(std::string name) {
    ComponentInfo& info = insert(std::move(name));
    info.type = typeid(T);
    info.has = [](const Registry& r, Entity e) { return r.has<T>(e); };
    info.add_default = [](Registry& r, Entity e) { r.add<T>(e); };
    info.remove = [](Registry& r, Entity e) { r.remove<T>(e); };
    info.data = [](Registry& r, Entity e) -> void* { return r.try_get<T>(e); };
    info.const_data = [](const Registry& r, Entity e) -> const void* { return r.try_get<T>(e); };
    info.copy = [](const void* source) -> std::shared_ptr<void> {
        return source ? std::make_shared<T>(*static_cast<const T*>(source)) : std::make_shared<T>();
    };
    info.move_in = [](Registry& r, Entity e, void* component) { r.add<T>(e, std::move(*static_cast<T*>(component))); };
    return ComponentBuilder<T>(info);
}

}  // namespace maze
