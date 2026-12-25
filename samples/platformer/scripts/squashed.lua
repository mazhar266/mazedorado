local Squashed = {}

function Squashed:on_animation_end()
    self.entity:destroy()
end

return Squashed
