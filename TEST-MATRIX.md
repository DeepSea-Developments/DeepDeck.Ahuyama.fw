# Ahuyama verification · Phoenix beta 2

December 17, 2026 · Original ESP32 · Svelte editor · 128 × 64 yellow and blue OLED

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

## Checks performed during development

The results combine simulated browser responses, production code compiled for a host computer and tests on one physical ESP32. A USB fixture injects specific events without requiring a person to press the keys. Those tests cannot establish the mechanical feel, actual hand tracking or the panel’s color boundary.

| Check | Method | Result |
| --- | --- | --- |
| Layout and OLED | Chrome at nine widths from 320 to 1366 px. Compared the board’s bounding box across Home, Keymap, gestures and knobs. Compared the board and effect grid across Solid and Rainbow. | Pass. All 14 digits and a 12-key chord fit. The enlarged preview has 16 labels. Firmware draw coordinates keep the title below the divider. |
| Offline editor | Type check, production build and six browser suites on Windows and Linux with simulated API responses. | Pass. Editor, macros, layers, history, waves and advanced actions. One 80,288-byte gzip document including dependencies. |
| Real browser and deck | Open the board’s own editor, enlarge the OLED, open advanced actions, select both knobs and the sensor, inspect connected Wi-Fi settings and download a profile. | Pass. Chrome downloaded exactly the bytes returned by the board. A three-step paragraph, delay and text sequence survived saving and reloading. |
| Macro capacity | Save a 2,045-character sample on the ESP32 with repeats, tabs and newlines. Read back, shrink, delete and check pre-existing IDs. | Pass. Filled all 2,048 program bytes. Stale and malformed updates were rejected. |
| Windows Bluetooth | On a dedicated foreground Raw Input receiver, trigger fixed USB test cases through the ESP32 and its real Bluetooth radio. | Pass. 32 actions, one key held through a knob action, eight press/release events for book and zero events after cancelling a delayed sample. These were synthetic triggers. |
| Input processing | Run production key scan and queue tests on the host. Use the ESP32 diagnostic loop for 16 matrix positions, ten knob actions and six gestures. | Pass. 68 full keyboard reports, first-action OLED wake, capture mask and held-key test. The loop bypasses Bluetooth. |
| Advanced actions | Run scanner, storage and timing tests with sanitizers and the ESP-IDF JSON parser. On the board create, read, edit and remove a definition in each family. | Pass. Tap Dance, Mod-Tap and Leader Key. Legacy API views, interruption, held modifiers and stale saves were checked on the host. |
| Gestures | Inject simple and compound strokes while Test controls is active on the board. | Pass. Six directions, matching, timeout, wrong return, cooldown and exit. This exercises recognition logic after the sensor. |
| Wi-Fi recovery | While connected, scan nearby networks and try a nonexistent test network six times. After each attempt compare the signed-in session, saved list and downloaded profile. | Pass after the streaming fix. All six returned in 6.3–7.3 seconds. Also saved and read back a full macro after the last recovery. |
| Local name | Check discovery on the same network using multicast and direct mDNS address queries, then try Windows name resolution. | Partial. The deck returned its correct address to both queries. Windows could not resolve the name through the default resolver. Use the IP shown on the OLED. |
| Bluetooth menu | On the board, enter and leave settings. Disconnect and select the same saved peer using the diagnostic interface. Simulate multiple peers, stale targets, removal and timeout on the host. | Pass with one physical host. Reconnection measured 0.23–0.34 seconds. No real bonds removed. |
| Profile integrity | Read the migrated profile, preview valid v1, v2 and v3 files and reject damaged checksums. Reboot with one 1,320-character program and three new definitions. | Pass. Exact v3 data survived reboot. Restored the original mappings and settings after the test. |
| Release checks | Build separate ESP-IDF 5.1.1 images. Check the checksum, single embedded editor, partition capacity and absence of diagnostic commands in the normal app. | Pass. The normal app uses 1,466,704 of 2,097,152 bytes. The diagnostic build is for isolated testing only. |

Use the [build and host instructions](BETA2.md), [browser checks](web-ahuyama/README.md) and [network procedure](tests/networks.md) to repeat the checks. The hardware run used a local Windows Raw Input receiver with foreground and modifier guards. The portable [USB loop test](tests/board.py) uses an isolated queue. Never run keyboard output tests in a shell or a live document.

## Why macro storage works this way

| Implementation | Model | Implication for Ahuyama |
| --- | --- | --- |
| [QMK dynamic recording](https://docs.qmk.fm/features/dynamic_macros) | Two recordings share a configurable RAM buffer, with a default of 128 keypresses. | Shared capacity works well for unequal recording lengths. The deck also needs persistence. |
| [QMK dynamic keymap](https://github.com/qmk/qmk_firmware/blob/master/quantum/dynamic_keymap.c) and [EEPROM storage](https://github.com/qmk/qmk_firmware/blob/master/quantum/nvm/eeprom/nvm_dynamic_keymap.c) | A configured number of macro IDs addresses variable-length data in a bounded region. | Keep stable IDs so editing one sequence cannot move another control’s assignment. |
| [ZMK macros](https://zmk.dev/docs/keymaps/behaviors/macros) | Actions can tap, press, release or wait. Queue capacity constrains execution. | Process one tap and release at a time, with a deadline for a stalled queue. |
| Ahuyama | Up to 40 named macros. Existing held chords retain their own 12-key representation. All sequences share 2,048 bytes. | Each text step uses three header bytes plus one per US ASCII character. An otherwise empty pool can hold one 2,045-character snippet. A sequence can have 32 steps. |

A chord holds keys together. **Text** types repeated letters separately. A sequence can mix text with key taps and pauses. Use the full v3 profile when transferring text or advanced actions. The existing single-layer interchange format only carries chord definitions. Snippets are stored as plain text in the profile. Keep secrets out of macros.
