# Changelog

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
