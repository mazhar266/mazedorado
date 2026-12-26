// Every component and field of docs/components.md in version 2.0, with type, default and allowed values.
#include "support.hpp"

#include <algorithm>

#include "maze/ecs/component_registry.hpp"

using namespace maze;
using namespace compat;

namespace {

const char* type_name(FieldType type) {
    switch (type) {
    case FieldType::Bool: return "bool";
    case FieldType::Int: return "int";
    case FieldType::Float: return "float";
    case FieldType::String: return "string";
    case FieldType::Vec2: return "vec2";
    case FieldType::Vec3: return "vec3";
    case FieldType::Rect: return "rect";
    case FieldType::Color: return "color";
    case FieldType::Asset: return "asset";
    case FieldType::Enum: return "enum";
    case FieldType::StringList: return "string list";
    case FieldType::Json: return "json";
    default: return "new in version 3";
    }
}

Json describe(const ComponentInfo& info) {
    const std::shared_ptr<void> component = info.copy(nullptr);
    Json fields = Json::object();
    for (const FieldInfo& field : info.fields) {
        Json j = {{"type", type_name(field.type)}, {"default", field.get(component.get())}};
        if (!field.enum_values.empty()) j["values"] = field.enum_values;
        if (!field.options.asset_type.empty()) j["asset_type"] = field.options.asset_type;
        if (field.options.min) j["min"] = *field.options.min;
        if (field.options.max) j["max"] = *field.options.max;
        fields[field.name] = std::move(j);
    }
    return fields;
}

}  // namespace

TEST_CASE("no component or field of version 2 is missing or has another default") {
    const PrefDir pref;
    const auto engine = open_project(data_dir() / "project-minimal");
    Json actual = Json::object();
    for (const ComponentInfo* info : engine->components().all())
        actual[info->name] = describe(*info);

    if (recording()) return check_expected("components", actual);
    // New components, fields and values are welcome; what was there has to stay. Whether new things get into
    // version 1 files is checked in formats_test.cpp.
    const Json expected = read_json(data_dir() / "expected/components.json");
    CHECK(expected.size() == 11);
    for (const auto& [component, fields] : expected.items()) {
        CAPTURE(component);
        REQUIRE_MESSAGE(actual.contains(component), "the component is gone");
        for (const auto& [name, field] : fields.items()) {
            CAPTURE(name);
            REQUIRE_MESSAGE(actual[component].contains(name), "the field is gone");
            Json now = actual[component][name];
            if (field.contains("values")) {
                REQUIRE(now.contains("values"));
                for (const Json& value : field["values"])
                    CHECK_MESSAGE(std::find(now["values"].begin(), now["values"].end(), value) != now["values"].end(),
                                  "the value " << value.dump() << " is gone");
                now["values"] = field["values"];
            }
            const std::vector<std::string> found = differences(field, now);
            CHECK_MESSAGE(found.empty(), joined(found));
        }
    }
}
