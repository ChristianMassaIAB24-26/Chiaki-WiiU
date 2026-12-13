// Audio output through AX (sndcore2): two voices (left/right) looping over ring buffers.
//
// Chiaki's Opus decoder pushes interleaved s16 PCM from its own thread. We
// de-interleave it into one ring buffer per channel; an AX frame callback (every
// ~3 ms) tracks the play head, silences what has already been played and resyncs
// after underruns, so a late packet can never replay old samples.
//
// The voice setup (offsets, mixer, sample rate, starting both voices together) is the one GreenU uses on a real
// console. `audio=0` in chiaki.conf disables this module.
#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include <coreinit/cache.h>
#include <coreinit/spinlock.h>
#include <sndcore2/core.h>
#include <sndcore2/device.h>
#include <sndcore2/voice.h>

#define RING_SAMPLES 16384u            // per channel, power of two (~340 ms at 48 kHz)
#define RING_MASK (RING_SAMPLES - 1u)
#define MAX_BUFFERED 9600u             // 200 ms: drop incoming audio beyond this to bound latency
#define MIN_AHEAD 144u                 // one AX frame: closer than this to the play head is too late
#define RESYNC_AHEAD 720u              // 15 ms of silence inserted after an underrun

static int16_t *ring[2];
static AXVoice *voices[2];
static bool running;
static uint32_t src_channels = 2;
static uint32_t src_rate = 48000;

static OSSpinLock lock;
static uint64_t write_abs;    // absolute sample index of the next sample to write
static uint64_t play_abs;     // absolute sample index at the play head
static uint64_t cleared_abs;  // everything before this has been silenced after playing
static uint32_t last_offset;

// On a real console one start out of eight left the play head still: everything was dropped and nothing was heard.
#define STUCK_FRAMES 30                // frames of 10 ms dropped in a row without the play head moving
static volatile uint32_t callbacks;    // AX frames seen
static uint64_t stuck_at;
static unsigned stuck_frames, restarts;

static void start_voices(void);
static bool audio_start(void);

static void clear_range(uint64_t from, uint64_t to)
{
  // Zero [from, to) in both rings, handling wrap-around.
  if (to - from >= RING_SAMPLES) {
    from = to - RING_SAMPLES;
  }
  while (from < to) {
    uint32_t start = (uint32_t) (from & RING_MASK);
    uint32_t n = (uint32_t) (to - from);
    if (start + n > RING_SAMPLES)
      n = RING_SAMPLES - start;
    for (int c = 0; c < 2; c++) {
      memset(ring[c] + start, 0, n * sizeof(int16_t));
      DCFlushRange(ring[c] + start, n * sizeof(int16_t));
    }
    from += n;
  }
}

static void ax_frame_callback(void)
{
  if (!running || !voices[0])
    return;

  callbacks++;
  uint32_t offset = AXGetVoiceCurrentOffsetEx(voices[0], ring[0]);

  OSUninterruptibleSpinLock_Acquire(&lock);
  uint32_t cur = offset & RING_MASK;
  play_abs += (cur - last_offset) & RING_MASK;
  last_offset = cur;

  if (cleared_abs < play_abs) {
    clear_range(cleared_abs, play_abs);
    cleared_abs = play_abs;
  }
  if (write_abs < play_abs)
    write_abs = play_abs;
  OSUninterruptibleSpinLock_Release(&lock);
}

static void configure_voice(AXVoice *v, int channel, int16_t *data, float ratio)
{
  AXVoiceBegin(v);
  AXVoiceVeData ve;
  ve.volume = 0x8000;
  ve.delta = 0;
  AXSetVoiceVe(v, &ve);

  // One entry per output channel; the left voice feeds channel 0, the right one channel 1.
  AXVoiceDeviceMixData mix[6];
  memset(mix, 0, sizeof(mix));
  mix[channel].bus[0].volume = 0x8000;
  AXResult mix_tv = AXSetVoiceDeviceMix(v, AX_DEVICE_TYPE_TV, 0, mix);
  AXResult mix_drc = AXSetVoiceDeviceMix(v, AX_DEVICE_TYPE_DRC, 0, mix);
  app_log("audio: voice %d device mix TV=%d DRC=%d (0 = success)", channel, (int) mix_tv, (int) mix_drc);

  AXVoiceOffsets offsets;
  memset(&offsets, 0, sizeof(offsets));
  offsets.dataType = AX_VOICE_FORMAT_LPCM16;
  offsets.loopingEnabled = AX_VOICE_LOOP_ENABLED;
  offsets.loopOffset = 0;
  offsets.endOffset = RING_SAMPLES - 1;
  offsets.currentOffset = 0;
  offsets.data = data;
  AXSetVoiceOffsets(v, &offsets);
  app_log("audio: voice %d ring=%p samples=%u ratio=%.4f", channel, (void *) data, (unsigned) RING_SAMPLES, ratio);

  AXSetVoiceSrcType(v, AX_VOICE_SRC_TYPE_LINEAR);
  AXSetVoiceSrcRatio(v, ratio);

  AXVoiceEnd(v);
}

void audio_init(void)
{
  AXInitParams params;
  memset(&params, 0, sizeof(params));
  params.renderer = AX_INIT_RENDERER_48KHZ;
  params.pipeline = AX_INIT_PIPELINE_SINGLE;
  AXInitWithParams(&params);
}

void audio_fini(void)
{
  audio_stop();
  if (AXIsInit())
    AXQuit();
}

