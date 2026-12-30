// Finds where the computer player first decides differently from the web version, with random numbers fixed.
// Usage: node lockstep.mjs <index.html> <host built with -DFIXED_RANDOM> <tmp dir> [random 0..1]
import { readFileSync, writeFileSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { join } from 'node:path';

const [, , webPath, host, tmp, rnd = '0.5'] = process.argv;
const src = readFileSync(webPath, 'utf8').split('<script>').pop().split('  let visible = true, last = 0')[0];
globalThis.window = {};
globalThis.document = { getElementById: () => ({ getContext: () => ({}) }), querySelectorAll: () => [] };
globalThis.getComputedStyle = () => ({ getPropertyValue: () => '' });
(0, eval)(`${src}
  globalThis.pb = { ball, flippers, cradle, update, newGame, resetCool: () => catchCool = 0, set drainT(v) { drainT = v; launchT = 0; } };
})();`);
const starts = [];
while (starts.length < 1500) {
  const x = 60 + Math.random() * 50, y = 120 + Math.random() * 60, a = Math.random() * 7, v = Math.random() * 250;
  starts.push([x, y, Math.cos(a) * v, Math.sin(a) * v, 0].map(n => +n.toFixed(5)));
}
const file = join(tmp, `starts_ai_${rnd}.txt`);
writeFileSync(file, starts.map(s => s.join(' ')).join('\n') + '\n');
const port = execFileSync(host, ['ai', file, rnd], { maxBuffer: 1 << 29 }).toString().trim().split('\n').map(l => l.trim().split(/\s+/).map(Number));
Math.random = () => +rnd;
let same = 0, diverged = 0;
const lost = { web: 0, gba: 0 };
const kinds = {}, shown = [];
starts.forEach(([x, y, vx, vy], n) => {
  pb.newGame();
  for (let i = 0; i < 60; i++) { pb.drainT = 0.1; pb.update(); }
  pb.drainT = 0;
  pb.resetCool();
  for (const f of pb.flippers) { f.up = false; f.hold = f.cool = 0; }
  Object.assign(pb.ball, { x, y, vx, vy, out: true });
  if (port[n].some((v, k) => k % 4 === 1 && v > 250)) lost.gba++;
  let done = false;
  for (let i = 0; i < 300; i++) {
    const before = { ...pb.cradle, f: pb.cradle.f && pb.flippers.indexOf(pb.cradle.f) };
    pb.update();
    if (pb.ball.y > 250) { lost.web++; if (!done) same++; return; }
    if (done) continue;
    const [gx, gy, l, r] = port[n].slice(i * 4, i * 4 + 4);
    const up = pb.flippers.map(f => +f.up);
    if (up[0] !== l || up[1] !== r) {
      const err = Math.hypot(pb.ball.x - gx, pb.ball.y - gy);
      if (err > 0.3) { diverged++; done = true; continue; }
      const kind = `web ${up} gba ${l},${r} cradle ${before.f}/${before.phase}`;
      kinds[kind] = (kinds[kind] || 0) + 1;
      if (shown.length < 12) shown.push(`start ${n} frame ${i} ball ${pb.ball.x.toFixed(2)},${pb.ball.y.toFixed(2)} v ${pb.ball.vx.toFixed(1)},${pb.ball.vy.toFixed(1)} err ${err.toFixed(4)} | ${kind} t ${before.t.toFixed(3)} still ${before.still.toFixed(3)}`);
      done = true;
    }
    if (Math.hypot(pb.ball.x - gx, pb.ball.y - gy) > 0.3) { diverged++; done = true; continue; }
  }
  if (!done) same++;
});
console.log(`random ${rnd}`, JSON.stringify({ same, diverged, lost, kinds }));
if (process.argv[6]) console.log(shown.join('\n'));
