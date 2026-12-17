# Wi-Fi and discovery checks

Use a test deck and two trusted 2.4 GHz access points, A and B. Keep a second client available for switching networks. Do not record raw request bodies, credentials, edit codes or cookies.

## Offline checks

Run `python3 tests/host.py` from the repository root. The network test simulates the radio callbacks, NVS and mDNS while exercising the firmware’s station loop and storage code. It covers migration, loss of power before acceptance, rejected credentials, DHCP timeout, unrelated IP events, a failed write, long outages, missing access points, duplicate scan results and removing the last network.

Build the editor and run `python tools/test_editor.py` from `web-ahuyama`. The 320 px Wi-Fi test intercepts every request. It checks setup, scan results, switching, hostname validation, a simulated collision, confirmation and cancellation.

## On a deck

1. Start with an older single-network configuration for A and upgrade without erasing NVS. Verify A is still selected. Check the SSID and IP on the Wi-Fi setup screen. With a fresh browser, GET /api/networks must return 403. After entering an Edit code, verify saved entries contain names only.
2. Record the profile revision and a local digest of the downloaded backup. Verify a mapped key and a knob over Bluetooth. Confirm scanning shows B and signal strength. Cancel a switch and ensure the editor stays connected.
3. Try B with an incorrect password and then an unavailable SSID. Confirm automatic return to A each time. While another attempt is pending, power-cycle before DHCP completes. The deck should still join A. Repeat with the correct credentials on B and verify both entries are present, B first.
4. Reboot with B unavailable. Confirm automatic fallback to A. Restore B, switch to it without re-entering a password, then switch back to A. Check Bluetooth, mappings, profile revision and backup digest again. Forget B, then forget A. Join the setup hotspot and re-provision A.
5. On desktop and mobile clients on A, browse the numeric address and effective .local name. Check that the HTTP service advertises TCP port 80 and path / only. A new browser address may require a new code. Request the same name on two decks. Confirm distinct names on their Wi-Fi setup screens and that each resolves to its own IP. Rename one, reboot it and switch networks. Verify that the active advertisement follows the address and that the old record expires.

The offline tests do not establish physical Bluetooth continuity, mDNS interoperability or recovery from an actual power interruption.
