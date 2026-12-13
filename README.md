# Chiaki Wii U

Play your PlayStation 4 (and, in theory, PlayStation 5) on a Wii U over your home network. An unofficial PlayStation
Remote Play client for [Aroma](https://aroma.foryour.cafe), built on the [chiaki-ng](https://github.com/chiaki-ng/chiaki-ng)
library and the Wii U's own H.264 decoder. Picture on the TV and the GamePad at the same time.

*Español: [LEEME.md](LEEME.md)*

![The menus: console found, PIN, several consoles, options](docs/images/menus.png)

> **Version 1.0.** Playing works on the one setup it has been tried on: a Wii U with a jailbroken PS4 Slim. If yours is another one, you are the
> first to test it: see [what has been tested](#what-has-been-tested) and please [tell how it went](../../issues). The app's menus are in Spanish only for now.

**Contents:** [What has been tested](#what-has-been-tested) · [Install](#install) · [Your account ID](#your-account-id) ·
[Pairing](#pairing) · [Playing](#playing) · [Options](#options) · [Updating](#updating) · [If something fails](#if-something-fails) ·
[**How it works**](#how-it-works) · [**Building**](#building) · [**Making your own version**](#making-your-own-version) ·
[Testing without a console](#testing-without-a-console) · [What the Wii U taught us](#what-the-wii-u-taught-us) · [Licence](#licence-and-credits)

## What has been tested

| Setup | State |
| --- | --- |
| Wii U with Aroma + PS4 Slim, firmware 14.02, **jailbroken** (GoldHEN), local account activated with Apollo Save Tool | **Works**: picture, sound and buttons |
| The same PS4 with a user that had signed in to PSN in the past. The PS4 was *not* connected to Sony's services | **Works** (ID also read with Apollo) |
| PS4 **without** jailbreak | Not tested. [How to try it](#b-console-without-jailbreak) |
| PS4 connected to PSN | Not tested |
| PS5, with or without jailbreak | Not tested. See [known limits](#known-limits) |
| PS4 firmware below 8.0 | Not tested |
| Waking the console from rest mode, console passcode, 1080p | Written and tried only against a simulated console |
| The GamePad's resolution (854x480) and the touchpad gestures (new in 1.0) | Tried only against a simulated console |
| Updating from the app (since 0.8.1) | Tried with the real GitHub from a simulated Wii U, not yet on a console |

Only on your **local network**. Playing over the internet is not included.

## Install

You need a Wii U with Aroma, and the PlayStation and the Wii U on the same network.

1. Download `Chiaki-WiiU-v1.0.0.zip` from [Releases](../../releases) and unzip it onto the root of the SD card. You should end up
   with `SD:/wiiu/apps/chiaki/chiaki.wuhb`.
2. Open **Chiaki Wii U** from the Wii U Menu.

No settings file is needed: everything is done from the app.

## Your account ID

Remote Play identifies you by the 8-byte **account ID** of your PlayStation user, not by its name. You type it once; the app keeps it.
It accepts both ways of writing it:

- 16 hexadecimal digits, as Apollo Save Tool shows it: `0123456789abcdef`
- 12 characters of base64, as chiaki-ng shows it: `782riWdFIwE=` (this is the same ID as the one above)

It has to be the ID of **the same user** that is signed in on the console when you pair.

### A. Console with jailbreak

This is the way that has been tested, on a PS4.

1. Install [Apollo Save Tool](https://github.com/bucanero/apollo-ps4) on the PS4 and open it with the user you want to play with.
2. In its user tools, look at the account ID of that user. If it already has one, **just copy it: do not change it**, your saves and
   trophies are tied to it.
3. If it is a local user that has none, activate it there and restart the console.

No PSN account or connection is needed on a PS4. Whether a local account can also use Remote Play on a jailbroken PS5 is not known to us.

### B. Console without jailbreak

**Not tested with this app yet**, but nothing in the protocol depends on the jailbreak: it is only used to read the ID. On a normal console the
user has to be linked to a PSN account, and the ID is that account's. Three ways to get it:

**With a website (easiest).** Open [PSNTools](https://www.psntools.com/psn/checker/), type your PSN name and search. There is nothing to install and no password to type. In the result, under *Account ID*, copy one of these two:

- **Base64 (for Remote Play)**: 12 characters, ending in `=`.
- **HEX (for Save Wizard)**: the same ID in 16 digits, easier to type with the GamePad. If you get fewer than 16, use the other one.

The long number of 15 to 19 digits does not work. It is a third-party website, not related to this app or to Sony: it sees the name you search for. **Never give it your "NPSSO token"**, which other tools of theirs ask for: it gives
access to private data of your account, and it is not needed for this.

**With the chiaki-ng program.** If the website does not work or you would rather not use it, there is a script for each computer. Copy your line, paste it into the *Terminal* application (on Windows, *Command Prompt*) and press Enter. A menu
appears that downloads [chiaki-ng](https://github.com/chiaki-ng/chiaki-ng), opens it and tells you what to press.

Mac with Apple Silicon (M1 or later), macOS 14 or later:

```bash
curl -fsSLO https://raw.githubusercontent.com/ChristianMassaIAB24-26/Chiaki-WiiU/main/tools/psn-id-mac-arm.sh && bash psn-id-mac-arm.sh
```

Mac with Intel, macOS 15 or later (it may not start on macOS 14):

```bash
curl -fsSLO https://raw.githubusercontent.com/ChristianMassaIAB24-26/Chiaki-WiiU/main/tools/psn-id-mac-intel.sh && bash psn-id-mac-intel.sh
```

Windows 10 and 11:

```bat
curl -fsSLO https://raw.githubusercontent.com/ChristianMassaIAB24-26/Chiaki-WiiU/main/tools/psn-id-windows.bat && psn-id-windows.bat
```

Linux:

```bash
curl -fsSLO https://raw.githubusercontent.com/ChristianMassaIAB24-26/Chiaki-WiiU/main/tools/psn-id-linux.sh && bash psn-id-linux.sh
```

If you do not know which Mac you have, look in the Apple menu > *About This Mac*: it says "Chip Apple…" or "Processor… Intel". If you pick the wrong one, the script tells you which is yours. The four files
are also in [Releases](../../releases/tag/v1.0.0); the Windows one opens with a double click.

Option **2** of the menu deletes chiaki-ng and everything it left behind. To get the menu again another day, use the same line. It asks for no administrator rights and not for your password, and if
you were already using chiaki-ng it leaves your settings alone. You stay signed in to Sony in your browser until you sign out.

Really tried only on an Intel Mac, without going as far as signing in. The Mac ARM and Linux ones were tested by simulating the computer, and the Windows one **has not been run yet**. If it fails, [open an issue](../../issues).

To do it by hand, install [chiaki-ng](https://github.com/chiaki-ng/chiaki-ng/releases), press the gear and go to *Consoles > Register New*. Next to the
*PSN Account-ID* field there are two buttons:

- **PSN Login**: you sign in on Sony's page, in your browser. After that the page only says "redirect": copy its whole address, and in chiaki-ng press *Click to Paste URL* and
  *Get Account ID*. Do not share that address.
- **Public Lookup**: finds it from your online ID, without a password. It asks a third-party website (psn.flipscreen.games), and your PSN privacy settings have to let anyone search for you.

Copy the text of the field, ending in `=`, and type it on the Wii U. You do not need to finish registering anything on the computer.

**With chiaki-ng's script.** It needs Python 3 with `requests`:

```bash
pip install requests
curl -O https://raw.githubusercontent.com/chiaki-ng/chiaki-ng/43728af2e639fecb8a7af1cd68c29820a40de973/scripts/psn-account-id.py
python3 psn-account-id.py
```

It gives you a link to Sony's sign-in page. After signing in, the page only says "redirect": copy its whole address and paste it into the script. The last line is
your ID in base64. Do not share the rest of what it prints, nor that address: they give access to your account for a while.

Then on the console: turn Remote Play on (PS4: *Settings > Remote Play Connection Settings*; PS5: *Settings > System > Remote Play*) and follow the
pairing steps below. If you try it, please [open an issue](../../issues) saying your model, firmware and whether it worked.

## Pairing

Only once per console.

1. On the PlayStation, with the user of that ID, open the screen with the 8-digit PIN and leave it open:
   - PS4: *Settings > Remote Play Connection Settings > Add Device*
   - PS5: *Settings > System > Remote Play > Link Device*
2. On the Wii U, the console should appear by itself. If not, choose **Añadir por IP** (add by IP) and type its address.
3. Press A, type the account ID, then the PIN. It pairs and connects.

From then on, choose the console and press A. If it is in rest mode, the app tries to wake it up. If its IP changes, the app finds it again.

## Playing

| GamePad | PlayStation |
| --- | --- |
| B / A / Y / X | Cross / Circle / Square / Triangle (by position; it can be changed to by name in the options) |
| L / R, ZL / ZR | L1 / R1, L2 / R2 (not analogue) |
| Sticks, and pressing them | Sticks, L3 / R3 |
| + / − | Options / Share |
| TV, or L + R + ZL + ZR together | PS button |
| Touch screen | Touchpad: the whole screen is the pad. Slide = touch; **tap = click**, in that place; keep the finger still for half a second = keep it pressed |
| **Hold − and + for 1.5 s**, or HOME for 3 s | Back to the list of consoles |

In the menus: D-pad, stick or touch to move, A to choose, B to go back, **Y** pairs a console again, **X** twice forgets it, **+** opens the options.

There is no motion control, vibration or support for other controllers yet.

## Options

| Option (as shown) | Meaning | Advice |
| --- | --- | --- |
| Resolución | 360p, GamePad (854x480), 540p, 720p or 1080p (1080p only on PS4 Pro and PS5) | 720p. [About the GamePad's](#the-gamepads-resolution) |
| Imágenes por segundo | 30 or 60 | Start with 30 |
| Calidad (bitrate) | Automatic: 2 / 3.5 / 5 / 8 Mbps for each resolution, half as much again at 60 fps | Automatic |
| Sonido | Sound on the TV and the GamePad | |
| Botones | By position or by name | |
| ID de cuenta | The account ID | |
| Registro para depurar | Writes `chiaki.log` to the SD card | On when something fails |
| Probar esta Wii U | Self-test: network, video, sound and cryptography | Not needed to play |
| Buscar actualizaciones | Looks for a new version and installs it if you say yes | [See below](#updating) |

#### The GamePad's resolution

The GamePad's screen is 854x480. Asking for exactly that saves Wi-Fi if you only look at the GamePad; on the TV it looks worse than 720p. **It is an experiment**: Sony's clients only ask for 360p, 540p, 720p and
1080p, and it is the console that decides. It may accept, send another size (the app adapts and tells you when you leave) or end the connection: then use 540p, the closest one. If you try it,
[tell which one it was](../../issues).

**The Wi-Fi matters more than anything else.** The Wii U only has 2.4 GHz. Connect the PlayStation to the router with a cable or, failing that, to its
5 GHz network: if both are on 2.4 GHz, every picture crosses the same air twice.

### Updating

Since 0.8.1: **+**, *Buscar actualizaciones* (look for updates). The app asks GitHub which is the newest release here, pre-releases included. If it is newer than yours it asks you; with **A** it
downloads it, checks it, puts it in the place of the one you opened and offers to close itself. Open it again and you have the new one. Your consoles and settings stay.

- It only happens when you ask for it. The app never looks for updates by itself, and GitHub receives nothing but your version's number (and your IP, as any website).
- It needs the internet and the **Wii U's date to be right**: without it the app cannot check that it is GitHub who answers.
- Nothing is replaced until the whole file is on the SD card and has been checked. If the power goes out in the very instant of the change, the previous version is on the card as `chiaki.wuhb.old`:
  take the `.old` away with a computer.
- From 0.8.0 or older, copy the new `chiaki.wuhb` over the old one, once, by hand.

### Files in `SD:/wiiu/apps/chiaki/`

| File | What it is |
| --- | --- |
| `chiaki.conf` | Settings, written by the app. It can be edited by hand: see [chiaki.conf.example](chiaki.conf.example) |
| `consoles.conf` | The paired consoles **with their keys. Never share it**: whoever has it can connect to your console from your network |
| `chiaki.log` | The log, if it is on. Emptied every time the app starts. It has your console's IP |
| `pruebas.txt` | Result of the self-test |

## If something fails

| What you see | What to try |
| --- | --- |
| The console does not appear | Same network? Guest networks isolate devices. Use *Añadir por IP*, without a port |
| It does not pair | A new PIN, with that screen open until the end. The ID and the signed-in user have to match. Check the model shown |
| "Remote Play is already in use" | Another device is connected, or you have just left: wait a few seconds |
| Cuts, blocks, delay | See the Wi-Fi advice above. Then 540p, or a lower quality |
| No sound | It should start again by itself within a second |
| It does not update | What the screen says. You can always copy `chiaki.wuhb` from [Releases](../../releases) by hand |

To report a problem, turn on *Registro para depurar*, repeat it, and attach `chiaki.log` **before opening the app again**. "Detallado" (2) also writes
the contents of the packets, **which may include your console's keys**: use it only to look for a fault yourself, and do not publish it.

While playing with the log on, the numbers at the top and the `stats:` lines tell what is going on:

| In `stats:` | Meaning |
| --- | --- |
| `samples` does not grow | No video is arriving: network or protocol |
| `samples` grows, `decoded` does not | The decoder is refusing it |
| `wait max` high, `waiting=0` | The delay is in the network |
| `away max` high, `waiting` with data | The delay is in this console: the app is not reading in time |
| `loss` | Packets lost, measured |
| `decode max` | The slowest picture to decode, in ms |

---

## How it works

### The pieces

```mermaid
flowchart LR
  subgraph PS[PlayStation]
    G[Game] --> E[H.264 + Opus]
  end
  subgraph W[Wii U]
    T[Takion thread<br>receive, check, decrypt,<br>repair] --> V[decode.c<br>H.264 hardware]
    T --> O[Opus] --> A[audio_ax.c<br>AX voices]
    V --> M[Main thread<br>app.c, gpu.c] --> S[TV + GamePad]
    P[GamePad<br>input.c] --> M --> F[Feedback thread]
  end
  E -- UDP 9296 --> T
  F -- UDP 9296 --> G
```

Three layers, from the outside in:

1. **`app/`**, the app: menus, what to do at each moment, drawing, video, sound, GamePad, settings. Written for this project or adapted from others.
2. **chiaki-ng's library** (`lib/`), not included here: `build.sh` downloads an exact version. It is the one that speaks Sony's protocol. It is changed by
   [`patches/chiaki-ng-wiiu.patch`](patches/chiaki-ng-wiiu.patch), 11 files.
3. **`src/` and `include/`**, the glue between both and the Wii U: what the library expects from the system and the console does not have, or does in another way.

`include/wiiu_compat.h` is included before anything else in **every** file (`-include`). It changes `recv`, `recvfrom`, `getaddrinfo`... for our versions, and defines
`CHIAKI_LIB_ENABLE_MBEDTLS`. That define changes the size of `ChiakiSession`: the library and the app must always be compiled with the same one.

### From opening the app to playing

`app.c` is a state machine that moves once per frame (`app_step`):

```mermaid
stateDiagram-v2
  [*] --> MENU
  MENU --> PAIRING: A on an unpaired console, ID and PIN
  PAIRING --> SETTLING: keys received
  MENU --> FINDING: A, console not seen yet
  MENU --> PLAYING: A, console on
  FINDING --> WAKING: it is in rest mode
  FINDING --> PLAYING: it answered, or 3 s passed
  WAKING --> SETTLING: it is on
  SETTLING --> PLAYING: 2 s later
  PLAYING --> MENU: − and +, or the session ended
  MENU --> SELFTEST: from the options
  SELFTEST --> MENU
  MENU --> UPDATING: from the options
  UPDATING --> UPDATE_ASK: there is a newer one
  UPDATE_ASK --> UPDATING: A, download
  UPDATING --> UPDATED: installed, only leaving is left
  UPDATING --> MENU: nothing new, cancelled or failed
```

| Step | Port | What happens | Where |
| --- | --- | --- | --- |
| Finding | UDP 987 (PS4), 9302 (PS5) | Every second `SRCH` is sent to everybody and to the known consoles. The answer says the name, model, firmware and whether it is on | `discover.c`, `consoles.c` |
| Waking | the same | `WAKEUP` with the credential received when pairing | `discover_wake` |
| Pairing | UDP and TCP 9295 | `SRC2` / `RES2` to see that the PIN screen is open. Then an HTTP request with the account ID, encrypted with a key made from the PIN. The answer brings `RegistKey` and `RP-Key` | library `regist.c` |
| Session | TCP 9295 | HTTP request with the `RegistKey`. The console gives a nonce, from which both make the keys of this session | library `session.c` |
| Control | TCP 9295 | An encrypted channel that stays open: session ID, heartbeat, console passcode | library `ctrl.c` |
| Line test | UDP 9297 | "Senkusha": measures latency and packet size | library `senkusha.c` |
| Stream | UDP 9296 | "Takion", similar to SCTP: keys are agreed (ECDH, secp256k1), then video, sound and control data | library `takion.c`, `streamconnection.c` |

### A picture's journey

1. The PS4 splits each frame into packets of about 1400 bytes and adds some more for error correction (FEC).
2. The **Takion thread** receives each packet, checks its signature (GMAC), puts them in order (it waits at most 16 ms for a late one) and decrypts them (AES-CTR with keys
   prepared in advance by another thread).
3. With the frame complete, or repaired with FEC, the library calls `video_sample_cb` (`decode.c`). If it cannot be repaired, the console is told and a whole new picture (IDR) is asked for.
4. `video_sample_cb` copies it to aligned memory, puts the stream header in front if it is an IDR, and gives it to the **hardware decoder** (`H264DECExecute`). The result is a texture in NV12 format.
   The size is read from the stream header (`sps.c`), not taken from what was asked for: the console decides. A picture that does not fit in the memory set aside (720p, or more if more was asked for) is not decoded.
5. There are three textures: the one on screen, the newest one, and the one being decoded. If two arrive between two refreshes, only the last is shown: less delay.
6. The **main thread** takes it in its next frame (`video_take_frame`) and `gpu.c` draws it on both screens. A shader turns NV12 into RGB.

**Sound**: Opus decodes 10 ms blocks at 48 kHz. `audio_ax.c` writes them to two circular buffers (left and right) that two AX voices play in a loop. Every 3 ms a callback looks at where
the play head is, erases what has been heard and, if the data arrived late, leaves 15 ms of silence. More than 200 ms waiting are thrown away, to keep the delay down.

**Buttons**: `input_read` reads the GamePad once per frame, `input_game` turns it into a `ChiakiControllerState` and the library sends it when it changes. The screen does not know how hard it is pressed, so `game_touchpad` tells touching from clicking by the gesture. Button events are repeated in
the following packets in case one is lost.

**The menus** are drawn with that same shader: the letters and rectangles are in a grey atlas used as the "Y" plane, and GX2's blending gives the colour. Text is drawn by FreeType with the console's own font.

### How it updates itself

`update.c` does it in three steps, the first two in a thread of their own:

1. **Ask.** `https://api.github.com/repos/<UPDATE_REPO>/releases` gives a list in JSON. Of the releases whose tag is exactly `vX.Y.Z` and that carry a file named `chiaki.wuhb` with its SHA-256, the one with
   the highest number is chosen, and compared with `APP_VERSION`.
2. **Download** to memory. Size and SHA-256 have to be those in the list. It is written next to the running program as `.new`, read again from the card and checked again.
3. **Swap** (main thread). Aroma keeps the `.wuhb` of the running program open; `aroma.c` asks its module `homebrew_rpx_loader` which file it is and to let go of it, as the official Aroma Updater does. Then
   the old one is renamed to `.old`, the new one takes its name, and the `.old` is deleted. If the second rename fails, the first is undone.

`https.c` is a small HTTPS client: TLS 1.2 by mbedTLS, certificates checked against Mozilla's list (`certs/cacert.pem`), and redirections only to `github.com` and `*.githubusercontent.com`. mbedTLS is built without dates, so
`check_dates` checks them, with a day of margin because the console's clock has no time zone.

### Threads

The Wii U has three cores. The thread with the lower number goes first.

| Thread | Priority | Work |
| --- | --- | --- |
| Takion | 11 | Receives, decrypts, repairs and decodes. **Nothing slow may be done in it** |
| GKCrypt (2) | 12 | Prepare the keys |
| Session, control, resends, feedback, congestion | 14 | The rest of the library |
| Main | 16 | Menus, GamePad, drawing |
| Updater | 20 | Only while looking for a version or downloading it |
| Log | 24 | Writes the log to the SD card every 250 ms |

Chiaki's callbacks (`video_sample_cb`, `audio_frame_cb`, `event_cb`, `regist_cb`) are called from its threads. They only leave data for the main thread, which picks it up in
`app_step`. **GX2 and the decoder's creation and destruction are only used from the main thread.**

### Security

- The session's keys come from the PIN and an ECDH exchange. Everything is signed and encrypted by Chiaki's protocol, the same as Sony's client.
- The console has no system random generator we know of. `src/wiiu_entropy.c` makes the numbers from timing variations mixed with SHA-512. Reasonable for playing at home; it is not a certified generator.
- Updates come through HTTPS with the certificate checked, and have to match the SHA-256 that GitHub publishes. They are not signed by anybody else: whoever controls the repository controls the updates.
- The log at its normal level does not contain the account ID, PIN, passcode or the keys of the consoles. The detailed one (2) may.

### Source map

| File | What it does |
| --- | --- |
| `app/main.c` | Starts everything and the frame loop |
| `app/app.c` | The state machine, pairing, sessions, why a session ended |
| `app/ui.c` | All the menus. Knows nothing about the Wii U: returns actions (`UiAction`) |
| `app/consoles.c` | The list of consoles and `consoles.conf` |
| `app/discover.c` | Finding and waking consoles, without blocking |
| `app/config.c` | `chiaki.conf` and the two formats of the account ID |
| `app/decode.c` | H.264 decoder and its textures |
| `app/sps.c` | The size of the picture, from the stream header |
| `app/gpu.c`, `app/texto.c` | Drawing with GX2, text |
| `app/audio_ax.c` | Sound |
| `app/input.c` | GamePad |
| `app/net.c` | Memory for the network, thread priorities |
| `app/proc.c` | HOME button and system messages |
| `app/log.c` | Log, and crash report |
| `app/selftest.c` | The self-test |
| `app/update.c` | Looking for, downloading and installing a new version |
| `app/https.c`, `app/ca_roots.c` | HTTPS client, and who it trusts |
| `app/aroma.c` | Which file this was opened from, and letting go of it |
| `src/wiiu_recv.c` | Receiving: alignment, buffer size, measurements |
| `src/wiiu_addr.c` | IP addresses without the console's resolver |
| `src/wiiu_entropy.c` | Random numbers |
| `src/chiaki_wiiu_stubs.c` | Empty functions for what is not included (playing over the internet) |
| `generated/` | Protocol messages made by nanopb from chiaki-ng's `takion.proto` |
| `patches/` | Changes to chiaki-ng and mbedTLS |
| `certs/` | Mozilla's list of certificate authorities, from [curl.se](https://curl.se/docs/caextract.html) |
| `test/`, `tools/`, `meta/` | Tests, tools, icon and start-up pictures |

The comments say *why*, not only what. Those of `gpu` and `texto` are in Spanish, as in GreenU, where they come from.

## Building

On macOS or Linux, with [devkitPro](https://devkitpro.org/wiki/Getting_Started):

```bash
sudo dkp-pacman -S wiiu-dev ppc-freetype ppc-libopus ppc-libpng ppc-zlib ppc-bzip2 ppc-brotli
git clone https://github.com/ChristianMassaIAB24-26/Chiaki-WiiU.git
cd Chiaki-WiiU
./build.sh
```

The first time it downloads chiaki-ng, mbedTLS and, if needed, part of wut (about 180 MB on disk) and takes a few minutes. The result is `build/out/chiaki.wuhb`.

| Command | When |
| --- | --- |
| `./build.sh app` | You changed something in `app/`. Seconds |
| `./build.sh lib app` | You changed `src/`, `include/` or the library in `build/src/chiaki-ng` |
| `./build.sh clean` | Start again without downloading |

This has been done on macOS with devkitPPC r51 (GCC 16.2), wut 1.9.2 and the packages above. Other versions and Linux should work, but nobody has checked. `build.sh` does not need CMake or Python.

## Making your own version

Remember the licence: if you publish it, publish its source code too, under the same licence.

**Change where it updates from. Do this first if you publish it**, or your users will be "updated" to this version: `UPDATE_REPO` in `app/update.h`. Then, for each version:

1. Raise `APP_VERSION` in `app/app.h`, three numbers: `0.9.0`.
2. Publish a release on GitHub with the tag `v0.9.0`, not as a draft, with `build/out/chiaki.wuhb` attached under that very name. Nothing else is needed: GitHub works out the SHA-256.

A tag with anything else, like `v0.9.0-beta`, is never offered to anybody: useful for tests. To try the updater, build an older one: `APP_FLAGS='-DAPP_VERSION="0.0.1"' ./build.sh app`.

**Change the buttons.** `input_game` in `app/input.c`, one `MAP(...)` line per button. The PlayStation ones are in chiaki-ng's `controller.h`.

**Add a setting.**

1. A field in `AppConfig` (`app/config.h`), its default in `config_defaults` and its line in `config_load` (`app/config.c`).
2. In `app/ui.c`: an `OPT_...` in the list, its name in `NAMES`, its help in `HELP`, how it is shown and what `change_option` does with it.
3. Use it in `app.c` through `cfg`. Document it in `chiaki.conf.example`.

**Translate it.** The texts are in `app/ui.c`, `app/app.c` and `target_name` in `app/consoles.c`. There is no language system yet: a table of texts and an option would be very welcome.

**Change the touchpad gestures.** `game_touchpad` and the `CLICK_...` values in `app/input.c`.

**Change the picture quality.** `auto_bitrate` and `start_playing` in `app/app.c`.

**Add a controller** (Pro Controller, Wiimote). Read it in `input_read` with `padscore` (KPAD/WPAD), add it to the same `ChiakiControllerState` and to `menu_bits`.

**Vibration.** Chiaki already delivers `CHIAKI_EVENT_RUMBLE` to `event_cb` in `app.c`. It has to be passed to the main thread and to `VPADControlMotor`.

**Change the protocol library.** Edit `build/src/chiaki-ng`, build with `./build.sh lib app` and keep your changes with:

```bash
git -C build/src/chiaki-ng diff -- lib > patches/chiaki-ng-wiiu.patch
```

**Move to a newer chiaki-ng.** Change `CHIAKI_COMMIT` in `build.sh`, delete `build/src/chiaki-ng` and build. If the patch does not apply, what each part is for is explained in its comments and
[below](#what-the-wii-u-taught-us). If `takion.proto` has changed, make `generated/takion.pb.*` again with nanopb's generator.

**Rules that cost us dearly**

- Nothing slow in the Takion thread: no SD card, no logging directly, no waiting.
- The library and the app with the same defines and the same `wiiu_compat.h`.
- If you change a struct, build everything again: `./build.sh lib unit app`.
- Run the simulation before copying anything to the SD card.

## Testing without a console

Most of the bugs were found without a Wii U. There are three sets of tests; they need `./build.sh` first and:

```bash
python3 -m venv .venv
.venv/bin/pip install -r test/requirements.txt
```

**The menus, on a Mac.** `test/run.sh` compiles `app.c`, `ui.c` and the rest for the Mac, with simulated consoles and memory error detection, uses the app as a person would and leaves a picture of each
screen in `build/test/shots` (`tools/screenshots.py` makes the one above).

**The updater, on a Mac.** `test/update/run.sh` runs `update.c` and `https.c` against a made-up GitHub on the same computer that sends wrong certificates, files cut short or changed, redirections to other places,
silence... With `real` at the end it also downloads the published version from the real one.

**The real program, in an emulated processor.** `test/ppc/` runs the PowerPC code of `chiaki.elf` with [Unicorn](https://www.unicorn-engine.org). The console's system (threads, network, sound) and the PS4 are
imitated in Python; nothing is sent to the network, except by `actualizar.py`, which asks the real GitHub.

```bash
cd test/ppc
../../.venv/bin/python pruebas.py  ../../build/out/chiaki.elf   # cryptography and packets, with Chiaki's own cases
../../.venv/bin/python vincular.py ../../build/out/chiaki.elf   # pairing, key exchange, error correction
../../.venv/bin/python app.py      ../../build/out/chiaki.elf   # the whole app: find, pair, play, bad Wi-Fi, leave
../../.venv/bin/python actualizar.py ../../build/out/chiaki.elf # updating, from the menu to the file on the card
../../.venv/bin/python coste.py    ../../build/out/chiaki.elf   # how much work each packet is
```

| File | What it imitates |
| --- | --- |
| `emu.py` | Memory, and the system calls |
| `hilos.py` | Threads, locks, alarms and time |
| `ps4.py` | A PS4: finding, pairing, session, control and stream, with lost packets |

If you add fields before `debug` in `AppConfig`, update `DEBUG_AT` in `app.py`.

What cannot be tested like this: the picture on screen, the H.264 decoder, the sound heard and the real network.

**On the console.** *Probar esta Wii U* tries the threads, loopback network, decoder, sound and Chiaki's unit tests, and notes each step in `pruebas.txt`. If it freezes, the last line starting with `empieza` is the
culprit. With 0.8.0 it ends on a real console with everything right except `gkcrypt`, a false alarm: one of its cases imposes a key and Chiaki, with mbedTLS, replaced it with a random one. Fixed in 0.8.1.

**Crashes.** The app prints `*** CRASH` with addresses through `OSReport` (and UDP, with `debug_host`). To turn them into function names, with the `chiaki.elf` of the same build:

```bash
tools/symbolize.sh build/out/chiaki.elf 0x0200abcd
```

With `debug_host=<your computer's IP>` in `chiaki.conf`, `python3 tools/logserver.py` shows the log live.

## What the Wii U taught us

In case they save somebody else's time. Seen on a real console, except the entropy one (found by running the program in an emulated processor) and
those marked GreenU, which that project found on its own.

| Problem | What was done |
| --- | --- |
| `recvfrom` may fail with `EMSGSIZE` for ever depending on where the buffer is in memory (found by GreenU) | Always receive in a buffer aligned to 2048 and copy |
| `SO_RCVBUF` of 102400 is refused with `EINVAL`. 1 MB is accepted with `SO_RUSRBUF` and memory given through `somemopt` | Sizes are tried from larger to smaller, and it goes on if none works |
| mbedTLS has no entropy source: every random number fails, and so does pairing | `MBEDTLS_ENTROPY_HARDWARE_ALT` and `src/wiiu_entropy.c` |
| Writing to the SD card takes milliseconds. A log written by the thread that receives the video took 80-100 % of the time when packets were lost, and caused more losses | The log is copied to memory and written by a low-priority thread |
| `send` fails with `ENOBUFS` when the Wi-Fi is congested | Reliable messages are kept and sent again; they never lose their number |
| Sometimes AX does not start playing (1 in 8 sessions, cause unknown) | It is detected because the play head does not move, and started again |
| Without starting AX, the Wii U's loading sound repeats for ever (GreenU) | `AXInitWithParams` as early as possible |
| Drawing while the HOME menu has the screen may freeze the console (GreenU) | `wiiu_proc_in_foreground` |
| There are no pipes or `socketpair` to wake a thread waiting for the network | A UDP socket to 127.0.0.1, plus a flag looked at every 20 ms |
| `elf2rpl` does not support thread-local variables | They are removed from munit |
| It is big-endian, with no IPv6 | Chiaki was ready for the first. Empty types in `wiiu_compat.h` for the second |

Four fixes in chiaki-ng's code may be useful outside the Wii U: an HMAC of 32 bytes written in 16 (`rpcrypt.c`, only with mbedTLS), `chiaki_ecdh_set_local_key` ignoring the key it is given (`ecdh.c`, only with
mbedTLS; only the tests use it), acknowledgements with gaps that were ignored, and failed sends that left a gap in the numbering (`takion.c`).

## Known limits

- **PS5**: H.264 is asked for because it is the only thing the Wii U decodes. chiaki-ng's Switch client uses H.265 on PS5, so it may not accept it.
- 1080p60 is probably too much for the decoder: GreenU measured about 18 ms per 1080p frame.
- No internet play, vibration, motion, microphone, other controllers or languages.

## Licence and credits

[AGPL-3.0](LICENSE), with the additional OpenSSL permission of Chiaki. It is made from:

- [chiaki-ng](https://github.com/chiaki-ng/chiaki-ng), by Street Pea and contributors, and the original [Chiaki](https://git.sr.ht/~thestr4ng3r/chiaki) by Florian Märkl: all the protocol.
- [moonlight-wiiu](https://github.com/GaryOderNichts/moonlight-wiiu), by GaryOderNichts (GPL-3.0): the decoder, the shader, the network memory and the handling of HOME.
- [GreenU](https://github.com/ImperioYoshi363/GreenU), by ImperioYoshi363 (GPL-3.0-or-later): drawing, text, the design of the menus and a good part of what is known here about the console.
- [Apollo Save Tool](https://github.com/bucanero/apollo-ps4), by bucanero, is not part of this, but it made testing possible.

The rest is in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Port by [ChristianMassaIAB24-26](https://github.com/ChristianMassaIAB24-26), written with the help of Claude (Anthropic).

Unofficial project, not affiliated with or approved by Sony or Nintendo. PlayStation, PS4 and PS5 are trademarks of Sony Interactive Entertainment. Wii U is a trademark of Nintendo. Use it with your own
consoles and account, and at your own risk.
