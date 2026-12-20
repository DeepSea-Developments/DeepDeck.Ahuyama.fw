# Phoenix 0.7.0 RC2 overnight verification

**Recommendation - keep RC2 in testing.** The single Ahuyama tested here passed the input, menu and peripheral checks. Release readiness still depends on real Wi-Fi traffic, the upgrade path and the remaining hands-on checks.

## What was tested

Run date 20 December 2026. See the [manual matrix](../TEST-MATRIX.md) and [RC2 upgrade notes](RC2.md).

- Tested source `26c10e7` on the original ESP32, using the previously provisioned dual-slot board. The normal application is 1,508,304 bytes. The smaller supported slot has 27,696 bytes left before sector rounding.
- Normal image SHA-256 `6e7b4d4ea8dd3210e523c5fe92038abef0f50c36bf63683bb81b60d181772775`.
- Temporary USB test image SHA-256 `a1a533a4f804c0bdfb73be0248ab1f2d9bdd19838f0cb6fb85e9d686c3857371`. The board tests below used this image. It adds USB controls, free memory and task measurements, and a fixed read-only HTTP client. The normal image excludes those commands.
- The 4 MiB encrypted backup was checked against flash and verified after decryption. The original application and partition map were checked before writing. No erase, unpair, profile import or factory migration was performed.

## Hardware results

| Check | Result | Scope |
|---|---|---|
| Input reports | Pass | Five sets of 68 expected reports, including releases and a held key during a knob turn. Tested normal operation, display failure, sensor failure, both failures and recovery. These 340 reports used an isolated queue. |
| Windows Bluetooth | Pass | The Windows receiver matched 32 simulated actions plus a held key and knob turn, both before and after a pause and reconnect. The repeated-letter sample produced eight events. Cancel produced zero. One repeat stopped before typing because the receiver lacked focus. The guarded retry passed. |
| Bluetooth state | Pass | Manual disconnect held for 32 seconds. Explicit resume worked. Three computer-to-phone and two phone-to-computer handoffs completed in 1.03-2.58 seconds after the initial PC selection. Both saved hosts survived Bluetooth off, reboot and turn-on. The phone reconnected. Handoffs confirm connection state, not typing on the phone. |
| USB-only battery | Pass | Uncached Windows service discovery found one keyboard service and no battery service. This does not check cached UI on other hosts. |
| Peripheral initialization | Pass | With each of three simulated fault combinations present during software restart, the HTTP server came up and the expected peripheral was reported offline. A clean restart brought both peripherals online. |
| Display and lighting | Pass | Compared menu frame buffers, checked Edit code placement and canceled both brightness dials. Exercised all effect rows, all four tap effects, both color editors and draft cancellation. A corner tap changed all 16 LED signals in Ripple. The saved profile revision stayed unchanged. Physical switch feel and visual appearance still need a person. |

## Web server under load

Only the PC's primary Wi-Fi adapter was available. The test client ran on the ESP32, opened a fresh connection to the deck's own interface for each request, and read a fixed sequence of configuration, health, protected profile and editor routes. No browser was approved and no profile contents were recorded. This puts both ends of each connection in the ESP32 memory pool.

- **Paced traffic passed.** Seven groups of four requests, 20 seconds apart, completed 28/28. Editor responses matched the packaged page. Public health remained locked. Profile reads without approval returned HTTP 403.
- **Rapid traffic failed twice.** In the instrumented repeat, 73 consecutive requests completed. The next editor request returned HTTP 200 but the client had received only 78,005 of 86,982 bytes by its read deadline. The lowest reported free heap was 788 bytes. The diagnostic client used a 4.5-second overall limit and a two-second socket timeout. This result alone cannot distinguish client timeout, local resource pressure and production server behavior.
- **Recovery passed without a reboot.** Free heap increased from 14,012 bytes immediately after failure to 29,508 bytes after 130 seconds idle. The next complete page matched in 0.156 seconds. Temporary connection overhead is a possibility. The test does not establish the cause.
- **Next check** Use an external client on the deck hotspot and again on a saved 2.4 GHz LAN. Download the editor repeatedly, compare every complete response with the packaged gzip, and measure failures and latency with and without Bluetooth traffic. Compare fresh connections with connection reuse. Do not infer a production memory leak from the loopback test alone.

## Software and delivery

- Host tests passed with GCC analysis, address and undefined-behavior sanitizers and cJSON. Covered storage failures, profile v1-v4 migration, backup and undo, 1,000 edit cycles, macros, simultaneous modifiers, advanced keys, synthetic Wi-Fi faults, Bluetooth state and LED animation. Line coverage was 93.77% for the lighting menu, 96.04% for the profile store and 100% for six other measured files. These are selected files.
- Eight browser suites passed with simulated device responses. Type checks had zero warnings or errors. The OLED renderer checked 2,255 frames. The setup QR decoded after installing the missing test dependencies in an isolated environment.
- A separate firmware rebuild matched the original application exactly. A clean editor build matched the 86,982-byte embedded gzip. Two generated local delivery ZIPs were identical. The offline editor checker had been looking for a retired Wi-Fi heading. The corrected check passed both builds and rejected each of six missing-marker test cases.
- **Manager mismatch.** The separate Manager project still bundles an earlier 1,495,168-byte RC2 image beginning `822ea7b0`. Its six updater tests, simulated browser app and demo ran successfully. A separate test copy pinned to the current image also passed all six updater tests. The original Manager project and its bundled image were left untouched. No native desktop launch or real RC1 upgrade was attempted.

## Remaining hands-on work

1. Confirm physical detents and press isolation on both knobs, six gestures, dim/off/wake, first input after sleep and LED appearance. Repeat a menu timeout a few times because an earlier attempt varied.
2. Switch to an unavailable target, wait at least 25 seconds, then wake it. Check actual text goes only to the selected device. Test real macro interruption and modifier release on a spare layer.
3. Scan the QR on a phone, approve and revoke a browser, switch two networks, verify a failed password recovers, and try local-name and numeric-IP access. Run the external download comparison above.
4. Use a spare board for profile restore, interruption recovery, last-host removal and stock upgrades. Validate each advertised starting version and layout. Manager currently supports a pinned RC1 upgrade only. Check actual macOS and Linux hosts before promising compatibility.

## Final state

The original normal RC2 image was restored and verified by flash readback. A second read-only check confirmed the application, bootloader, partition map, OTA selection and storage outside the active slot. The raw settings region changed during the run. Comparing the active storage records with the encrypted pre-test backup found all 279 entries identical, including 15,184 bytes of profile records. No entries were missing or added. The normal build reported ready, hotspot active and HTTP server started after both resets. No test image remains active.

The test-only corrections to the image checker and its README do not change the installed firmware.
