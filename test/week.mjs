// Plays the whole week. usage: node test/week.mjs [seed frames] [picture dir or -] [plain]
// The usual player plans ahead perfectly. The plain one takes the letters in bag order, the short way round, and is slow to react.
import { boot } from './gb.mjs';
import { readFileSync } from 'fs';
const seed = +(process.argv[2] || 60), dir = process.argv[3] === '-' ? '' : process.argv[3], plain = process.argv[4] === 'plain';
const g = await boot();
const src = readFileSync(new URL('../src/art.h', import.meta.url), 'utf8');
const tide = src.match(/tide\[[^\]]*\]\s*=\s*\{([^}]*)\}/)[1].split(',').map(Number).filter(x => !isNaN(x));
const main = readFileSync(new URL('../src/main.c', import.meta.url), 'utf8');
const rows = n => main.match(new RegExp(n + '\\[8\\] = \\{([^}]*)\\}'))[1].split(',').map(Number);
const HI = rows('hi_row'), LO = rows('lo_row');
const gaps = main.match(/gaps\[7\]\[8\] = \{([\s\S]*?)\};/)[1].match(/\{[^}]*\}/g).map(s => { const a = s.slice(1, -1).split(',').map(Number); while (a.length < 8) a.push(0); return a; });
let n = 0; const pic = name => dir && g.shot(`${dir}/${String(n++).padStart(2, '0')}-${name}.png`);
const shut = (v, wl) => !v ? false : v < 16 ? wl + 2 > v * 8 : wl + 2 > (v - 16) * 8 && wl - 13 < (v - 16) * 8 + 6;
const diff = (a, b) => ((a - b + 384) & 255) - 128;
function eta(code, dirn, x, ph, sp, day) {       // frames until this letter could be handed over going this way
  const tx = (code >> 1) * 32 + 12, s = ((code & 1) ? HI : LO)[code >> 1] * 8;
  let there = false;
  for (let t = 0; t < 4000; t++) {
    const wl = tide[((ph + sp * t) >> 8) & 255];
    if (Math.abs(diff(x, tx)) < 5) there = true;
    if (there) { if (wl + 4 >= s && wl <= s + 4) return t; continue; }
    const nx = (x + dirn * 1.4 + 256) % 256;
    if (gaps[day].some((v, i) => shut(v, wl) && Math.abs(diff(nx, i * 32 + 28)) < 11)) continue;
    x = nx;
  }
  return 1e9;
}
const hold = d => { g.press('left', d < 0); g.press('right', d > 0); };
g.step(seed); pic('title');
g.tap('start');
let late = 0;
for (let day = 0; day < 7; ) {
  g.step(30); pic('card' + day); g.tap('A');
  g.step(20);
  const start = g.rd16('clock_'); let t0 = g.frames, plan = null, shots = 0, stuck = 0;
  const live = () => [0, 1, 2].some(i => g.rd('bag', i) !== 255);
  while (live()) {
    const x = g.rd('bx', 1), wl = g.rd('wl');
    if (day < 6 && g.rd16('clock_') === 0) break;
    if (plain && !plan) { const c = [0, 1, 2].map(i => g.rd('bag', i)).find(c => c !== 255); hold(0); g.step(25); plan = { c, d: diff((c >> 1) * 32 + 12, g.rd('bx', 1)) < 0 ? -1 : 1 }; }
    if (!plain && ((g.frames - t0) % 8 === 0 || !plan)) {
      plan = null;
      for (let i = 0; i < 3; i++) { const c = g.rd('bag', i); if (c === 255) continue;
        for (const d of [1, -1]) { const t = eta(c, d, x, g.rd16('tph'), g.rd16('tspeed'), day); if (!plan || t < plan.t) plan = { t, c, d }; } }
    }
    const off = diff(x, (plan.c >> 1) * 32 + 12), v = (g.rd('vel') << 24) >> 24;
    if (Math.abs(off) < 14) hold(Math.abs(off) < 3 ? 0 : (off < 0 ? 1 : -1) * (Math.abs(v) > Math.abs(off) * 1.5 ? 0 : 1)); else hold(plan.d);
    if (g.rd('can_give')) { if (plain) { hold(0); g.step(12); if (!g.rd('can_give')) continue; } if (shots < 2) { g.step(6); pic('door' + day); shots++; } g.press('A', true); g.step(3); g.press('A', false); plan = null; }
    g.step(1);
    if (g.frames - t0 > 60000) { console.log('stuck', day, x, wl); pic('stuck'); process.exit(1); }
  }
  hold(0);
  const used = g.frames - t0;
  g.step(100); pic('end' + day);
  const failed = g.rd('left_') !== 0;
  console.log(`day ${day}: ${used} frames of ${start} (${(used / 60).toFixed(0)}s, ${(100 * used / (start || used)).toFixed(0)}%) ${failed ? 'LATE' : 'ok'}`);
  if (failed && ++late > 5) process.exit(1);
  if (day < 6) g.tap('A');
  if (!failed) day++;
}
for (let i = 0; i < 4; i++) { g.step(40); pic('ending' + i); g.tap('A'); }
g.step(60); pic('again');
