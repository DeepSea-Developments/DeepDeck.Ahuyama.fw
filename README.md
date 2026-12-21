# DeepDeck Ahuyama

**DeepDeck 0.7.0** targets Ahuyama on the original ESP32. Read the [release notes and installation limits](docs/v0.7.0.md) before updating. The application ZIP cannot initialize a blank board.

DeepDeck is an open-source 4×4 Bluetooth keyboard built around the original ESP32. It serves the Ahuyama editor over local Wi-Fi. Key mappings, text macros and lighting run on the deck even when the browser is closed.

![The Ahuyama editor showing a video editing layer, two knobs, gesture sensor, display and brightness controls](docs/ahuyama-home.jpg)

*Example settings in the embedded editor. Use the address on your own display.*

## First connection

1. **Open the menu** by holding both knobs. Turn the left knob to move, press it to select. The right knob pages through long lists and its press goes back.
2. **Pair a keyboard** using **Bluetooth → Pair new**. Choose DeepDeck on your computer. Use **Device → Device info** to check the active host and turn a knob for Wi-Fi details.
3. **Open the editor** on your phone or computer. On an existing network, try [deepdeck.local](http://deepdeck.local/) or type the numeric address from Device info into your browser with `http://`. Both devices must be on the same network.
4. **For first use**, open **Wi-Fi → Start setup** or **Show setup QR**. Scan the OLED code or use the Wi-Fi name and password on the screen. Stay connected when your phone reports no internet. If the setup window doesn't appear, open [192.168.4.1/setup](http://192.168.4.1/setup).
5. **Approve the browser** by pressing the left knob on the QR screen or selecting **Edit code** in the menu. Enter the six digits within two minutes. Use a trusted network because local HTTP is unencrypted.
6. **Choose a network** in **Device → Manage networks**. Test a password-protected 2.4 GHz network. Reopen the editor at the new address after the switch. The menu’s **Stop setup** returns to a saved network. A failed test leaves the last working credentials intact.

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
- **Device** shows status and manages browser access.
- **Berlin** plays the Samoyed dance. **Exit** returns to the dashboard.
- **Edit code** shows a six-digit code for the browser. It is the last item. From Lighting, turn the left knob one click counterclockwise to reach it.

## Disconnecting and forgetting Bluetooth hosts

**Bluetooth → Disconnect** pauses reconnection until you choose **Reconnect**, switch hosts, start pairing or reboot. Accidental link loss still allows automatic reconnection. Use Disconnect to take a break without removing any pairing.

Select a device and choose **Rename** to give it a local name such as Phone or PC. **Use ID** restores the original suffix. Changing the name keeps the pairing intact.

**Forget device** deletes the deck's copy of a pairing. **Forget all** clears all Bluetooth pairings on the deck. After the last removal the deck waits for explicit pairing, including after a restart. On Windows, open Settings > Bluetooth & devices, remove the old DeepDeck entry, then choose **Bluetooth > Pair new** on the deck and add it again in Windows. The deck cannot clear the computer's saved keys. **Device → Forget browsers** affects editor approvals separately.

USB-powered boards no longer expose a simulated battery. Some hosts cache the old Bluetooth service list. Recheck after reconnecting before taking any further steps.

## Where to find things

| Goal | Controls |
| --- | --- |
| Edit a key, knob or gesture | Select it in the illustration. In **Keymap** choose an action and save. Search for Command, Option or Windows to find modifiers. |
| Automate an action | **Macros** supports key combinations, repeated text and pauses. Assign the saved macro in **Keymap**. Open **Advanced actions** for Tap Dance, Mod-Tap and Leader Key. |
| Check a missed press | Use **Device → Test controls** with all keys released. Mapped actions pause during the test. |
| Adjust lights | **Lighting** previews changes live and saves after a short pause. Configure the press highlight, fade and independent idle dim and off timers. |
| Customize the OLED | **Device → Edit dashboard** selects a key grid or compact layout and icons. **Startup logo** accepts a 128 × 64 PNG. In the physical **Display → Brightness** menu turn either knob for small or large steps. Left press saves and right cancels. |
| Switch computers | **Bluetooth** lists saved hosts. Choose one to switch or forget. Only one host receives input at a time. |

## Platforms and testing

| Platform | Coverage |
| --- | --- |
| Original ESP32 Ahuyama | ESP-IDF 5.1.1 with the existing 2 MiB application slot. The single-file Svelte editor needs no CDN or filesystem. |
| Windows | Bluetooth keyboard and local Chrome testing. When name lookup fails, use the numeric address. |
| Linux | Chromium layout and simulated API tests. Physical Bluetooth checks remain open. |
| macOS | Command maps to GUI and Option maps to Alt. Hardware and shortcut behavior need checking with a Mac. |
| Phones | Responsive layouts tested in narrow browser windows. Captive prompts and optical QR scanning depend on the device. |

## Upgrade or roll back

1. Download a **Device** profile backup **before** updating. Keep the matching firmware and a copy of custom startup artwork. Profiles include private text snippets. They exclude Wi-Fi credentials, browser approvals, Bluetooth bonds and the startup bitmap.
2. Check the [supported upgrade paths](docs/v0.7.0.md) before writing flash. Preserve NVS and the partition table. The current build reads v1–v4 device profiles and writes v4. Verify the layer names and macro counts before editing.
3. To go back, reinstall the previous normal application and restore the backup made by that version. Older builds can show stale settings when they encounter newer slots. Avoid saving those settings over your current profile.

## Contributing

With Node.js 24, run `npm ci`, `npm run check` and `npm run build` in [web-ahuyama](web-ahuyama/README.md) before building firmware. Use [the firmware checks](BETA2.md), [migration checklist](web-ahuyama/MIGRATION.md) and [hardware matrix](TEST-MATRIX.md). Keep bench images private. Include your board revision, operating system and reproducible steps in bug reports. Omit network credentials and profile files.

[Project website](https://deepdeck.co) · [Community](https://linktr.ee/deepdeck)

Thank you to everyone who shared a layout, reported a bug, tested a build or contributed code and documentation. See the [0.7.0 contributor acknowledgments](docs/v0.7.0.md#thank-you).
