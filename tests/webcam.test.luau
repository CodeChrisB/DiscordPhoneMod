-- The script's half of the virtual webcam: event in, camera state out, red sign on the screen.
local T = require("vise_test")
local STATE = "MOBILE::_GET_MOBILE_PHONE_STATE_FOR_PED"

local function ipc_cam(): any
    local d = T.storage_read("phone_discord")
    return d.ipc and d.ipc.cam
end

T.test("camera state only while a website uses the camera", function()
    T.reset()
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake(STATE, "i32", 13)
    T.wait(4000)
    T.assert_not_called(STATE)
    T.equal(ipc_cam(), false)
    vise.events.emit("phone_discord_live", { cam = true, mic = false })
    T.wait(500)
    T.equal(ipc_cam(), true)
    T.fake(STATE, "i32", 9)
    T.wait(500)
    T.equal(ipc_cam(), false)
    T.fake(STATE, "i32", 13)
    vise.events.emit("phone_discord_live", { cam = false, mic = false })
    T.wait(500)
    T.equal(ipc_cam(), false)
end)

-- tests/run.sh gives the script a fake phone, see fake_phone.py
local BLOCKED = "PAD::DISABLE_CONTROL_ACTION"

local function opened(n: number) -- how often since the last question
    vise.events.emit("fake_count", {})
    T.wait(100)
    T.logged("fake phone: opened " .. n)
end

local function fresh(state: number) -- call counts stop at 64, so start counting again
    T.reset()
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake(STATE, "i32", state)
end

local function start(tap: boolean)
    fresh(9)
    T.wait(6000)
    vise.events.emit("fake_count", {})
    if tap then vise.events.emit("fake_tap", {}) end
    T.wait(1000)
end

T.test("choosing a camera on a website keeps the app open", function()
    start(true)
    vise.events.emit("phone_discord_camera", { front = true })
    T.wait(3000)
    fresh(9)
    T.wait(500)
    T.assert_called(BLOCKED) -- only an open app blocks controls
end)

T.test("camera opened with the app on top: lets go of the buttons, comes back afterwards", function()
    start(false) -- still open from before
    T.fake(STATE, "i32", 13)
    T.wait(1000)
    T.logged("closed (phone camera)")
    local clock = vise.time.clock() -- real time here: the app blocks for 0.3 s after closing
    while vise.time.clock() < clock + 0.4 do T.wait(16) end
    fresh(14)
    T.wait(2000)
    T.assert_not_called(BLOCKED)
    T.fake(STATE, "i32", 9)
    T.wait(1500)
    opened(1)
end)

local PRESS = "PAD::SET_CONTROL_VALUE_NEXT_FRAME"
local function real(sec: number) -- the script's pauses use the real clock
    local clock = vise.time.clock()
    while vise.time.clock() < clock + sec do T.wait(16) end
end

local function commands(): string
    T.wait(100)
    return table.concat(T.storage_read("phone_discord").ipc.q, "|")
end

for _, how in { "pad", "key" } do
    T.test("hold Y (" .. how .. "): leaves and puts the phone away", function()
        start(true)
        local n = T.log_count("closed (hold Y)")
        local before = commands()
        if how == "pad" then T.pad_hold("Y") else T.hold("Y") end
        T.wait(500)
        T.equal(T.log_count("closed (hold Y)"), n)
        T.wait(600)
        T.equal(T.log_count("closed (hold Y)"), n + 1)
        if how == "pad" then T.pad_release("Y") else T.release("Y") end
        T.equal(string.find(commands(), "untype", 1, true) ~= nil and string.find(before, "untype", 1, true) == nil, how == "key")
        real(0.5)
        T.assert_called(PRESS)
        vise.events.emit("fake_away", { on = true })
        T.wait(200)
        T.logged("phone put away with INPUT_GAME_MENU_CANCEL")
        vise.events.emit("fake_away", { on = false })
    end)
end

T.test("tap Y on the pad: menu, as before", function()
    start(true)
    local n = T.log_count("closed (hold Y)")
    T.pad_hold("Y")
    T.wait(150)
    T.pad_release("Y")
    T.equal(string.find(commands(), " home", 1, true) ~= nil, true)
    T.equal(T.log_count("closed (hold Y)"), n)
end)
