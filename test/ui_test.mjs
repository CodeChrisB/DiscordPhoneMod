// The plugin with the real discord.com, outside the game: lock, menu, typing. Pictures exactly as the phone gets them.
//   node ui_test.mjs <empty work dir>      (needs host.exe and ..\plugin\phone_discord.asi; under a minute; own temporary profile, no login)
import { spawn, execFileSync } from 'node:child_process'; import fs from 'node:fs'; import path from 'node:path';
const here = path.dirname(new URL(import.meta.url).pathname.slice(1)), dir = path.resolve(process.argv[2]), DBG = 9493;
const at = (...p) => path.join(dir, ...p), sleep = ms => new Promise(r => setTimeout(r, ms));
fs.mkdirSync(at('scripts', '.data'), { recursive: true }); fs.rmSync(at('stop'), { force: true }); fs.writeFileSync(at('keys'), '');
fs.copyFileSync(path.join(here, 'host.exe'), at('host.exe')); fs.copyFileSync(path.join(here, '..', 'plugin', 'phone_discord.asi'), at('phone_discord.asi'));
const out = fs.openSync(at('host.log'), 'w');
const host = spawn(at('host.exe'), ['phone_discord.asi', '100000'], { cwd: dir, stdio: ['ignore', out, out], env: { ...process.env, WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS: `--remote-debugging-port=${DBG} --remote-allow-origins=*` } });
let seq = 0; const st = { active: false, want: 1, bwant: 1, kwant: 1, sid: 't' + Date.now(), q: [], cam: false };
const save = () => fs.writeFileSync(at('scripts', '.data', 'phone_discord.json'), JSON.stringify({ ipc: st }));
const cmd = c => { st.q = [...st.q, `${++seq} ${c}`].slice(-20); save(); };
const pump = setInterval(() => { let ch = 0; for (const [k, n] of [['want', 'frame'], ['bwant', 'bar'], ['kwant', 'kb']]) for (let f; fs.existsSync(f = at('scripts', 'phone_discord', `${n}_${st[k]}.jpg`)); ch = 1) { fs.copyFileSync(f, at(n + '.jpg')); st[k]++; } if (ch) save(); }, 20);
const targets = async () => (await (await fetch(`http://127.0.0.1:${DBG}/json`)).json()).filter(t => t.type == 'page');
async function attach(t) { const ws = new WebSocket(t.webSocketDebuggerUrl); await new Promise(r => ws.onopen = r); let id = 0; const w = new Map(); ws.onmessage = e => { const d = JSON.parse(e.data); w.get(d.id)?.(d); };
    return async x => { const r = await new Promise(f => { w.set(++id, f); ws.send(JSON.stringify({ id, method: 'Runtime.evaluate', params: { expression: x, awaitPromise: true, returnByValue: true, userGesture: true } })); setTimeout(f, 5000, {}); }); return r.result?.result?.value; }; }
