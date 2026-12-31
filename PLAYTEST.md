# Wildband 0.4.0 · Online, solo and two-board playtest

**Playing solo?** Use [section 4](#4-the-dawn-chorus) with a known empty test board or a fresh browser save slot. For sections 1–3, label two M5Stack Cardputer ADV boards A and B. Set them beside a stopwatch. Keep other Wildband hosts off. **Use 0.4.0 on both boards.**

**Back up saves before upgrading.** Record the owner’s position, lead, collection, levels and XP. Wildband 0.4.0 shares v4 saves with 0.3.1, 0.3.2 and 0.3.3. It imports v1–v3 adventures into a separate pair at the first save or autosave. Close old tabs first.

**M5Launcher setup** · Read the [installation notes](README.md#installation). Copy `dist/Wildband-0.4.0-M5Launcher.bin` to microSD. On each board insert the card, press **Enter** at Launcher startup, open **SD**, select the file and choose **Install**. Let Launcher choose the slot. Avoid the standalone image, direct writes and flash erasure.

## Online browser duel

Use the [online server](README.md#run-wildband-online) with two browsers. Keep your existing adventure slots intact.

- [ ] Choose **Online → Create room** in the first browser. Open the invitation link in the second browser and confirm **Join room**. Check that a third browser cannot join. The host and guest see the same code.
- [ ] Pick Bramble and Puddle on the host and Mistfin and Whistle on the guest. Use the [nine-turn sequence](#play-nine-turns) below. Each player sees their own team on the left. Reload the host tab after locking the first move. Check that the move remains locked when the tab resumes.
- [ ] Confirm **Victory** for the host, **Defeat** for the guest and final totals of 12 and 0. Press **Rematch** on one side. Play must wait until the other agrees, then reset to turn 1 with the same teams and different weather.
- [ ] Leave the room and create another. Join by entering the new code. Drop the connection briefly during play, then reconnect. Check that HP and choices match. Leave and verify that both players can resume their local saves.
- [ ] On the hosted site check **+ Second player** and the local Host and Join options. Open the downloaded HTML without a connection and check solo play and same-screen duels.

## 1. Controls and first duel

Note **Continue** or **New story** at each title. Never replace or repair a save during testing.

- [ ] Check colors, orientation and legibility. Press **I** for Help and verify **0.4.0** on both boards. Return with **K**. Optional serial logs at **115200 baud** should show `Wildband 0.4.0 ready`.
- [ ] Highlight **2 CPU duel**. Hold **Enter** for one second. Stop at the rival picker. Release between presses. **Numbers highlight. Enter confirms.** Confirm each choice unless a step calls for highlighting only.
- [ ] Select **1 Rookie**. Use WASD and the printed arrows to inspect all six portraits. Pick **4 Bramble**, try **4** again as reserve (rejected), then pick **5 Puddle**. Try **3 Burst** without charge. Turn 1 stays open. Use **1 Strike** to finish the duel, then **K** to return home.

- [ ] Start a second Rookie duel with Puddle and Mistfin. Strike twice, then highlight Guard. With two lit squares it should show **Block 6** without promising a charge. Press **K** and check the moves disappear. Press **Enter** to leave.

### Pair up

| Role | Title | Lead | Reserve |
|---|---|---|---|
| A hosts | 3 Host battle | 4 Bramble | 5 Puddle |
| B joins | 4 Join battle | 1 Mistfin | 6 Whistle |

- [ ] A opens first. Check **On air**, then let B join. **Compare all six digits every time you pair.** If they differ, cancel on both with **K** and log the mismatch. A confirms first with **Enter**. Expect **Waiting for confirmation** and no moves on either board until B confirms.
- [ ] Both show **LINK**, **T01/12**, matching forecasts, 20 HP per creature and zero charge. Your team is always on the left. Press **I** to compare both rosters and **I** to return.

### Play nine turns

On turn 1 host locks Strike and tries changing to Guard. Joiner waits **25 seconds** before locking Strike. Expect **Move locked** on host, no warning and no early reveal. Compare screens after each animation. Weather cycles Sun → Rain → Gale → Sun every two turns.

Check **active HP / reserve HP** and **lit yellow squares** after turns 1–8. Use **I** for reserves. Any starting weather works.

| Turn | Host move | Joiner move | Host HP · charge | Joiner HP · charge |
|---|---|---|---|---|
| 1 | 1 Strike | 1 Strike | 16 / 20 · 1 | 15 / 20 · 1 |
| 2 | 1 Strike | 1 Strike | 12 / 20 · 2 | 10 / 20 · 2 |
| 3 | 1 Strike | 4 Relay | 12 / 20 · 2 | 15 / 10 · 2 |
| 4 | 1 Strike | 1 Strike | 8 / 20 · 2 | 10 / 10 · 2 |
| 5 | 1 Strike | 1 Strike | 4 / 20 · 2 | 5 / 10 · 2 |
| 6 | 3 Burst | 1 Strike | 20 / 0 · 0 | 10 / 0 · 2 |
| 7 | 2 Guard | 1 Strike | 20 / 0 · 1 | 10 / 0 · 2 |
| 8 | 1 Strike | 1 Strike | 16 / 0 · 2 | 7 / 0 · 2 |
| 9 | 3 Burst | 1 Strike | 12 HP total | 0 HP total |

- [ ] Whistle takes the hit on turn 3. Bramble and Whistle both fall on turn 6. Puddle and Mistfin step in. Puddle cannot Guard again on turn 8.
- [ ] Wait through **CHECKING RESULT** if it appears. Photograph both **Turn 9 Knockout** results. Both show **FINAL SCORE**, **Host 12 HP** and **Guest 0 HP**. Check that **(you)** marks the host on A and the guest on B.

## 2. Rematch and lobby timing

### Rematch and reverse roles

- [ ] Press **Enter** on both results to pair again. Compare codes. B confirms first, then A. Check for a fresh turn 1 with the same teams. Both Strike twice. Follow the row for the weather **on turn 3**.

| Weather | Host | Joiner | After Guard |
|---|---|---|---|
| Sun | 3 Burst (10) | 2 Guard | Mistfin has 6 HP |
| Rain | 2 Guard | 3 Burst (12) | Bramble has 6 HP |
| Gale | 1 Strike, then 2 Guard | 4 Relay, then 3 Burst (14) | Bramble has 4 HP after turn 4 |

- [ ] After the animation, B presses **K**, then **K** to stay. B locks Strike while A waits. B presses **K**, then **Enter** to leave. B reaches the title. A sees **Link closed** with **Rival left**. Neither wins. Press **K** on A.
- [ ] Without rebooting, **B hosts** with Bramble and Puddle. **A joins** with Mistfin and Whistle. Repeat the nine turns by role. B wins 12–0. Press **T** on each result to check team selection, then **K** to return home.

### Cancel and retry

- [ ] A hosts again with **4 Bramble / 5 Puddle**. B joins with **1 Mistfin / 6 Whistle** and confirms the matching code. Reselect the teams because the picker remembers each previous lead. A presses **K** instead of confirming. A returns home and B sees **Rival left**. Press **Enter** on B to retry with the same team. Rehost on A. Compare, confirm, then both Strike. Check the first row of the duel table.

### Test the 60-second cutoff

Return home between runs. From battle use **K**, then **Enter** on one board and **K** on the other's error screen. After a failed pairing, use **K** on both error screens except for the retry below. Use the original teams. Film both screens and the stopwatch together if possible.

1. Prepare both boards at reserve selection. **Start timing when the first board opens its lobby** by confirming its reserve. Expect **On air** for host or **Listening** for joiner. Each has 60 seconds to see both confirmations. The earlier clock sets the cutoff.
2. For the first three rows, confirm the other reserve at **50 s**. Compare codes. The earlier board confirms immediately. The later one waits as shown. Displaying codes does not restart the clock.
3. **Reverse confirmation order for the last row.** Open the second lobby at **53.5 s**. Compare codes. The later opener confirms first. The earlier opener presses **Enter** as close to 60 s as possible while the code prompt is still visible.
4. Run each row twice, first opening A's host lobby early, then B's join lobby early. Record actual press and start or close times. Only press **Enter** while the prompt is visible. On the error screen it starts a retry.

| Second confirmation | Expected outcome | A early | B early |
|---|---|---|---|
| About 55 s | Both start. Both Strike once and compare HP. | ☐ | ☐ |
| Aim for 59–60 s | Both start and can play, or both close. | ☐ | ☐ |
| Withhold until both close | Around 60 s the earlier board reports **Lobby timed out**. The other should see **Rival left**. | ☐ | ☐ |
| Earlier opener last at 59–60 s | Both start and can play, or both close. | ☐ | ☐ |

- [ ] **Fail if only one starts or either move menu flashes on a failed pairing.** On each successful start, both players Strike and verify 16 active HP on the host and 15 on the joiner. If both confirmations arrived in time, **Syncing battle...** can finish after 60 s. A stall here should warn at 4 s and close at 20 s.
- [ ] After each withheld run, press **Enter** on the later board at about 62 s once closed. It must retry into a lobby. Retry the earlier one too, compare codes, confirm and verify turn 1.

## 3. Recovery and saves

### Interrupt the radio

- [ ] Start a fresh match with A hosting. Before either player locks, highlight **Relay** on A by pressing **4 only**. Move B out of range while keeping it running. After about **4 s** of silence check **Link interrupted**. Tap and release **Enter** on A during the warning. Bring B back before **20 s**. The same turn should return with Relay still highlighted and no move locked. Both press **1**, then **Enter** and check one resolution. If contact never breaks, mark this test skipped.
- [ ] Optional timing test on a repeat of turn 9. Break contact as soon as both last moves lock. Restore it after 6 s and check that the final turn resolves once. Repeat with a break longer than 20 s. Photograph both screens. A finished board shows **FINAL SCORE** even if its rival lost contact. Compare both scores by role. Replay if either score is missing or they differ. Record a missed timing window if both had already finished.
- [ ] In a linked duel, press **I** on A to open its roster. Leave it open. Switch B off between turns without leaving in the game. Check that USB is not keeping B on. A should show **Link interrupted** over the roster around **4 s**, then **Link closed** with **Link lost** around **20 s** from last contact. Neither player wins.
- [ ] Restart B. Press **Enter** on A to retry. B reselects Join battle and its team. Compare and confirm, then check a fresh turn 1 and one exchange. Leave cleanly. Both title screens should still show the original **Continue** or **New story**.

### Check persistence

**Stop on any save warning**, including **OLDER** or **1 COPY**. Photograph it and back out with **K** where offered. Never confirm a repair, replacement or unsaved exit. **New story** alone does not prove the board is empty.

- [ ] **Existing adventure.** After a restart use **Continue**. Compare the landmark, lead, collection, levels and XP with the owner's saved progress. Press **T** and highlight creatures without confirming a new lead. Stop here on this board.

## 4. The Dawn Chorus

Use one **known empty** test board or a fresh browser slot with saving enabled. Skip this section on the owner’s adventure. Stop on any save warning. For a browser restart, close and reopen the same file in the same profile. **Numbers highlight. Enter confirms.** Release each key and wait for animations to finish.

### Catch a partner and reload

- [ ] Press **I** at the title. Check **0.4.0** and press **K** to return. Select **1 New story**, then **4 Bramble**. This creates a save. Open **M Map**. Expect **0/8** signals. **6 Fly to flag** should be locked. Press **K** to return.
- [ ] On the Cardputer, hold the printed **.** key until the tower stops you after seven steps. In the browser, tap **S** seven times across the bridge. Check that the ranger’s face stays visible behind the flashing relay mast. Another **S** should stop at the tower. Tap **W** seven times to return to camp.
- [ ] Tap **D** twice. Expect Sunchime. Highlight **3 Burst** with empty charge and verify the hint explains the cost. Use **1 Strike** three times to reach 5/20 HP. **4 Catch** should highlight at 100%. Press **K**. Check **Enter Flee** and **K Stay** replace the moves. Press **K** again to stay. Confirm Catch for +8 XP and Bramble level 2. Press **T** to verify 22 HP and two creatures caught.
- [ ] Choose **2 Sunchime** as lead. Press **P** on the trail. Wait for **Progress saved.** Photograph the location. Use **K**, then **4 Save & exit**. At the title, power cycle, choose **1 Continue** and verify the location and Sunchime lead. Press **T**, then **4 without Enter**. Expect 2/6 caught and Bramble at level 2 with 0/11 XP. Confirm to put Bramble back in front.

### Win the first signal

- [ ] Select **M**, **2 Sun coil**, **Enter**. Tap **A A S** to reach Pico. Press **Enter** to see **Duel 1 / 9**. Leave Assist off. Press **Enter** and play **1 1 3 1 1 3 1 1**, confirming each move. Expect **Signal found**, +8 XP each and Sunchime level 2. Press **Enter** to return to the trail.
- [ ] Open **M** and confirm the map still highlights **Sun coil**. Choose **5** to fly to camp and **M**, then **6** to return to Pico. Expect **Practice**. Win again with the same moves. Confirm no XP and **1/8** signals on the map.

### Tune the signal boxes

- [ ] On the map select **2 Sun coil**. Follow the gold arrow and press **Enter** at **Tune**. Flip one lamp. Check that its immediate neighbors flip too. Press **K** and reopen to check the reset. Repeat the pair **I Hint** and **Enter** until **Tuned!** appears. Inspect it again to check the upgrade stays active.
- [ ] Repeat for **3 Lake lens** and **4 Gale cell**. On a fresh Lake puzzle flip **2** then **3**. Press **I** and expect **5** to be highlighted. Confirm to finish. Check that Sun has four lamps, Lake five and Gale six. Open **J**, then **4** and check **Tinker** is complete. Press **Enter** to return.
- [ ] Fly to camp with **M**, then **5**. Tap **A** 17 times across the bridge, then **W** once into the teal reeds. Press **Enter** if needed. Expect a new lake species and one charge. Weaken it with Strike, Guard every third turn and Catch at 100%. Return to the trail and press **Enter** in the same patch to check that the other lake species appears. Flee with **K**, then **Enter**.

### Restore the tower

- [ ] Track **1 Story** on the map. Find Nell and press **Enter**. Press **T** to change reserve. Start with Assist off and verify the Gale cell gives one charge. Play Relay until a partner falls, then alternate Guard and Strike to lose. Check that the signal count holds. Press **Enter** to retry with the same reserve.
- [ ] Toggle **I Assist** before starting. Check the tip refers to **Foe**. Compare the forecast with each move. Expect two charges and 14 HP for each opponent. Win and verify **2/8** signals and up to +9 XP per owned partner. Follow the arrow to Beck, June, Aero, Mica, Rue and Otis. Check the count after each win. Assist is available at every stop.
- [ ] At **8/8** signals, find Dawn west of the tower. Win and check **On air!** Press **Enter** for the finale and again to keep exploring. Save and exit, restart and continue. Check **ON AIR** on the map, all three upgrades and the same team. In the journal choose **6**, then **Enter** to replay the ending. Press **Enter** to return.
- [ ] Return to the tower with **M**, then **6**. Check that **I** cannot enable Assist on the **Encore** preview, then start the duel. Expect 20 HP for each foe and one starting charge from the Gale cell. Win once for up to +10 XP per owned partner. Check streak and record **1** on the prize screen. A win on HP should also show both HP totals. Check the counters again on the next preview. Press **Enter** to return to the trail and again to open the next preview. Back out with **K** and verify the streak holds. Start another duel, then quit with **K**, **Enter**. Restart and check journal page **6** for streak **0**, best **1**.

## Bench record

Date __________  Players __________________  A build / install __________  B build / install __________

Mark **Pass**, **Fail** or **Skipped** for each check. For a failure save both screens, roles, last keys, time or turn, expected and actual behavior, and how often it repeats. Attach available serial logs with initialization errors, receive drops and delivery failures. Flag deliberate outages.

| Check | Result | Evidence or reason skipped |
|---|---|---|
| Boot, controls and CPU | | |
| Both duel directions and rematch | | |
| Cancel, leave and retry | | |
| Eight timed pairings | | |
| Short interruption and recovery | | |
| Power loss and retry | | |
| Existing save | | |
| Tower, catch and save | | |
| Pico, flag travel and practice | | |
| Three boxes and upgrades | | |
| Reserve, retry and Assist | | |
| Eight signals, Dawn and replay | | |
| Encore streak and saved record | | |
