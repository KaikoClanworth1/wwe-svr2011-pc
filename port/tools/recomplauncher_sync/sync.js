// Reads the signed-in developer's own reports from RecompLauncher and sends them to Kaiko's Ports. It only reads there,
// and the sync key can only replace the page's copy. The RecompLauncher sign-in never leaves the browser.
export const FROM = 'https://recomplauncher.com/api/dev.php?a=pc-reports';
export const TO = 'https://sho-ti.me/svr/api/ports/recomplauncher';
const MOST = 5000, BYTES = 6.5 * 1024 * 1024;  // (what the server takes)
const KEEP = ['id', 'app', 'verdict', 'note', 'fix', 'version', 'sys', 'specs', 'user', 'account', 'problems', 'log', 'when', 'replies', 'devFixed', 'aside', 'noReply'];

export async function readReports(get) {
  const all = [], seen = new Set();
  let before = '', partial = false;
  for (;;) {
    const r = await get(FROM + (before ? '&before=' + encodeURIComponent(before) : ''), {cache: 'no-store', credentials: 'include'});
    const j = await r.json().catch(() => null);
    if (!r.ok || !j) throw new Error('RecompLauncher didn\'t answer (' + r.status + ').');
    if (!j.ok || !Array.isArray(j.reports)) throw new Error('Sign in to RecompLauncher (recomplauncher.com/dev) in this browser.');
    for (const x of j.reports) if (!seen.has(x.id)) { seen.add(x.id); all.push(Object.fromEntries(KEEP.filter((k) => k in x).map((k) => [k, x[k]]))); }
    if (!j.next) break;
    if (all.length >= MOST || String(j.next) === String(before)) { partial = true; break; }
    before = j.next;
  }
  return {reports: all, partial};
}

export async function sync(get, key) {
  if (!key) throw new Error('Paste the sync key first.');
  const got = await readReports(get);
  got.empty = got.reports.length === 0;
  let body = JSON.stringify(got);
  while (new TextEncoder().encode(body).length > BYTES) {  // (the oldest go first: the list is newest first)
    got.reports = got.reports.slice(0, Math.floor(got.reports.length * 0.8));
    got.partial = true;
    body = JSON.stringify(got);
  }
  const r = await get(TO, {method: 'POST', credentials: 'omit', headers: {'Content-Type': 'application/json', 'X-Sync-Key': key}, body});
  const j = await r.json().catch(() => null);
  if (!j || !j.ok) throw new Error((j && j.error) || 'Kaiko\'s Ports didn\'t answer (' + r.status + ').');
  return j.reports;
}
