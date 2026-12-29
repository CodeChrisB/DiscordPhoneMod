"""fake_phone.py <phone_discord.luau> <out>: the offline tester has no phone, so give the script a fake one.
Open until "fake_away" {on}; test event "fake_tap" chooses the browser's tile."""
import sys

s = open(sys.argv[1], encoding='utf8').read()


def rep(a, b):
    global s
    assert s.count(a) == 1, (a, s.count(a))
    s = s.replace(a, b)


rep('    log("opened")\n', '    log("opened")\n    fake_opened += 1\n')
rep('local phone = gameui.phone\n', '''local fake_taps, fake_opened, fake_away = 0, 0, false
local phone: any = {
    app_add = function() return 7 end, app_remove = function() return true end, overlay_set = function() return true end,
    is_open = function() return not fake_away end, app_poll = function() local n = fake_taps; fake_taps = 0; return n end,
}
vise.events.on("fake_tap", function() fake_taps = 1 end)
vise.events.on("fake_away", function(p: any) fake_away = p.on end)
vise.events.on("fake_count", function() vise.log(`fake phone: opened {fake_opened}`); fake_opened = 0 end)
''')
# the tester keeps only 64 calls: remember every blocked control. "fake_blocked" {} forgets, {c} answers with "fake_answer" {on}
rep('local function native(name: string, sig: string, ...: any): any return', '''local fake_blocked: any = {}
vise.events.on("fake_blocked", function(p: any)
    if p.c then vise.events.emit("fake_answer", { on = fake_blocked[p.c] == true }) else fake_blocked = {} end
end)
local function native(name: string, sig: string, ...: any): any
    if name == "PAD::DISABLE_CONTROL_ACTION" then fake_blocked[select(2, ...)] = true end
    return''')
# there is no picture of a phone in the hand here: do not close because of that
rep('if not render() then close("phone no longer in hand") end', 'pcall(render)')
open(sys.argv[2], 'w', encoding='utf8').write(s)
