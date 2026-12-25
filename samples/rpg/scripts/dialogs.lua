-- What people say. Each person has a `start` function that picks the first line, and named lines.
-- A line has `text` and either `next` (a line name), `choices`, or neither to end the talk.
-- `action` runs when the line is shown.
local game = require("scripts/game")

local function has_sword() return game.count("sword") > 0 end

return {
    mira = {
        name = "Mira",
        start = function()
            local quest = game.state().quest
            if quest == "none" then return "hello" end
            if quest == "accepted" then return "waiting" end
            if quest == "found" then return "found" end
            return "done"
        end,
        lines = {
            hello = { text = "Good evening, traveller. Forgive the darkness. Our lamps went out when the Sun Stone was stolen.", next = "ask" },
            ask = { text = "The slimes dragged it into the cave in the east. Will you bring it back to us?", choices = {
                { "I will find it.", "accept" },
                { "What is the Sun Stone?", "explain" },
                { "Not now.", "refuse" },
            } },
            explain = { text = "A stone that keeps the light of a summer day. One is enough for the whole village.", next = "ask" },
            accept = { text = "Thank you! The cave is locked. Ask Bram the smith for the key.", action = function()
                game.state().quest = "accepted"
                maze.log.info("quest accepted")
            end },
            refuse = { text = "I understand. Come back if you change your mind." },
            waiting = { text = "The cave is in the east, behind the bridge. Bram has the key. Be careful!" },
            found = { text = "You have it! I can feel its warmth from here. May I take it?", choices = {
                { "Of course.", "thanks" },
                { "Let me hold it a little longer.", "later" },
            } },
            later = { text = "Ha! I would not want to let go of it either." },
            thanks = { text = "Look, the lamps! Thank you, friend. You will always have a home here.", action = function()
                game.give("sunstone", -1)
                game.state().quest = "done"
                maze.log.info("quest done")
                maze.audio.play("sounds/quest")
                maze.events.emit("state_changed")
            end, next = "the_end" },
            the_end = { text = "THE END. Thank you for playing! You can stay in the village as long as you like." },
            done = { text = "What a beautiful evening. Look at the light!" },
        },
    },

    bram = {
        name = "Bram",
        start = function()
            if has_sword() then return "after" end
            if game.state().quest == "none" then return "busy" end
            return "offer"
        end,
        lines = {
            busy = { text = "Bram the smith, at your service. Mira looks worried. You should talk to her." },
            offer = { text = "The cave key? I have it. But I think better with soup, and my soup needs 3 mushrooms.", choices = {
                { "Here are 3 mushrooms.", function() return game.count("mushroom") >= 3 and "trade" or "too_few" end },
                { "Where do they grow?", "where" },
                { "I will come back.", "bye" },
            } },
            where = { text = "Under the trees around the village. I saw one by the pond, too." },
            too_few = { text = "That is not 3 mushrooms. I may be a smith, but I can count." },
            bye = { text = "Mind the slimes." },
            trade = { text = "Wonderful! Here is the key. And take this sword. It is dangerous to go without one.", action = function()
                game.give("mushroom", -3)
                game.give("key")
                game.give("sword")
                maze.log.info("got key and sword")
                maze.audio.play("sounds/item")
            end, next = "teach" },
            teach = { text = "Press X to swing it. Slimes hate that." },
            after = { text = "The soup is excellent. Is the sword still sharp?" },
        },
    },

    pip = {
        name = "Pip",
        start = function() return game.state().taken["pip_potion"] and "again" or "hello" end,
        lines = {
            hello = { text = "Are you a hero? Heroes need potions! I found one. Do you want it?", choices = {
                { "Yes, please!", "give" },
                { "Keep it, you may need it.", "keep" },
            } },
            give = { text = "Here! Press I to look into your bag and drink it when you are hurt.", action = function()
                game.state().taken["pip_potion"] = true
                game.give("potion")
                maze.audio.play("sounds/item")
            end },
            keep = { text = "Okay! I will guard it for you." },
            again = { text = "When I grow up I will fight slimes, too!" },
        },
    },
}
