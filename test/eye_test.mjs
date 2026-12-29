// The camera on the phone, on the real discord.com: Take photo, live picture, shutter, use it (fake game window).
//   node eye_test.mjs <empty work dir>      (needs host.exe and ..\plugin\phone_discord.asi; about 30 s; no login)
import { spawn, execFileSync } from 'node:child_process'; import fs from 'node:fs'; import path from 'node:path';
const here = path.dirname(new URL(import.meta.url).pathname.slice(1)), dir = path.resolve(process.argv[2]), DBG = 9495;
const at = (...p) => path.join(dir, ...p), sleep = ms => new Promise(r => setTimeout(r, ms));
fs.mkdirSync(at('scripts', '.data'), { recursive: true }); fs.rmSync(at('stop'), { force: true }); fs.writeFileSync(at('keys'), '');
fs.copyFileSync(path.join(here, 'host.exe'), at('host.exe')); fs.copyFileSync(path.join(here, '..', 'plugin', 'phone_discord.asi'), at('phone_discord.asi'));
const out = fs.openSync(at('host.log'), 'w');
const host = spawn(at('host.exe'), ['phone_discord.asi', '70000', 'game'], { cwd: dir, stdio: ['ignore', out, out], env: { ...process.env, WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS: `--remote-debugging-port=${DBG} --remote-allow-origins=*` } });
let seq = 0; const st = { active: false, want: 1, bwant: 1, kwant: 1, sid: 't' + Date.now(), q: [], cam: false };
const save = () => fs.writeFileSync(at('scripts', '.data', 'phone_discord.json'), JSON.stringify({ ipc: st }));
const cmd = c => { st.q = [...st.q, `${++seq} ${c}`].slice(-20); save(); };
const pump = setInterval(() => { let ch = 0; for (const [k, n] of [['want', 'frame'], ['bwant', 'bar'], ['kwant', 'kb']]) for (let f; [`${n}_${st[k]}.jpg`, `${n}_f${st[k]}.jpg`].some(x => fs.existsSync(f = at('scripts', 'phone_discord', x))); ch = 1) { fs.copyFileSync(f, at(n + '.jpg')); st[k]++; } if (ch) save(); }, 20);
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
    const dt = await until(async () => (await targets()).find(t => /^https:\/\/discord\.com\/login/.test(t.url))); check('opens the login of Discord', dt, dt?.url ?? (await targets()).map(t => t.url));
    const v = {}; for (const t of await targets()) { const e = await attach(t); v[t.id == dt.id ? 'page' : await e('typeof upd=="function"?"bar":typeof hit=="function"?"kb":"menu"')] = e; }
    const url = () => v.page('location.href'), tap = async (e, q, z, y0) => { const r = await e(`(()=>{const r=document.querySelector(${JSON.stringify(q)}).getBoundingClientRect();return [r.x+r.width/2,r.y+r.height/2]})()`); cmd(`click ${Math.round(r[0] * z)} ${Math.round(r[1] * z + y0)}`); await sleep(500); };
    const events = () => fs.readFileSync(at('host.log'), 'utf8').split('\n').filter(l => l.startsWith('EVENT phone_discord_look')).at(-1) || '', aiming = () => fs.readFileSync(at('host.log'), 'utf8').split('\n').filter(l => l.startsWith('EVENT phone_discord_eye')).at(-1)?.includes('"on":true'), title = () => v.bar('document.body.innerText'), px = () => v.menu(`(c=>c?[...c.getContext('2d').getImageData(640,300,1,1).data].join():'no canvas')(document.querySelector('canvas'))`);
    await until(() => v.page('!!document.querySelector("input[name=email]")'));
    await v.page(`(()=>{for(const [id,c] of [['up',0],['ca',1]]){const e=document.createElement('input');e.type='file';e.id=id;if(c)e.setAttribute('capture','environment');e.style.cssText='position:fixed;z-index:99999;left:0;width:300px;height:80px;top:'+(c?100:0)+'px';document.body.append(e)}})()`);
    await tap(v.page, '#up', 1, 120); await sleep(1500); check('a file field opens the camera roll', await v.menu(`document.querySelector('h2')?.firstChild.textContent`) == 'Camera roll');
    await tap(v.menu, '#cm', 1.75, 120); check('"Take photo": viewfinder', await until(() => aiming(), 5000)); check('looking around is free', events().includes('false'), events());
    cmd('shot 1'); check('photo of the game', await until(async () => await px() == '0,128,0,255', 5000), await px()); check('viewfinder off', !aiming()); check('whole screen, panel like the top bar', await v.menu('innerHeight*1.75>1200&&Math.abs(b.getBoundingClientRect().height*1.75-120)<2&&Math.abs(b.getBoundingClientRect().bottom*1.75-1206)<2'));
    await sleep(900); fs.copyFileSync(at('frame.jpg'), at('eye.jpg')); await tap(v.menu, '#use', 1.75, 0); await sleep(1500);
    check('Discord gets the photo', await v.page(`(f=>f&&/^CAM_.*jpg$/.test(f.name)&&f.size>5000)(document.querySelector('#up').files[0])`)); check('look lock is back', events().includes('true'), events());
    await tap(v.page, '#ca', 1, 120); check('capture field: camera at once', await until(() => aiming(), 5000));
    cmd('rec 0'); await sleep(3500); cmd('rec -1'); check('video: plays on the phone, with sound', await until(() => v.menu(`document.body.classList.contains('clip')&&m.videoWidth==720&&m.currentTime>.2&&!m.muted`), 6000)); await tap(v.menu, '#use', 1.75, 0); await sleep(1500);
    check('Discord gets the video', await v.page(`(f=>f&&/^CAM_.*mp4$/.test(f.name)&&f.type=='video/mp4'&&f.size>20000)(document.querySelector('#ca').files[0])`)); await tap(v.page, '#ca', 1, 120); await until(() => aiming(), 5000);
    cmd('back'); await sleep(1000); check('back: roll', await v.menu(`document.querySelector('h2')?.firstChild.textContent`) == 'Camera roll'); cmd('back'); await sleep(500);
} catch (e) { check('run', false, String(e.stack)); }
clearInterval(pump); fs.writeFileSync(at('stop'), ''); await Promise.race([new Promise(r => host.on('exit', r)), sleep(8000)]); if (host.exitCode === null) host.kill();
check('clean unload', host.exitCode === 0); console.log(fails ? fails + ' FAILED' : 'all ok'); process.exit(fails ? 1 : 0);
