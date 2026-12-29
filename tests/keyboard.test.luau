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
local ones = function(n: number): string return string.sub(string.rep("1,", n), 1, -2) end
local ROWS = ones(10) .. "|" .. ones(11) .. "|" .. ones(11) .. "|1.5," .. ones(7) .. ",1.5|1.5,1,4.5,1,1,1,1"
local function board(open: boolean) vise.events.emit("phone_discord_kb", { open = open, pan = 0, cols = 11, rows = ROWS }); T.wait(100) end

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
    T.equal(last(), "key 345 996") -- middle key of 11, middle row
    tap("DPAD_RIGHT"); tap("DPAD_UP"); tap("A")
    T.equal(last(), "key 407 912") -- one key each
    local n = #sent()
    tap("A", 0.9)
    local held = 0
    for _, c in sent() do if string.find(c, "key 407 912 1", 1, true) then held += 1 end end
    T.truthy(held >= 3 and held <= 6, "repeats while held: " .. held)
    T.truthy(n > 0)
    tap("DPAD_LEFT", 2)
    tap("A")
    T.equal(last(), "key 31 912") -- stops at the edge
    tap("DPAD_DOWN"); tap("DPAD_DOWN"); tap("DPAD_DOWN"); tap("DPAD_RIGHT"); tap("DPAD_RIGHT"); tap("A")
    T.equal(last(), "key 297 1164") -- space, wide keys count as one
    tap("DPAD_DOWN"); tap("DPAD_UP"); tap("A")
    T.equal(last(), "key 282 1080") -- no row below; up again: the key above the middle of it
    vise.events.emit("phone_discord_kb", { open = true, pan = 5, cols = 11, rows = ROWS }); T.wait(100); tap("A")
    T.equal(last(), "key 282 1080") -- a new page position keeps the key
    board(false)
    tap("A")
    T.equal(last(), "click 345 603") -- closed: the cursor is back where it was
end)
