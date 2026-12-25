local Menu = { properties = { next_scene = "" } }

function Menu:on_update()
    if maze.input.pressed("start") then maze.scene.load(self.properties.next_scene) end
    if maze.input.pressed("quit") then maze.quit() end
end

return Menu
