-- The script's half of the on-screen keyboard: cursor steps, typing, hold to repeat, X.
local T = require("vise_test")

local function real(sec: number) -- the script's pauses use the real clock
    local clock = vise.time.clock()
    while vise.time.clock() < clock + sec do T.wait(16) end
end
local function sent(): { string }
    T.wait(100)
    return T.storage_read("phone_discord").ipc.q
end
local function last(): string local q = sent() return string.gsub(q[#q] or "", "^%d+ ", "") end
local function tap(b: string, sec: number?) T.pad_hold(b); real(sec or 0.05); T.pad_release(b); real(0.05) end
local function board(open: boolean) vise.events.emit("phone_discord_kb", { open = open, pan = 0, cols = 11 }); T.wait(100) end

T.test("keyboard: steps, typing, repeat, X", function()
    T.reset()
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake("MOBILE::_GET_MOBILE_PHONE_STATE_FOR_PED", "i32", 9)
    T.wait(6000)
    vise.events.emit("fake_tap", {})
    T.wait(1000)
    tap("X")
    T.equal(last(), "kb")
    board(true)
    tap("A")
    T.equal(last(), "key 282 996") -- middle key of 11, middle row
    tap("DPAD_RIGHT"); tap("DPAD_UP"); tap("A")
    T.equal(last(), "key 345 912") -- one key each
    local n = #sent()
    tap("A", 0.9)
    local held = 0
    for _, c in sent() do if string.find(c, "key 345 912 1", 1, true) then held += 1 end end
    T.truthy(held >= 3 and held <= 6, "repeats while held: " .. held)
    T.truthy(n > 0)
    tap("DPAD_LEFT", 2)
    tap("A")
    T.equal(last(), "key 31 912") -- stops at the edge
    board(false)
    tap("A")
    T.equal(last(), "click 31 912") -- closed: a normal click again
end)
