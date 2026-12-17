# Phoenix beta 2 development

Build for the original ESP32 Ahuyama with ESP-IDF 5.1.1, the checked-in sdkconfig, dependencies.lock and original single-app partition table. The editor is embedded in the application. No SPIFFS, bootloader or partition update is needed on a compatible beta 1 bench deck.

Run `python3 tests/host.py` with Ubuntu 24.04 and GCC 13. This extracts types and constants from the shipped headers, builds the production report and profile functions with GCC static analysis, and runs gcov, AddressSanitizer and UBSan with an in-memory flash adapter. It covers synthetic storage errors, 1,000 edit cycles, active-ID selection, duplicate actions, held keys and invalid mappings. Hardware scheduling and actual flash power loss require separate tests.

Build the normal application with `idf.py -B build -DDEEPDECK_BENCH=OFF build` and check it with `python3 tests/image.py beta build/DeepDeck.bin`. Build a temporary fixture separately with `idf.py -B build-test -DDEEPDECK_BENCH=ON build`. Verify with `python3 tests/image.py beta-test build-test/DeepDeck.bin`. Only use that second image on an isolated development board. Its USB testing commands include session approval and synthetic keyboard input. Never distribute it. Release builds contain none of these commands.

## Profile v1

New builds migrate layers, palettes, macros, RGB, proximity and OLED timeout once. The original namespaces are retained. Each profile has two alternating NVS slots, monotonically increasing generations and CRC32. The highest valid generation wins. A prior valid generation enables one-level undo. Restoring an old application shows its legacy settings. A later return to beta 2 resumes the newer slots. Export before downgrading.

The .ddp file is the 4,228-byte, versioned ESP32 profile with no pointers, Wi-Fi credentials or BLE bonds. Treat the file as private. CRC is for corruption detection. Files require matching format, ABI and hardware. Advanced tap dance, mod-tap and leader key data remain in the legacy store with read-only HTTP views. The editor reset affects layers, their colors and macros. Wi-Fi, BLE, display timeout and lighting settings survive a mapping reset.

## Operation

Hold both knobs and choose **Edit code**. Sign in with the six digits within two minutes. The code works once, with at most five attempts. Leave **Trust this browser** checked on a private computer to stay signed in at the same deck address across restarts. The cookie lasts up to a year. The deck keeps the last four approvals until revoked or displaced, using SHA-256 digests in a separate NVS namespace. Backups, imports and undo do not change trust. Uncheck the box to use a single temporary session for 15 minutes or until restart.

**Deck tools → Sign out** revokes this browser. **Forget browsers → Forget all** on the deck revokes all approvals, including a lost browser. Only version, sign-in state and static editor files are available before signing in. The connection uses plain HTTP. Use a trusted local network.

Use **Test controls** with all controls released. The 60-second mode suppresses mapped input. Keys are 1–16 in row order. IDs 17–21 and 22–26 are left and right clockwise, counterclockwise, press, hold and double press. IDs 27–32 are up, down, left, right, near and far. The health API returns only the latest event and a sequence counter during an authorized test. Polling can miss closely spaced events. Use paced actions for human tests.

### Lighting

In the LEDs tab, selecting a color in Solid color previews it across the full keyboard and selects solid mode. The editor holds one request in flight and sends the latest preview at most every 100 ms. A 400 ms pause saves the final color. Save applies the selection immediately. Brightness alone retains its 200 ms delay. Layer palettes and individual key colors stay in the keymap editor.

**Rainbow** adds speed (1–255, faster to the right), intensity (HSV value) and saturation (white to vivid) under the global brightness setting. The editor converts speed to the existing delay field with `256 - speed`. The sliders share the color picker's preview queue and automatic save behavior.

Authenticated POST requests to `/api/led/preview` update the live Solid color or Rainbow effect in RAM. They expire after 2.5 seconds without an update. GET `/api/led` always returns saved settings. The normal POST endpoint persists changes and ends any preview. Identical saves preserve the undo slot. The LED task interpolates between solid colors in four steps. ESP32 RMT blocks 0 through 6 hold a full keyboard frame plus its stop symbol. Channel 7 serves the two notification LEDs. The USB fixture command `DD FRAME` reads the encoded keyboard symbols back from RMT memory for diagnostics. It cannot measure the physical LEDs.

### Bench smoke test

The temporary USB command `DD AP` restarts the fixture into hotspot mode for one boot. It bypasses the credential lookup without changing saved network settings. After the test, reset the board to resume normal station startup. `DD LINK` disconnects the station to exercise the reconnect timer. Neither command is included in the owner image. Station startup and AP fallback now share one Wi-Fi driver and one retry timer. Radio configuration stays in RAM. The network selected through the editor is still saved in the existing credential namespace.

On a single USB-connected development deck with the matching fixture image, install pyserial and run `python3 tests/board.py --port PORT --ip ADDRESS` with its actual serial port and local IP. The fixture listens for 15 minutes from boot. This verifies 68 full report buffers on 32 inputs plus a held-key chord, isolated from BLE. It temporarily sets the OLED timeout to four seconds in RAM. Reboot afterward. For the owner image, the serial fixture commands must be absent. The private Windows hardware suite also checks the BLE Raw Input collection with an isolated foreground receiver.
