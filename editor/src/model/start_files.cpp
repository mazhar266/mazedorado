#include "model/start_files.hpp"

namespace maze::editor {

std::string_view playground_scene() {
    return R"text({
  "version": 2,
  "dimension": "3d",
  "entities": [
    { "name": "camera", "components": {
        "Transform": { "position": [0, 2.9, 12.8], "rotation": [-12, 0, 0] },
        "Camera3D": {},
        "Script": { "script": "scripts/camera" } } },
    { "name": "sun", "components": {
        "Transform": { "position": [0, 8, 0], "rotation": [-42, 38, 0] },
        "DirectionalLight": { "color": [255, 240, 218], "intensity": 3.2 } } },
    { "name": "environment", "components": {
        "Environment": { "sky_color": [70, 138, 226], "horizon_color": [204, 226, 248], "ground_color": [186, 204, 206], "fog_color": [204, 226, 248], "fog_density": 0.012, "fog_start": 20, "exposure": 0.5 } } },
    { "name": "ground", "components": {
        "Transform": { "position": [0, -0.5, 0], "scale": [200, 1, 200] },
        "MeshRenderer": { "shape": "box", "color": [146, 164, 122] },
        "Collider3D": {} } },
    { "name": "hero", "id": "hero", "components": {
        "Transform": { "position": [0, 0, 6] },
        "CharacterController3D": { "radius": 0.35, "gravity_scale": 2 },
        "Script": { "script": "scripts/character" } } },
    { "name": "body", "id": "body", "parent": "hero", "components": {
        "Transform": { "position": [0, 0.9, 0], "scale": [0.7, 0.9, 0.7] },
        "MeshRenderer": { "shape": "capsule", "color": [232, 120, 84] } } },
    { "name": "visor", "parent": "body", "components": {
        "Transform": { "position": [0, 0.45, -0.32], "scale": [0.7, 0.28, 0.5] },
        "MeshRenderer": { "shape": "sphere", "color": [46, 58, 74] } } },
    { "name": "boxes", "id": "boxes", "components": {
        "Transform": { "position": [0, 0, -2] } } },
    { "name": "box 1", "parent": "boxes", "components": {
        "Transform": { "position": [-1.05, 0.5, 0] },
        "MeshRenderer": { "shape": "box", "color": [200, 152, 98] },
        "Collider3D": { "density": 40, "layer": "loose" },
        "RigidBody3D": {} } },
    { "name": "box 2", "parent": "boxes", "components": {
        "Transform": { "position": [0.0, 0.5, 0] },
        "MeshRenderer": { "shape": "box", "color": [224, 184, 130] },
        "Collider3D": { "density": 40, "layer": "loose" },
        "RigidBody3D": {} } },
    { "name": "box 3", "parent": "boxes", "components": {
        "Transform": { "position": [1.05, 0.5, 0] },
        "MeshRenderer": { "shape": "box", "color": [214, 170, 112] },
        "Collider3D": { "density": 40, "layer": "loose" },
        "RigidBody3D": {} } },
    { "name": "box 4", "parent": "boxes", "components": {
        "Transform": { "position": [-0.525, 1.5, 0] },
        "MeshRenderer": { "shape": "box", "color": [200, 152, 98] },
        "Collider3D": { "density": 40, "layer": "loose" },
        "RigidBody3D": {} } },
    { "name": "box 5", "parent": "boxes", "components": {
        "Transform": { "position": [0.525, 1.5, 0] },
        "MeshRenderer": { "shape": "box", "color": [224, 184, 130] },
        "Collider3D": { "density": 40, "layer": "loose" },
        "RigidBody3D": {} } },
    { "name": "box 6", "parent": "boxes", "components": {
        "Transform": { "position": [0.0, 2.5, 0] },
        "MeshRenderer": { "shape": "box", "color": [214, 170, 112] },
        "Collider3D": { "density": 40, "layer": "loose" },
        "RigidBody3D": {} } },
    { "name": "dominoes", "id": "dominoes", "components": {
        "Transform": { "position": [-5, 0, 3] } } },
    { "name": "domino 1", "parent": "dominoes", "components": {
        "Transform": { "position": [-0.0, 0.9, -0.0], "rotation": [0, 0, 0], "scale": [0.9, 1.8, 0.25] },
        "MeshRenderer": { "shape": "box", "color": [92, 140, 190] },
        "Collider3D": { "density": 60, "layer": "loose" },
        "RigidBody3D": {} } },
    { "name": "domino 2", "parent": "dominoes", "components": {
        "Transform": { "position": [-0.11, 0.9, -1.14], "rotation": [0, 11, 0], "scale": [0.9, 1.8, 0.25] },
        "MeshRenderer": { "shape": "box", "color": [108, 158, 200] },
        "Collider3D": { "density": 60, "layer": "loose" },
        "RigidBody3D": {} } },
    { "name": "domino 3", "parent": "dominoes", "components": {
        "Transform": { "position": [-0.44, 0.9, -2.25], "rotation": [0, 22, 0], "scale": [0.9, 1.8, 0.25] },
        "MeshRenderer": { "shape": "box", "color": [126, 174, 210] },
        "Collider3D": { "density": 60, "layer": "loose" },
        "RigidBody3D": {} } },
    { "name": "domino 4", "parent": "dominoes", "components": {
        "Transform": { "position": [-0.97, 0.9, -3.27], "rotation": [0, 33, 0], "scale": [0.9, 1.8, 0.25] },
        "MeshRenderer": { "shape": "box", "color": [92, 140, 190] },
        "Collider3D": { "density": 60, "layer": "loose" },
        "RigidBody3D": {} } },
    { "name": "domino 5", "parent": "dominoes", "components": {
        "Transform": { "position": [-1.68, 0.9, -4.17], "rotation": [0, 44, 0], "scale": [0.9, 1.8, 0.25] },
        "MeshRenderer": { "shape": "box", "color": [108, 158, 200] },
        "Collider3D": { "density": 60, "layer": "loose" },
        "RigidBody3D": {} } },
    { "name": "domino 6", "parent": "dominoes", "components": {
        "Transform": { "position": [-2.56, 0.9, -4.91], "rotation": [0, 55, 0], "scale": [0.9, 1.8, 0.25] },
        "MeshRenderer": { "shape": "box", "color": [126, 174, 210] },
        "Collider3D": { "density": 60, "layer": "loose" },
        "RigidBody3D": {} } },
    { "name": "domino 7", "parent": "dominoes", "components": {
        "Transform": { "position": [-3.56, 0.9, -5.48], "rotation": [0, 66, 0], "scale": [0.9, 1.8, 0.25] },
        "MeshRenderer": { "shape": "box", "color": [92, 140, 190] },
        "Collider3D": { "density": 60, "layer": "loose" },
        "RigidBody3D": {} } },
    { "name": "domino 8", "parent": "dominoes", "components": {
        "Transform": { "position": [-4.65, 0.9, -5.85], "rotation": [0, 77, 0], "scale": [0.9, 1.8, 0.25] },
        "MeshRenderer": { "shape": "box", "color": [108, 158, 200] },
        "Collider3D": { "density": 60, "layer": "loose" },
        "RigidBody3D": {} } },
    { "name": "ball", "components": {
        "Transform": { "position": [3, 0.7, 1.5], "scale": [1.4, 1.4, 1.4] },
        "MeshRenderer": { "shape": "sphere", "color": [236, 196, 92] },
        "Collider3D": { "shape": "sphere", "density": 15, "restitution": 0.5, "layer": "loose" },
        "RigidBody3D": { "angular_damping": 0.4 } } },
    { "name": "step 1", "components": {
        "Transform": { "position": [6, 0.5, -1], "scale": [2.4, 1, 2.4] },
        "MeshRenderer": { "shape": "box", "color": [166, 172, 182] },
        "Collider3D": {} } },
    { "name": "step 2", "components": {
        "Transform": { "position": [7.5, 1, -4.5], "scale": [2.4, 2, 2.4] },
        "MeshRenderer": { "shape": "box", "color": [166, 172, 182] },
        "Collider3D": {} } },
    { "name": "step 3", "components": {
        "Transform": { "position": [5, 1.5, -8], "scale": [2.4, 3, 2.4] },
        "MeshRenderer": { "shape": "box", "color": [166, 172, 182] },
        "Collider3D": {} } },
    { "name": "ramp", "components": {
        "Transform": { "position": [-0.95, 1.33, -8], "rotation": [0, 0, 15.6], "scale": [10.2, 0.3, 2.4] },
        "MeshRenderer": { "shape": "box", "color": [166, 172, 182] },
        "Collider3D": {} } },
    { "name": "keys", "components": {
        "Transform": { "position": [24, 20, 0] },
        "Text": { "text": "Walk: W A S D      Jump: Space      Look: mouse      Free the mouse: Esc", "size": 22, "space": "screen", "color": [40, 50, 62] } } }
  ]
}
)text";
}

