/* Backstage mods (Mods/Backstage) for players: 0 off, 1 on. The only place that says so. The game reads it through
 * no_mods.h BackstageModsOff(), the Mod Maker too; the launcher through launcher/mod_rows.h; Android's Mods page gets
 * it from tools/build_apk.py. With 1, only the mods src/backstage_rows.h finds rows in are loaded and shown as on. */
#pragma once

#define SVR2011_BACKSTAGE_MODS_ON 1
