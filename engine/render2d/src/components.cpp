#include "maze/render2d/components.hpp"

#include "maze/ecs/component_registry.hpp"

namespace maze {

void register_render_components(ComponentRegistry& components) {
    const FieldOptions layer{.help = "Larger numbers are drawn on top."};
    const FieldOptions space{.help = "screen: position in screen units, not moved by the camera."};
    const FieldOptions pivot{.help = "Point placed at the position. 0, 0: top left; 1, 1: bottom right."};

    const FieldOptions anchor{.help =
                                  "Point of the screen that it stays with in a larger window. 0, 0: top left; 1, 1: "
                                  "bottom right. For space screen and \"fit\": \"expand\" in the project.",
                              .since = 2};

    components.add<Sprite>("Sprite")
        .field("texture", &Sprite::texture, {.asset_type = "texture"})
        .field("region", &Sprite::region, {.help = "Part of the texture in pixels. Zero size: all of it."})
        .field("size", &Sprite::size, {.help = "Zero: the size of the region."})
        .field("pivot", &Sprite::pivot, pivot)
        .field("color", &Sprite::color, {.help = "Multiplied with the texture."})
        .field("flip_x", &Sprite::flip_x)
        .field("flip_y", &Sprite::flip_y)
        .field("layer", &Sprite::layer, layer)
        .field("visible", &Sprite::visible)
        .enum_field("space", &Sprite::space, {{"world", Space::World}, {"screen", Space::Screen}}, space)
        .field("anchor", &Sprite::anchor, anchor);

    components.add<SpriteAnimation>("SpriteAnimation")
        .field("animation", &SpriteAnimation::animation, {.asset_type = "animation"})
        .field("clip", &SpriteAnimation::clip, {.help = "A change starts the clip from the beginning."})
        .field("speed", &SpriteAnimation::speed, {.min = 0.0})
        .field("playing", &SpriteAnimation::playing);

    components.add<Shape>("Shape")
        .enum_field("shape", &Shape::shape, {{"rect", ShapeKind::Rect}, {"circle", ShapeKind::Circle}})
        .field("size", &Shape::size, {.help = "A circle uses the first number as its diameter."})
        .field("pivot", &Shape::pivot, pivot)
        .field("color", &Shape::color)
        .field("filled", &Shape::filled, {.help = "Off: only the outline."})
        .field("layer", &Shape::layer, layer)
        .field("visible", &Shape::visible)
        .enum_field("space", &Shape::space, {{"world", Space::World}, {"screen", Space::Screen}}, space)
        .field("anchor", &Shape::anchor, anchor);

    components.add<Text>("Text")
        .field("text", &Text::text)
        .field("font", &Text::font, {.asset_type = "font"})
        .field("size", &Text::size, {.help = "Font height.", .min = 0.0})
        .field("pivot", &Text::pivot, pivot)
        .field("wrap_width", &Text::wrap_width, {.help = "Longest line. 0: no wrapping.", .min = 0.0})
        .enum_field("direction", &Text::direction,
                    {{"auto", TextDirection::Auto}, {"ltr", TextDirection::Ltr}, {"rtl", TextDirection::Rtl}},
                    {.help = "Reading direction. auto: from the first letter of each paragraph."})
        .enum_field("align", &Text::align,
                    {{"start", TextAlign::Start},
                     {"left", TextAlign::Left},
                     {"center", TextAlign::Center},
                     {"right", TextAlign::Right}},
                    {.help = "Place of the lines within wrap_width, or within the longest line. start: left, or right "
                             "for text read from the right."})
        .field("color", &Text::color)
        .field("layer", &Text::layer, layer)
        .field("visible", &Text::visible)
        .enum_field("space", &Text::space, {{"world", Space::World}, {"screen", Space::Screen}}, space)
        .field("anchor", &Text::anchor, anchor);

    components.add<Camera>("Camera")
        .field("active", &Camera::active, {.help = "The first active camera is used."})
        .field("zoom", &Camera::zoom, {.help = "2 shows everything twice as large.", .min = 0.001})
        .field("follow", &Camera::follow, {.help = "Name of the entity to follow."})
        .field("smoothing", &Camera::smoothing, {.help = "Seconds to cover most of the distance.", .min = 0.0})
        .field("offset", &Camera::offset, {.help = "Added to the view, for example to shake it."})
        .field("bounds", &Camera::bounds, {.help = "The view stays inside. Zero size: no limit."})
        .only_in(Dimension::Two);

    components.add<Tilemap>("Tilemap")
        .field("map", &Tilemap::map, {.asset_type = "tilemap"})
        .field("layer", &Tilemap::layer, layer)
        .field("visible", &Tilemap::visible)
        .field("collision", &Tilemap::collision, {.help = "Make static colliders from solid tiles."})
        .field("collision_layer", &Tilemap::collision_layer)
        .only_in(Dimension::Two);
}

}  // namespace maze