std::string_view character_script() {
    return R"text(-- Walks and jumps. For an entity with a CharacterController3D.
-- What you see of it is the entity "body" below it.
local Character = {
    -- You can change these numbers in the inspector.
    properties = {
        speed = 6, -- metres per second
        jump = 8, -- a larger number jumps higher
        turn = 720, -- degrees per second
    },
}

function Character:on_start()
    self.body = self.entity:find("body")
    self.start_x, self.start_y, self.start_z = self.entity:position()
end

function Character:on_update(dt)
    local p, input = self.properties, maze.input

    -- "Forward" is where the camera looks.
    local yaw = 0
    local camera = maze.find("camera")
    if camera then
        local _, camera_yaw = camera:world_rotation()
        yaw = camera_yaw
    end
    local x, z = maze.math.ground_move(input.axis("move_x"), -input.axis("move_z"), yaw)

    -- Gravity changes the y of the velocity, so keep it, except to jump.
    local _, y = self.entity:velocity()
    if self.entity:on_ground() and input.pressed("jump") then y = p.jump end
    self.entity:set_velocity(x * p.speed, y, z * p.speed)

    if self.body then self.body:face(x, 0, z, p.turn * dt) end

    -- Fell off the world? Back to the start.
    local _, height = self.entity:position()
    if height < -20 then
        self.entity:teleport(self.start_x, self.start_y, self.start_z)
        self.entity:set_velocity(0, 0, 0)
    end
end

return Character
)text";
}

