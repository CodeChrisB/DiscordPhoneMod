-- Hold B closes the app only, not the phone; and the tile opens it although VISE says the phone is away.
local T = require("vise_test")
local BLOCKED, STATE = "PAD::DISABLE_CONTROL_ACTION", "MOBILE::_GET_MOBILE_PHONE_STATE_FOR_PED"

local function real(sec: number)
    local clock = vise.time.clock()
    while vise.time.clock() < clock + sec do T.wait(16) end
end
local function fresh(state: number)
    T.reset()
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake(STATE, "i32", state)
end

T.test("B still held after closing: kept from the game until it is let go", function()
    fresh(9)
    T.wait(6000)
    vise.events.emit("fake_tap", {})
    T.wait(1000)
    local n = T.log_count("closed (hold B)")
    T.pad_hold("B")
    T.wait(900)
    T.equal(T.log_count("closed (hold B)"), n + 1)
    real(0.6)
    fresh(9)
    T.wait(50)
    T.assert_called(BLOCKED)
    T.pad_release("B")
    real(0.4)
    fresh(9)
    T.wait(50)
    T.assert_not_called(BLOCKED)
end)

T.test("reported as away, but in use: opens and stays; really away: closes", function()
    fresh(9)
    T.wait(1000)
    vise.events.emit("fake_away", { on = true })
    vise.events.emit("fake_count", {})
    vise.events.emit("fake_tap", {})
    T.wait(1000)
    vise.events.emit("fake_count", {})
    T.wait(100)
    T.logged("fake phone: opened 1")
    local n = T.log_count("closed (phone put away)")
    fresh(9)
    T.wait(300)
    T.assert_called(BLOCKED)
    T.equal(T.log_count("closed (phone put away)"), n)
    fresh(-1)
    T.wait(100)
    T.equal(T.log_count("closed (phone put away)"), n + 1)
    vise.events.emit("fake_away", { on = false })
end)

T.test("VISE drops the press: the game's own press event opens the app", function()
    local function press(id: number, away: boolean): number
        fresh(9)
        vise.events.emit("fake_away", { on = away }); T.wait(200)
        local n = T.log_count("opened")
        vise.events.emit("phone_tile", { id = id }); T.wait(300)
        return T.log_count("opened") - n
    end
    T.wait(1000)
    T.equal(press(8, true), 0) -- another app's tile
    T.equal(press(7, false), 0) -- VISE is fine: it reports the press itself
    T.equal(press(7, true) > 0, true)
    T.equal(press(7, true), 0) -- already open
    fresh(-1); T.wait(200)
    vise.events.emit("fake_away", { on = false }); T.wait(500)
end)
