# DeepDeck Phoenix 0.7.0 RC2

This internal release candidate targets Ahuyama on the original ESP32. The ZIP includes one application with its offline editor. Bluetooth keyboard input is enabled after installation. Academy training mode is unavailable on this build. Keep hands clear during startup and use a blank document for shortcuts.

## Before installing

1. Confirm the board, running application, storage layout and active boot slot. Save a verified full flash backup privately. Download a Device profile and save custom startup art separately when available.
2. Extract the archive and run `sha256sum -c SHA256SUMS` or compare the SHA-256 of the BIN with manifest.json. Check the application slot size including sector rounding. Never flash this file at address zero.
3. Use only an already provisioned Phoenix bench unit with a verified recovery path. Preserve the bootloader, partition table, OTA selectors, settings and other slots. Write only the existing active application and verify its checksum before reboot. The ZIP contains no factory image or automatic installer.
4. A 2 MiB single-app unit and a 1500 KiB dual-slot unit can share the application while requiring different installation procedures. A matching slot size alone does not establish eligibility. This build does not migrate an untouched 0.5.4 device. Stop on unknown layouts or missing storage markers.

## First boot

Confirm 0.7.0-rc2 in Device info or the health API. Hold both knobs for settings. Turn and press the left to select, and press the right to go back. Use Wi-Fi → Start setup on a trusted network, scan the OLED, then use the Edit code. If the setup window fails, open http://192.168.4.1/setup while connected to the hotspot. After joining your LAN use the IP on the display if the local name fails. The editor uses plain HTTP.

Back up before editing. Check layer names, macro counts, mappings and saved lighting. Profile imports accept v1 through v4 and export v4. Profiles can contain private macro text. They exclude Bluetooth bonds, network credentials, browser approvals and artwork.

## Using the OLED menu

Hold both knobs for Settings. Turn the left knob one step per row and press to select. Turn the right knob to page through long lists. Press it to go back one level. The highlight follows the cursor. A check marks an exact saved value, even while you browse other values.

- **Lighting → Effect** previews each effect as you scroll. When you see **Tap keys**, press the keys to try Ripple, Reactive, Pulsating or Heatmap. While Settings is open the keys light up without typing or running their assigned actions.
- Press the left knob to save the effect and open its controls. Turn the left knob for fine adjustments or the right knob for larger steps. Press the left knob to accept a value or the right knob to cancel that edit.
- Open **Color** to browse presets or choose **Custom color**. Both status LEDs preview the color even between taps.
  - **Hue & saturation** moves the dot across the spectrum with the left knob and from white to vivid with the right. Press left to save or right to cancel.
  - **RGB** lets you set red, green and blue individually. Choose **Save color** to apply all three channels or **Cancel** to discard the draft.
- **Key colors** lets you tap a mapped key on the current layer to edit its color. Choose **Use layer** to clear the override. **Layer color** changes the fallback for that layer.
- **Lighting** also has a brightness shortcut, **Key highlight** for the optional flash on each press and **Idle lights** for dimming and switching off. A timer at zero reads **Never**.
- **Display** changes OLED brightness and timeout.
- **Bluetooth** manages pairing and connections. **Wi-Fi** opens network setup.
- **Edit code** authorizes a browser. **Device** shows status and manages browser access.
- **Berlin** plays the Samoyed dance. **Exit** returns to the dashboard.

## Disconnecting and forgetting Bluetooth hosts

**Bluetooth → Disconnect** pauses reconnection until you choose **Reconnect**, switch hosts, start pairing or reboot. Accidental link loss still allows automatic reconnection. Use Disconnect to take a break without removing any pairing.

**Forget host** deletes the deck's copy of a pairing. **Forget all** clears all Bluetooth pairings on the deck. After the last removal the deck waits for explicit pairing, including after a restart. On Windows, open Settings > Bluetooth & devices, remove the old DeepDeck entry, then choose **Bluetooth > Pair new** on the deck and add it again in Windows. The deck cannot clear the computer's saved keys. **Device → Forget browsers** affects editor approvals separately.

USB-powered boards no longer expose a simulated battery. Some hosts cache the old Bluetooth service list. Recheck after reconnecting before taking any further steps.

## Acceptance

Run the manual section of TEST-MATRIX.md on this exact build. Results from beta builds are historical. Record board revision, image hash, OS, keyboard layout, browser, result and reproduction steps. Do not share raw logs, credentials or profiles. Stop on missed releases, unintended input, persistent resets or lost settings.

Before wider distribution, verify fresh setup and recovery with a real phone, second network and second Bluetooth host. Test Windows, macOS and Linux, sleep, wake and everyday use. Text sequences assume a US English keyboard layout. Confirm upgrade and rollback separately on each supported source version. An automatic setup prompt and local name discovery can vary by client.

## Recovery

If the boot or profile looks wrong, do not save or reset settings. Restore the exact previous application to its verified original slot. Use a matching pre-upgrade profile if needed. Older versions may display stale settings. If storage recovery is necessary, use only the verified backup from this specific board. A profile export cannot replace that backup. For Academy, restore its matching build and verify the OLED reports HID off before practicing.