std::string_view camera_script() {
    return R"text(-- Follows an entity. The mouse or the right stick of a gamepad turns the camera around it.
local Camera = {
    properties = {
        target = "hero", -- name of the entity to follow
        distance = 7, -- metres
        height = 1.4, -- looks at this height above the feet of the target
        mouse_speed = 0.12, -- degrees for each step of the mouse
        stick_speed = 160, -- degrees per second
    },
}

function Camera:on_start()
    self.yaw, self.pitch = 0, -12
    self.distance = self.properties.distance
    maze.input.capture_mouse(true) -- hides the pointer
end

function Camera:on_update(dt)
    local p, input = self.properties, maze.input
    if input.pressed("menu") then input.capture_mouse(false) end -- Esc: the pointer is back
    if input.pressed("look") then input.capture_mouse(true) end -- a click: the game has it again

    local x = input.axis("look_x") * p.stick_speed * dt
    local y = input.axis("look_y") * p.stick_speed * dt
    if input.mouse_captured() then
        local mouse_x, mouse_y = input.mouse_motion()
        x, y = x + mouse_x * p.mouse_speed, y + mouse_y * p.mouse_speed
    end
    self.yaw = self.yaw - x
    self.pitch = maze.math.clamp(self.pitch - y, -80, 40)
end

-- After everything has moved, so that the camera does not lag behind.
function Camera:on_late_update(dt)
    local p = self.properties
    local target = maze.find(p.target)
    if not target then return end
    local x, y, z = target:world_position()
    y = y + p.height

    -- A wall between the camera and the target? Then go closer, at once. Back again slowly.
    -- Boxes that can be pushed are in the layer "loose" and do not count.
    local cx, cy, cz = maze.math.orbit(x, y, z, self.yaw, self.pitch, p.distance)
    local hit = maze.physics.sphere_cast(x, y, z, cx, cy, cz, 0.2, { ignore = target, layers = { "default" } })
    local free = hit and hit.distance or p.distance
    self.distance = math.min(free, maze.math.damp(self.distance, p.distance, 5, dt))

    self.entity:set_position(maze.math.orbit(x, y, z, self.yaw, self.pitch, self.distance))
    self.entity:set_rotation(self.pitch, self.yaw, 0)
end

return Camera
)text";
}

std::string_view playground_input() {
    return R"text({
  "actions": {
    "jump": ["key:space", "pad:south"],
    "look": ["mouse:left"],
    "menu": ["key:escape", "pad:start"]
  },
  "axes": {
    "move_x": { "negative": ["key:left", "key:a", "pad:dpad_left"], "positive": ["key:right", "key:d", "pad:dpad_right"], "analog": ["pad:left_x"] },
    "move_z": { "negative": ["key:up", "key:w", "pad:dpad_up"], "positive": ["key:down", "key:s", "pad:dpad_down"], "analog": ["pad:left_y"] },
    "look_x": { "analog": ["pad:right_x"] },
    "look_y": { "analog": ["pad:right_y"] }
  }
}
)text";
}

}  // namespace maze::editor
