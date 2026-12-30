#include "maze/ecs/component_registry.hpp"

#include <cmath>
#include <format>
#include <limits>

#include "maze/core/log.hpp"

namespace maze {
namespace {

bool is_finite_number(const Json& j) { return j.is_number() && std::isfinite(j.get<float>()); }

bool is_number_list(const Json& j, std::size_t min, std::size_t max) {
    return j.is_array() && j.size() >= min && j.size() <= max && std::all_of(j.begin(), j.end(), is_finite_number);
}

const char* expected_form(FieldType type) {
    switch (type) {
    case FieldType::Bool: return "true or false";
    case FieldType::Int: return "an integer";
    case FieldType::Float: return "a number";
    case FieldType::String: return "a string";
    case FieldType::Vec2: return "[x, y]";
    case FieldType::Vec3: return "[x, y, z], [x, y] or a number for z";
    case FieldType::Rect: return "[x, y, width, height]";
    case FieldType::Color: return "[r, g, b] or [r, g, b, a] with integers from 0 to 255";
    case FieldType::Asset: return "an asset ID (characters a-z 0-9 _ - . /) or \"\"";
    case FieldType::Enum: return "a string";
    case FieldType::StringList: return "a list of strings";
    case FieldType::Json: return "a value";
    }
    return "a value";
}

bool has_form(FieldType type, const Json& j) {
    switch (type) {
    case FieldType::Bool: return j.is_boolean();
    case FieldType::Int: {
            // Lua numbers can arrive as 3.0.
        if (!j.is_number()) return false;
        const double value = j.get<double>();
        return value == std::floor(value) && value >= std::numeric_limits<int>::min() &&
               value <= std::numeric_limits<int>::max();
    }
    case FieldType::Float: return is_finite_number(j);
    case FieldType::String:
    case FieldType::Enum: return j.is_string();
    case FieldType::Vec2: return is_number_list(j, 2, 2);
    case FieldType::Vec3: return is_finite_number(j) || is_number_list(j, 2, 3);
    case FieldType::Rect: return is_number_list(j, 4, 4);
    case FieldType::Color:
        return is_number_list(j, 3, 4) && std::all_of(j.begin(), j.end(), [](const Json& part) {
                   const double value = part.get<double>();
                   return value >= 0.0 && value <= 255.0 && value == std::floor(value);
               });
    case FieldType::Asset:
        return j.is_string() &&
               (j.get_ref<const std::string&>().empty() || AssetId::is_valid_text(j.get_ref<const std::string&>()));
    case FieldType::StringList:
            // An empty Lua table can arrive as an object.
        if (j.is_object()) return j.empty();
        return j.is_array() && std::all_of(j.begin(), j.end(), [](const Json& s) { return s.is_string(); });
    case FieldType::Json: return true;
    }
    return false;
}

}  // namespace

std::string detail::describe_json(const Json& value) {
    if (value.is_null()) return "null";
    std::string text = value.dump(-1, ' ', false, Json::error_handler_t::replace);
    if (text.size() > 60) text = text.substr(0, 57) + "...";
    return std::format("{} {}", value.type_name(), text);
}

Result<void> detail::check_field(const FieldInfo& field, const Json& value) {
    if (!has_form(field.type, value)) {
        return Error{
            std::format("{}: expected {}, got {}", field.name, expected_form(field.type), describe_json(value))};
    }
    if (field.type == FieldType::StringList && !field.options.asset_type.empty()) {
        for (const Json& id : value)
            if (!has_form(FieldType::Asset, id))
                return Error{std::format("{}: expected {}, got {}", field.name, expected_form(FieldType::Asset),
                                         describe_json(id))};
    }
    if (field.type == FieldType::Enum) {
        const auto& text = value.get_ref<const std::string&>();
        if (std::find(field.enum_values.begin(), field.enum_values.end(), text) == field.enum_values.end()) {
            std::string allowed;
            for (const std::string& name : field.enum_values)
                allowed += (allowed.empty() ? "\"" : ", \"") + name + "\"";
            return Error{std::format("{}: \"{}\" is not one of {}", field.name, text, allowed)};
        }
    }
    if (field.type == FieldType::Int || field.type == FieldType::Float) {
        const double number = value.get<double>();
        if (field.options.min && number < *field.options.min)
            return Error{std::format("{}: must be at least {}, got {}", field.name, *field.options.min, number)};
        if (field.options.max && number > *field.options.max)
            return Error{std::format("{}: must be at most {}, got {}", field.name, *field.options.max, number)};
    }
    return {};
}

void detail::check_item_fields(ComponentInfo& item) {
    std::erase_if(item.fields, [&](const FieldInfo& field) {
        if (!field.asset_ids) return false;
        log::error("{}.{}: a list of objects cannot have fields with asset IDs; it is ignored", item.name, field.name);
        return true;
    });
}

Json detail::save_item(const ComponentInfo& info, const void* item, const void* defaults) {
    Json result = Json::object();
    for (const FieldInfo& field : info.fields) {
        Json value = field.get(item);
        if (&field == &info.fields.front() || value != field.get(defaults)) result[field.name] = std::move(value);
    }
    return result;
}

// Errors begin with ": " or ".field: ", to follow the name and the place in the list.
Result<void> detail::read_item(const ComponentInfo& info, void* item, const Json& value) {
    if (value.is_array() && value.empty()) return {};
    if (!value.is_object()) return Error{": expected an object, got " + describe_json(value)};
    for (const auto& [name, one] : value.items()) {
        const FieldInfo* field = info.find_field(name);
        if (!field) {
            std::string known;
            for (const FieldInfo& f : info.fields)
                known += (known.empty() ? "" : ", ") + f.name;
            return Error{std::format(": unknown field \"{}\" (fields: {})", name, known)};
        }
        if (Result<void> set = field->set(item, one); !set) return Error{"." + set.error()};
    }
    return {};
}

const FieldInfo* ComponentInfo::find_field(std::string_view field) const {
    for (const FieldInfo& info : fields)
        if (info.name == field) return &info;
    return nullptr;
}

ComponentRegistry::ComponentRegistry() = default;
ComponentRegistry::~ComponentRegistry() = default;

ComponentInfo& ComponentRegistry::insert(std::string name) {
    auto info = std::make_unique<ComponentInfo>();
    info->name = std::move(name);
    auto place = std::lower_bound(infos_.begin(), infos_.end(), info->name,
                                  [](const auto& other, const std::string& n) { return other->name < n; });
    if (place != infos_.end() && (*place)->name == info->name) {
        log::error("component \"{}\" is registered twice; the second one is ignored", info->name);
        return *rejected_.emplace_back(std::move(info));
    }
    return **infos_.insert(place, std::move(info));
}

const ComponentInfo* ComponentRegistry::find(std::string_view name) const {
    auto place = std::lower_bound(infos_.begin(), infos_.end(), name,
                                  [](const auto& info, std::string_view n) { return info->name < n; });
    return place != infos_.end() && (*place)->name == name ? place->get() : nullptr;
}

std::vector<const ComponentInfo*> ComponentRegistry::all() const {
    std::vector<const ComponentInfo*> result;
    result.reserve(infos_.size());
    for (const auto& info : infos_)
        result.push_back(info.get());
    return result;
}

Json ComponentRegistry::save(const Registry& registry, Entity e, const ComponentInfo& info) const {
    Json result = Json::object();
    const void* component = info.const_data(registry, e);
    assert(component);
    if (!component) return result;
    std::shared_ptr<void> defaults;  // made when needed
    for (const FieldInfo& field : info.fields) {
        Json value = field.get(component);
        if (field.only_changed || field.options.since > info.since) {
            if (!defaults) defaults = info.copy(nullptr);
            if (value == field.get(defaults.get())) continue;
        }
        result[field.name] = std::move(value);
    }
    return result;
}

Result<void> ComponentRegistry::apply(Registry& registry, Entity e, const ComponentInfo& info,
                                      const Json& fields) const {
    if (!registry.valid(e)) return Error{std::format("{}: the entity does not exist", info.name)};
    // An empty Lua table can arrive as a list.
    if (!fields.is_object() && !(fields.is_array() && fields.empty()))
        return Error{
            std::format("{}: expected an object with fields, got {}", info.name, detail::describe_json(fields))};

    // Change a copy, so an error in the last field leaves the component as it was.
    const std::shared_ptr<void> component = info.copy(info.const_data(registry, e));
    if (fields.is_object()) {
        for (const auto& [name, value] : fields.items()) {
            const FieldInfo* field = info.find_field(name);
            if (!field) {
                std::string known;
                for (const FieldInfo& f : info.fields)
                    known += (known.empty() ? "" : ", ") + f.name;
                return Error{std::format("{}: unknown field \"{}\" (fields: {})", info.name, name, known)};
            }
            if (Result<void> set = field->set(component.get(), value); !set)
                return Error{std::format("{}.{}", info.name, set.error())};
        }
    }
    info.move_in(registry, e, component.get());
    return {};
}

}  // namespace maze
