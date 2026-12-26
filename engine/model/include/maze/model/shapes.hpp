#pragma once
// Simple shapes that need no file, for the renderer, physics and the editor.

namespace maze {

struct Mesh;

// Model: the file named by a component. The others fit in a box of 1 metre around the origin.
// Plane: flat, faces up. Cylinder and Capsule stand upright; the capsule is 2 metres high.
enum class MeshShape { Model, Box, Sphere, Plane, Cylinder, Capsule };

// Made at the first call and then kept; any thread. One part with normals, tangents, UVs and levels of detail. The
// picture of a material is upright and not mirrored when seen from outside. Model gives an empty mesh.
const Mesh& shape_mesh(MeshShape shape);

}  // namespace maze
