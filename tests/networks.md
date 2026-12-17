# Wi-Fi and discovery checks

Use a test deck and two trusted 2.4 GHz access points, A and B. Keep a second client available for switching networks. Do not record raw request bodies, credentials, edit codes or cookies.

## Offline checks

Run `python3 tests/host.py` from the repository root. The network test simulates the radio callbacks, NVS and mDNS while exercising the firmware’s station loop and storage code. It covers migration, loss of power before acceptance, rejected credentials, DHCP timeout, unrelated IP events, a failed write, long outages, missing access points, duplicate scan results and removing the last network.

Build the editor and run `python tools/test_editor.py` from `web-ahuyama`. The 320 px Wi-Fi test intercepts every request. It checks setup, scan results, switching, hostname validation, a simulated collision, confirmation and cancellation.

## On a deck

To verify the setup portal, choose **Wi-Fi setup → Start setup**. Scan the QR or use the hotspot details shown on the OLED. Stay on the hotspot despite the lack of internet. Run `python tests/portal.py` on a joined computer to check DNS, the setup page, HTTP probe redirects and blocked network access without sending credentials or changing settings. The check also simulates a phone probe and a returning browser with about 1.7 KiB of headers. ESP-IDF uses one request buffer per server. Both sdkconfig files set the header limit to 2,048 bytes, which costs 1,536 bytes more than the original 512-byte buffer.

On the USB test build, [the board smoke test](board.py) checks that unrelated cookies on the setup address cannot grant access or prevent a valid browser approval. Run this separately from the read-only portal check.

On a phone, check whether the automatic prompt opens and repeat in a regular browser via the numeric IP. Press the left knob on the QR screen for an Edit code. Verify that no network names or password fields appear before approval. Cancel a pending join, then choose **Stop setup**. With a saved network, expect reconnection. Without one, expect Wi-Fi to stay off until started from the menu or the next boot. Test the physical **Stop setup** action as well.

Reopen setup with a saved network. Leave the AP unattended and check for return after one minute. Reopen, interact with the form for over a minute and verify that the hotspot remains available. After three idle minutes, confirm the saved network reconnects. A fresh deck with no saved networks should continue offering setup.

The optional `python tests/setup_qr.py` check requires qrcode 8.2, Pillow and zxing-cpp. It compares the checked-in rows with the setup constants and decodes the exact OLED pixel grid. Regenerate the rows with `--write` after a change to the setup credentials.

## Network switching and discovery

1. Start with an older single-network configuration for A and upgrade without erasing NVS. Verify A is still selected. Check the SSID and IP on the Wi-Fi setup screen. With a fresh browser, GET /api/networks must return 403. After entering an Edit code, verify saved entries contain names only.
2. Record the profile revision and a local digest of the downloaded backup. Verify a mapped key and a knob over Bluetooth. Confirm scanning shows B and signal strength. Cancel a switch and ensure the editor stays connected.
3. Try B with an incorrect password and then an unavailable SSID. Confirm automatic return to A each time. While another attempt is pending, power-cycle before DHCP completes. The deck should still join A. Repeat with the correct credentials on B and verify both entries are present, B first.
4. Reboot with B unavailable. Confirm automatic fallback to A. Restore B, switch to it without re-entering a password, then switch back to A. Check Bluetooth, mappings, profile revision and backup digest again. Forget B, then forget A. Join the setup hotspot and re-provision A.
5. On desktop and mobile clients on A, browse the numeric address and effective .local name. Check that the HTTP service advertises TCP port 80 and path / only. A new browser address may require a new code. Request the same name on two decks. Confirm distinct names on their Wi-Fi setup screens and that each resolves to its own IP. Rename one, reboot it and switch networks. Verify that the active advertisement follows the address and that the old record expires.

The offline tests do not establish physical Bluetooth continuity, mDNS interoperability or recovery from an actual power interruption.
