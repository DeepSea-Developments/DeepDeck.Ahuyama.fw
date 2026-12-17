# Shared I²C recovery on Ahuyama

The OLED and APDS9960 share one ESP32 I²C bus. Each transfer uses the bus mutex and the checked-in configuration allows 50 ms for lock acquisition and 50 ms for the controller command. A failed display packet suppresses the rest of that frame. A failed sensor read discards the pending gesture and disarms proximity wake. Each task checks its peripheral once per second, even during idle periods. A missing display also exits the settings menu.

Run `python3 tests/host.py` on Ubuntu. The peripheral suite substitutes a fake I²C controller and clock for production transfers, OLED callbacks and sensor reads. It checks resource cleanup, missing acknowledgements, lock contention, a stuck FIFO, stale interrupts, invalid samples, recovery and a valid swipe.

## Isolated board procedure

Use the temporary `beta-test` build from [the firmware test guide](../BETA2.md). Keep the normal image available for the final installation. These USB commands exist only during the fixture's 15-minute window. Use a 115200 baud terminal with LF endings. Do not record raw serial output, approval codes or cookies.

1. Connect Bluetooth to a test host and confirm Wi-Fi. In an approved browser, check that `GET /api/health` reports both `oledOnline` and `gestureOnline` as true. In a private window, verify those fields are hidden and `GET /api/profile` returns 403.
2. Send `DD I2C 1` for a simulated OLED timeout, `DD I2C 2` for a sensor missing acknowledgement, or `DD I2C 3` for both. The fixture echoes the command. Wait at least two seconds. Only the selected peripherals should report false. The fault is injected at the point of command submission while the mutex is held.
3. During each fault check the Bluetooth connection and monotonically increasing uptime. Use input diagnostics to check all keys and both knobs, including releases. With diagnostics off, use a harmless held key in a blank local document, rotate both knobs and release the key. Confirm no stuck keys or unexpected shortcuts. Test that the unaffected peripheral still works. Repeat the private-window check.
4. Send `DD I2C 0` to clear faults. They also expire after 45 seconds or on `DD STOP`. Verify both devices recover, wake the OLED if needed and check that only a fresh gesture triggers input.
5. Repeat with `DD I2CBOOT 1`, `DD I2CBOOT 2` and `DD I2CBOOT 3`. These commands echo and perform a software reset, selecting faults for one boot. The startup requests are kept in RTC memory. Reconnect Wi-Fi, reauthorize if necessary, check the flags and repeat steps 3 and 4.
6. Reinstall the normal image. Run `tests/image.py beta` to confirm the test command markers are absent.

The injector exercises firmware error paths. It cannot reproduce a shorted bus or verify panel pixels and physical input on its own.
