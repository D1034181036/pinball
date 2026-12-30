// Compares the fixed point port with the web version. Usage: node compare.mjs <index.html> <host.exe> <tmp dir>
import { readFileSync, writeFileSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { join } from 'node:path';

const [, , webPath, host, tmp] = process.argv;
const GAMES = 1500;

// The simulation half of index.html, without the page around it.
let src = readFileSync(webPath, 'utf8').split('<script>').pop().split('  let visible = true, last = 0')[0];
// Count the same events as host.c does.
for (const [at, type] of [
  ['b.hit = 0.15; score += 100;', "'ABC'[b.note]"],
  ['rebound.hit = 0.12; score += 10;', "'R'"],
  ['sl.hit = 0.12; score += 10;', "sl === slings[0] ? 'S' : 'T'"],
  ['saucer.hold = 1;', "'H'"],
  ['drainT = 1;', "'D'"],
]) {
  if (src.split(at).length !== 2) throw new Error(`not found once: ${at}`);
  src = src.replace(at, `${at} events.push(${type});`);
}
globalThis.events = [];
const cv = { getContext: () => ({}) };
globalThis.window = {};
globalThis.document = { getElementById: () => cv, querySelectorAll: () => [] };
globalThis.getComputedStyle = () => ({ getPropertyValue: () => '' });
(0, eval)(`${src}
  globalThis.pb = { ball, keys, flippers, saucer, update, newGame, setManual: v => manual = v,
    get score() { return score; }, get overT() { return overT; },
    set drainT(v) { drainT = v; } };
})();`);

// --- trajectories
const starts = [];
while (starts.length < 1000) {
  const x = 25 + Math.random() * 120, y = 45 + Math.random() * 150, a = Math.random() * 7, v = Math.random() * 400;
  if ([[58, 70], [84, 104], [110, 70], [28, 107]].some(([bx, by]) => Math.hypot(x - bx, y - by) < 17)) continue;
  if ((x < 40 || x > 128) && y > 155) continue;
  starts.push([x, y, Math.cos(a) * v, Math.sin(a) * v, starts.length % 2].map(n => +n.toFixed(5)));
}
const file = join(tmp, 'starts.txt');
writeFileSync(file, starts.map(s => s.join(' ')).join('\n') + '\n');
const port = execFileSync(host, ['traj', file], { maxBuffer: 1 << 28 }).toString().trim().split('\n').map(l => l.trim().split(/\s+/).map(Number));
const errs = Array.from({ length: 120 }, () => []);
pb.setManual(true);
starts.forEach(([x, y, vx, vy, flips], n) => {
  pb.newGame();
  pb.keys[0] = pb.keys[1] = false;
  for (let i = 0; i < 60; i++) { pb.drainT = 0.1; pb.update(); }
  pb.drainT = 0;
  Object.assign(pb.ball, { x, y, vx, vy, out: true });
  for (let i = 0; i < 120; i++) {
    pb.keys[0] = pb.keys[1] = !!flips && i % 40 >= 20 && i % 40 < 30;
    pb.update();
    if (pb.ball.y > 250) break;
    errs[i].push(Math.hypot(pb.ball.x - port[n][i * 2], pb.ball.y - port[n][i * 2 + 1]));
  }
});
const q = (a, p) => a.sort((m, n) => m - n)[Math.min(a.length - 1, Math.floor(a.length * p))];
console.log('trajectory error in table units (ball radius is 4.5)');
for (const i of [4, 14, 29, 59, 89, 119]) console.log(`  frame ${String(i + 1).padStart(3)}  n=${errs[i].length}  median ${q(errs[i], 0.5).toFixed(4)}  p75 ${q(errs[i], 0.75).toFixed(4)}  p90 ${q(errs[i], 0.9).toFixed(3)}`);

// --- self-playing games
pb.setManual(false);
const web = [];
for (let n = 0; n < GAMES; n++) {
  while (pb.overT > 0) pb.update();     // the web version starts the next game by itself
  pb.newGame(); events.length = 0;
  let frames = 0;
  while (pb.overT <= 0) { pb.update(); frames++; }
  web.push([pb.score, frames, ...'ABCRSTHD'].map((c, i) => i < 2 ? c : events.filter(e => e === c).length));
}
const gba = execFileSync(host, ['stat', String(GAMES), '12345'], { maxBuffer: 1 << 28 }).toString().trim().split('\n').map(l => l.trim().split(' ').map(Number));
const stat = (rows, i) => {
  const v = rows.map(r => r[i]), m = v.reduce((a, b) => a + b) / v.length;
  return [m, Math.sqrt(v.reduce((a, b) => a + (b - m) ** 2, 0) / v.length / v.length)];
};
console.log(`self-play, ${GAMES} games each: mean +- standard error`);
['score', 'frames', 'bumper A', 'bumper B', 'bumper C', 'rebound', 'sling L', 'sling R', 'hole', 'drain'].forEach((name, i) => {
  const [a, ea] = stat(web, i), [b, eb] = stat(gba, i);
  console.log(`  ${name.padEnd(9)} web ${a.toFixed(1)} +- ${ea.toFixed(1)}   gba ${b.toFixed(1)} +- ${eb.toFixed(1)}   ratio ${(b / a).toFixed(3)}   z ${((b - a) / (Math.hypot(ea, eb) || 1)).toFixed(1)}`);
});
