local Turn = {}

function Turn:on_update(dt)
    local t = self.entity:get("Transform")
    t.rotation[2] = t.rotation[2] + 90 * dt
    self.entity:set("Transform", { rotation = t.rotation })
end

return Turn
