-- Looking around is blocked while the app is open, but not while the player aims with the phone's camera.
local T = require("vise_test")

local function look_blocked(): boolean
    T.reset()
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake("MOBILE::_GET_MOBILE_PHONE_STATE_FOR_PED", "i32", 9)
    T.wait(50)
    for _, c in T.calls("PAD::DISABLE_CONTROL_ACTION") do
        for _, a in (c.args or c) do if a == vise.joaat("INPUT_LOOK_LR") then return true end end
    end
    return false
end

T.test("look lock pauses for the camera", function()
    look_blocked()
    T.wait(6000)
    T.equal(look_blocked(), false) -- closed
    vise.events.emit("fake_tap", {})
    T.wait(500)
    T.equal(look_blocked(), true)
    vise.events.emit("phone_discord_look", { on = false })
    T.wait(100)
    T.equal(look_blocked(), false)
    vise.events.emit("phone_discord_look", { on = true })
    T.wait(100)
    T.equal(look_blocked(), true)
end)
