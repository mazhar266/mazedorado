#include "maze/physics3d/components.hpp"

#include "maze/ecs/component_registry.hpp"

namespace maze {

void register_physics3d_components(ComponentRegistry& components) {
    components.add<RigidBody3D>("RigidBody3D")
        .enum_field(
            "type", &RigidBody3D::type,
            {{"static", BodyType3D::Static}, {"kinematic", BodyType3D::Kinematic}, {"dynamic", BodyType3D::Dynamic}},
            {.help = "Kinematic bodies move with their velocity and are not pushed."})
        .field("mass", &RigidBody3D::mass, {.help = "Kilograms; 0: from the density of the colliders.", .min = 0})
        .field("velocity", &RigidBody3D::velocity, {.help = "Metres per second."})
        .field("angular_velocity", &RigidBody3D::angular_velocity, {.help = "Degrees per second."})
        .field("linear_damping", &RigidBody3D::linear_damping, {.help = "Slows movement down over time.", .min = 0})
        .field("angular_damping", &RigidBody3D::angular_damping, {.help = "Slows turning down over time.", .min = 0})
        .field("gravity_scale", &RigidBody3D::gravity_scale)
        .field("lock_rotation_x", &RigidBody3D::lock_rotation_x, {.help = "Does not turn about the world's x axis."})
        .field("lock_rotation_y", &RigidBody3D::lock_rotation_y, {.help = "Does not turn about the world's y axis."})
        .field("lock_rotation_z", &RigidBody3D::lock_rotation_z, {.help = "Does not turn about the world's z axis."})
        .field("continuous", &RigidBody3D::continuous, {.help = "For small and fast bodies."})
        .only_in(Dimension::Three)
        .since(2);

    components.add<Collider3D>("Collider3D")
        .enum_field("shape", &Collider3D::shape,
                    {{"box", ColliderShape3D::Box},
                     {"sphere", ColliderShape3D::Sphere},
                     {"capsule", ColliderShape3D::Capsule},
                     {"cylinder", ColliderShape3D::Cylinder},
                     {"convex", ColliderShape3D::Convex},
                     {"mesh", ColliderShape3D::Mesh}},
                    {.help = "Convex and mesh take their form from the model. Mesh is not for dynamic bodies."})
        .field("size", &Collider3D::size,
               {.help = "Sphere: x is the diameter. Capsule, cylinder: x diameter, y height."})
        .field("offset", &Collider3D::offset, {.help = "Centre of the shape relative to the entity."})
        .field("model", &Collider3D::model, {.asset_type = "model", .help = "For convex and mesh."})
        .field("node", &Collider3D::node, {.help = "Only this part of the model; empty: all of it."})
        .field("density", &Collider3D::density, {.help = "Kilograms per cubic metre.", .min = 0})
        .field("friction", &Collider3D::friction, {.min = 0})
        .field("restitution", &Collider3D::restitution, {.help = "1 bounces back fully.", .min = 0, .max = 1})
        .field("sensor", &Collider3D::sensor, {.help = "Reports contacts, blocks nothing."})
        .field("layer", &Collider3D::layer, {.help = "Collision layer, any name."})
        .field("collides_with", &Collider3D::collides_with, {.help = "Layers to collide with. Empty: all."})
        .only_in(Dimension::Three)
        .since(2);

    components.add<CharacterController3D>("CharacterController3D")
        .field("radius", &CharacterController3D::radius, {.help = "Metres.", .min = 0.01})
        .field("height", &CharacterController3D::height, {.help = "The whole height in metres.", .min = 0.02})
        .field("max_slope", &CharacterController3D::max_slope, {.help = "Degrees.", .min = 0, .max = 89})
        .field("step_height", &CharacterController3D::step_height, {.help = "Climbs steps up to this.", .min = 0})
        .field("gravity_scale", &CharacterController3D::gravity_scale)
        .field("mass", &CharacterController3D::mass, {.help = "Kilograms.", .min = 0.001})
        .field("push_force", &CharacterController3D::push_force,
               {.help = "Newton, against dynamic bodies in its way.", .min = 0})
        .field("layer", &CharacterController3D::layer, {.help = "Collision layer, any name."})
        .field("collides_with", &CharacterController3D::collides_with, {.help = "Layers to collide with. Empty: all."})
        .field("velocity", &CharacterController3D::velocity,
               {.help = "Metres per second, relative to the ground it stands on."})
        .only_in(Dimension::Three)
        .since(2);
}

}  // namespace maze
