# RecompLauncher sync

A small Chrome add-on for the owner of Kaiko's Ports. Every 15 minutes while Chrome is open it copies your own
RecompLauncher player reports to the RecompLauncher tabs on Kaiko's Ports.

Why it exists: only the signed-in developer can see those reports, and RecompLauncher has no key for programs. So your
own browser reads them. Your RecompLauncher sign-in stays in the browser and never goes to our server.

## Set it up (once, after the server has the new page)

1. In Chrome, sign in at recomplauncher.com/dev.
2. Open `chrome://extensions`, switch on **Developer mode**, press **Load unpacked** and choose this folder.
3. On the Kaiko's Ports page, under "Issues from elsewhere", press **Make a sync key** and copy it.
4. Press the add-on's button in Chrome, paste the key, press **Save and sync**.

Keep this folder where it is: Chrome runs the add-on from it. A red `!` on its button means the last sync failed. Press
it to see why (usually: signed out of RecompLauncher).

## Good to know

- It only reads RecompLauncher. It never replies, marks or deletes there.
- The key can only replace the copy on Kaiko's Ports. A new key ends the old one.
- Logs aren't copied: a report says "with a log", and you open it on RecompLauncher.
- Reading the list may clear the "New" marks on RecompLauncher, as opening its Reports page does.
- Test: `node test_sync.mjs` (no network).
