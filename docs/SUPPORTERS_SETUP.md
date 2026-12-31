# Supporters list: setup

The launcher's **Supporters** tab lists the people who support the project. Supporting is optional and the whole game
stays free; supporters become VIP (section 4), and the tab says so at the top. The online server fills the list from three places:

- **Ko-fi**: Ko-fi tells the server about each payment (a "webhook").
- **Patreon**: the server checks your active patrons every 6 hours.
- **By hand**: you add PayPal donors (or anyone else) who ask to be listed, on the dashboard's Supporters tab.

Only names are kept, and only names people chose to show:

- A Ko-fi payment the supporter marked private is never listed.
- A patron who stops is taken off the list.
- No email, amount, message or tier is ever stored or shown.

Each part works on its own. If a token file is missing, that source is simply off.

## 1. Ko-fi

1. Open https://ko-fi.com/manage/webhooks (Ko-fi: More → API → Webhooks).
2. In **Webhook URL**, paste: `https://sho-ti.me/svr/api/supporters/kofi`
3. Ko-fi shows a **Verification Token** on the same page. Copy it. (Or paste it on the dashboard:
   **Settings**, Supporters; then step 4 isn't needed.)
4. On the server, put the token in a file only the server can read:

   ```
   sudo sh -c 'printf "%s\n" "PASTE-THE-TOKEN-HERE" > /etc/svr2011/kofi_token'
   sudo chown root:svr2011 /etc/svr2011/kofi_token
   sudo chmod 640 /etc/svr2011/kofi_token
   ```

   The server reads this file on each Ko-fi call, so a new token works without a restart.
5. Back on Ko-fi, press **Send Test**. The dashboard's Supporters tab should show Ko-fi's test name (e.g.
   "Jo Example"). Press **Hide** on it so it never shows in the launcher. The line at the top of that tab shows Ko-fi's
   last call and what came of it: "REFUSED" means the token isn't the right one, "has not called yet" the Webhook URL.

## 2. Patreon

1. Open https://www.patreon.com/portal/registration/register-clients and press **Create Client**.
   - App name: anything, e.g. "SvR2011 supporters list".
   - Redirect URI: anything, e.g. `https://sho-ti.me/`. The server doesn't use it.
   - Client API version: **2**.
2. Open the new client and copy the **Creator's Access Token**.
3. On the server:

   ```
   sudo sh -c 'printf "%s\n" "PASTE-THE-TOKEN-HERE" > /etc/svr2011/patreon_token'
   sudo chown root:svr2011 /etc/svr2011/patreon_token
   sudo chmod 640 /etc/svr2011/patreon_token
   ```

4. On the dashboard's Supporters tab, press **Check Patreon now**. The line at the top shows the result, e.g.
   "12 active patron(s), 12 new".
   - If it says "Patreon said HTTP 401", the token was refused or has expired. Copy a fresh one from the same page
     into the file and press the button again.
   - The server uses your first campaign. If you have more than one, start it with `--patreon-campaign <id>`.

## 3. PayPal and others: by hand

On the dashboard's **Supporters** tab, type the name as it should show, pick PayPal or Other, and press **Add**.
**Remove** takes off a name added by hand. **Hide** works on any name; a hidden name stays hidden whatever comes in
later. **Show** brings a hidden name back.

## 4. VIP: bigger mods on Discovery (2.3.0)

A VIP can upload mods up to 1024 MB each and 10 GB in all; everybody else up to 250 MB each and 1 GB in all, unless
the dashboard says otherwise. Everyone can download them. One donation is enough,
and VIP stays.

- **Ko-fi, by itself:** a donation or membership with the player's online name in its message makes that account VIP,
  also when the payment is private. The message isn't kept. A shop order doesn't count. When no name is found, or more
  than one, the VIP log on the dashboard says "not given".
- **PayPal, Patreon or a forgotten name, by hand:** dashboard, **Supporters**, **VIP accounts**: type the player's online
  name, pick the reason, **Give VIP**. Ask the player for their online name; a donor's name proves nothing.
- **Take VIP** takes it away. Mods already uploaded stay.
- The limits: dashboard, **Settings**, Discovery: `discovery max mod mb` (everybody), `discovery max mod vip mb` (VIPs),
  and the same for all mods of one account together (`discovery quota mb`, `discovery quota vip mb`).

## What the launcher shows

`GET /svr/api/supporters` returns the names, the platform (Ko-fi, Patreon, PayPal, Other) and the date each one
started, newest first. It holds at most 500 names and is cached for a minute.

## Notes for the server

- Code: `port/server/supporters.py`. Tests: `port/server/test_supporters.py` uses fake Ko-fi calls and a mock
  Patreon, and contacts neither service.
- Flags: `--kofi-token-file` (default `/etc/svr2011/kofi_token`), `--patreon-token-file` (default
  `/etc/svr2011/patreon_token`) and `--patreon-campaign`.
- The tokens are never logged, never stored in the database and never sent anywhere except to Patreon itself (the
  Patreon token only).
- You can also replace either token on the dashboard: **Settings -> Supporters -> Replace**. That copy is kept in
  `<data>/secrets/` (mode 600) and is used before the `/etc/svr2011` file (docs/DASHBOARD_SETTINGS.md).
- Android doesn't have the tab yet. A note in `SuggestionsList.java` shows where the same endpoint would plug in.
