Words that the documentation uses all the time.

| Word | Meaning |
|---|---|
| Asset | A file that a game uses: a picture, sound, model, scene, script. It has an ID in the [manifest](Project-Files#asset-manifest), and everything names it by that ID |
| Collider | The shape of a thing for physics. It can be different from what you see |
| Component | A set of values that gives an entity one ability, such as [Sprite](Components#sprite) or [RigidBody](Components#rigidbody) |
| Entity | A thing in the game. It has a name, tags and components, and nothing else |
| Frame | One picture on the screen. Its number per second depends on the computer |
| Hot reload | A changed file is used at once, while the game runs |
| Instance | One copy of a prefab in a scene |
| Layer | In drawing: what is in front of what. In physics: who meets whom |
| Level of detail | A simpler model for things that are far away |
| Manifest | `assets.json`, the list of all assets |
| Prefab | A template for an entity that you need many times |
| Project | The folder of a game, with `project.json` in it |
| Replay | Recorded input that plays a game without a person |
| Scene | The entities that exist when a level starts |
| Screen space | Positions on the screen, for scores and menus. *World space* is seen through the camera |
| Sensor | A collider that notices others and stops nobody |
| Step | One tick of the game's logic. There are 60 per second on every computer |
| Tag | A word for a kind of entity, such as `enemy` |
