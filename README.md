<div align="center">

# frieNDS

**A DSi-style dual-screen theme and add-on for the Anbernic RG DS / RG DS Plus on ROCKNIX.**
Game info and cover art on the top screen, a touch menu of game cartridges on the bottom one.

![Status](https://img.shields.io/badge/status-beta-orange)
![Platform](https://img.shields.io/badge/ROCKNIX-RG%20DS%20%2F%20RG%20DS%20Plus-4c8bf5)
![Languages](https://img.shields.io/badge/languages-10-brightgreen)
![License](https://img.shields.io/badge/license-source--available-lightgrey)

![Cartridge launch](docs/launch.gif)

</div>

> **Status: beta.** Tested and working on the **RG DS**. Not tested on the RG DS Plus yet. If something breaks, please [open an issue](../../issues/new/choose).
>
> **About the pictures:** the Pokémon Emerald screens were captured on an RG DS. The other screenshots are PC renders made from the theme's own files and the launch code, because the console cannot capture both screens. Game covers, screenshots and titles are real (libretro-thumbnails). Account names, points, friends and achievement texts are example data.

## Contents

- [Install](#install)
- [Theme and menus](#theme-and-menus)
- [Games and menus](#games-and-menus)
- [Account and friends](#account-and-friends)
- [Pokémon Emerald second screen](#pokémon-emerald-second-screen)
- [frieNDS Music](#friends-music)
- [Chromium (experimental)](#chromium-experimental)
- [Updates](#updates)
- [Settings](#settings)
- [Commands](#commands)
- [Limits](#limits)
- [How it works](#how-it-works)
- [License and credits](#license-and-credits)
- [Support the project](#support-the-project)

## Install

1. Copy the `themes` and `ports` folders from the zip (see [Releases](../../releases)) to `/storage/roms`.
2. Refresh the game list and run **frieNDS** from **Ports**. The device restarts.

After that, new versions install from the console itself (**Account > Settings > frieNDS update**).

To remove it, run **Ports > frieNDS** again. ROCKNIX's own settings come back. Games and saves are never touched.

## Theme and menus

![Game shelves in the light look](docs/01-home-light.png)
![Game shelves in the dark look](docs/01-home-dark.png)

- **DSi-style dual-screen theme.** The top screen shows the game's info, screenshot and cover; the bottom one is a touch menu.
- **Games are cartridges.** Every game on the shelf is a cartridge with its cover art as the label.
- **Cartridge launch animation.** The cartridge lifts to the top screen, its name appears, a slot opens at the bottom, and the cartridge swings down and clicks in with a tiny buzz and a 2-pixel shake.

  ![Launch steps](docs/07-launch-steps.png)

- **Looks:** Light, Dark, Warm (cream tones) and Night (almost black), plus 8 accent colours.
- **10 languages:** Turkish, English, German, French, Spanish, Italian, Portuguese, Russian, Polish and Dutch.
- **Its own keyboard on the bottom screen**; what you type shows on the top screen.
- **Vibration**, adjustable or off in settings.
- **Battery indicator** with charging state.
- **DSi-style volume animation** when you press the volume buttons.
- **Brightness** of the two screens, separately or together.

## Games and menus

- **Covers and info download automatically.** Covers, screenshots, genre, year and description arrive in the background on Wi-Fi. A cover the thumbnail server does not give is taken from the same libretro collection on GitHub. Your own artwork is never overwritten.

  | Info | Source |
  |---|---|
  | Cover and screenshot | libretro-thumbnails (GitHub copy as fallback) |
  | Genre, year, developer, publisher, players | libretro-database |
  | Description | Wikipedia (your language first, English as fallback) |

- **Nintendo DS games** get the same cartridge shelf (dark look above). They run in DraStic, and closing the lid closes the DS for the game too, so puzzles that ask you to shut the lid work.
- **3DS menu.** 3DS games installed with the **Pocket Native** repository leave Ports and get their own menu tab, with the same cartridge shelf.
- **Utilities menu** with **frieNDS Music** and **Chromium**. ROCKNIX's own music player and the menu's background music are off while frieNDS runs.

## Account and friends

![New account, e-mail code and RetroAchievements code](docs/02-account-setup.png)

![Account home in light and dark, RetroAchievements settings](docs/02-account-home.png)

- **Password account.** A 6-digit code arrives by e-mail and confirms it; one account per e-mail address. Sign in on another device and your name, avatar, friends and RetroAchievements link come back.
- **RetroAchievements link**, proven with a code you put in your profile **Motto**.
- **Friends by ID** (their RetroAchievements username), with points, rank, last game and your point difference.
- **Original 3D avatar** that breathes, blinks, waves and hops.
- **Settings screen:** language, look, colour, brightness, vibration, animation, fetching info, updates, Chromium install, uninstall, delete account and sign out.

![Achievements by game, one game's achievements, dark list](docs/03-achievements.png)

![Play time, friends and adding a friend](docs/04-playtime-friends.png)

![Avatar editor and avatar code, light and dark](docs/05-avatar.png)

![Twelve example avatars](docs/08-avatars.png)

![Avatar waving and turning](docs/avatar.gif)

![Language setting, then German, Russian and Spanish](docs/06-languages.png)

| What | Where it lives |
|---|---|
| Name, avatar, friend list, RetroAchievements link | On the server |
| Password | Only in Google's sign-in service; never on the device |
| Play times, settings | On the device |
| RetroAchievements password and key | On the device; never sent to the frieNDS server |

**A server is required** for password accounts. Setting it up is free and done once: [docs/SERVER.md](docs/SERVER.md). With an empty `device/server.conf` the account stays on the device only. See also the [privacy notice](PRIVACY.md).

### Linking RetroAchievements

1. Create a free account at `retroachievements.org` and confirm your e-mail.
2. On the device open **Account > RetroAchievements** and type your RetroAchievements name. A 15-minute code appears.
3. On the site put the code in **Settings > Profile > Motto** and save.
4. On the device press **I put it in my Motto, check it**. You can remove the code afterwards.
5. Enter your password (for achievements in games) and the **Web API Key** from **Settings > Keys** (for lists and friends).

> Only write a code you saw on your own device into your Motto. A code someone else gives you links your account to theirs.

## Pokémon Emerald second screen

For **Pokémon Emerald (US)** in RetroArch with mGBA:

- **The game's own screens, full screen, on the bottom screen:** party, bag, Town Map and trainer card. All of them are drawn from **your own ROM**; nothing from the game ships with frieNDS.
- Switch screens with **L1 / L2** or by swiping left and right.
- **Battle helper** with the type effectiveness of your moves.
- **Optional: use items from the bottom screen** (potions, status medicine, Revive, berries). Blocked during battles and in RetroAchievements hardcore mode.
- **Optional: frieNDS card view** instead of the game's screens. In both views, tapping a Pokémon opens its detail card.
- The bottom screen shows only this panel; RetroArch is kept on the top screen.

![Party, Pokémon detail card, bag, Town Map and trainer card, captured on an RG DS](docs/09-companion.png)

*Captured on an RG DS with the panel's own `--shot` option. Top row: party, the detail card you get by tapping a Pokémon, bag. Bottom row: Town Map and trainer card.*

`touch /storage/.config/frieNDS/no-companion` turns the panel off.

## frieNDS Music

- **DSi-style music player.** Top screen: cover, song info, progress bar and spectrum bars. Bottom screen: library, queue and big buttons.
- Plays **MP3, FLAC, Ogg and WAV**; **Opus and M4A** when the system has the needed library or ffmpeg.
- Shuffle, repeat (all / one), seeking. Works by touch and with the buttons.
- **Soulseek:** search and download into `roms/music/Soulseek`. Download only; nothing is shared.
- Coming soon: background play and an in-game music panel.

## Chromium (experimental)

- Installed from **Account > Settings**, opened from **Utilities**.
- Runs on the bottom touch screen, with button controls and an on-screen keyboard.

## Updates

- **Update from the console:** after the first install, **Account > Settings > frieNDS update**.
- Releases are **signed (Ed25519)** and checked before installing. If an install fails, the previous version comes back.
- Your account, play times and settings are kept. Uninstalling brings back ROCKNIX's own settings.

![Update and Chromium settings, settings list](docs/10-settings.png)

## Settings

All under **Account > Settings**:

| Setting | Options |
|---|---|
| Language | 10 languages |
| Appearance | Light, Dark, Warm, Night |
| Accent colour | Turquoise, Blue, Purple, Pink, Red, Orange, Green, Gray |
| Brightness | Top and bottom screen, linked or separate |
| Vibration strength | Off, Light, Medium, Strong |
| Vibration in menus | On, Off |
| Launch animation | Full, Quick, Off |
| Screen shake on insert | On, Off |
| Fetch artwork and info | On, Off |
| Update achievements after a game | On, Off |
| Second-screen look (Emerald) | Game screens, frieNDS cards |
| frieNDS update | Check, download, install |
| Chromium web browser | Install, remove |
| Uninstall, Delete account, Sign out | Each asks to confirm |

## Commands

```sh
# Install / remove
bash /storage/roms/themes/frieNDS/device/install.sh [--no-reboot]
bash /storage/.config/frieNDS/uninstall.sh
bash /storage/.config/frieNDS/uninstall.sh --purge   # also delete avatar, play time, friends, sign-in and settings

# Fetch artwork and game info now
python3 /storage/.config/frieNDS/sync.py scrape force

# Refresh achievements and friends
python3 /storage/.config/frieNDS/sync.py account
python3 /storage/.config/frieNDS/sync.py friend-add USERNAME
python3 /storage/.config/frieNDS/sync.py friend-remove USERNAME

# Turn parts off
touch /storage/.config/frieNDS/no-shim        # theme only: no cartridge animation, Account, keyboard or vibration
touch /storage/.config/frieNDS/no-lid         # do not forward the lid to DraStic
touch /storage/.config/frieNDS/no-companion   # no Emerald panel

# Restart the interface, read logs
systemctl restart essway.service
tail -n 50 /var/log/frieNDS.log /var/log/es_log.txt
```

## Limits

- Tested on the RG DS. The RG DS Plus has not been tried yet.
- RetroAchievements works only in RetroArch cores. Achievements are not earned in DS games played with DraStic; for DS pick RetroArch's `melondsds` core.
- The Emerald panel supports the US version only, on ROCKNIX stable (Sway).
- Friends come from RetroAchievements. There is no chat yet.
- Play times stay on the device and do not travel with the account.
- Password accounts depend on the server owner's free Google project. If it closes, accounts close too; the theme and games keep working.
- About 100 verification codes can be sent per day.
- Oddly named game files may not get info.
- If the device boots with HDMI plugged in, ROCKNIX's own single-screen interface is used.

If the add-on crashes EmulationStation, the next start runs without it. If that crashes too, ROCKNIX's own interface starts, so you are never left without a menu.

## How it works

| Part | Job |
|---|---|
| `themes/frieNDS/` | The EmulationStation theme |
| `device/libfrieNDS.so` | Loaded into ROCKNIX's EmulationStation: cartridge animation, keyboard, vibration, Account, brightness, volume |
| `device/frieNDS-companion` | The Pokémon Emerald second screen (`source/companion`) |
| `device/sync.py` | Background service: account, RetroAchievements, friends, artwork and info |
| `source/music/` | frieNDS Music |
| `source/server/` | Account ownership verifier and setup check |
| `source/tools/release.py` | Builds and signs releases ([docs/RELEASING.md](docs/RELEASING.md)) |

ROCKNIX's system partition is untouched. Everything lives under `/storage`, so system updates install the normal way.

## License and credits

Copyright (c) 2026 Eren Akcakaya. All rights reserved.

The source is **available to read, learn from and improve** under the [frieNDS Source-Available License](LICENSE). It is not an OSI "open source" license. Please read [CONTRIBUTING.md](CONTRIBUTING.md) before sending changes.

Font: M PLUS Rounded 1c (SIL Open Font License). Game artwork and descriptions are downloaded at run time from libretro-thumbnails, libretro-database and Wikipedia and belong to their owners; the same artwork appears in the screenshots. All game and character names belong to their owners.

frieNDS is an independent fan project, not affiliated with or endorsed by Nintendo, The Pokémon Company, Anbernic, ROCKNIX or RetroAchievements. No ROMs or BIOS files are included.

## Support the project

frieNDS is free and will stay free. Supporting it never unlocks features.

[![Support frieNDS on Patreon](https://img.shields.io/badge/Patreon-support%20frieNDS-F96854?logo=patreon&logoColor=white)](https://www.patreon.com/cw/erenakcakaya0)

I build frieNDS alone, as a student, in my free time. Your support on [Patreon](https://www.patreon.com/cw/erenakcakaya0) goes to:

- **Servers.** Accounts and friends run on a free plan today. If the community grows, frieNDS will need its own paid server for accounts, friends, and later chat and rankings.
- **Testing on more devices**, the RG DS Plus first.
- **More languages, avatar items and second-screen games.**

| Tier | Price | What you get |
|---|---|---|
| Free Member | Free | Every release post and development update |
| Cartridge | $3 / month | A thank-you in the monthly supporters post, development log posts, and a supporter role on the frieNDS Discord once it opens |
| Dual Screen | $7 / month | Everything above, beta builds a few days early, and votes in "next feature" polls |
| Hall of Fame | $15 / month | Everything above, and your name in the supporters list here and on the app's About screen |

The best help is also free: test frieNDS, report bugs, improve a translation, or tell a friend.
