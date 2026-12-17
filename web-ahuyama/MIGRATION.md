# Ahuyama editor migration checklist

This tracks [DeepDeck.Web #20][20] against the [classic editor](https://github.com/DeepSea-Developments/DeepDeck.Web/tree/5d7caf6c0a53d66f8a5f972ab6e4fb06cefbd3a8). Test target is the original ESP32 Ahuyama on Phoenix beta 2. The normal image reports `0.6.2-b2`. The temporary USB fixture reports `0.6.2-b2T`. Both embed the same offline Svelte page.

The three editor URLs share one copy of the app. The classic bundle was removed in [60ffdd3](https://github.com/DeepSea-Developments/DeepDeck.Ahuyama.fw/commit/60ffdd3). There is no in-page fallback. Before downgrading, verify profile compatibility and keep a backup for the target version. See [storage and build notes](../BETA2.md).

## Workflow coverage

The table distinguishes browser tests with simulated API responses from tests using a USB-connected ESP32. Some board checks use synthetic input. They do not establish physical sensor accuracy.

| Classic workflow | Ahuyama equivalent | Coverage and open work |
| --- | --- | --- |
| Unlock, remember a browser, sign out | Enter the one-time code. Revoke the current browser by signing out, or all browsers in the deck menu. | Temporary and remembered sessions and private access checks on hardware. Manual code entry from the physical OLED still needs a visual check. [Firmware #74](https://github.com/DeepSea-Developments/DeepDeck.Ahuyama.fw/issues/74) |
| Network setup and status | Device shows the signal, IP and local name. Scan and manage up to four networks while connected. The OLED setup hotspot remains a recovery option. | Six failed attempts on hardware returned to the prior network with the same profile and session. A second real router still needs testing. [Firmware #75](https://github.com/DeepSea-Developments/DeepDeck.Ahuyama.fw/issues/75) |
| Overview and layers | Home previews all 16 keys and two knobs. Manage layers handles blank, duplicate, rename, order, enable and delete. Switch on deck changes the active layer. | Board edits, selection and reboot. Simulated capacity, final enabled layer and failed save. [Web #15][15] and [#18][18] |
| Labels, colors, keyboard shortcuts and both knobs | Click the sensor or either knob for icon controls. Keymap includes five actions per knob, six gestures, mouse actions, lighting controls and a change review. | Browser tests and board save, readback and reboot. Physical knob direction and host-specific mouse behavior need checking. [Web #16][16] |
| Macro slots | Macros edits held chords and sequences of text, taps and delays. The sequence pool is shared. Keymap shows full chords and sequence summaries. | First and last removal, retry, reorder, empty save, preserving IDs and mapping a macro to a key and knob. A real ESP32 saved 2,045 characters. Windows received repeated letters over Bluetooth. See [firmware #104](https://github.com/DeepSea-Developments/DeepDeck.Ahuyama.fw/issues/104). [Web #14][14] |
| Gesture assignments and display wake | Keymap keeps per-layer assignments. Device configures Simple or Compound mode, sensitivity, prompt, timing, proximity wake and display timeout. | Synthetic sensor samples, test events and failure recovery. Physical wave timing and screen readability need human verification. [Web #17][17] |
| Live lighting | Home brightness and Lighting effects preview automatically and save after a pause. Local shortcuts save after a burst. | Browser retry and ordering checks, board RGB transmit buffer and save counts. Actual emitted colors need visual verification. [Web #13][13] |
| Download, preview, restore, undo and reset | Device reads v1 through v4 profiles and writes v4 backups. Reset mappings requires confirmation. Optional browser snapshots and single-layer transfer extend the classic workflow. | Board round trips, rejection of damaged data, undo and restored profile bytes. Stale writes are rejected. No automatic draft merge or complete cross-browser diff. [Web #12][12], [#19][19] and [#21][21] |
| Control diagnostics and storage | Device shows a 32-input grid, ordered gesture events, memory, restart and storage status. | USB fixture, forced peripheral failures and automatic test expiry. Windows Raw Input received and released all 32 USB-triggered actions over Bluetooth and a key held during knob rotation. Physical control actuation remains open. [Firmware #73](https://github.com/DeepSea-Developments/DeepDeck.Ahuyama.fw/issues/73) |
| Advanced actions | Tap Dance, Mod-Tap and Leader Key are under Keymap → Advanced actions. Compatible legacy definitions migrate into v4. | Host scanner and API checks plus hardware save and reboot. Physical timing and modifier interactions need hands-on checks. |
| OLED and Bluetooth | Enlarge the diagram display. Hold both knobs to browse settings, view device info or manage Bluetooth. | One saved peer reconnected. Confirm the color boundary and switching with a second host using the [test matrices](../TEST-MATRIX.md). |

The classic firmware update placeholder has no supported upload API. The embedded app makes no external asset requests. The layout checks run in desktop Chromium with viewports from 320 to 1366 pixels. Testing real phones, interaction with assistive technology and a router with no internet uplink remains open.

## Repeat the checks

Run the [browser suites](README.md#test), [host suite and both image checks](../BETA2.md). Use `tests/board.py` only with the temporary fixture. Keep credentials, downloaded profiles, local captures and fixture images out of source control.

The December 17, 2026 beta candidate embeds 80,288 bytes of gzip data against a 98,304-byte editor limit. The local normal app measures 1,466,704 bytes in a 2,097,152-byte partition. Exact firmware sizes can vary with the toolchain and build metadata. The [automated workflow](../.github/workflows/quality.yml) checks both limits and verifies the fixture markers are absent from the normal image.

[12]: https://github.com/DeepSea-Developments/DeepDeck.Web/issues/12
[13]: https://github.com/DeepSea-Developments/DeepDeck.Web/issues/13
[14]: https://github.com/DeepSea-Developments/DeepDeck.Web/issues/14
[15]: https://github.com/DeepSea-Developments/DeepDeck.Web/issues/15
[16]: https://github.com/DeepSea-Developments/DeepDeck.Web/issues/16
[17]: https://github.com/DeepSea-Developments/DeepDeck.Web/issues/17
[18]: https://github.com/DeepSea-Developments/DeepDeck.Web/issues/18
[19]: https://github.com/DeepSea-Developments/DeepDeck.Web/issues/19
[20]: https://github.com/DeepSea-Developments/DeepDeck.Web/issues/20
[21]: https://github.com/DeepSea-Developments/DeepDeck.Web/issues/21