let fails = 0; const check = (name, ok, info) => { console.log((ok ? 'ok   ' : 'FAIL ') + name + (info === undefined ? '' : '  ' + JSON.stringify(info))); if (!ok) fails++; };
const until = async (f, ms = 20000) => { const t0 = Date.now(); let r; while (!(r = await f()) && Date.now() - t0 < ms) await sleep(200); return r; };
const shot = async n => { await sleep(900); execFileSync('python', ['-c', 'import sys\nfrom PIL import Image\nd=sys.argv[1];i=Image.new("RGB",(690,1206));i.paste(Image.open(d+"/bar.jpg"),(0,0));i.paste(Image.open(d+"/frame.jpg"),(0,120));i.save(sys.argv[2])', dir, at(n + '.png')]); };
try {
    save(); check('starts', await until(() => fs.readFileSync(at('host.log'), 'utf8').includes('webview ready'))); await sleep(1000);
    check('nothing is loaded before the app is opened', !(await targets()).some(t => /discord/.test(t.url)));
    st.active = true; save();
    const dt = await until(async () => (await targets()).find(t => /^https:\/\/discord\.com\/login/.test(t.url))); check('opens the login of Discord', dt, dt?.url);
    const v = {}; for (const t of await targets()) { const e = await attach(t); v[t.id == dt.id ? 'page' : await e('typeof upd=="function"?"bar":typeof hit=="function"?"kb":"menu"')] = e; }
    const url = () => v.page('location.href'), tap = async (e, q, z, y0) => { const r = await e(`(()=>{const r=document.querySelector(${JSON.stringify(q)}).getBoundingClientRect();return [r.x+r.width/2,r.y+r.height/2]})()`); cmd(`click ${Math.round(r[0] * z)} ${Math.round(r[1] * z + y0)}`); await sleep(500); };
    check('login form is there', await until(() => v.page('!!document.querySelector("input[name=email]")'))); await shot('1-login');
    check('desktop user agent', !/Mobile|Android/.test(await v.page('navigator.userAgent')));
    const press = async (k, ms) => { fs.writeFileSync(at('keys'), String(k)); await sleep(ms); fs.writeFileSync(at('keys'), ''); await sleep(300); };
    await tap(v.page, 'input[name=email]', 1, 120); await sleep(600); await press(65, 60); check('typing works', (await v.page('document.querySelector("input[name=email]").value')).toLowerCase() == 'a');
    const board = () => JSON.parse(fs.readFileSync(at('host.log'), 'utf8').match(/phone_discord_kb (\{.*\})/g)?.at(-1).slice(17) ?? '{}');
    check('real keyboard: ours is closed', !board().open);
    await tap(v.page, 'input[name=email]', 1, 120); check('A on a field opens the keyboard', await until(() => board().open, 1500), board()); check('and sends the widths of its keys', board().rows?.split('|').length == 5, board().rows);
    await v.page('(e=>{e.blur();setTimeout(()=>e.focus(),200)})(document.querySelector("input[name=email]"))'); await sleep(1200); check('field swapped by the site: stays open', board().open);
    cmd('back'); await sleep(400); check('B closes it', !board().open);
    const m = await v.page('(()=>{const r=document.querySelector("input[name=email]").getBoundingClientRect();return [r.x+40,r.y+r.height/2+120].map(Math.round)})()');
    cmd(`down ${m[0]} ${m[1]}`); await sleep(100); cmd(`up ${m[0] + 20} ${m[1]}`); check('stick moved during the tap: opens too', await until(() => board().open, 1500));
    cmd('back'); await sleep(400); await v.page('document.activeElement.blur()'); cmd('click 345 1190'); await sleep(2500); await v.page('document.querySelector("input[name=email]").focus()'); check('focus 2.5 s after the click: opens', await until(() => board().open, 1500));
    cmd('back'); await sleep(400);
    const hlog = () => fs.readFileSync(at('host.log'), 'utf8');
    fs.writeFileSync(at('mouse'), '30 -12 -120'); check('mouse arrives', await until(() => hlog().includes('phone_discord_mouse {"x":30,"y":-12,"wheel":-120}'), 1500));
    cmd(`click ${m[0]} ${m[1]} m`); await sleep(1200); check('mouse click on a field: focus, but no keyboard on the screen', !board().open && await v.page('document.activeElement.name') == 'email');
    fs.writeFileSync(at('keys'), '0'); check('another window in front: does not listen', await until(() => hlog().trimEnd().includes('HOOK off'), 1500)); fs.writeFileSync(at('keys'), ''); await sleep(300);
    const was = await url();
    for (const u of ['https://example.com/', 'https://discord.com.example.com/', 'https://example.com/?https://discord.com', 'http://discord.com/', 'https://user@example.com/']) {
        await v.page(`void(location.href=${JSON.stringify(u)})`); await sleep(500); check('stays away from ' + u, await url() == was && /only inside/.test(await v.bar('u.textContent')), await url()); }
    await shot('2-refused');
    await v.page('void window.open("https://example.com/")'); await sleep(700); check('no new windows', await url() == was && (await targets()).length == 4, (await targets()).length);
    await sleep(3000); check('the bar shows the title again', await v.bar('u.textContent') == await v.page('document.title'), await v.bar('u.textContent'));
    await v.page('void(location.href="https://discord.com/terms")'); check('other Discord pages open', await until(async () => /discord\.com\/terms/.test(await url())), await url());
    cmd('home'); await sleep(1000); await shot('3-menu'); check('menu', await v.menu('mo.children.length') == 5 && await v.bar('u.textContent') == 'Menu', await v.menu('mo.innerText'));
    for (const [i, id] of [[0, 'media'], [1, 'perms'], [2, 'keys']]) { await tap(v.menu, `#mo>:nth-child(${i + 1})`, 1.75, 120); check('opens ' + id, await v.menu(`!document.getElementById('${id}').hidden`)); await shot('4-' + id); cmd('back'); await sleep(400); check('back to the hub', await v.menu('!hub.hidden')); }
    await tap(v.menu, '#mo>:nth-child(4)', 1.75, 120); check('start page', await until(async () => /discord\.com\/login/.test(await url())), await url());
} catch (e) { check('run', false, String(e.stack)); }
clearInterval(pump); fs.writeFileSync(at('stop'), ''); await Promise.race([new Promise(r => host.on('exit', r)), sleep(8000)]); if (host.exitCode === null) host.kill();
check('clean unload', host.exitCode === 0); console.log(fails ? fails + ' FAILED' : 'all ok'); process.exit(fails ? 1 : 0);
