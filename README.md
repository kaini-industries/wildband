# Wildband 0.4.0

Wildband is a creature-catching RPG for the **M5Stack Cardputer ADV** and **web browsers**. Explore the meadow, collect six creatures and train a team for turn-based duels. Challenge computer opponents, duel on nearby Cardputers over ESP-NOW, or invite a friend to a private browser battle in **Wildband Online**.

The relay tower has gone quiet. Catch a partner, win back eight lost signals and challenge Dawn to put **The Dawn Chorus** back on the air.

[![Play now](web/play-now.svg)](https://wildband.vercel.app/)

Play at [wildband.vercel.app](https://wildband.vercel.app/) or [download the offline game](https://github.com/kaini-industries/wildband/raw/refs/heads/main/dist/Play-Wildband.html). To bring an existing adventure to the live site, [export and import your save](#move-a-browser-save).

[Private online battles](#private-online-battles) · [Run the server](#run-wildband-online) · [Controls](#controls) · [Move a browser save](#move-a-browser-save) · [M5Launcher firmware](dist/Wildband-0.4.0-M5Launcher.bin) · [Deploy to Vercel](#deploy-to-vercel) · [Build and verify](#build-and-verify) · [Playtest guide](PLAYTEST.md)

![Ember Meadow, a guaranteed catch, the campaign map, a trainer challenge, a signal box and a duel](dist/preview.png)

**Returning players, back up your save before upgrading.** Saves from 0.3.1, 0.3.2 and 0.3.3 work directly. Older adventures import into two separate records. [Check the upgrade steps](#upgrading-to-040) before you play.

## Private online battles

Open [Wildband Online](https://wildband.vercel.app/) and choose **Online** above the title screen in single-screen mode. In a story, save and exit first. The numbered **Host battle** and **Join battle** options on the console still start local play.

1. Choose **Create room**. Send **Copy invite link** or the eight-character code to one friend. Keep the invitation private. The first guest to join takes the second seat.
2. The guest opens the invitation and confirms **Join room**, or chooses **Online**, types the code and selects **Join room**. Spaces, hyphens and lowercase letters work.
3. Each player chooses a lead and a different reserve with **1–6**, pressing **Enter** after each. Battle starts when both teams are ready. Choose a move with **1–4** and lock it with **Enter**. Both players see the same outcome, with their own team on the left.
4. Both players can press **Rematch** or **Enter** after the result. The next battle starts when both agree. The teams stay the same, HP and charges reset, and the opening weather changes. **Leave** closes the room for both players.

Online duels use the [quick duel rules](#how-duels-work) and all six creatures. No accounts, adventure saves or XP transfers are involved. Each player's team stays hidden until both are ready. The server accepts the first legal move per player per turn and reveals both together.

A dropped connection gets up to 90 seconds to resume after the server detects it. Keep the tab open. Reloading the same tab can recover your seat if session storage is available. An invitation alone cannot reclaim an occupied seat. A room closes after ten minutes without progress.

The downloadable HTML, single-device duels and Cardputer nearby battles still work offline. The Online button appears only on a configured website.

## Quickstart · Win your first signal

[Play in your browser](https://wildband.vercel.app/) or [install the game on a Cardputer ADV](#installation). **Numbers highlight. Enter confirms.** On a touchscreen, tap the keypad buttons. Wait for each move to finish before picking the next one.

1. Choose **1 New story**, then **4 Bramble**. Any starter works, but Bramble has a knack for this first catch.
2. Tap **D** twice (→ →). Sunchime pops out of the grass. Pick **1 Strike** three times to leave it at 5 of 20 HP.
3. **4 Catch** lights up at **100%**. Press **Enter** to catch Sunchime. Bramble earns 8 XP and reaches level 2.
4. Press **Enter** to return to the trail. Tap **A A S** (← ← ↓). When you see **Duel**, press **Enter** to meet Pico, then **Enter** again to battle with Sunchime in reserve.
5. Play **Strike, Strike, Burst** twice, then finish with two Strikes. The move numbers are **1 1 3 · 1 1 3 · 1 1**. Pico hands over the first signal and both partners earn 8 XP. Press **Enter** and follow the gold arrow to Nell.

**Lost the trail?** Press **M**, choose **1 Story** and confirm. **P** saves your place. Choose **Continue** at the title to load your last checkpoint.

## The Dawn Chorus

Follow the gold arrow to the next trainer. Step onto clear ground beside them and press **Enter** when **Duel** appears. Pico, Nell, Beck and June take you from camp to the lake beacon. Aero, Mica, Rue and Otis take you through the north meadow, windmill and ridge. With all eight signals, head for Dawn’s raft just west of the relay tower.

- **Choose a pair.** On the trail, open **T Team** and confirm a creature to make it your lead. Your strongest remaining catch by level starts in reserve. Once you have three creatures, press **T** on the challenge screen to cycle through reserves. A lone starter gets a loaner for the duel.
- **Read the trainer’s tip.** It gives away part of their strategy. For example, Nell aims a Burst at you on turn 3. Guard that turn to block 6 damage. In duels, **4 Relay** swaps partners and keeps your charge.
- **Need a hand?** With Assist off, the first three trainers show their next move. Press **I** on any story or practice challenge screen for **Assist**. Follow the **Foe** line each turn. Assist can change when a rival uses Burst. You start with two charges and each rival starts at 14 HP. Rewards stay the same. After a loss or draw, **Enter** retries and **K** returns to the trail.
- **Train both partners.** Pico awards 8 XP to each partner you own. Each new trainer adds 1 XP to the prize, up to 16 XP at Dawn. Loaners and level 10 creatures earn no XP. A level 4 or higher lead starts story and practice duels with one charge. Revisit defeated signal trainers for practice without XP.
- **Play the encore.** Beat Dawn and press **Enter** to see the ending. Return to the tower for rotating opponents and 10 XP per win. Assist and the level 4 bonus are off. A draw keeps your streak. A loss or quitting an active encore breaks it. Both counters stop at 99. The opponents keep rotating after that, even across saves.

### Map, signal boxes and journal

Open **M Map**. Choose **1 Story** to follow the main route, or track an untuned signal box. The selected box stays marked through trainer battles during this session. Tuning it switches the arrow back to the story. **5 Fly to camp** takes you home. After your first victory, **6 Fly to flag** takes you to the last trainer you beat in the story.

| Map choice | Permanent upgrade |
|---|---|
| 2 Sun coil | Start each wild encounter with one charge. |
| 3 Lake lens | Meet a species you’re missing whenever the habitat has one. |
| 4 Gale cell | Start trainer duels with one extra charge, including encores. The limit is two. |

At a box, press **Enter** when you see **Tune**. Select a lamp, then press **Enter** to flip it and its immediate neighbors. Light every lamp to activate the upgrade. **I** highlights a move on a shortest solution. You can ask again after each flip. **K** leaves an unfinished puzzle and resets its lamps.

Press **J** on the trail or **I** on the map for the **Ranger Journal**. Use **1–6** to check your goals, from catching a friend to training a level 10 companion. After the finale, page **6** shows your streak and record. Press **Enter** there to replay the ending.

## Upgrading to 0.4.0

**Back up your device or browser save first.** Keep the Cardputer’s existing NVS partition and **do not erase flash to upgrade**. Close older browser tabs before opening this build. Keep the same file path or web origin and browser profile.

1. Choose **Continue** and check your location and team. A v3 save from 0.3.0 also keeps trainers, signal boxes and tower records.
2. Press **P** on the trail and wait for **Progress saved.** Versions 0.3.1, 0.3.2 and 0.3.3 already use the same v4 records. For versions up to 0.3.0, the first save or autosave creates a new v4 pair and leaves the old records in place. If you see **Storage offline**, back out or play without saving.
3. Use **0.4.0** to continue. Close old tabs first. Versions 0.3.1, 0.3.2 and 0.3.3 can write the same saves. Versions up to 0.3.0 only see their own progress and later changes there do not merge. If the game detects a newer save format, open it in the newer version.

Your v1 or v2 adventure keeps its location, team, levels and XP. The new campaign starts with zero signals and upgrades. Version 2 saves keep their encounter counters. Version 1 saves had none, so a lone level 1 starter with zero XP gets the guaranteed first encounter. Other v1 teams get three safe steps.

## Installation

**On a computer or phone**, open [Wildband](https://wildband.vercel.app/) or download [Play-Wildband.html](dist/Play-Wildband.html) and open it in a browser with JavaScript and WebAssembly enabled. On GitHub file pages, use **Download raw file**. Tap the fullscreen icon to enlarge the console. Turn a phone sideways to put the keypad beside the screen.

**Offline play** works immediately with the downloaded HTML. On the hosted site, wait for **Ready offline** below the game. Wildband checks again when you return to the tab or your connection changes. If setup is interrupted, reconnect and leave the game open while it retries. If the game never starts, reload online. If you can already play, save before reloading. Choose **Install** when offered or use your browser’s **Add to Home Screen** option. Test an offline reload before leaving coverage. Clearing the site’s data can remove both the offline app files and your saves.

**Local multiplayer** runs two simulated Cardputers on the same page. Choose **+ Second player** and tap a display or use Tab to focus it. The orange lamp and the **P1** or **P2** on the save buttons identify the player using the keyboard and save controls. Both players can use their own touch controls at once. Hiding the tab pauses both consoles together. Wireless ESP-NOW battles require two physical Cardputers.

**On a Cardputer ADV with M5Launcher**, copy [Wildband-0.4.0-M5Launcher.bin](dist/Wildband-0.4.0-M5Launcher.bin) to microSD. Insert the card, press **Enter** on the Launcher start screen, open **SD**, select the file and choose **Install**. Let Launcher choose the slot. Never write this file directly to address `0x10000` on a Launcher device.

**Standalone installation replaces M5Launcher and can erase local data, including Chess saves.** Back up the device first. The [standalone image](dist/Wildband-0.4.0-standalone.bin) is for an 8 MB Cardputer ADV dedicated to Wildband. It contains the ESP32-S3 bootloader, partition table, initial OTA data and application in one file starting at `0x0`. Use this image only if you intend to replace the current firmware. The [checksums](dist/SHA256SUMS) cover both binaries.

Both images were built and checked locally. Physical installation, controls, power-cycle saves, radio behavior and memory headroom still need verification on actual boards.

## Exploring and training

Hold **WASD**, the Cardputer direction keys or the browser arrows to walk. Stand near a sign or building and press **Enter** for a hint. Highlight a missing species in **T Team** to find its habitat. Walking through tall grass can start a fight. Pressing **Enter** while standing in the grass starts one immediately. You get three safe steps after a wild battle or escape.

| Habitat | Where to look | Wild creatures |
|---|---|---|
| Ember Meadow · Sun | Green grass east of camp | Sunchime, Bramble |
| Mirror Lake · Rain | Cross the bridge west of camp, then look north of the path for teal reeds | Mistfin, Puddle |
| Kite Ridge · Gale | Follow the road east past the meadow to the violet grass | Kitecap, Whistle |

**Wild battles** use one companion. Each attack you survive gives you another chance to catch the creature. The chance starts at 15% and rises as its HP drops. At one-third HP or less a catch is guaranteed. If the creature already belongs to your team, defeat it for XP. You can keep one of each species.

Use **Strike** to gain charge and **Burst** to spend two charges. Habitat weather stays fixed. A wild creature counters if still free and conscious. Every third turn it hits harder. **Guard** blocks the entire counter and needs one turn to recharge. **K** followed by **Enter** lets you run. Health resets after each encounter. A defeat returns you to camp with your team and XP intact.

In the wild, your active companion earns XP from wins and catches. Each level adds 2 HP. At every even level Strike gains 1 damage and Burst gains 2. Wild creatures appear at your lead's level or one level below. Focus on a favorite or change your lead to train the rest of your collection.

## Saving and continuing

- Press **P** on the trail to save immediately, or **K** to open the trail menu. **3 Save** returns you to the trail and **4 Save & exit** returns to the title. Select **Continue** to resume.
- Checkpoints preserve position, facing, steps, collection, lead, levels, XP, encounter counters, story progress, tuned boxes and the tower streaks and opponent rotation. Wildband saves after picking a starter, changing leads, finishing or escaping a wild battle, completing a story or encore duel, tuning a box, flying and every 32 steps. Active fights and unfinished puzzles are temporary. Save manually before switching off to keep your exact location.
- Each Cardputer has one adventure in the `wildband` NVS namespace. If Arduino reports no free pages or a newer storage layout at startup, Wildband skips automatic formatting and offers unsaved play. A **NO SAVE** warning means changes are in memory only.
- Two alternating records preserve a previous checkpoint. **1 COPY** means a single checkpoint was readable or only one write could be verified. Opening Continue and hiding the tab leaves that checkpoint alone. If another tab has newer progress in memory, restore there first. Otherwise use **P** to repair the pair. If Save & exit reports **One copy saved**, **K** goes back to retry and **Enter** exits with the verified copy. Lost progress beyond it cannot be recovered. If neither v4 copy is usable, a readable legacy save can surface again. **OLDER** means you are viewing progress from an earlier format. Check your location and press **I** to check your team before using **P** to import or continuing play. If no record is readable and the game reports damage, picking a starter replaces the damaged adventure.
- In the browser, each player has a separate local save. Return to the same site or file in the same browser profile. The live site, preview URLs and downloaded files have separate storage. Saves stay on the device. Use **Export save** before changing domains, browser profiles or devices.
- Browser saving needs local storage and Web Locks. Use a supported local file, localhost or HTTPS. Without these, you can play in memory. Before closing, press **P** and wait for confirmation. If saving fails, choose **Export save** to keep a backup of the adventure in this tab. Hiding or closing a tab only gives the browser a chance to save.
- **Continue** from an idle title checks for a newer checkpoint. If another tab saved first and you chose **Leave unsaved**, **Continue** and **Export save** keep the adventure in memory. Export it before closing the tab. To load the other tab’s progress, choose **Import save** at the title and confirm the prompt to discard this player’s in-memory copy and reload the shared save. You can then import your preferred backup. The other player’s slot stays intact.
- If your records disappear or become damaged during play, **P** or menu **3 Save** asks before recreating them from memory. If only the previous checkpoint survives, restore is available when that checkpoint exactly matches the known backup. The game checks it again before writing. If **Save & exit** fails, **K** returns to the menu to retry. Leaving unsaved keeps the adventure in memory and suspends its autosaves until you select Continue. Closing the game first loses the unsaved changes.

### Move a browser save

1. Check the orange lamp and **P1** or **P2** on the button. Choose **Export save** on the trail, at the title, in the trail menu or when a save conflict appears. Keep the downloaded `.wildband` file. The trail export includes your current steps, even if the browser cannot save locally. If the title cannot verify the latest checkpoint, check the step and trainer counts. Cancel and try exporting again, or accept to keep the copy in memory.
2. On the destination device, close other Wildband tabs and open the game. Select the destination player. **Export a backup of that player’s adventure first** if you want to keep it. Save and exit to the title.
3. Choose **Import save**, select the file and check the player number, step count and trainer progress. Confirm to replace the selected adventure. Choose **Continue** and check your team. The other player’s slot stays intact.

Import needs browser storage and Web Locks. If only one copy survived, choose **Continue**, press **P** on the trail to repair the pair, then save and exit. If both copies are damaged, choose **Import save** at the title and confirm replacement only after checking the backup details. The transfer file works between the hosted and downloadable browser editions. It does not transfer a Cardputer save.

If both save records disappear while the title is open, **Export save** first to back up the adventure in this tab. Choose **Continue**, press **P** on the trail and confirm the restore. Save and exit before importing another backup.

If a newer version saves to your slot while you are playing, use **Export save** to keep the adventure in this tab. Open the shared save in a version of Wildband that supports its format. Retrying Save in the older version cannot replace that record.

If your older download lacks the save buttons, close the old tab, keep a backup of the original HTML, and put the updated file at the same path and filename. Use the same browser profile and check **Continue** before starting a new adventure. Local file storage varies by browser.

## Quick duels

CPU and ESP-NOW duels use the full roster and fixed stats so both players start on equal terms. Your adventure levels and collection stay separate.

1. Highlight **2 CPU duel** and press **Enter**. Pick **Rookie**, **Ranger** or **Ace**. Rookie tends to attack. Ranger weighs this turn's options. Ace looks a turn further ahead. Each computer chooses before you lock your move.
2. Choose a lead and a different reserve with **1–6**. Press **Enter** after each selection. Try **4 Bramble** with **5 Puddle** for a strong opening and a defensive reserve.
3. Your creature is on the left. Strike twice to fill both yellow squares. If Rain is coming, consider using Relay to put Puddle in front. A Burst from Puddle does 12 damage in Rain.
4. After a result, press **Enter** to play again, **T** to change your team or **K** for the main menu.

## Controls

| Control | Action |
|---|---|
| Number keys | Highlight a numbered option. In the journal, switch pages. |
| W A S D or arrows | Walk or move the cursor. Cardputer keys are `;` up, `,` left, `.` down and `/` right. |
| Enter, L or Space | Confirm, interact, search grass or lock a move. |
| K, Backspace or Esc | Go back or open the trail menu. In battle, press Enter to confirm leaving or K to stay. |
| M / J / P | On the trail, open the map, open the journal or save. |
| I | Show title help, trail team, map journal, puzzle hint or both teams in a duel. Toggle Assist on a story or practice challenge. |
| T | Open your collection on the trail or after a wild encounter. Cycle reserves before a trainer duel. Pick a new team after a quick duel. |

The browser also accepts arrow keys. Tap **Map** or **Save** on the trail, **Journal** on the map, **Hint** at a box and **Assist** before a story duel. **Reserve** becomes available when you have at least three creatures. Use the number buttons and **Enter** to make choices. During a flee or quit prompt, tap **Stay** to resume, **Flee** to run or **Leave** to end the duel. Wait for the buttons to light up between turns. Presses begun during an animation cannot choose a move on the next turn. Release held keys before switching consoles. Press a direction again to move the other player.

**Touch controls.** If you hold two directions, the most recent one takes priority. Lift that finger to resume the earlier direction. To scroll without moving a character, start on the display or the page margin.

**Screen readers.** Tab to a player’s display. Press **I** at the title for the guide, **Enter** for the next page and **K** to return. On the trail, follow the announced gold arrow and listen for the current **Enter** action. The map describes the selected destination, reward and travel options. Wild battles include damage previews and warnings when a move would knock out a creature. Save warnings stay available alongside ordinary game messages.

When choosing a starter, listen for its trait. **Team** describes each caught creature’s level, HP, weather affinity and XP progress. Before a duel, you can compare CPU tactics and your lead and reserve. Highlight a move to hear its effect or why it’s unavailable.

At the tower, the encore preview announces your streak and personal best. Press **K** there to return to the trail safely. During the duel, **K** opens a confirmation. Press **K** again to stay. Choosing **Leave** ends your current streak and keeps your personal best.

The browser also exposes journal goals, signal box lamps and hints, lobby codes and confirmation, Assist, visible forecasts, both teams’ rosters and final scores. The illustrated map remains visual.

## How duels work

Each creature normally starts with 20 HP. Levels affect wild battle stats. Duels use the fixed damage values below. Both players choose privately. Relays happen first, then attacks land simultaneously. A knocked-out creature's surviving reserve steps in automatically and takes no excess damage. Defeat both rivals to win. After turn 12, the team with the most HP left wins. Equal totals give a draw, including a double knockout.

| Move | Effect |
|---|---|
| 1 Strike | Deal the listed damage and add one team charge, even when blocked. Charge caps at two. |
| 2 Guard | Block up to 6 damage. You must use another move before guarding again. |
| 3 Burst | Spend two charges. Matching weather increases damage. |
| 4 Relay | Swap with a living reserve. The incoming creature takes this turn's hit. The team keeps its charge. |

Weather follows **Sun → Rain → Gale → Sun** and changes every two turns. Trainer challenges show the opening weather. Quick duels start at a random point in the cycle. **SUN 1T > RAIN** means this is the last turn of Sun. The move menu shows damage for the current weather. Two yellow squares mean Burst is ready.

| Key | Creature | Weather | Strike | Burst | Matching Burst |
|---|---|---|---:|---:|---:|
| 1 | Mistfin | Rain | 4 | 8 | 12 |
| 2 | Sunchime | Sun | 4 | 8 | 12 |
| 3 | Kitecap | Gale | 4 | 8 | 12 |
| 4 | Bramble | Sun | 5 | 6 | 10 |
| 5 | Puddle | Rain | 3 | 8 | 12 |
| 6 | Whistle | Gale | 4 | 6 | 14 |

Puddle also gains one team charge from Guard if there is an empty square. At two charges, Guard still blocks 6.

## ESP-NOW battles

1. Run 0.4.0 on both Cardputer ADVs. Press **I** at the title to check the version. Use the same version on both boards. One player selects **3 Host battle**. The other selects **4 Join battle**. Each player chooses a lead and reserve.
2. The joiner selects the first compatible host it hears on channel 1. No router or internet connection is needed. Compare the six digits on both screens. Press **Enter** on both only if the numbers match. Otherwise cancel on both with **K** and try again.
3. Select and confirm a move on each board. A locked choice cannot be changed. The animation plays once both sides have exchanged moves and checked the resulting battle state. Your team is on the left during play. Both result screens put the host first.
4. For a rematch, press **Enter** on each result screen and compare the new codes. To switch teams, press **T** before pairing again.

Each board has **60 seconds from opening its lobby** to see both confirmations. Comparing codes does not restart the clock. A joiner resumes searching if the original host leaves before accepting. If either board runs out of time, it closes the lobby and signals its rival. A successful confirmation can briefly show **Syncing battle...** while the boards finish pairing, even past the 60-second mark. Wait for the move menu on both boards. While **Lock waits for rival** is visible, you can highlight a move. Press Enter once the message clears. **Sending move...** means the local choice is locked. **Waiting for rival...** means the other board received it.

During that final exchange and in battle, four seconds of silence or stalled progress brings up a connection warning, including over team and quit screens. The game retries automatically. An unfinished duel closes after 20 seconds without contact or progress in an active exchange. The board tries to notify its rival. Wait until both leave the old duel before retrying. You can still take your time choosing a move while connected. On the error screen **Enter** retries with the same team and **K** returns to the menu. Stay in range and keep both devices on until both show the result.

**CHECKING RESULT** means this board is waiting for the rival’s final message. Keep both boards in range. A finished board can show its local **FINAL SCORE** even if the last message never arrives. Compare both screens before accepting the result. They list Host, then Guest, and mark your role with **(you)**. If both screens agree, the higher score wins. Equal scores mean a draw. **Replay if the scores differ between screens or either is missing.** Wireless results never change an adventure.

The game uses the Chess project's ESP-NOW transport and adapts its session authentication. Discovery uses broadcast, followed by one peer per console. The players compare a code derived from the key exchange. Game packets carry authentication tags. **Radio traffic is unencrypted.** Each move is committed with a random salt before reveal. Receipts, retries, turn numbers and a state comparison handle duplicates, loss and disagreement. The largest frame is 60 bytes.

## Known issues in 0.4.0

- If one player loses contact while comparing codes, the other board can keep showing the old code. Cancel with **K** on both boards and pair again.

## Run Wildband Online

Use Node.js 22.15 or later. The browser game and the server's WebAssembly rules are already built. From the project root run

```sh
npm ci
npm start
```

Open [localhost on port 8080](http://127.0.0.1:8080/) in two tabs to try the online flow. The default listener is local to this computer. For two devices on a trusted network, run `HOST=0.0.0.0 PORT=8080 npm start` and open the same computer's LAN address on both devices. A localhost link only works on its own computer. On plain HTTP some browser features, including clipboard access and Web Locks for saves, may be unavailable. You can select the displayed invitation link manually or share the room code.

To self-host, run **one** persistent Node process behind HTTPS with WebSocket upgrades forwarded at `/online`. Install with `npm ci --omit=dev`, set `HOST=0.0.0.0` and the assigned `PORT`, then run `npm start`. By default the game and rooms share an origin. Preserve the original Host header at the proxy or set `WILDBAND_ORIGINS` to the public game origin. This server keeps rooms in memory and loses them on restart.

The game sends only duel commands and receives the room's current state. `server/rooms.cjs` manages private seats, disconnections, turns and rematches. `server/rules.cjs` runs the C++ resolver with the same snapshot format as the browser. After changes to battle rules or that format run `python3 tools/rules.py` and `python3 tools/preview.py`, and include both generated artifacts. Bump the online version in `web/online.js` and `server/rooms.cjs` for incompatible rule or protocol changes.

## Deploy to Vercel

The [live game](https://wildband.vercel.app/) deploys from `main` through [Vercel’s Git integration](https://vercel.com/docs/git). The [Vercel configuration](vercel.json) runs `node tools/site.cjs --vercel` to build `public/` from the checked-in [browser game](dist/Play-Wildband.html). The browser connects to the WebSocket function at `wss://wildband.vercel.app/api/online` on the same site. Leave `WILDBAND_WS_URL` unset for this setup.

The production project needs read/write access to its **private** Vercel Blob store `wildband-rooms` in `iad1`. For a fork, [import the repository](https://vercel.com/new) with the **Other** preset, use the repository root and keep the settings in `vercel.json`. With permission to manage storage and deploy, link your own private store and redeploy. Keep credentials server-side and use a stable HTTPS address at `/` for saves and offline play.

Workers poll the shared room record for changes and use conditional writes to keep simultaneous moves from overwriting each other. Active records include private seat tokens and duel state. Leaving replaces them with a closed marker. Each write sets a one-day expiry, with physical removal on the storage provider’s daily cleanup schedule. The ten-minute inactivity limit and 90-second reconnect window still apply. Monitor Vercel usage. Open sockets, polling, writes and storage can incur costs.

To use a [separate Node server](#run-wildband-online), set `WILDBAND_ORIGINS=https://wildband.vercel.app` on that server, substituting your site origin without a trailing slash. Separate additional origins with commas. Set `WILDBAND_WS_URL=wss://rooms.example.com/online` to your server’s public address at build time. Invitations still point to the game site.

To preview the static game without online rooms, leave `WILDBAND_WS_URL` unset, run these commands and open [localhost on port 8080](http://localhost:8080/).

```sh
node tools/site.cjs --static
python3 -m http.server 8080 --bind 127.0.0.1 --directory public
```

The site build checks that the browser file matches its sources. After changing the game, browser controls or save transfers, run `python3 tools/preview.py` with Emscripten and Node.js installed. Commit the regenerated `dist/Play-Wildband.html` with the source changes. Changes to the manifest, icons or offline worker in `web/` only need a new site build. The build updates the offline cache key automatically. Leave the generated `public/` folder out of Git.

## Build and verify

The repository includes the playable browser game and both firmware images. To build from source, clone the project with Git.

```sh
git clone https://github.com/kaini-industries/wildband.git
cd wildband
```

Install PlatformIO Core and Python 3. The first build downloads the pinned ESP32 and M5 libraries. For an isolated installation, set `PLATFORMIO_CORE_DIR` to a dedicated directory for both the build and packaging commands.

```sh
pio run -e cardputer-adv
python3 tools/package.py
(cd dist && shasum -a 256 -c SHA256SUMS)
```

These steps build and package without uploading. The PlatformIO environment uses Espressif 32 6.9.0, Arduino ESP32 2.0.17, M5Cardputer 1.1.1 and the 8 MB partition layout from Chess. The 240 × 135 RGB565 framebuffer uses 64,800 bytes of internal memory. PlatformIO's static RAM count excludes this buffer, the runtime stacks and Wi-Fi allocations.

For a complete release, run `npm ci` and install Clang with AddressSanitizer and UndefinedBehaviorSanitizer, Emscripten with `em++` on your path and a recent Node.js. The bundle command runs PlatformIO, builds and tests the native game and offline edition from the files being packaged, then verifies each ZIP member. It replaces the browser game and preview only after the checks pass.

```sh
python3 tools/package.py --bundle
```

The result is `dist/Wildband-0.4.0.zip`. To run individual checks, use the following commands. Packaging checks both NVS startup calls against the ELF fingerprint in the app image. The native suite also writes framebuffer captures to `.build/`. Set `CXX` to use a different compatible compiler.

```sh
python3 tools/test.py
python3 tools/preview.py
node test/browser.cjs
node test/save-transfer.cjs
node tools/site.cjs
node test/offline.cjs
node test/rules.cjs
node test/rooms.cjs
node test/distributed.cjs
```

For the two-browser test, run `npx playwright install chromium` or set `CHROMIUM_PATH` to a local Chromium executable. With `WILDBAND_WS_URL` and `WILDBAND_TEST_URL` unset, `npm run test:online` starts a loopback server and checks invitations, code entry, a nine-turn match, reconnection, a rematch and a return to local play.

After deploying, optionally run `WILDBAND_TEST_URL=https://wildband.vercel.app npm run test:online` to check the live site. This creates two real rooms in isolated browser profiles and consumes hosting resources. Also verify **Continue** after saving on the trail, an offline reload and a save transfer.

The story tests follow the campaign through the finale and encore, checking loaners, reserve selection, puzzles, travel, retries, practice, rewards, failed writes and reloading. The circuit suite exercises 576 assisted campaigns across all starter and partner combinations. The adventure tests check navigation, catches, training and save migration, including fallback after corruption.

Other tests cover keyboard events, computer duels, pairing, packet loss, duplicate messages and rematches. The radio tests include one-way loss, busy shutdown, a canceled host, slow frames, stalled readiness and recovery. Staggered starts check the one-minute cutoff, including clock rollover and next-frame delivery. The browser suite exercises the generated WebAssembly with simulated storage and input. The physical Wi-Fi driver is outside the simulation.

### Solo and two-board playtests

Use the [step-by-step checklist](PLAYTEST.md). The solo route needs a known empty save slot. Two boards and a stopwatch let you check the nine-turn duel, reversed roles, late confirmation and recovery from radio loss.

## Source map and credits

The [Cardputer ADV Chess](https://github.com/kaini-industries/cardputer-chess) project supplied CardGFX, the keyboard handling, ESP-NOW transport, session primitives, board configuration and partition layout. The reused code carries its [MIT notice](LICENSE.chess). Wildband has its own creatures, art, rules, screens and wire format. The Chess project is independent of this directory.

- `src/world.cpp` contains the terrain, landmarks, collision checks and animated map. `src/trail.cpp` connects exploration to encounters and checkpoints.
- `src/training.cpp` handles catching, wild battles and XP. `src/save.cpp` handles versioned saves and fallback on the handheld and in the browser. `src/nvs_guard.cpp` wraps NVS initialization at link time for the pinned Arduino core.
- `src/circuit.cpp` defines the trainers, tactics and rewards. `src/story.cpp` handles campaign controls, travel and puzzles. `src/story_screen.cpp` draws the map, journal, challenges and ending.
- `src/battle.cpp` holds the roster, rules and opponent strategies.
- `src/game.cpp` runs the menus, battles, animations and rematches. `src/screen.cpp` and `src/art.cpp` draw the screens and creatures.
- `src/link.cpp` runs discovery, confirmation and turn exchange. Increment its rules version when changing battle behavior or creature stats.
- `src/main.cpp` connects the game to CardGFX and the ESP-NOW driver. `tools/desktop.cpp` provides two local consoles for testing and browser play.
