-- Mouse: moves the cursor, left = click (never opens the on-screen keyboard), right = back / close, wheel scrolls; on the on-screen
-- keyboard it chooses the key it points at.
local T = require("vise_test")

local function real(sec: number)
    local clock = vise.time.clock()
    while vise.time.clock() < clock + sec do T.wait(16) end
end
local function last(): string
    T.wait(100)
    local q = T.storage_read("phone_discord").ipc.q
    return (string.gsub(q[#q] or "", "^%d+ ", ""))
end
local function click(b: string) T.hold(b); real(0.05); T.release(b); real(0.05) end
local function move(x: number, y: number, wheel: number?) vise.events.emit("phone_discord_mouse", { x = x, y = y, wheel = wheel or 0 }); T.wait(50) end
local ones = function(n: number): string return string.sub(string.rep("1,", n), 1, -2) end
local ROWS = ones(10) .. "|" .. ones(11) .. "|" .. ones(11) .. "|1.5," .. ones(7) .. ",1.5|1.5,1,4.5,1,1,1,1"
local function board(open: boolean) vise.events.emit("phone_discord_kb", { open = open, pan = 0, cols = 11, rows = ROWS }); T.wait(100) end

T.test("mouse: cursor, click, select, wheel, keyboard, back", function()
    T.reset()
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake("MOBILE::_GET_MOBILE_PHONE_STATE_FOR_PED", "i32", 9)
    T.wait(6000)
    vise.events.emit("fake_tap", {})
    T.wait(1000)
    move(100, -50); click("LMB")
    T.equal(last(), "click 505 523 m") -- 345 + 160, 603 - 80
    move(9999, 9999); click("LMB")
    T.equal(last(), "click 689 1205 m") -- stops at the edge
    T.hold("LMB"); real(0.05); move(-100, -100); real(0.1)
    T.release("LMB")
    T.equal(last(), "up 529 1045 m") -- selects text
    move(0, 0, -120)
    T.equal(last(), "scroll 160 529 1045") -- towards the user = down
    board(true)
    move(0, 1); click("LMB")
    T.equal(last(), "key 345 996") -- a small move keeps the key
    move(39, 0); click("LMB")
    T.equal(last(), "key 407 996") -- one key width further
    move(-9999, 9999); click("LMB")
    T.equal(last(), "key 47 1164")
    board(false)
    click("LMB")
    T.equal(last(), "click 529 1045 m") -- the cursor is back
    T.hold("RMB"); T.wait(100); T.release("RMB"); T.wait(50)
    T.equal(last(), "back")
    local n = T.log_count("closed (hold B)")
    T.hold("RMB"); T.wait(1000); T.release("RMB")
    T.equal(T.log_count("closed (hold B)"), n + 1)
end)
