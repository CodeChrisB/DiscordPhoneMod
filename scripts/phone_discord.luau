--!strict
-- Discord Phone App 0.9.0: Discord on the in-game phone. Needs plugins\phone_discord.asi of the same version. Made from the "browser" mod.
-- The plugin renders the bar (690x120) and the page or menu below it (690x1086) into scripts/phone_discord/bar_<n>.jpg and
-- frame_<n>.jpg (on-screen keyboard: kb_<n>.jpg). This script shows the newest of each on the handset screen and sends input
-- back through vise.storage key "ipc" (scripts/.data/phone_discord.json). Screen technique after Bundle Vice's vice_phone.luau (MIT).
--
-- Controls: cursor = left stick / D-pad / arrows (speeds up while held), click = A / Enter, select text = hold A and move,
-- scroll = right stick / PgUp PgDn, zoom = LB / RB, back = B / Backspace (outside text fields), menu = Y (tap) / Home,
-- on-screen keyboard = X (opens by itself when A is pressed on a text field; D-pad = key to key), reload = F5,
-- close = hold B / End, put the phone away and stay in the call = hold Y (pad or keyboard). The plugin handles typing; while
-- you type, the arrows move the text cursor (event "phone_discord_keys") until Up / Down leaves the field.
--
-- Webcam for websites: the plugin sends the game picture. This script tells it when the phone's Camera app is open
-- and shows a red sign on the screen while a website uses the camera or a microphone.

local N = vise.native
local gameui = vise.gameui
local phone = gameui.phone

local W, H, BAR = 690, 1206, 120
local SPRITE = "GRAPHICS::_DRAW_SCRIPT_SPRITE_WITH_UV"
local SPRITE_SIG = "u64,u32,f32,f32,f32,f32,f32,i32,i32,i32,i32,f32,f32,f32,f32->"
local FRAME_COUNT = "0x030EFF3E882056A7" -- MISC::GET_FRAME_COUNT
local WARM, HAND_WAIT, HAND_GRACE, SETTLE = 3, 8, 1, 0.5
local SLOW, FAST, RAMP = 450, 1700, 0.7 -- cursor px/s: SLOW at first, FAST after RAMP seconds held
local SCROLL = 3000 -- px/s at full right stick (response is squared: gentle near the centre)
-- Game controls blocked while the app is open (Bundle Vice / Palmshift list).
local BLOCK = {
    0x911CB09E, 0x0DC15ADD, 0x6319DB71, 0x4403F97F, 0xB1DA5574, 0x05CA7C52, 0xAD7FCC5B, 0x1AF81D9E,
    0xA65EBAB4, 0x65F9EC5B, 0x82A9B758, 0xDEB34313, 0x43DBF61F, 0x37933367, 0xC7B5340A, 0x308588E6,
    0x22A3B800, 0x156F7119, 0xD596CFB0, 0x771D6E13, 0x7C0162C0, 0x4CF871D0,
}
-- Camera look (right stick / mouse) too, so the right stick only scrolls. Control hash = joaat("INPUT_<name>").
for _, name in { "LOOK_LR", "LOOK_UD", "LOOK_LEFT_ONLY", "LOOK_RIGHT_ONLY", "LOOK_UP_ONLY", "LOOK_DOWN_ONLY",
    "LOOK_BEHIND", "VEH_LOOK_LR", "VEH_LOOK_UD", "VEH_LOOK_BEHIND",
    -- LB / RB zoom here: no handbrake, weapon wheel or cover meanwhile
    "JUMP", "RELOAD", -- X = on-screen keyboard
    "VEH_HANDBRAKE", "VEH_HANDBRAKE_ALT", "SELECT_WEAPON", "QUICK_SELECT_WEAPON", "OPEN_WHEEL_MENU", "COVER" } do
    table.insert(BLOCK, vise.joaat("INPUT_" .. name))
end

