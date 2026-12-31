const el = (id) => document.getElementById(id);
const show = (s) => { el('state').textContent = s ? s.text + (s.at ? ' (' + new Date(s.at).toLocaleTimeString() + ')' : '') : 'Not synced yet.'; };
chrome.storage.local.get(['key', 'state']).then((d) => { if (d.key) el('key').placeholder = 'A key is saved'; show(d.state); });
async function now() { el('state').textContent = 'Syncing…'; show(await chrome.runtime.sendMessage('sync')); }
el('now').addEventListener('click', now);
el('save').addEventListener('click', async () => {
  const key = el('key').value.trim();
  if (!key) { el('state').textContent = 'Paste the key first.'; return; }
  await chrome.storage.local.set({key});
  el('key').value = ''; el('key').placeholder = 'A key is saved';
  now();
});
