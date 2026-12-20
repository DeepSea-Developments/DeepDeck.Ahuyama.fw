# Ahuyama verification - Phoenix 0.7.0 RC2

Original ESP32 with the embedded Svelte editor. Use the BIN checksum from manifest.json to identify the exact build.

## Next hands-on checks for the current RC2 branch

The two-host test passed five automated round trips with Windows and a phone. The owner also confirmed switching in both directions and the saved device names. The on-device naming test preserved both names across a restart. Keep these pairings for the remaining checks.

1. **Settings and browser approval** (10, 14). Hold both knobs. Lighting should be first. Turn the left knob counterclockwise one click. Edit code should be last, with the key icon. Press it and verify the six-digit code on the OLED. In a fresh browser use it once, check that access works, then test remembering the browser and signing out. Confirm the Wi-Fi QR shortcut still works. Browser-initiated requests are future work in [#106](https://github.com/DeepSea-Developments/DeepDeck.Ahuyama.fw/issues/106).
2. **Physical controls, light and screen** (02–04, 10, 15–17). Check both knob directions, push actions, gestures, saved brightness, dim and wake, menu timeout, legibility and Berlin. Use Test controls for input isolation. Automated input reports do not measure mechanical behavior.
3. **Saved hosts and late wake** (13). Leave the target offline beyond 25 seconds and wake it. Confirm a known harmless key goes only to the selected device. Repeat after reboot. See [switching checks](tests/bluetooth-switch.md).
4. **Real typing** (05–09). Use a spare layer and blank editor. Check repeated letters, cancellation, Tap Dance, Mod-Tap and Leader Key, including modifier release.
5. **Networks and upgrade** (01, 11, 12, 14). Try phone setup, saved network fallback and local name lookup. Verify backup and restore on a spare board, including upgrade from a stock layout. Keep destructive recovery and last-pairing removal off the daily-use deck.

## Checks to perform by hand

Start by downloading a full backup in **Device**. Use a spare layer and a blank document for input tests. Stop **Test controls** before checking normal keyboard output. For the two-device checks, keep the current network and original host saved.

| Check | What to try | Expected result |
| --- | --- | --- |
| 01 · Layout | Switch Home → Keymap → Lighting. Alternate Solid and Rainbow, then try a narrow phone screen. | The board stays anchored, effect choices stay under the pointer and no control runs off the side. |
| 02 · Display | Choose the 14-digit layer and enlarge the OLED in the editor. Compare the physical panel in its normal view. | Status is yellow. The whole title and all four label rows are blue. Check the lowest row and letters with tails. |
| 03 · Knobs | In Keymap select each knob, check its five icons and use Device → Test controls to turn, press, double press and hold each knob. | The correct side and motion appear once per action. Test mode sends nothing to the computer. |
| 04 · Sensor | Select the sensor on the diagram. With Test controls active, try Up, Down, Left, Right, Near and Far separately. Lift your hand between strokes. | The physical sensor reports the intended direction. Note misses, reversed movements or unwanted repeats. |
| 05 · Text | On a spare key, assign a macro containing Coffee, a short pause and bookkeeper. Focus a blank local document with a US English layout and Caps Lock off. Press once. | Both words arrive exactly, with doubled letters and one pause. Preview alone types nothing. Avoid confidential text. |
| 06 · Cancel | Use a longer harmless paragraph. Press another deck key during playback. Start again and change layers during a pause. | Playback stops. No modifiers stay down and the remaining text never resumes. |
| 07 · Tap Dance | On a spare key assign A, B and C to one, two and three taps. Try slow and fast groups around the configured timeout. | Each completed group produces exactly one intended result. |
| 08 · Mod-Tap | Try Space on tap and Shift on hold. Then try Escape and Control. Hold another modifier while testing. | Quick taps and holds behave differently. Releasing one modifier leaves other held modifiers active. |
| 09 · Leader Key | Assign a spare trigger and two positions. Try the correct path, a wrong position, a pause and a layer switch. | The OLED guides the sequence. Only a complete valid path produces the action. |
| 10 · Settings | Hold both knobs. Turn and press the left to browse and select. Turn and press the right to page and go back. Open Device info. Wait one minute in a menu. | Controls do not type while navigating. No pending action is accepted on timeout. Normal controls resume afterward. |
| 11 · Second Wi-Fi | With a second 2.4 GHz network you control, use Device → Manage networks → Test & connect. Follow the deck to its new IP. Restart and return to the first network. | Only verified networks are saved. Bluetooth and mappings survive. A bad password returns to the previous network. |
| 12 · Local address | On the same LAN, open the displayed .local address on a phone and a computer. Also try the numeric IP. | Both should open the deck. If only the IP works, record the OS, browser and router. |
| 13 · Second Bluetooth host | Open Bluetooth → Pair new. Pair another device, switch back and forth, then restart. If desired, forget only the new test device and pair it again. | Only the selected device receives input. The original host, Wi-Fi and profiles remain available. |
| 14 · Setup hotspot | Start Wi-Fi setup, scan the OLED with a phone and request an Edit code. Try both the phone prompt and the manual IP. Stop setup. | The QR joins the hotspot. No saved names appear until approval. The previous network reconnects. |
| 15 · OLED | Turn both knobs at different speeds in OLED brightness. Cancel, then save a different value. Try the compact view and a layer icon. Restart after saving a monochrome PNG. | The level changes independently of the LEDs. The title stays blue, the icon follows the layer, and the logo fits. Restore built-in artwork afterward. |
| 16 · LED idle | Enable a highlight, set dim earlier than off, and wait. Try a key, a knob and a gesture separately. | The pressed key fades back to the effect. Idle changes leave the saved brightness intact. Each first action wakes the lights and still runs. |
| 17 · Volume and shortcuts | On a spare profile with factory defaults compare the Chrome and Media left knobs. Assign one macro to each knob, move the layer, then repeat. | Clockwise increases volume on both defaults. Both custom assignments survive the move. Pre-existing profiles keep their saved directions. |

## Menu preview checks

Run `python3 tests/menu_preview.py` with GCC on Linux to exercise the list renderer with the bundled u8g2 display library. Pass an output JSON path to export the 128 by 64 frame buffers. The list views use the production renderer. Single-value previews simulate feedback screens.

On the physical panel check that the yellow header fits, the blue rows remain legible, and the checkmark stays on the saved value when the highlight moves. From Settings, select Lighting, then Brightness. Press the right knob twice and verify that each level returns to its previous row. Repeat with Display and Screen timeout. The Bluetooth and Wi-Fi flows still require a separate hardware test.

| Check | Expected behavior |
| --- | --- |
| Effect preview | With a blank text editor focused, browse Lighting → Effect. Pause on Ripple for five seconds. Tap opposite corners and check the wave starts on the pressed key. Try Reactive, Pulsating and repeated taps on Heatmap. No text or shortcuts should reach the host. Back out without selecting and verify the previous effect returns. |
| Two-knob color | In Ripple, open Color → Custom color → Hue & saturation. Without pressing keys, turn left through the hue wrap and right from white to vivid. Both status LEDs should match each other and the dot should move horizontally then vertically. Tap a key to check the wave. Cancel to restore the original color. Save a new color and verify it after reboot. Leave the picker idle for 60 seconds and confirm the status LEDs return to normal. |
| Custom RGB | Open Color → Custom color → RGB. Change red, cancel the draft and switch to Hue & saturation. Check that the original color is still selected. Return to RGB, change all three channels and select Save color. Verify that the presets remain accessible from Color. |
| Effect tuning | Select Ripple. Compare low and high speed, pick a color and cancel a brightness change. Switch to Rainbow, change saturation and return to Ripple. Verify each effect retains its saved settings after reboot. Check that a preview left idle for 60 seconds reverts. |
| Palette and idle | On a spare layer, edit a mapped key in Key colors. Verify other keys stay unchanged and Use layer restores the fallback. Check highlight color and fade, idle dim, off and wake. Restore the starting settings. |
| LED brightness | Save 90% and then 100%. Each shows the saved percentage for about one second and returns to Lighting with Brightness highlighted. Reopening starts on the saved value. |
| OLED brightness | Save 90%, then preview another value and cancel with the right knob. Only the save gets a confirmation. The saved value returns after cancel. |
| Dancing Berlin | Watch three loops. Check the ear tips, alternating paws, curled tail and bottom edge on the two-color panel. |
| Disconnect BLE | Start from a paired host. Disconnect from Bluetooth and check for 30 seconds without pressing keys. Reconnect explicitly and repeat using the active host submenu. Confirm a normal song or volume binding still works. |
| Forget | Only with a disposable pairing, forget the last host. No reconnect churn should occur, even after reboot. Remove the stale entry from the host before starting Pair new. Test on a second host separately. |
| Battery | On the USB-only deck verify that a fresh service discovery shows HID without Battery Service. Distinguish stale Windows UI from a live service. |

### RC2 engineering evidence

The companion service now describes the device on USB-only boards. The five companion attributes and HID descriptor positions stay in place because changing the report handles stopped input on a previously paired Windows PC during development.

- Host tests passed for LED 90% and 100%, OLED 90%, timed confirmation, cancellation, storage failure, explicit pause, reconnect, removal and timeout. These simulate controls and storage.
- The ESP32 diagnostic build remained paused for 20 samples over at least 12 seconds. Explicit reconnect restored the same host and saved host count. A Windows Raw Input receiver verified all 32 injected actions and a held key across a knob turn before and after the pause. These inputs cross the real BLE radio but bypass physical switches.
- A Windows uncached service query returned one HID service and no battery service. Windows retained the previous battery entry in its cached list. Check the actual Settings display separately.
- The real pairing was preserved. Forgetting the last host, rebooting after removal and pairing from a clean host remain manual checks. Confirm the animation and brightness readability on the physical display.

## Historical RC1 engineering results

These checks used an already provisioned dual-slot ESP32 with a 1,536,000-byte application slot. The board previously ran Academy on a legacy partition layout. This is not evidence of migration directly from stock v0.5.4.

| Check | Result |
| --- | --- |
| Build | ESP-IDF 5.1.1 owner and isolated fixture images passed descriptor, digest, embedded editor, command marker and smaller-slot checks. The owner build has no fixture or Academy command interface. |
| Software | Host tests passed with the ESP-IDF cJSON parser and sanitizers. Seven measured modules had 96.04 to 100 percent line coverage. This is selective coverage. Eight browser suites, type checks, QR decoding and the packaged editor build passed. The editor accepted the matching versions and rejected the previous beta. |
| USB report loop | The fixture compared 68 keyboard reports in each of five conditions. All 340 matched, including expected releases and holding a key across a clockwise turn. This test bypasses Bluetooth and physical actuation. |
| Peripheral failures | Repeated the report suite with display, gesture sensor and simultaneous I2C failures, then cleared the faults and repeated. Separately booted with all three fault masks and with none. All four boots reached the ready, hotspot and HTTP server markers. After clearing each mask the sensor failure counter stabilized and the settings menu responded. |
| Recovery | Verified an encrypted full flash backup before writing. After the diagnostic runs, the settings partition was byte-identical. Reinstalled the prior Academy application, verified its checksum and received its training-mode handshake. |
| Normal firmware | Flashed only the owner application. The image matched flash on write and again after boot. Settings were still byte-identical. Bootloader, partition table, OTA selectors, alternate application and adjacent web storage matched the pre-test snapshot. Both first boot and deliberate reboot reported 0.7.0-rc1, setup AP and HTTP server startup. This board had no configured LAN. These markers alone do not verify a wireless client connection. |
| Archive safeguards | Rejected the fixture, previous Academy application, corrupt digest, wrong version, wrong chip, oversized application, altered embedded page and a fixture marker injected into the normal image. |
| Open checks | Run the manual rows above on the normal image. Real wireless delivery, phone setup, visual behavior, detents, other layouts and operating systems, stock upgrades and extended daily use still require RC1 evidence. |

## Historical beta 2 results

The following results describe beta builds only. They are included for regression planning.

The earlier three-batch run used a normal application with SHA-256 `71b10fa2514531b411eec3ff36ba390c331d04a978d46b0226247a5229cea7ef`. The local editor gzip has SHA-256 `b4b8f4e56922eccc3a691b3938cf734d84bcb170271fed83065b1b5a7cedcdd1`. Build metadata may change an image hash across environments.

The results below cover beta 2 unless a row specifies an earlier run. The results combine simulated browser responses, production code compiled for a host computer and tests on one physical ESP32. A USB fixture injects specific events without requiring a person to press the keys. Those tests cannot establish the mechanical feel, actual hand tracking or the panel’s color boundary.

| Check | Method | Result |
| --- | --- | --- |
| Layout and OLED | Chrome at nine widths from 320 to 1366 px. Compared the board’s bounding box across Home, Keymap, gestures and knobs. Compared the board and effect grid across Solid and Rainbow. | Pass. All 14 digits and a 12-key chord fit. The enlarged preview has 16 labels. Firmware draw coordinates keep the title below the divider. |
| Offline editor | Type check, production build and eight browser suites on Windows and Linux with simulated API responses. | Pass. Editor, macros, layers, history, waves, advanced actions, display and energy. One 86,973-byte gzip document including dependencies. |
| Real browser and deck | Open the board’s own editor, enlarge the OLED, open advanced actions, select both knobs and the sensor, inspect connected Wi-Fi settings and download a profile. | Pass. Chrome downloaded exactly the bytes returned by the board. A three-step paragraph, delay and text sequence survived saving and reloading. |
| Macro capacity | Fill the free space on the ESP32 with repeated text, tabs and newlines. Read back, shrink, delete and check pre-existing IDs. | Pass. Filled all 2,048 program bytes, including 62 bytes already used on the deck. The new program used 1,986 bytes including its header. Stale and malformed updates were rejected. |
| Windows Bluetooth | On a dedicated foreground Raw Input receiver, trigger fixed USB test cases through the ESP32 and its real Bluetooth radio. | Pass. 32 actions, one key held through a knob action, eight press/release events for book and zero events after cancelling a delayed sample. These were synthetic triggers. |
| Input processing | Run production key scan and queue tests on the host. Use the ESP32 diagnostic loop for 16 matrix positions, ten knob actions and six gestures. | Pass. 68 full keyboard reports, first-action OLED wake, capture mask and held-key test. The loop bypasses Bluetooth. |
| Advanced actions | Run scanner, storage and timing tests with sanitizers and the ESP-IDF JSON parser. On the board create, read, edit and remove a definition in each family. | Pass. Tap Dance, Mod-Tap and Leader Key. Legacy API views, interruption, held modifiers and stale saves were checked on the host. |
| Gestures | Inject simple and compound strokes while Test controls is active on the board. | Pass. Six directions, matching, timeout, wrong return, cooldown and exit. This exercises recognition logic after the sensor. |
| Wi-Fi recovery | While connected, scan nearby networks and try a nonexistent test network. Compare the signed-in session, saved list and downloaded profile. | Pass. The deck rejected the new network and returned to the original one in 7.1 seconds. The session, saved list and exact profile survived. |
| Unattended Wi-Fi recovery | Drop the first DHCP notification, then boot again with six simulated connection failures. Use serial events to measure recovery. | Pass. The deck retried after the missed lease. Six failures opened setup at 35.7 seconds. It resumed station mode at 95.7 seconds and rejoined without user input. Profile and saved network survived. |
| Local name | Check discovery on the same network using multicast and direct mDNS address queries, then try Windows name resolution. | Partial. The first multicast check after a rename timed out. After waiting for the announced name, both a temporary hostname and the restored original returned the correct address to both queries. Windows could not resolve the name through the default resolver. Use the IP shown on the OLED. |
| Bluetooth menu | On the board, enter and leave settings. Disconnect and select the same saved peer using the diagnostic interface. Simulate multiple peers, stale targets, removal and timeout on the host. | Pass with one physical host. Reconnection took 0.25 seconds. No real bonds removed. |
| Profile integrity | Read the migrated profile, preview valid v1, v2, v3 and v4 files and reject damaged checksums. Reboot with one 1,320-character program and three new definitions. | Pass. Exact v4 data survived reboot. Restored the original mappings and settings after the test. |
| Knobs and keyboard | Feed both encoder maps through the production dispatcher. Simulate moving a layer, changing a macro and repeating turns. Test BLE boot keyboard and normal reports. | Pass. Ten knob bindings sent the expected shortcuts and releases. The host test also checked boot-mode rollover. The Windows run used regular BLE reports. |
| Setup portal | Decode the exact 64-pixel QR grid in software. Use the spare Wi-Fi adapter to join the physical deck. Check DNS A and AAAA responses, probe redirects, the setup page, locked networks, approval and Stop. | Pass. The page matched the built gzip. The deck rejoined the saved network and the PC returned to its original route. No physical phone scan or automatic popup test. |
| Mobile setup headers | On the physical hotspot send iPhone-style (550 bytes) and Android-style (662 bytes) probes. Fetch setup and status with 1,748 bytes of headers. Include unrelated cookies before a valid or invalid approval. | Pass. Both probes redirected to the numeric address, the page matched the editor gzip and only a valid approval unlocked settings. This used simulated requests over the spare adapter. Actual phone prompts still need confirmation. |
| OLED settings | Check malformed inputs, stale edits and RAM-only previews. Save compact mode, four icons, 55% contrast and a temporary 1 KiB startup bitmap. Reboot and read the settings and image back. | Pass. Restored the original artwork and settings. The first reboot exceeded the test client’s connection timeout. The deck came back without a crash. Repeat runs connected in 8.0 and 7.8 seconds. |
| LED output | Read the ESP32 LED transmission buffer after setting a blue effect to 40%, dim to 20%, and then switch off. Inject a key press and check the fade. Repeat in Off mode. | Pass. All 16 outputs changed from 40% to 8% to zero. One key highlighted on wake and returned to the base color. Off stayed dark. These are digital output checks. Power consumption remains unmeasured. |
| Release checks | Build separate ESP-IDF 5.1.1 images. Check the checksum, single embedded editor, partition capacity and absence of diagnostic commands in the normal app. | Pass. The mobile setup fix uses 1,482,480 of 2,097,152 bytes in the normal image (SHA-256 `b50f5f3f22c89d391cec5e2c93428b805ae339145787de75fecad56634db9793`). The diagnostic build is for isolated testing only. |

Use the [build and host instructions](BETA2.md), [browser checks](web-ahuyama/README.md) and [network procedure](tests/networks.md) to repeat the checks. The hardware run used a local Windows Raw Input receiver with foreground and modifier guards. The portable [USB loop test](tests/board.py) uses an isolated queue. Never run keyboard output tests in a shell or a live document.

## Why macro storage works this way

| Implementation | Model | Implication for Ahuyama |
| --- | --- | --- |
| [QMK dynamic recording](https://docs.qmk.fm/features/dynamic_macros) | Two recordings share a configurable RAM buffer, with a default of 128 keypresses. | Shared capacity works well for unequal recording lengths. The deck also needs persistence. |
| [QMK dynamic keymap](https://github.com/qmk/qmk_firmware/blob/master/quantum/dynamic_keymap.c) and [EEPROM storage](https://github.com/qmk/qmk_firmware/blob/master/quantum/nvm/eeprom/nvm_dynamic_keymap.c) | A configured number of macro IDs addresses variable-length data in a bounded region. | Keep stable IDs so editing one sequence cannot move another control’s assignment. |
| [ZMK macros](https://zmk.dev/docs/keymaps/behaviors/macros) | Actions can tap, press, release or wait. Queue capacity constrains execution. | Process one tap and release at a time, with a deadline for a stalled queue. |
| Ahuyama | Up to 40 named macros. Existing held chords retain their own 12-key representation. All sequences share 2,048 bytes. | Each text step uses three header bytes plus one per US ASCII character. An otherwise empty pool can hold one 2,045-character snippet. A sequence can have 32 steps. |

A chord holds keys together. **Text** types repeated letters separately. A sequence can mix text with key taps and pauses. Use the full v4 profile when transferring text or advanced actions. The existing single-layer interchange format only carries chord definitions. Snippets are stored as plain text in the profile. Keep secrets out of macros.
