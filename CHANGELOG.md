# Changelog

## 3.3 (beta, not released yet)

- **Second screen for Pokémon Emerald (US):** party, battle helper with type effectiveness, bag, map and trainer card on the bottom screen while the game runs in RetroArch (mGBA). Read only, through RetroArch's network commands. Names and icons come from the player's own game file. ROCKNIX stable (Sway) only for now.
- `touch /storage/.config/frieNDS/no-companion` turns it off.
- **Updates from the device:** Account > Settings > frieNDS update. Releases are signed (Ed25519) and checked before installing; a failed install puts the previous version back. `source/tools/release.py` signs and builds releases (docs/RELEASING.md).
- **Chromium web browser (experimental):** installed from Account > Settings, opens from Ports on the bottom touch screen, with gamepad controls and an on-screen keyboard. Runs from its own Alpine Linux folder.
- **Emerald panel, full screen:** the game's own screens fill the bottom screen (no switch buttons); L1 / L2 or a sideways swipe go through party, bag, Town Map and the trainer card. The trainer card is the game's own (as from the player's name in the START menu), drawn from the player's ROM.
- **Utilities menu:** frieNDS Music and Chromium (Chromium moved here from Ports). ROCKNIX's own music player is hidden while frieNDS runs.
- **frieNDS Music:** a DSi-style player (MP3, FLAC, Ogg, WAV; Opus and M4A when the system can decode them) with now playing, spectrum and cover on the top screen, library, queue and big buttons on the bottom one. The music stops when the app closes; background play and the in-game panel (Anbernic key + R3) are shown as "coming soon".
- **Soulseek in Music:** search and download songs into `roms/music/Soulseek`. A small client written for frieNDS from the public protocol description; download only, nothing is shared.
- Cover art: pictures that the thumbnail server does not give are taken from the same collection on GitHub, by the exact libretro name; the artwork log says how many pictures each list has.
- Emerald: the bottom screen shows only the panel; RetroArch is kept on the top screen even when it opens across both.
- Play time: the time on the game list (top screen) no longer counts sleep; it grows by the same seconds as the Account screen. Earlier totals stay as they were.
- Battery with charging state on the Account screens and the Emerald panel; the battery text in the menu is larger.
- Fixed: after the switch to English file names, texts on the Account screens, the keyboard and the cartridge label did not show (wrong font file names).
- `source/theme.py` writes the English file names again.

## 3.2 (beta)

- The project is now called **frieNDS** (formerly Menteşe). Folders, commands, environment variables, texts and e-mails were renamed. Avatar codes start with `AVT-`, RetroAchievements verification codes with `FND-`.
- All file and folder names are now English (`assets`, `colors`, `lang`, `layouts`, `fonts`...). Theme settings ids are unchanged.
- Upgrading from Menteşe keeps your account, play times and settings.
- Not yet tested on a real RG DS (see README).

## 3.1

- E-mail confirmation: a 6-digit code is sent when an account is created; one account per e-mail address.

## 3.0

- Password accounts on a free Firebase project, with a Google Apps Script verifier.
- A frieNDS account links to one RetroAchievements account, proven by a code in the profile Motto.

## 2.1

- Full-body original 3D avatar; local account linked to RetroAchievements.

## 2.0

- Bottom-screen keyboard, 10 languages, automatic artwork and info, play time, RetroAchievements, friends by ID, cartridge launch animation, vibration with a setting.

## 1.0

- First dual-screen DSi-style theme.
