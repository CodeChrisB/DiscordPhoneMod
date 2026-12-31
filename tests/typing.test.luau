-- While a text field has the focus (bit 8 of "phone_discord_keys") the game's keys are blocked: W must not walk, P must not pause.
-- (The tester keeps the last 64 calls: TYPING is blocked last, FRONTEND_PAUSE_ALTERNATE is its last entry.)
local T = require("vise_test")
local BLOCKED, PAUSE = "PAD::DISABLE_CONTROL_ACTION", vise.joaat("INPUT_FRONTEND_PAUSE_ALTERNATE")

local function pause_blocked(): boolean
    T.reset()
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake("MOBILE::_GET_MOBILE_PHONE_STATE_FOR_PED", "i32", 9)
    T.wait(50)
    for _, c in T.calls(BLOCKED) do
        for _, a in (c.args or c) do if a == PAUSE then return true end end
    end
    return false
end

T.test("typing blocks the game's keys", function()
    pause_blocked()
    T.wait(6000)
    vise.events.emit("fake_tap", {})
    T.wait(500)
    T.equal(pause_blocked(), false) -- browsing: the game's keys work
    vise.events.emit("phone_discord_keys", { arrows = 8 })
    T.wait(100)
    T.equal(pause_blocked(), true)
    vise.events.emit("phone_discord_keys", { arrows = 0 })
    T.wait(100)
    T.equal(pause_blocked(), false)
end)
