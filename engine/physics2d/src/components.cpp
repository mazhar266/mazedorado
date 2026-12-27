#include "maze/physics2d/components.hpp"

#include "maze/ecs/component_registry.hpp"

namespace maze {

void register_physics_components(ComponentRegistry& components) {
    components.add<RigidBody>("RigidBody")
        .enum_field("type", &RigidBody::type,
                    {{"static", BodyType::Static}, {"kinematic", BodyType::Kinematic}, {"dynamic", BodyType::Dynamic}},
                    {.help = "Kinematic bodies move with their velocity and are not pushed."})
        .field("velocity", &RigidBody::velocity, {.help = "Units per second."})
        .field("angular_velocity", &RigidBody::angular_velocity, {.help = "Degrees per second."})
        .field("linear_damping", &RigidBody::linear_damping, {.help = "Slows movement down over time.", .min = 0.0})
        .field("angular_damping", &RigidBody::angular_damping, {.help = "Slows turning down over time.", .min = 0.0})
        .field("gravity_scale", &RigidBody::gravity_scale)
        .field("fixed_rotation", &RigidBody::fixed_rotation)
        .field("bullet", &RigidBody::bullet, {.help = "For small and fast bodies."})
        .only_in(Dimension::Two);

    components.add<Collider>("Collider")
        .enum_field(
            "shape", &Collider::shape,
            {{"box", ColliderShape::Box}, {"circle", ColliderShape::Circle}, {"capsule", ColliderShape::Capsule}})
        .field("size", &Collider::size, {.help = "Circle: the first number is the diameter."})
        .field("offset", &Collider::offset, {.help = "Centre of the shape relative to the entity."})
        .field("density", &Collider::density, {.min = 0.0})
        .field("friction", &Collider::friction, {.min = 0.0})
        .field("restitution", &Collider::restitution, {.help = "1 bounces back fully.", .min = 0.0, .max = 1.0})
        .field("sensor", &Collider::sensor, {.help = "Reports contacts, blocks nothing."})
        .field("layer", &Collider::layer, {.help = "Collision layer, any name."})
        .field("collides_with", &Collider::collides_with, {.help = "Layers to collide with. Empty: all."})
        .only_in(Dimension::Two);
}

}  // namespace maze
