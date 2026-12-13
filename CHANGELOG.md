# Changelog

## 1.0.0

The first version that is not a pre-release.

- **The touch screen behaves like the controller's touchpad.** Sliding only touches; a tap is a click; keeping the finger still keeps it pressed. Until now touching was always a click too.
- New resolution: the GamePad's, 854x480. An experiment: the console may not accept it or send another one.
- The app adapts to the size of the picture the console really sends, instead of trusting that it is the one asked for.
- Added to the release on 2026-12-13, for a computer: `psn-id-mac-arm.sh`, `psn-id-mac-intel.sh`, `psn-id-linux.sh` and `psn-id-windows.bat`. They download chiaki-ng, open it to get the PSN account ID, and delete it afterwards. The app is the same.

## 0.8.1 (pre-release)

- **New: the app updates itself.** Options > *Buscar actualizaciones* asks GitHub for the newest release, downloads it, checks it and installs it. Only when asked to.
- The self-test no longer reports a failure that was not one (`gkcrypt`). With 0.8.0 it ran to the end on a real console for the first time.
- The log no longer repeats its first line each time an option is changed.

To come from 0.8.0, copy `chiaki.wuhb` over the old one by hand. From here on the app does it.

## 0.8.0 (pre-release)

First public version. Works on a Wii U with a jailbroken PS4 Slim (14.02): picture, sound and buttons.

What was fixed on the way here, for whoever reads the code:

- **0.8** The log was written to the SD card by the thread that receives the video and held it back; now another thread writes it. Messages the console could not send
  are sent again, and acknowledgements with gaps are accepted: the picture comes back after a bad moment. Thread priorities, lower automatic bitrate, sound that did not start.
- **0.7** The console refuses the receive buffer size Chiaki asks for: others are tried.
- **0.6** The app and the library disagreed about the size of `ChiakiSession`, and connecting wiped the list of consoles.
- **0.4** Random numbers for mbedTLS, without which pairing was impossible. A 32-byte HMAC written into 16 bytes.
- **0.3** The video self-test uses the GPU from the main thread.
- **0.2** Menus, pairing from the app, aligned receive buffers.