static void start_voices(void)
{
  // both protected while they start: they begin in the same AX frame
  AXVoiceBegin(voices[0]);
  AXVoiceBegin(voices[1]);
  AXSetVoiceState(voices[0], AX_VOICE_STATE_PLAYING);
  AXSetVoiceState(voices[1], AX_VOICE_STATE_PLAYING);
  AXVoiceEnd(voices[1]);
  AXVoiceEnd(voices[0]);
}

static bool audio_start(void)
{
  if (running)
    return true;
  if (!AXIsInit()) {
    app_log("audio: AX is not initialised");
    return false;
  }

  uint32_t out_rate = AXGetInputSamplesPerSec();
  app_log("audio: AX input rate=%u Hz, source %u Hz x %u ch", (unsigned) out_rate,
          (unsigned) src_rate, (unsigned) src_channels);
  if (out_rate == 0)
    out_rate = 48000;
  float ratio = (float) src_rate / (float) out_rate;

  for (int c = 0; c < 2; c++) {
    ring[c] = memalign(0x40, RING_SAMPLES * sizeof(int16_t));
    if (!ring[c])
      goto fail;
    memset(ring[c], 0, RING_SAMPLES * sizeof(int16_t));
    DCFlushRange(ring[c], RING_SAMPLES * sizeof(int16_t));
  }

  OSInitSpinLock(&lock);
  write_abs = play_abs = cleared_abs = 0;
  stuck_at = 0;
  stuck_frames = 0;
  last_offset = 0;

  for (int c = 0; c < 2; c++) {
    voices[c] = AXAcquireVoice(25, NULL, NULL);
    if (!voices[c]) {
      app_log("audio: could not acquire an AX voice");
      goto fail;
    }
    configure_voice(voices[c], c, ring[c], ratio);
  }

  AXRegisterFrameCallback(ax_frame_callback);
  running = true;
  app_log("audio: voices configured, starting playback");

  start_voices();
  return true;

fail:
  running = false;
  for (int c = 0; c < 2; c++) {
    if (voices[c]) {
      AXFreeVoice(voices[c]);
      voices[c] = NULL;
    }
    free(ring[c]);
    ring[c] = NULL;
  }
  return false;
}

uint64_t audio_debug_play_pos(void)
{
  OSUninterruptibleSpinLock_Acquire(&lock);
  uint64_t p = play_abs;
  OSUninterruptibleSpinLock_Release(&lock);
  return p;
}

void audio_stop(void)
{
  if (!running)
    return;
  running = false;

  AXRegisterFrameCallback(NULL);
  for (int c = 0; c < 2; c++) {
    if (voices[c]) {
      AXVoiceBegin(voices[c]);
      AXSetVoiceState(voices[c], AX_VOICE_STATE_STOPPED);
      AXVoiceEnd(voices[c]);
      AXFreeVoice(voices[c]);
      voices[c] = NULL;
    }
    free(ring[c]);
    ring[c] = NULL;
  }
}

void audio_settings_cb(uint32_t channels, uint32_t rate, void *user)
{
  (void) user;
  audio_stop();
  src_channels = channels ? channels : 2;
  src_rate = rate ? rate : 48000;
  app_log("audio: stream settings %u ch @ %u Hz", (unsigned) src_channels, (unsigned) src_rate);
  if (!audio_start())
    app_log("audio: failed to start AX output");
}

void audio_frame_cb(int16_t *buf, size_t samples_per_channel, void *user)
{
  (void) user;
  if (!running || !buf || samples_per_channel == 0)
    return;

  OSUninterruptibleSpinLock_Acquire(&lock);

  g_stats.audio_frames++;
  if (write_abs - play_abs > MAX_BUFFERED) {
    g_stats.audio_dropped++;
    stuck_frames = play_abs == stuck_at ? stuck_frames + 1 : 0;
    stuck_at = play_abs;
    bool stuck = stuck_frames >= STUCK_FRAMES;
    OSUninterruptibleSpinLock_Release(&lock);
    if (stuck) {
      stuck_frames = 0;
      app_log("audio: the output is not moving (AX frames %u, offset %u), starting it again (%u)", (unsigned) callbacks,
              (unsigned) last_offset, ++restarts);
      if (restarts % 2) {
        start_voices();
      } else {  // that was not enough: from scratch
        audio_stop();
        audio_start();
      }
    }
    return;
  }
  // Too close to (or behind) the play head: leave a short silent gap and continue from there.
  if (write_abs < play_abs + MIN_AHEAD) {
    write_abs = play_abs + RESYNC_AHEAD;
    g_stats.audio_resync++;
  }

  size_t remaining = samples_per_channel;
  const int16_t *in = buf;
  while (remaining > 0) {
    uint32_t start = (uint32_t) (write_abs & RING_MASK);
    uint32_t n = (uint32_t) remaining;
    if (start + n > RING_SAMPLES)
      n = RING_SAMPLES - start;

    for (uint32_t i = 0; i < n; i++) {
      int16_t l = in[i * src_channels];
      int16_t r = src_channels > 1 ? in[i * src_channels + 1] : l;
      ring[0][start + i] = l;
      ring[1][start + i] = r;
    }
    DCFlushRange(ring[0] + start, n * sizeof(int16_t));
    DCFlushRange(ring[1] + start, n * sizeof(int16_t));

    in += (size_t) n * src_channels;
    write_abs += n;
    remaining -= n;
  }

  OSUninterruptibleSpinLock_Release(&lock);
}
