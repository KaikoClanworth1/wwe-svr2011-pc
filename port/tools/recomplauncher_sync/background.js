import {sync} from './sync.js';

let running = null;
function run() {
  running = running || (async () => {
    const {key} = await chrome.storage.local.get('key');
    if (!key) return {ok: false, text: 'Paste the sync key first.'};
    let state;
    try { state = {ok: true, text: (await sync(fetch, key)) + ' reports sent.', at: Date.now()}; }
    catch (e) { state = {ok: false, text: e.message, at: Date.now()}; }
    await chrome.storage.local.set({state});
    await chrome.action.setBadgeText({text: state.ok ? '' : '!'});
    return state;
  })().finally(() => { running = null; });
  return running;
}
const plan = () => chrome.alarms.create('sync', {delayInMinutes: 1, periodInMinutes: 15});
chrome.runtime.onInstalled.addListener(plan);
chrome.runtime.onStartup.addListener(plan);
chrome.alarms.onAlarm.addListener((a) => { if (a.name === 'sync') run(); });
chrome.runtime.onMessage.addListener((m, from, answer) => { if (m === 'sync') { run().then(answer); return true; } });
