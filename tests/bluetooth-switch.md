# Bluetooth switch check

Use an already paired computer and phone. Keep the deck on the same firmware
throughout the check. Record the two six-digit suffixes and the OS versions.
Use harmless key bindings in blank editors on both hosts. The preview simulates
the radio. It cannot validate real reconnection or the host's stored bond.

1. With the computer active, choose Bluetooth, Saved (phone), Connect.
   Wake the phone, then tap the existing DeepDeck entry if needed. Verify
   Active changes to its suffix. Type on the deck. Only the phone should react.
2. Repeat in reverse with both hosts awake. Verify both directions five times.
   A new pairing prompt, a changed saved count, or input on the wrong host
   is a failure. Record which host, screen, time and whether input worked.
3. Disable Bluetooth on the target only. Choose that saved device. After
   25 seconds expect BT waiting. The previous host must not receive input.
   Enable the target. Verify it can connect without another menu action.
4. Disconnect. Expect BT on / idle, with no reconnect until Reconnect or
   an explicit selection. Cancel a switch from idle. Verify idle returns.
   A manual disconnect is temporary and resets on a power cycle.
5. Turn off, restart, and check that both hosts stay disconnected. Turn on.
   Verify the saved count is unchanged and both hosts still work. Off blocks
   connections and advertising. The controller remains initialized.
6. Optional with a third, unpaired device only. Pair new allows a new host
   for 45 seconds. Cancel or let it expire. Verify previous policy returns.

The keyboard advertises. The computer or phone initiates the connection.
Connect restricts acceptance to one saved identity until connection, cancel,
Stop waiting, another selection or restart. Normal reconnect policy resumes
after a successful connection. If a prompt appears on an existing device,
cancel it and capture the reproduction before trying any bond removal.

## Device names

1. Choose Bluetooth, select a saved or active device, then choose Rename.
   Check the original ID in the header and the checkmark on the current
   name. Use the left knob to select a name. The right knob cancels.
2. Assign distinct names to the phone and computer. Check that a name
   assigned to one device is hidden when renaming another. Check the
   active connection is unchanged. The keyboard name seen by the OS
   stays the same.
3. Restart. Switch in both directions using only the names. Check the
   selected device name on the waiting screen and in Device info.
4. Select Use ID to restore the original suffix without unpairing.
   Verify the released name is now offered for another device.

## Regression checks for reconnection order

- With both radios on, start with Windows connected. Select the phone on
  the OLED. Repeat in reverse. Record whether the prior host still shows
  connected and whether selecting the existing entry on the phone helps.
- Include a reset with both bonds stored. Windows can finish encryption
  before the HID connect callback. For an existing bond, expect an active
  connection by the next one-second check once the link is encrypted.
  A new device must still complete normal authentication.
- Keep the target asleep for at least 25 seconds. For a confirmed public or
  static identity the first five seconds use directed advertising. A private
  or unresolved identity uses ordinary advertising immediately. Both paths
  must reject the other host throughout the wait. Wake the target and check
  that the active identity changes without a new pairing prompt.
- When updating ESP-IDF, rebuild the Bluedroid adapter in bond_status.c
  against the selected SDK. Recheck live LE link, encryption and known-key
  flags and rerun tests/host.py plus both physical switch directions.
