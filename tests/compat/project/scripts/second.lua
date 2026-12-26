-- The end of the test in api.lua: what is left after a scene change.
local Second = {}

function Second:on_start()
    local state = maze.state
    assert(maze.scene.current() == "scenes/second", "current scene")
    assert(state.kept == "kept", "maze.state survives")
    assert(state.started == 1, "the startup script runs once")
    assert(require("scripts/module").runs == state.module_runs, "modules survive")
    assert(maze.time.now() == 0, "time starts again")
    assert(not maze.scene.paused(), "a scene change ends the pause")
    maze.events.emit("ping")
    assert(state.pings == state.pings_before, "event handlers end")
    assert(state.destroyed == "victim", "on_destroy is not called for a scene change")
    local x, y = maze.physics.gravity()
    assert(x == 0 and y == 0, "gravity stays")
    maze.log.info("compat: scene change passed")
    maze.quit()
end

return Second
