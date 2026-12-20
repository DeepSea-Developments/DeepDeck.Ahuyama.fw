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
