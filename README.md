# DeepDeck Ahuyama

To know more visit https://deepdeck.co and https://linktr.ee/deepdeck

DeepDeck is an open source 4×4 mechanical keyboard built around an ESP32.
The firmware serves the [Ahuyama Svelte editor](web-ahuyama/README.md) directly at the deck’s local address.

Before building firmware, run `npm ci` and `npm run build` inside `web-ahuyama` with Node.js 24. Then follow the [ESP-IDF build and test instructions](BETA2.md).

For the beta workflow, see the [migration checklist](web-ahuyama/MIGRATION.md).

## DeepDeck features

✅ - Implemented

🚧 - In process of improvement

📝 - In the roadmap

💬 - For feature releases/depending on the community votes

### Software Features

- ✅ Keys:
    - ✅ Single Key (any key as you regular keyboard)
    - ✅ Media key (like volume up/down, play, pause)
    - ✅ Macro ( like Ctr+c, Ctrl+alt+supr)
    - ✅ Mouse control (move x, y, scroll, etc)
    - 📝 String of characters, like passwords, or fast answers.
    - ✅ Layer change
    - ✅ Local lighting shortcuts for effect, speed, brightness and power
    - 💬 Tap dancing (More info [here](https://github.com/samhocevar-forks/qmk-firmware/blob/master/docs/feature_tap_dance.md) and [here](https://thomasbaart.nl/2018/12/13/qmk-basics-tap-dance/))
    - 💬Mod - Tap (info [here](https://github.com/qmk/qmk_firmware/blob/master/docs/mod_tap.md))
    - 💬 Leader Key (info [here](https://github.com/samhocevar-forks/qmk-firmware/blob/master/docs/feature_leader_key.md))
- ✅ Knobs:
    - ✅ 5 gestures per knob (Clock-wise rotation, CCW rotation, single push, double push, long push)
- ✅ APDS-9960 aka Gesture sensor (Like [this](https://www.youtube.com/watch?v=A3QRyixnEl8) or [this](https://www.youtube.com/watch?v=HUOJGhNNV6A))
    - ✅ Six Simple gestures and four Compound directions with a return swipe
    - 💬 Color sensor
- ✅ Layers
    - ✅ Up to 10 saved layers. Each name can use up to 14 UTF-8 bytes.
    - ✅ Each layers contains the info of
        - ✅ The name of the layer
        - ✅ 16 keys
        - ✅ 16 labels (up to 6 UTF-8 bytes each)
        - ✅ 5 actions for each knob and 6 gesture assignments
- ✅ OLED screen
    - ✅ DeepDeck Splash screen
    - ✅ Shows layer name
    - ✅ Show names of the 16 keys
    - 🚧 Battery status
    - ✅ Bluetooth Status
    - ✅ Wi-Fi status and current local address
- ✅Embedded OLED menu (hold both knobs down to activate)
    - ✅ Go to Sleep
    - 📝 Change sleep settings
    - ✅ Change LED settings:
        - ✅ RGB Pattern
        - ✅ Brightness per effect ([lighting guide](BETA2.md#lighting))
    - 📝Bluetooth settings
        - 📝 List of saved devices
        - 📝 Remove item from saved devices
        - 📝 Connect to specific device
    - 📝 WiFi Settings
        - 📝 Current SSID and IP
        - 📝 Forget network
        - 📝 Initialize web portal
    - 📝 [Pomodoro timer](https://www.toptal.com/project-managers/tomato-timer)
    - 💬 Pong Game
    - 💬 Simon Says Game
    - 📝 Plugins (this will contain connectivity, like API connections, etc)
- ✅ Local Svelte editor with macros, layers, live lighting, gestures, Wi-Fi setup, diagnostics, profile backups and local history

### Beta limitations

The beta targets ESP-IDF 5.1.1 and the original ESP32. Run the [host and board checks](BETA2.md) when changing the radio, LED or input tasks. Battery reporting, Bluetooth host selection and advanced action editors remain open. The OLED shows network status independently of the Bluetooth connection.

### Many thanks to:
- Gal Zaidenstein, creator of MK32, which this repo was fork from. https://github.com/Galzai/MK32
