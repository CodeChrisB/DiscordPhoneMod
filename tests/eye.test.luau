local T = require("vise_test")

-- The viewfinder of the phone's camera: a script camera, walking and looking free, photo upright or sideways.
T.test("camera: viewfinder", function()
    local function last(): string local q = T.storage_read("phone_discord").ipc.q; return (string.gsub(q[#q] or "", "^%d+ ", "")) end
    local function real(sec: number) local clock = vise.time.clock(); while vise.time.clock() < clock + sec do T.wait(16) end end
    local function tap(b: string) T.pad_hold(b); real(0.05); T.pad_release(b); real(0.1) end
    local riding, heading = false, 0
    local function world()
        T.reset(); vise.events.emit("fake_blocked", {})
        T.fake("PLAYER::PLAYER_PED_ID", "h", 1); T.fake("MOBILE::_GET_MOBILE_PHONE_STATE_FOR_PED", "i32", 9)
        T.fake("ENTITY::GET_ENTITY_COORDS", "v3", 100, 200, 30); T.fake("CAMERA::GET_GAMEPLAY_CAM_ROT", "v3", -1, 0, math.pi / 2)
        T.fake("CAMERA::CREATE_CAMERA", "i32", 5); T.fake("CAMERA::GET_GAMEPLAY_CAM_RELATIVE_HEADING", "f32", 0.5); T.fake("ENTITY::GET_ENTITY_HEADING", "f32", heading); T.fake("PED::IS_PED_IN_ANY_VEHICLE", "b", riding)
    end
    local answer: any = nil
    vise.events.on("fake_answer", function(p: any) answer = p.on end)
    local function blocked(name: string): boolean
        answer = nil
        vise.events.emit("fake_blocked", { c = vise.joaat("INPUT_" .. name) }); T.wait(50)
        return answer
    end
    local SIG: any = { ["CAMERA::SET_CAM_COORD"] = "i32,v3,b", ["CAMERA::SET_CAM_ROT"] = "i32,v3,i32,b", ["CAMERA::RENDER_SCRIPT_CAMS"] = "b,b,i32,b,b,i32" }
    local function args(name: string): any local c = T.calls(name, SIG[name]); local l = c[#c]; return l and (l.args or l) end
    local function pitch(): number local r = args("CAMERA::SET_CAM_ROT")[2]; return math.floor((r.x or r[1]) * 100 + 0.5) end
    world()
    vise.events.emit("fake_away", { on = false }); T.wait(6000)
    vise.events.emit("fake_tap", {}); T.wait(500)
    
    world(); T.wait(100)
    T.equal(blocked("LOOK_LR"), true); T.equal(blocked("CONTEXT_Y"), false); T.equal(#T.calls("CAMERA::RENDER_SCRIPT_CAMS"), 0)

    vise.events.emit("phone_discord_look", { on = false }); vise.events.emit("phone_discord_eye", { on = true, ratio = 16 / 9 })
    T.wait(100); world(); T.wait(100)
    T.equal(blocked("LOOK_LR"), false); T.equal(blocked("MOVE_LR"), false); T.equal(blocked("VEH_ACCELERATE"), false); T.equal(blocked("FRONTEND_PAUSE"), false)
    for _, c in { "ENTER", "VEH_EXIT", "CONTEXT_Y", "MELEE_ATTACK", "SPRINT", "NEXT_CAMERA", "CURSOR_ACCEPT" } do T.equal(blocked(c), true) end
    -- also with "Stand still while browsing"
    local at = args("CAMERA::SET_CAM_COORD")
    T.equal(math.floor((at[2].x or at[2][1]) * 100 + 0.5), 9935); T.equal(math.floor((at[2].y or at[2][2]) * 100 + 0.5), 20000) -- ahead of the player, who looks to -x
    T.equal(pitch(), 0) -- level, not down at the phone
    vise.events.emit("phone_discord_mouse", { x = 0, y = -100, wheel = 0 }); T.wait(100)
    T.equal(pitch(), 22) -- up
    vise.events.emit("phone_discord_mouse", { x = 0, y = 9000, wheel = 0 }); T.wait(100)
    T.equal(pitch(), -130) -- not over the head
    -- turning sideways is ours, whatever the game's camera does; that one is left alone
    local GAIT = "PLAYER::SIMULATE_PLAYER_INPUT_GAIT"
    SIG[GAIT] = "i32,f32,i32,f32,b,b"
    local function walk(hold: () -> (), free: () -> ()): string -- speed and direction in the world, in hundredths
        world(); T.fake("PLAYER::PLAYER_ID", "i32", 77); hold(); T.wait(100)
        local a = args(GAIT); local s = a and `{math.floor(a[2] * 100 + 0.5)} {math.floor(a[4] * 100 + 0.5)}` or "nil"
        if a then T.equal(a[1], 0); T.equal(a[5], false); T.equal(a[6], true) end
        free(); T.wait(50); T.equal(#T.calls("PLAYER::RESET_PLAYER_INPUT_GAIT") > 0, a ~= nil); return s
    end
    local function keys(k: string): string return walk(function() T.hold(k) end, function() T.release(k) end) end
    local function yaw(): number world(); T.wait(50); local r = args("CAMERA::SET_CAM_ROT")[2]; return math.floor((r.z or r[3]) * 100 + 0.5) end
    local function mouse(x: number): number local was = yaw(); vise.events.emit("phone_discord_mouse", { x = x, y = 0, wheel = 0 }); T.wait(100); return yaw() - was end
    T.equal(yaw(), 157); T.equal(mouse(100), -30); T.equal(mouse(-100), 30) -- to the right and back
    T.equal(keys("W"), "200 157"); T.equal(keys("D"), "200 0"); T.equal(keys("S"), "200 -157"); T.equal(keys("A"), "200 -314")
    T.equal(mouse(-1000), 300) -- looking back: forward goes there, whatever the game's camera does
    T.equal(keys("W"), "200 -171"); T.equal(keys("D"), "200 300")
    T.equal(walk(function() T.pad_axis("LY", 0.5) end, function() T.pad_axis("LY", 0) end), "100 -171") -- half the stick: walks
    yaw(); T.equal(#T.calls(GAIT), 0) -- standing
    T.equal(mouse(1000), -300)
    real(0.25); T.pad_axis("RX", 1); T.wait(500); T.pad_axis("RX", 0); T.wait(50); T.truthy(yaw() < 100, `the stick turns: {yaw()}`)
    -- in a car: all the way round, turns with the car, the game's camera is left alone
    riding = true; local was = yaw()
    heading = 0.5; T.equal(yaw() - was, 50); heading = 0; T.equal(yaw(), was)
    T.equal(mouse(-1000), 300); T.equal(keys("W"), "nil"); riding = false; yaw()
    T.equal(#T.calls("CAMERA::_CUT_GAMEPLAY_CAM_TO_RELATIVE_HEADING_AND_PITCH"), 0)
    -- zoom: wheel and triggers
    local function fov(): number return math.floor(args("CAMERA::SET_CAM_FOV")[2] + 0.5) end
    SIG["CAMERA::SET_CAM_FOV"] = "i32,f32"
    T.equal(fov(), 55)
    vise.events.emit("phone_discord_mouse", { x = 0, y = 0, wheel = 600 }); T.wait(50); T.equal(fov(), 29)
    vise.events.emit("phone_discord_mouse", { x = 0, y = 0, wheel = 60000 }); T.wait(50); T.equal(fov(), 7)
    T.equal(mouse(-1000), 38) -- slower when zoomed in
    vise.events.emit("phone_discord_mouse", { x = 0, y = 0, wheel = -60000 }); T.wait(50); T.equal(fov(), 70)
    T.pad_axis("RT", 1); T.wait(1000); T.pad_axis("RT", 0); T.truthy(fov() < 40, `RT zooms in: {fov()}`)
    local near = fov(); T.pad_axis("LT", 1); T.wait(200); T.pad_axis("LT", 0); T.truthy(fov() > near, "LT zooms out")
    near = fov(); T.fake("PED::IS_PED_IN_ANY_VEHICLE", "b", true); T.pad_axis("RT", 1); T.wait(300); T.pad_axis("RT", 0); T.equal(fov(), near) -- gas
    -- filters: d-pad and arrows, round and round, gone with the viewfinder
    real(0.2); tap("DPAD_RIGHT"); real(0.1); T.equal(last(), "filter 1 0"); tap("DPAD_LEFT"); real(0.1); T.equal(last(), "filter 0 0")
    tap("DPAD_LEFT"); T.equal(last(), "filter 7 0"); T.equal(#T.calls("VISE::_SET_TIMECYCLE_VAR_OVERRIDE"), 0) -- never the whole screen
    real(0.6); tap("A"); T.equal(last(), "shot 0")
    vise.events.emit("phone_discord_eye", { on = false }); T.wait(100)
    T.equal(args("CAMERA::RENDER_SCRIPT_CAMS")[1], false); T.equal(#T.calls("CAMERA::DESTROY_CAM"), 1)

    vise.events.emit("phone_discord_eye", { on = true, ratio = 16 / 9 }); real(0.7); tap("X"); -- Discord stays upright, only the picture turns
    tap("A"); T.equal(last(), "shot 1")
    vise.events.emit("phone_discord_eye", { on = true, ratio = 16 / 9 }); real(0.7); tap("B"); T.equal(last(), "back")
    vise.events.emit("phone_discord_eye", { on = true, ratio = 16 / 9 }); real(0.7); tap("Y"); T.equal(last(), "rec 1") -- video
    vise.events.emit("phone_discord_rec", { on = true }); real(0.1); tap("X"); T.equal(last(), "rec 1") -- no turning meanwhile
    -- while filming: X / Shift = run, A / Space nothing (no jump), nothing of it ends the video
    local PRESS = "PAD::SET_CONTROL_VALUE_NEXT_FRAME"
    SIG[PRESS] = "i32,u32,f32"
    local function moves(hold: () -> (), free: () -> ()): string
        real(0.3); world(); T.wait(50); hold(); real(0.05); T.wait(50); vise.events.emit("fake_blocked", {}); T.wait(50)
        local s = (if blocked("SPRINT") then "" else "run ") .. (if blocked("JUMP") then "" else "jump ") .. (if blocked("ENTER") then "" else "enter ")
        local pressed = {}
        for _, c in T.calls(PRESS, SIG[PRESS]) do pressed[(c.args or c)[2]] = true end
        for _, n in { "SPRINT", "JUMP" } do if pressed[vise.joaat("INPUT_" .. n)] then s ..= n end end
        T.equal(#T.calls("TASK::TASK_JUMP"), 0)
        free(); real(0.05); return s
    end
    local function pads(...: string): string local b = { ... }; return moves(function() for _, x in b do T.pad_hold(x) end end, function() for _, x in b do T.pad_release(x) end end) end
    T.equal(pads(), ""); T.equal(pads("A"), ""); T.equal(pads("X"), "run SPRINT"); T.equal(pads("A", "X"), "run SPRINT")
    T.equal(string.sub(walk(function() T.hold("W"); T.hold("SHIFT") end, function() T.release("W"); T.release("SHIFT") end), 1, 4), "300 ") -- sprints
    T.equal(#T.calls("PED::_CLEAR_PED_MIN_MOVE_BLEND_RATIO"), 1)
    T.equal(moves(function() T.hold("SHIFT"); T.pad_hold("A") end, function() T.release("SHIFT"); T.pad_release("A") end), "run SPRINT") -- Shift arrives as A too
    T.equal(moves(function() T.hold("SPACE"); T.pad_hold("X") end, function() T.release("SPACE"); T.pad_release("X") end), "")
    T.hold("LMB"); real(0.1); T.release("LMB"); real(0.1); T.equal(last(), "rec 1")
    tap("B"); T.equal(last(), "rec -1") -- ends it, does not leave
    vise.events.emit("phone_discord_rec", { on = false }); real(0.1); tap("A"); T.equal(string.sub(last(), 1, 4), "shot") -- it failed: photos still work
    vise.events.emit("phone_discord_eye", { on = true, ratio = 16 / 9 }); real(0.1)
    world(); T.wait(100); vise.events.emit("fake_away", { on = true }); T.wait(200) -- phone put away: the game's camera again
    T.equal(args("CAMERA::RENDER_SCRIPT_CAMS")[1], false)
    vise.events.emit("fake_away", { on = false }); T.wait(100)
end)
