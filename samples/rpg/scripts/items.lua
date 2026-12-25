-- All items. `use` gets the game state and returns true when the item is used up, and a message.
return {
    mushroom = { name = "Mushroom", text = "Bram likes these in his soup." },
    key = { name = "Cave key", text = "It opens the door of the cave in the east." },
    sword = { name = "Sword", text = "Press X to swing it." },
    sunstone = { name = "Sun Stone", text = "It is warm and glows softly. Mira is waiting for it." },
    potion = {
        name = "Potion", text = "Heals 3 hearts.",
        use = function(state, max_health)
            if state.health >= max_health then return false, "You are not hurt." end
            state.health = math.min(max_health, state.health + 3)
            maze.audio.play("sounds/heal")
            return true, "You drink the potion and feel better."
        end,
    },
}
