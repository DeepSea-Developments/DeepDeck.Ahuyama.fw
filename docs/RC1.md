# DeepDeck Phoenix 0.7.0 RC1

This internal release candidate targets Ahuyama on the original ESP32. The ZIP includes one application with its offline editor. Bluetooth keyboard input is enabled after installation. Academy training mode is unavailable on this build. Keep hands clear during startup and use a blank document for shortcuts.

## Before installing

1. Confirm the board, running application, storage layout and active boot slot. Save a verified full flash backup privately. Download a Device profile and save custom startup art separately when available.
2. Extract the archive and run `sha256sum -c SHA256SUMS` or compare the SHA-256 of the BIN with manifest.json. Check the application slot size including sector rounding. Never flash this file at address zero.
3. Use only an already provisioned Phoenix bench unit with a verified recovery path. Preserve the bootloader, partition table, OTA selectors, settings and other slots. Write only the existing active application and verify its checksum before reboot. The ZIP contains no factory image or automatic installer.
4. A 2 MiB single-app unit and a 1500 KiB dual-slot unit can share the application while requiring different installation procedures. A matching slot size alone does not establish eligibility. This build does not migrate an untouched 0.5.4 device. Stop on unknown layouts or missing storage markers.

## First boot

Confirm 0.7.0-rc1 in Device info or the health API. Hold both knobs for settings. Turn and press the left to select, and press the right to go back. Use Wi-Fi setup on a trusted network, scan the OLED, then use the Edit code. If the setup window fails, open http://192.168.4.1/setup while connected to the hotspot. After joining your LAN use the IP on the display if the local name fails. The editor uses plain HTTP.

Back up before editing. Check layer names, macro counts, mappings and saved lighting. Profile imports accept v1 through v4 and export v4. Profiles can contain private macro text. They exclude Bluetooth bonds, network credentials, browser approvals and artwork.

## Acceptance

Run the manual section of TEST-MATRIX.md on this exact build. Results from beta builds are historical. Record board revision, image hash, OS, keyboard layout, browser, result and reproduction steps. Do not share raw logs, credentials or profiles. Stop on missed releases, unintended input, persistent resets or lost settings.

Before wider distribution, verify fresh setup and recovery with a real phone, second network and second Bluetooth host. Test Windows, macOS and Linux, sleep, wake and everyday use. Text sequences assume a US English keyboard layout. Confirm upgrade and rollback separately on each supported source version. An automatic setup prompt and local name discovery can vary by client.

## Recovery

If the boot or profile looks wrong, do not save or reset settings. Restore the exact previous application to its verified original slot. Use a matching pre-upgrade profile if needed. Older versions may display stale settings. If storage recovery is necessary, use only the verified backup from this specific board. A profile export cannot replace that backup. For Academy, restore its matching build and verify the OLED reports HID off before practicing.