local tile: number? = nil
local next_try = 0
local open, block_until = false, 0
local lost_at: number? = nil -- since when the phone prop is missing from the hand
local rt: any = { id = nil, entity = nil, original = nil, attached = false, draws = 0 }
local leaving: { any } = {}
local game_count: number? = nil
local white: string? = nil
-- Two picture streams from the plugin; each keeps its last few loaded pictures (newest last).
local page = { kind = "frame", want = 1, pics = {} :: { any } }
local bar = { kind = "bar", want = 1, pics = {} :: { any } }
local kb = { kind = "kb", want = 1, pics = {} :: { any } } -- on-screen keyboard, over the lower end of the page
local KB_H = 420
local board = { open = false, pan = 0, cols = 10 } -- plugin event; pan = px the page moves up so the text field stays visible
local step_at = 0 -- D-pad on the keyboard: from key to key, repeats while held
local next_poll = 0
local cx, cy = W / 2, H / 2
local move_held = 0
local b_held = 0
local y_held, y_pad = 0, false -- math.huge = done, wait for the release
local put_away: any = nil -- { i, at0 }: presses the game's buttons that put the phone away
local a_down: any = nil -- while A is held: { x, y, dragging, next_drag, skip }
local scroll_acc = 0
local text_arrows = 0 -- arrow keys the text field uses: 1 = left and right, 2 = up, 4 = down
local arrow_moves: { [string]: boolean } = {} -- held arrow keys: does it move the phone cursor? Decided when pressed

-- IPC state written to storage
local sid = tostring(math.floor(vise.time.clock() * 1000))
local seq = 0
local q: { string } = {}
local dirty = true

-- What websites use right now (plugin event, repeated every second while anything is on)
local live = { cam = false, mic = false, at = 0 }
local cell_cam = false
local cell_lens = ""

local reopen: () -> () = function() end -- set below
local function log(s: string) vise.log("phone_discord: " .. s) end
local function native(name: string, sig: string, ...: any): any return N.call(name, sig, ...) end
local function valid(e: any): boolean return type(e) == "string" and N.handle_valid(e) end

local function send(cmd: string)
    seq += 1
    table.insert(q, seq .. " " .. cmd)
    while #q > 20 do table.remove(q, 1) end
    dirty = true
end

local function flush()
    if dirty then
        dirty = false
        vise.storage.set("ipc", { active = open, want = page.want, bwant = bar.want, kwant = kb.want, sid = sid, q = q, cam = cell_cam })
    end
end

------------------------------------------------------------ pictures

