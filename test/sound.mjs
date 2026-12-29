// Records the title tune to a raw file and names the notes it finds in it.
import { boot } from './gb.mjs';
import { writeFileSync } from 'fs';
const g = await boot(); g.step(5); g.audio = []; g.step(1500);
const b = Buffer.concat(g.audio), n = b.length / 2, x = new Float32Array(n);
let lo = 255, hi = 0; for (let i = 0; i < n; i++) { x[i] = b[i * 2]; lo = Math.min(lo, x[i]); hi = Math.max(hi, x[i]); }
writeFileSync('/tmp/title.raw', b);
const names = ['A','A#','B','C','C#','D','D#','E','F','F#','G','G#'], out = [];
for (let p = 0; p + 6000 < n; p += 14700 / 2) {           // twice a beat
  let best = 0, bf = 0;
  for (let k = -5; k < 36; k++) { const f = 220 * 2 ** (k / 12); let s = 0, c = 0; for (let i = 0; i < 5000; i++) { const a = 2 * Math.PI * f * i / 44100, v = x[p + 1500 + i | 0] * Math.sin(Math.PI * i / 5000) ** 2; s += v * Math.sin(a); c += v * Math.cos(a); }
    const e = s * s + c * c; if (f > 250 && e > best) { best = e; bf = k; } }
  out.push(names[(bf + 24) % 12] + (3 + Math.floor((bf + 9) / 12)));
}
console.log('level', lo, hi, 'seconds', (n / 44100).toFixed(1)); console.log(out.join(' '));
