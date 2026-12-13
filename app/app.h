// Chiaki for Wii U - shared declarations.
// Parts of this frontend come from other projects: the decoder, proc.c and net.c from moonlight-wiiu by
// GaryOderNichts (GPL-3.0); gpu.c, texto.c and the design of the menus from GreenU (GPL-3.0-or-later).
// The combined work is AGPL-3.0.
#pragma once

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <stddef.h>

#include <gx2/texture.h>
#include <chiaki/controller.h>
#include <chiaki/log.h>

#include "config.h"
#include "ui.h"

#ifndef APP_VERSION
#define APP_VERSION "1.0.0"  // the same numbers as the release's tag: the updater compares them
#endif

// ---- logging and diagnostics (log.c, selftest.c) ---------------------------------
// Level 0 (default): messages go to OSReport only. Level 1 (debug=1 in chiaki.conf): also to
// sd:/wiiu/apps/chiaki/chiaki.log and to UDP port 4405 of debug_host, if set.
// Level 2 adds Chiaki's own verbose log.
#define LOG_FILE_PATH APP_DIR "/chiaki.log"
#define LOG_UDP_PORT 4405
void log_early_init(void);
void log_configure(int level, const char *udp_host);
int log_level(void);
void log_fini(void);
void app_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void log_chiaki_cb(ChiakiLogLevel level, const char *msg, void *user);
void log_install_crash_handler(void);
// The first error Chiaki reported since the last clear, to show next to our own explanation.
void log_clear_problem(void);
void log_get_problem(char *out, size_t size);

typedef struct {
  volatile uint32_t video_samples, video_bytes, video_max_au;
  volatile uint32_t video_decoded, video_errors, video_dropped;
  volatile uint32_t frames_shown;
  volatile uint32_t audio_frames, audio_dropped, audio_resync;
  volatile uint32_t decode_max_us;  // longest decode since the last report
  volatile uint32_t input_polls;
} AppStats;
extern AppStats g_stats;

bool selftest_start(const AppConfig *cfg);  // false if the previous run has not ended yet
void selftest_main_step(void);     // call every frame from the main thread while the tests run
const char *selftest_stage(void);  // name of the step being run
bool selftest_finished(void);
void chiaki_wiiu_entropy_init(void);  // src/wiiu_entropy.c: once, before any random numbers are needed
const char *selftest_summary(void);
int selftest_failures(void);

// ---- video decode (decode.c) ----------------------------------------------
#define NUM_BUFFERS 3

typedef struct {
  unsigned width, height;              // what is seen
  unsigned coded_width, coded_height;  // what the decoder writes: multiples of 16
} VideoSize;
bool sps_size(const uint8_t *buf, size_t size, VideoSize *out);  // sps.c

typedef struct yuv_texture {
  GX2Texture yTex;
  GX2Texture uvTex;
  VideoSize size;       // of the picture in it
  VideoSize described;  // the one yTex and uvTex are made for
  float v_max;          // how much of its height is seen
} yuv_texture_t;

// For the size asked to the console. If it sends another one, the pictures take that one.
bool video_init(uint32_t width, uint32_t height);
void video_fini(void);
// Matches ChiakiVideoSampleCallback. Runs on a chiaki thread.
bool video_sample_cb(uint8_t *buf, size_t buf_size, int32_t frames_lost, bool frame_recovered, void *user);
// Returns the newest decoded frame that has not been displayed yet, or NULL.
yuv_texture_t *video_take_frame(void);

// ---- audio (audio_ax.c) -------------------------------------------------------
// Matches ChiakiOpusDecoderSettingsCallback / ChiakiOpusDecoderFrameCallback.
// Starting AX also silences the Wii U's loading sound, which otherwise loops forever: do it as early as possible.
void audio_init(void);
void audio_fini(void);
void audio_settings_cb(uint32_t channels, uint32_t rate, void *user);
void audio_frame_cb(int16_t *buf, size_t samples_per_channel, void *user);
void audio_stop(void);
uint64_t audio_debug_play_pos(void);  // samples played so far (0 if the AX callback never ran)

// ---- input (input.c) ----------------------------------------------------------
void input_init(void);
// Reads the GamePad, once per frame.
void input_read(void);
// The last reading, for the menus.
void input_menu(UiInput *in);
// The last reading, as a PlayStation controller. Returns how far the "leave" gesture (hold - and +, or HOME) is,
// from 0 to 1 (= leave).
float input_game(ChiakiControllerState *state, bool swap_buttons);
// While playing, the TV button is the PS button instead of opening the TV remote.
void input_set_playing(bool playing);

// ---- proc / net (proc.c, net.c) ---------------------------------------------
void wiiu_proc_init(void);
void wiiu_proc_shutdown(void);
int wiiu_proc_running(void);
int wiiu_proc_in_foreground(void);
void wiiu_proc_set_home_enabled(int enabled);
void wiiu_proc_stop_running(void);
void wiiu_proc_register_home_callback(void);
void wiiu_net_init(void);
void wiiu_net_shutdown(void);
void wiiu_thread_priorities(void);  // the thread that receives the stream goes first
void wiiu_background_thread(void);  // the calling thread only works when nobody else wants to
// Since the last call: {packets, longest wait for one (us), longest time away from the socket (us), most bytes waiting}.
// Long waits with nothing waiting = the network; long times away with bytes waiting = this console.
void chiaki_wiiu_net_take(unsigned out[4]);

// ---- Aroma (aroma.c), for the updater (update.h) ------------------------------
bool aroma_program_path(char *out, size_t size);  // the .wuhb this was opened from
bool aroma_release_program(void);                 // from here on that file can be replaced

// ---- the app itself (app.c) --------------------------------------------------
void app_start(uint64_t now);      // after everything else is up: reads the settings and shows the first screen
void app_step(uint64_t now);       // once per frame, before drawing
uint32_t app_background(void);     // colour behind everything, for gpu_pantalla_empezar
void app_draw(uint64_t now);       // for each screen, between gpu_pantalla_empezar and gpu_pantalla_terminar
void app_stop(void);
