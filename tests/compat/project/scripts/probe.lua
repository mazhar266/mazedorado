-- Notes in which order its functions are called.
local Probe = { properties = { speed = 1, label = "probe" } }

local function note(self, text)
    self.notes = self.notes or {}
    self.notes[#self.notes + 1] = text
end

function Probe:on_start() note(self, "start") end
function Probe:on_update(dt)
    if not self.updated then
        self.updated = dt
        note(self, "update")
    end
end
function Probe:on_late_update(dt)
    if not self.late then
        self.late = dt
        note(self, "late")
    end
end
function Probe:on_contact_begin(other, contact) self.began = { other = other, contact = contact } end
function Probe:on_contact_end(other, contact) self.ended = { valid = other:valid(), contact = contact } end
function Probe:on_animation_end(clip) self.animation_ended = clip end
function Probe:on_destroy() maze.state.destroyed = self.entity:name() end
function Probe:add(a, b) return a + b, self.properties.speed end

return Probe
