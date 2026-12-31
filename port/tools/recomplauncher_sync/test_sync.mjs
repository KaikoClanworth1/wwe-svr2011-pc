// node test_sync.mjs: the add-on's reading and sending against a pretend RecompLauncher and Kaiko's Ports (no network).
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
const code = readFileSync(new URL('./sync.js', import.meta.url), 'utf8');
const {sync, readReports, FROM, TO} = await import('data:text/javascript,' + encodeURIComponent(code));

const answer = (status, data) => ({ok: status === 200, status, json: async () => { if (data === undefined) throw new Error('not JSON'); return data; }});
const rep = (id, more) => ({id, app: 'one-pc', note: 'n' + id, email: 'private@example.com', ...more});
function world(pages, reply = answer(200, {ok: true, reports: 1})) {
  const calls = [];
  return {calls, get: async (url, o) => { calls.push([url, o]); return url === TO ? reply : pages[new URL(url).searchParams.get('before') || '']; }};
}

let w = world({'': answer(200, {ok: true, reports: [rep(3), rep(2)], next: 2}), 2: answer(200, {ok: true, reports: [rep(2), rep(1)]})});
await sync(w.get, 'RL-key');
const [to, o] = w.calls.at(-1), sent = JSON.parse(o.body);
assert.deepEqual(sent.reports.map((r) => r.id), [3, 2, 1]);           // every page, nothing twice
assert.ok(!o.body.includes('private@example.com'));                    // only the fields the page shows
assert.equal(to, TO); assert.equal(o.credentials, 'omit'); assert.equal(o.headers['X-Sync-Key'], 'RL-key');
assert.ok(w.calls.slice(0, -1).every(([u, x]) => u.startsWith(FROM) && !x.method && !x.headers));  // only reads there; no key goes there

w = world({'': answer(200, {ok: true, account: null})});               // (signed out: 200 without reports)
await assert.rejects(sync(w.get, 'k'), /Sign in/); assert.equal(w.calls.length, 1);  // nothing is sent
w = world({'': answer(500)}); await assert.rejects(sync(w.get, 'k'), /didn't answer/);
w = world({}); await assert.rejects(sync(w.get, ''), /Paste/); assert.equal(w.calls.length, 0);
w = world({'': answer(200, {ok: true, reports: [rep(1)]})}, answer(403, {ok: false, error: 'bad key'})); await assert.rejects(sync(w.get, 'k'), /bad key/);
w = world({'': answer(200, {ok: true, reports: [rep(1)], next: 5}), 5: answer(200, {ok: true, reports: [], next: 5})});
assert.equal((await readReports(w.get)).partial, true);                // (a page that points at itself ends)
w = world({'': answer(200, {ok: true, reports: Array.from({length: 1000}, (_, i) => rep(i + 1, {note: 'é'.repeat(8000)}))})});
await sync(w.get, 'k');
const big = w.calls.at(-1)[1].body; assert.ok(new TextEncoder().encode(big).length < 7 * 2 ** 20); assert.equal(JSON.parse(big).partial, true);
console.log('sync: all checks passed');