local function sprite(key: string, name: string, x: number, y: number, w: number, h: number, c: number, a: number)
    native(SPRITE, SPRITE_SIG, key, vise.joaat(name), (x + w / 2) / W, (y + h / 2) / H, w / W, h / H, 0,
        c // 65536 % 256, c // 256 % 256, c % 256, a, 0, 0, 1, 1)
end

local function make_white()
    if white ~= nil then return end
    local b = buffer.create(64)
    buffer.fill(b, 0, 255)
    local ok, key = pcall(gameui.picture_rgba, "phone_discord_white", 4, 4, b)
    white = if ok and type(key) == "string" then key else nil
end

local function release(s: any, keep: number)
    while #s.pics > keep do
        local ok, done = pcall(gameui.picture_release, s.pics[1].key)
        if ok and done == true then table.remove(s.pics, 1) else break end -- still in use: retry next tick
    end
end

-- The plugin writes <kind>_<want>.jpg; once it loads, ask for the next one.
local function poll(s: any)
    local name = "phone_discord_" .. s.kind .. (s.want % 4)
    local ok, key = pcall(gameui.picture_load, "phone_discord/" .. s.kind .. "_" .. s.want .. ".jpg", name)
    if ok and type(key) == "string" then
        table.insert(s.pics, { key = key, name = name })
        s.want += 1
        dirty = true
        release(s, 3)
    end
end

local function paint()
    if white ~= nil then sprite(white, "phone_discord_white", 0, 0, W, H, 0x1E1F22, 255) end
    local f = page.pics[#page.pics]
    local k = kb.pics[#kb.pics]
    local pan = if board.open and k ~= nil then board.pan else 0
    if f ~= nil then sprite(f.key, f.name, 0, BAR - pan, W, H - BAR, 0xFFFFFF, 255) end
    local b = bar.pics[#bar.pics]
    if b ~= nil then sprite(b.key, b.name, 0, 0, W, BAR, 0xFFFFFF, 255) end -- after the page, which can reach under it
    if board.open and k ~= nil then sprite(k.key, k.name, 0, H - KB_H, W, KB_H, 0xFFFFFF, 255) end
    if white ~= nil then -- cursor: dark ring + white dot (blue while selecting)
        sprite(white, "phone_discord_white", cx - 11, cy - 11, 22, 22, 0x000000, 200)
        sprite(white, "phone_discord_white", cx - 7, cy - 7, 14, 14, if a_down ~= nil and a_down.dragging then 0x5865F2 else 0xFFFFFF, 255)
    end
end

------------------------------------------------------------ phone screen

local function handset(): string?
    local ped = native("PLAYER::PLAYER_PED_ID", "->h")
    if not valid(ped) then return nil end
    local model = native("MOBILE::_GET_MOBILE_PHONE_MODEL_FOR_PED", "h->u32", ped)
    if type(model) ~= "number" or model == 0 then return nil end
    for _, side in { "ENTITY::_GET_ENTITY_ATTACHED_TO_PED_RIGHT_HAND", "ENTITY::_GET_ENTITY_ATTACHED_TO_PED_LEFT_HAND" } do
        local e = native(side, "h->h", ped)
        if valid(e) and native("ENTITY::GET_ENTITY_MODEL", "h->u32", e) == model then return e end
    end
    return nil
end

local function put_screen(e: string, id: number)
    native("GRAPHICS::_UPDATE_RENDER_TARGET_ON_ENTITY", "h,i32,i32->i32", e, 0, id)
end

-- Give the phone its own screen back first, free ours a moment later (else the phone freezes).
local function give_back()
    if rt.id == nil then return end
    local safe = true
    if rt.attached and valid(rt.entity) then safe = pcall(put_screen, rt.entity, rt.original) end
    if safe then table.insert(leaving, { id = rt.id, at = vise.time.clock() + SETTLE }) end
    rt = { id = nil, entity = nil, original = nil, attached = false, draws = 0 }
end

local function free_screens()
    for i = #leaving, 1, -1 do
        if vise.time.clock() >= leaving[i].at then
            pcall(native, "GRAPHICS::_DEALLOCATE_RENDER_TARGET", "i32->", table.remove(leaving, i).id)
        end
    end
end

-- False once the phone has been out of the hand for too long (short gaps happen in animations).
local function render(): boolean
    local e = handset()
    if e == nil then
        local t = vise.time.clock()
        local since = lost_at or t
        lost_at = since
        return t - since < (if rt.attached then HAND_GRACE else HAND_WAIT)
    end
    lost_at = nil
    if rt.id ~= nil and rt.entity ~= e then give_back() end
    if rt.id == nil then
        local id = native("GRAPHICS::_ALLOCATE_RENDER_TARGET", "i32,i32,i32,b->i32", W, H, 28, false)
        if type(id) ~= "number" or id <= 0 then error("no render target") end
        rt.id, rt.entity = id, e
    end
    if rt.draws >= WARM and not rt.attached then -- first draws on a new target are lost
        local was = native("HUD::_GET_ENTITY_RENDER_TARGET_ID", "h,i32->i32", e, 0)
        if type(was) ~= "number" or was <= 0 or was == rt.id then error("phone screen not found") end
        rt.original, rt.attached = was, true
        put_screen(e :: string, rt.id)
    end
    local default = native("HUD::GET_DEFAULT_SCRIPT_RENDERTARGET_RENDER_ID", "->i32")
    native("HUD::SET_TEXT_RENDER_ID", "i32->", rt.id)
    local ok, why = pcall(paint)
    native("HUD::SET_TEXT_RENDER_ID", "i32->", default)
    if not ok then error(why, 0) end
    rt.draws += 1
    return true
end

------------------------------------------------------------ webcam for websites

vise.events.on("phone_discord_live", function(p: any)
    if type(p) ~= "table" then return end
    if p.cam == true and not live.cam then dirty = true end -- a reloaded plugin has forgotten `cam`
    live = { cam = p.cam == true, mic = p.mic == true, at = vise.time.clock() }
end)

vise.events.on("phone_discord_keys", function(p: any)
    if type(p) == "table" and type(p.arrows) == "number" then text_arrows = p.arrows end
end)

vise.events.on("phone_discord_kb", function(p: any)
    if type(p) ~= "table" or type(p.pan) ~= "number" or type(p.cols) ~= "number" or p.cols < 1 then return end
    local on = p.open == true
    if on and not board.open then -- the cursor starts on a key in the middle
        cx, cy = W / p.cols * (p.cols // 2 - 0.5), H - KB_H / 2
    end
    board = { open = on, pan = p.pan, cols = p.cols }
end)

-- The website gets the whole game picture ("GTA VI Gameplay"), also with the phone put away. While the phone's Camera app
-- is open it gets that app's picture. The player opens it: VISE cannot open stock apps.
-- Seen in the game 2026-12-27: phone state 13 = back camera, 14 = selfie camera, and phone.is_open() stays true in both.
-- MOBILE::_IS_CELL_CAM_ACTIVE_FOR_PED and the other CELL_CAM natives always say "no" for this app.
local trip: any = nil -- camera open and the app comes back afterwards: { t, off (since when the camera is gone), back }

local function phone_camera(): string? -- "back", "selfie" or nil = the Camera app is not open
    local ped = native("PLAYER::PLAYER_PED_ID", "->h")
    if not valid(ped) then return nil end
    local ok, state = pcall(native, "MOBILE::_GET_MOBILE_PHONE_STATE_FOR_PED", "h->i32", ped)
    return if not ok then nil elseif state == 13 then "back" elseif state == 14 then "selfie" else nil
end

local function camera_trip(dt: number, on: boolean)
    local c = trip
    c.t += dt
    if on then c.off, c.back = nil, false; return end
    if not c.back then
        c.off = c.off or c.t
        if c.t - c.off > 0.4 then c.back, c.t = true, 0 end
    -- leaving the camera can put the phone away: then the app returns when the phone is taken out again
    elseif phone.is_open() then trip = nil; if not open then reopen() end
    elseif c.t > 30 then trip = nil end
end

local function webcam(t: number)
    if t - live.at > 5 then live.cam, live.mic = false, false end -- plugin gone
    local lens = if live.cam then phone_camera() else nil
    local now = lens ~= nil
    if lens ~= nil and lens ~= cell_lens then cell_lens = lens; log("website sees the phone camera: " .. lens) end
    if now ~= cell_cam then cell_cam, dirty = now, true end
end

-- Red square at the top left: left of the Camera app's square picture, so it is not in the stream.
local function live_sign()
    if not (live.cam or live.mic) then return end
    make_white()
    if white == nil then return end
    native(SPRITE, SPRITE_SIG, white, vise.joaat("phone_discord_white"), 0.02, 0.035, 0.0125, 0.0222, 0, 224, 43, 43, 255, 0, 0, 1, 1)
end

-- "LEAVE & KEEP DISCORD  HOLD [Y]" above the game's own button hints, with a bar that fills while Y is held
local HOLD_Y = 0.8
local HINT_W, HINT_H, HINT_RIGHT, HINT_Y = 264, 40, 1880, 881 -- on a 1920x1080 screen
local hint: string? = nil
local function leave_hint()
    if hint == nil then
        local ok, k = pcall(gameui.picture_load, "phone_discord/leave.png", "phone_discord_leave")
        hint = if ok and type(k) == "string" then k else nil
    end
    if hint == nil then return end
    native(SPRITE, SPRITE_SIG, hint, vise.joaat("phone_discord_leave"), (HINT_RIGHT - HINT_W / 2) / 1920, HINT_Y / 1080,
        HINT_W / 1920, HINT_H / 1080, 0, 255, 255, 255, 255, 0, 0, 1, 1)
    make_white()
    if white == nil or y_held <= 0.1 or y_held == math.huge then return end
    local w = HINT_W * math.min(1, y_held / HOLD_Y)
    native(SPRITE, SPRITE_SIG, white, vise.joaat("phone_discord_white"), (HINT_RIGHT - HINT_W + w / 2) / 1920,
        (HINT_Y + HINT_H / 2 + 2) / 1080, w / 1920, 4 / 1080, 0, 255, 255, 255, 255, 0, 0, 1, 1)
end

-- After "hold Y": VISE has no call for it, so press what the player would. The log tells which one worked.
local AWAY = { "INPUT_GAME_MENU_CANCEL", "INPUT_FRONTEND_CANCEL", "INPUT_PHONE" }
local function phone_away(t: number)
    local p = put_away
    if #leaving > 0 or t < block_until then return end
    if not phone.is_open() then
        log("phone put away with " .. (AWAY[p.i] or "nothing"))
        put_away = nil
    elseif p.i > 0 and t < p.at0 + 0.1 then
        for pad_no = 0, 2 do native("PAD::SET_CONTROL_VALUE_NEXT_FRAME", "i32,u32,f32->b", pad_no, vise.joaat(AWAY[p.i]), 1) end
    elseif p.i > 0 and t < p.at0 + 1 then
        return
    elseif p.i == #AWAY then
        log("phone stays open")
        put_away = nil
    else
        p.i, p.at0 = p.i + 1, t
    end
end

------------------------------------------------------------ open / close / input

local function hold_home(on: boolean)
    if tile ~= nil and type(phone.overlay_set) == "function" then
        if on then pcall(phone.overlay_set, tile, true, "Discord") else pcall(phone.overlay_set, tile, false) end
    end
end

local function close(why: string)
    if not open then return end
    open = false
    dirty = true
    hold_home(false)
    give_back()
    block_until = vise.time.clock() + 0.3
    log("closed (" .. why .. ")")
end

local function open_app()
    open, lost_at, dirty = true, nil, true
    text_arrows = 0
    board.open = false
    b_held = math.huge -- the button that opened us does nothing
    y_held, put_away = math.huge, nil
    a_down = { x = 0, y = 0, dragging = false, next_drag = 0, skip = true }
    hold_home(true)
    log("opened")
end

reopen = open_app

local input = vise.input
local function key(k: string): boolean local ok, d = pcall(input.just_pressed, k) return ok and d == true end
local function kdown(k: string): boolean local ok, d = pcall(input.is_down, k) return ok and d == true end
local function pad(b: string): boolean local ok, d = pcall(input.pad_just_pressed, b) return ok and d == true end
local function pdown(b: string): boolean local ok, d = pcall(input.pad_is_down, b) return ok and d == true end
local function axis(a: string): number local ok, v = pcall(input.pad_axis, a) return if ok and type(v) == "number" then v else 0 end

local function arrow(k: string, bit: number): boolean
    if not kdown(k) then arrow_moves[k] = nil; return false end
    if arrow_moves[k] == nil then arrow_moves[k] = bit32.band(text_arrows, bit) == 0 end
    return arrow_moves[k]
end

local function read_input(dt: number)
    local mx, my = axis("LX"), -axis("LY")
    local dx = (if pdown("DPAD_RIGHT") then 1 else 0) - (if pdown("DPAD_LEFT") then 1 else 0)
    local dy = (if pdown("DPAD_DOWN") then 1 else 0) - (if pdown("DPAD_UP") then 1 else 0)
    if board.open and cy >= H - KB_H then
        local now = vise.time.clock()
        if dx == 0 and dy == 0 then step_at = 0
        elseif now >= step_at then
            step_at = now + (if step_at == 0 then 0.35 else 0.09)
            local kw, kh = W / board.cols, KB_H / 5
            cx = math.clamp(cx + dx * kw, kw / 2, W - kw / 2)
            cy = math.min(cy + dy * kh, H - kh / 2)
        end
    else
        mx += dx
        my += dy
    end
    if arrow("LEFT", 1) then mx -= 1 end
    if arrow("RIGHT", 1) then mx += 1 end
    if arrow("UP", 2) then my -= 1 end
    if arrow("DOWN", 4) then my += 1 end
    local mag = math.min(1, math.sqrt(mx * mx + my * my))
    move_held = if mag > 0.2 then move_held + dt else 0
    local speed = SLOW + (FAST - SLOW) * math.min(1, move_held / RAMP)
    cx = math.clamp(cx + math.clamp(mx, -1, 1) * speed * dt, 0, W - 1)
    cy = math.clamp(cy + math.clamp(my, -1, 1) * speed * dt, 0, H - 1)

    local ry = -axis("RY")
    scroll_acc += ry * math.abs(ry) * SCROLL * dt
    if key("PAGEDOWN") then scroll_acc += H * 0.8 end
    if key("PAGEUP") then scroll_acc -= H * 0.8 end
    local now = vise.time.clock()
    if math.abs(scroll_acc) >= 40 then send(`scroll {math.floor(scroll_acc)} {math.floor(cx)} {math.floor(cy)}`); scroll_acc = 0 end

    local px, py = math.floor(cx), math.floor(cy)
    -- A: tap = click, hold and move = select text
    if pdown("A") then
        if a_down == nil and board.open and py >= H - KB_H then -- a key: types at once, repeats while held
            a_down = { x = px, y = py, dragging = false, next_drag = 0, skip = true, again = now + 0.45 }
            send(`key {px} {py}`)
        elseif a_down ~= nil and a_down.again ~= nil then
            if now >= a_down.again and board.open and py >= H - KB_H then
                a_down.again = now + 0.1
                send(`key {a_down.x} {a_down.y} 1`)
            end
        elseif a_down == nil then
            a_down = { x = px, y = py, dragging = false, next_drag = 0, skip = false }
        elseif not a_down.skip and not a_down.dragging and math.abs(px - a_down.x) + math.abs(py - a_down.y) > 12 then
            a_down.dragging = true
            send(`down {a_down.x} {a_down.y}`)
        end
        if a_down.dragging and vise.time.clock() >= a_down.next_drag then
            a_down.next_drag = vise.time.clock() + 0.06
            send(`drag {px} {py}`)
        end
    elseif a_down ~= nil then
        if a_down.dragging then send(`up {px} {py}`)
        elseif not a_down.skip then send(`click {a_down.x} {a_down.y}`) end
        a_down = nil
    end
    if key("RETURN") then send(`enter {px} {py}`) end
    if pad("X") then send("kb") end
    if pad("RB") then send("zoom 1") end
    if pad("LB") then send("zoom -1") end
    if key("HOME") then send("home") end
    if key("F5") then send("reload") end
    if key("END") then return close("End") end
    -- Y: tap = menu (pad only, it is a letter on the keyboard), hold = leave
    local on_pad, on_key = pdown("Y"), kdown("Y")
    if on_pad or on_key then
        y_held += dt
        y_pad = on_pad
        if y_held >= HOLD_Y and y_held ~= math.huge then
            if on_key then send("untype") end -- a text field got one y
            put_away = { i = 0, at0 = 0 }
            return close("hold Y")
        end
    else
        if y_pad and y_held > 0 and y_held < 0.5 then send("home") end
        y_held, y_pad = 0, false
    end
    -- B: tap = back, hold = close
    if pdown("B") then
        if b_held ~= math.huge then b_held += dt end
        if b_held > 0.7 and b_held ~= math.huge then return close("hold B") end
    else
        if b_held > 0 and b_held <= 0.7 then send("back") end
        b_held = 0
    end
end

local function tick(dt: number)
    local t = vise.time.clock()
    if N.available() then webcam(t) end
    if N.available() and (open or trip ~= nil or live.cam) then
        local on = phone_camera() ~= nil
        if on and trip == nil then trip = { t = 0, back = false } end
        if open and on then close("phone camera") end -- never block the game's buttons in the camera: nobody could leave it
        if trip ~= nil then
            local ok, why = pcall(camera_trip, dt, on)
            if not ok then trip = nil; log("camera: " .. tostring(why)) end
        end
    end
    flush()
    if tile == nil then
        if t >= next_try then
            next_try = t + 3
            local okp, icon = pcall(gameui.picture_load, "phone_discord/icon.png", "phone_discord_icon")
            local ok, id = pcall(phone.app_add, "phone_discord", "Discord", if okp and type(icon) == "string" then icon else nil)
            if ok and type(id) == "number" then tile = id; log("tile on phone") end
        end
        return
    end
    if not N.available() then close("game unavailable"); return end
    local ok, n = pcall(native, FRAME_COUNT, "->i32")
    local fresh = not (ok and n == game_count)
    if ok then game_count = n end
    if open or t < block_until then
        for _, c in BLOCK do native("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, c, false) end
    end
    if fresh then free_screens(); live_sign(); if open then leave_hint() end end
    if put_away ~= nil then phone_away(t) end
    local taps = phone.app_poll(tile)
    if not open then
        if #leaving == 0 then release(page, 0); release(bar, 0); release(kb, 0) end
        if phone.is_open() and type(taps) == "number" and taps > 0 then open_app() end
        flush()
        return
    end
    if not phone.is_open() then close("phone put away"); flush(); return end
    read_input(math.min(dt, 0.1))
    if open and fresh then
        make_white()
        if t >= next_poll then next_poll = t + 0.01; poll(page); poll(bar); if board.open then poll(kb) end end
        if not render() then close("phone no longer in hand") end
    end
    flush()
end

local slow_logged = 0
vise.on_tick(function(dt: number)
    local t0 = vise.time.clock()
    local ok, why = pcall(tick, dt)
    local ms = (vise.time.clock() - t0) * 1000
    if ms > 20 and t0 - slow_logged > 5 then slow_logged = t0; log(string.format("slow tick %.0f ms", ms)) end
    if not ok then
        log("error: " .. tostring(why))
        pcall(close, "error")
        pcall(flush)
    end
end)

vise.on_unload(function(why: string)
    if why ~= "shutdown" then
        pcall(close, "script unloaded")
        pcall(flush)
        if tile ~= nil then pcall(phone.app_remove, tile) end
    end
end)
