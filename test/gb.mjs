// The ROM in the binjgb emulator, driven from node, with the game's variables by name.
import { readFileSync, writeFileSync } from 'fs';
import { createRequire } from 'module';
import { execFileSync } from 'child_process';
const root = new URL('..', import.meta.url).pathname;
const Binjgb = createRequire(import.meta.url)(root + 'docs/binjgb.js');
export async function boot() {
  const m = await Binjgb({ instantiateWasm: (im, ok) => { WebAssembly.instantiate(readFileSync(root + 'docs/binjgb.wasm'), im).then(r => ok(r.instance, r.module)); return {}; } });
  const rom = readFileSync(root + 'build/stairs.gb');
  const p = m._malloc(rom.length);
  new Uint8Array(m.HEAP8.buffer, p, rom.length).set(rom);
  const e = m._emulator_new_simple(p, rom.length, 44100, 4096, 0);
  const joy = m._joypad_new(); m._emulator_set_default_joypad_callback(e, joy);
  const at = {};
  for (const l of readFileSync(root + 'build/stairs.noi', 'utf8').split('\n')) {
    const q = l.match(/^DEF _(\w+) 0x([0-9A-Fa-f]+)/); if (q) at[q[1]] = parseInt(q[2], 16);
  }
  const g = { m, e, at, frames: 0, audio: null };
  g.rd = (n, i = 0) => { if (!(n in at)) throw Error('no ' + n); return m._emulator_read_mem(e, at[n] + i); };
  g.rd16 = n => g.rd(n) | g.rd(n, 1) << 8;
  g.press = (k, on) => m['_set_joyp_' + k](e, on);
  g.step = (n = 1) => { while (n--) { for (;;) {
    const ev = m._emulator_run_until_f64(e, m._emulator_get_ticks_f64(e) + 70224 * 2);
    if (ev & 2 && g.audio) g.audio.push(Buffer.from(new Uint8Array(m.HEAP8.buffer, m._get_audio_buffer_ptr(e), m._get_audio_buffer_capacity(e))));
    if (ev & 1) break; } g.frames++; } };
  g.tap = k => { g.press(k, true); g.step(4); g.press(k, false); g.step(4); };
  g.shot = out => {
    const px = new Uint8Array(m.HEAP8.buffer, m._get_frame_buffer_ptr(e), 160 * 144 * 4);
    writeFileSync('/tmp/stairs.rgba', px);
    execFileSync('convert', ['-size', '160x144', '-depth', '8', 'rgba:/tmp/stairs.rgba', '-alpha', 'off', '-scale', '300%', out]);
  };
  return g;
}
