// On-console self-tests, run before connecting when debug=1 (or selftest=1) is set.
// They answer, without needing a PlayStation, the questions that decide whether a first
// real session can work: threads/timeouts, loopback sockets (Chiaki's stop pipe), byte-order-
// sensitive code (Chiaki's own unit tests: FEC, crypto, packet parsing), the H.264 decoder
// allocation and the AX audio path (a short 440 Hz beep).
#include "app.h"

#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include <coreinit/time.h>
#include <coreinit/thread.h>

#include <chiaki/common.h>
#include <chiaki/ecdh.h>
#include <chiaki/random.h>
#include <chiaki/stoppipe.h>
#include <chiaki/thread.h>
#include <munit.h>

// Suites compiled into libchiaki-unit.a (build-tests.sh); weak so a suite that failed to compile is skipped.
#define SUITE(name) extern MunitTest name[] __attribute__((weak))
SUITE(tests_seq_num);
SUITE(tests_key_state);
SUITE(tests_feedback);
SUITE(tests_reorder_queue);
SUITE(tests_rpcrypt);
SUITE(tests_gkcrypt);
SUITE(tests_takion);
SUITE(tests_fec);
SUITE(tests_regist);
SUITE(tests_bitstream);

static MunitSuite unit_suites[] = {
  { "/seq_num", tests_seq_num, NULL, 1, MUNIT_SUITE_OPTION_NONE },
  { "/key_state", tests_key_state, NULL, 1, MUNIT_SUITE_OPTION_NONE },
  { "/feedback", tests_feedback, NULL, 1, MUNIT_SUITE_OPTION_NONE },
  { "/reorder_queue", tests_reorder_queue, NULL, 1, MUNIT_SUITE_OPTION_NONE },
  { "/rpcrypt", tests_rpcrypt, NULL, 1, MUNIT_SUITE_OPTION_NONE },
  { "/gkcrypt", tests_gkcrypt, NULL, 1, MUNIT_SUITE_OPTION_NONE },
  { "/takion", tests_takion, NULL, 1, MUNIT_SUITE_OPTION_NONE },
  { "/fec", tests_fec, NULL, 1, MUNIT_SUITE_OPTION_NONE },
  { "/regist", tests_regist, NULL, 1, MUNIT_SUITE_OPTION_NONE },
  { "/bitstream", tests_bitstream, NULL, 1, MUNIT_SUITE_OPTION_NONE },
  { NULL, NULL, NULL, 0, MUNIT_SUITE_OPTION_NONE }
};

static const MunitSuite unit_root = { "/chiaki", NULL, unit_suites, 1, MUNIT_SUITE_OPTION_NONE };

static AppConfig cfg_copy;
static pthread_t thread;
static volatile bool finished;
static volatile bool running;  // the thread still exists (it outlives `finished`)
static char summary[256];
static int checks_failed;
static const char *volatile stage = "";
static volatile bool want_video;  // the decoder test touches GX2: only the main thread may run it

// Every step is written to the card and the file closed at once, so it survives a frozen console that
// has to be switched off. The last "empieza" line with nothing after it is the step that hung.
#define TRACE_PATH APP_DIR "/pruebas.txt"

static void trace(const char *mode, const char *a, const char *b)
{
  FILE *f = fopen(TRACE_PATH, mode);
  if (!f)
    return;
  fprintf(f, "%s %s\n", a, b);
  fclose(f);
}

static void begin(const char *name)
{
  stage = name;
  trace("a", "empieza", name);
  app_log("selftest: %s", name);
  OSSleepTicks(OSMillisecondsToTicks(300));  // let the screen show the name before the step runs
}

static uint64_t now_ms(void)
{
  return (uint64_t) OSTicksToMilliseconds(OSGetTime());
}

static void check(bool ok, const char *what)
{
  app_log("selftest %s: %s", ok ? "ok  " : "FAIL", what);
  trace("a", ok ? "  ok  " : "  FALLA", what);
  if (!ok)
    checks_failed++;
}

// ---- individual checks ---------------------------------------------------------------
static void *quick_thread(void *arg)
{
  *(int *) arg = 42;
  return arg;
}

static void *slow_thread(void *arg)
{
  OSSleepTicks(OSMillisecondsToTicks(400));
  return arg;
}

static void test_environment(void)
{
  uint32_t probe = 0x01020304u;
  bool big_endian = *(uint8_t *) &probe == 0x01;
  check(big_endian && htonl(1) == 1, "host is big-endian and htonl() is the identity");
  app_log("selftest info: sizeof(long)=%u sizeof(time_t)=%u sizeof(sockaddr_storage)=%u", (unsigned) sizeof(long),
          (unsigned) sizeof(time_t), (unsigned) sizeof(struct sockaddr_storage));
}

static void test_threads(void)
{
  ChiakiThread t;
  int value = 0;
  void *ret = NULL;
  ChiakiErrorCode err = chiaki_thread_create(&t, quick_thread, &value);
  check(err == CHIAKI_ERR_SUCCESS, "chiaki_thread_create");
  if (err == CHIAKI_ERR_SUCCESS) {
    err = chiaki_thread_join(&t, &ret);
    check(err == CHIAKI_ERR_SUCCESS && ret == &value && value == 42, "chiaki_thread_join returns the thread's result");
  }

  // timed join: must time out on a slow thread, then succeed after a plain join
  err = chiaki_thread_create(&t, slow_thread, &value);
  if (err == CHIAKI_ERR_SUCCESS) {
    uint64_t t_start = now_ms();
    err = chiaki_thread_timedjoin(&t, NULL, 100);
    uint64_t waited = now_ms() - t_start;
    app_log("selftest info: chiaki_thread_timedjoin(100 ms) -> %d after %u ms", (int) err, (unsigned) waited);
    check(err == CHIAKI_ERR_TIMEOUT && waited >= 80 && waited < 300, "chiaki_thread_timedjoin times out in ~100 ms");
    chiaki_thread_join(&t, NULL);
  }

  // condition variable timeout
  ChiakiMutex m;
  ChiakiCond c;
  chiaki_mutex_init(&m, false);
  chiaki_cond_init(&c);
  chiaki_mutex_lock(&m);
  uint64_t t_start = now_ms();
  err = chiaki_cond_timedwait(&c, &m, 150);
  uint64_t waited = now_ms() - t_start;
  chiaki_mutex_unlock(&m);
  app_log("selftest info: chiaki_cond_timedwait(150 ms) -> %d after %u ms", (int) err, (unsigned) waited);
  check(err == CHIAKI_ERR_TIMEOUT && waited >= 120 && waited < 400, "chiaki_cond_timedwait times out in ~150 ms");
  chiaki_cond_fini(&c);
  chiaki_mutex_fini(&m);
}

static void test_stop_pipe(void)
{
  ChiakiStopPipe sp;
  ChiakiErrorCode err = chiaki_stop_pipe_init(&sp);
  check(err == CHIAKI_ERR_SUCCESS, "chiaki_stop_pipe_init (loopback UDP socket)");
  if (err != CHIAKI_ERR_SUCCESS)
    return;

  uint64_t t_start = now_ms();
  err = chiaki_stop_pipe_sleep(&sp, 100);
  uint64_t waited = now_ms() - t_start;
  check(err == CHIAKI_ERR_TIMEOUT && waited >= 80 && waited < 300, "stop pipe sleep times out in ~100 ms");

  chiaki_stop_pipe_stop(&sp);
  t_start = now_ms();
  err = chiaki_stop_pipe_sleep(&sp, 2000);
  waited = now_ms() - t_start;
  app_log("selftest info: stop pipe after stop() -> %d after %u ms", (int) err, (unsigned) waited);
  check(err == CHIAKI_ERR_CANCELED && waited < 500, "stop pipe wakes up immediately once stopped (loopback works)");
  chiaki_stop_pipe_fini(&sp);
}

static void test_video_decoder(void)
{
  bool ok = video_init(1280, 720);
  check(ok, "H.264 decoder opens (720p textures)");
  video_fini();

  ok = video_init(1920, 1080);
  check(ok, "H.264 decoder opens (1080p textures)");
  video_fini();
}

static void test_audio(void)
{
  if (!cfg_copy.audio) {
    app_log("selftest skip: audio disabled in config");
    return;
  }

  audio_settings_cb(2, 48000, NULL);
  int16_t chunk[480 * 2];
  double phase = 0.0;
  const double step = 2.0 * 3.14159265358979 * 440.0 / 48000.0;
  for (int i = 0; i < 80; i++) {  // 800 ms in real time
    for (int s = 0; s < 480; s++) {
      int16_t v = (int16_t) (sin(phase) * 5000.0);
      phase += step;
      chunk[s * 2] = v;
      chunk[s * 2 + 1] = v;
    }
    audio_frame_cb(chunk, 480, NULL);
    OSSleepTicks(OSMillisecondsToTicks(10));
  }
  OSSleepTicks(OSMillisecondsToTicks(100));
  uint64_t played = audio_debug_play_pos();
  app_log("selftest info: AX play head advanced %u samples; frames=%u dropped=%u resync=%u", (unsigned) played,
          (unsigned) g_stats.audio_frames, (unsigned) g_stats.audio_dropped, (unsigned) g_stats.audio_resync);
  check(played > 20000, "AX voices are playing (you should have heard a short beep from TV/GamePad)");
  audio_stop();
}

// Runs the real Chiaki unit tests (known-answer vectors: FEC, GKCrypt, RPCrypt, Takion packet parsing...).
// munit selects tests by path prefix.
static int run_unit_tests(const char *const *paths, size_t count)
{
  char *argv[24];
  int argc = 0;
  argv[argc++] = (char *) "chiaki-unit";
  argv[argc++] = (char *) "--color";
  argv[argc++] = (char *) "never";
  for (size_t i = 0; i < count && argc < 23; i++)
    argv[argc++] = (char *) paths[i];
  argv[argc] = NULL;
  return munit_suite_main(&unit_root, NULL, argc, argv);
}

static void test_unit_suites(void)
{
  // One at a time, so the trace names the group that fails or hangs. The Takion handshake over loopback
  // is not run on the console: a real connection exercises it anyway.
  static const char *const safe_paths[] = {
    "/chiaki/seq_num", "/chiaki/key_state", "/chiaki/feedback", "/chiaki/reorder_queue", "/chiaki/rpcrypt",
    "/chiaki/gkcrypt", "/chiaki/fec", "/chiaki/regist", "/chiaki/bitstream",
    "/chiaki/takion/av_packet_parse", "/chiaki/takion/send_buffer", "/chiaki/takion/format_congestion",
  };
  for (MunitSuite *su = unit_suites; su->prefix; su++) {
    if (!su->tests)
      app_log("selftest warn: unit suite %s is not part of this build", su->prefix);
  }
  for (size_t i = 0; i < sizeof(safe_paths) / sizeof(safe_paths[0]); i++) {
    begin(safe_paths[i]);
    check(run_unit_tests(&safe_paths[i], 1) == 0, safe_paths[i]);
  }
}

static void test_account_id(void)
{
  // the same account written in both ways (a made-up one)
  uint8_t hex[8], b64[8];
  bool ok = account_id_parse("0123456789abcdef", hex) == ACCOUNT_ID_HEX && account_id_parse("782riWdFIwE=", b64) == ACCOUNT_ID_BASE64
            && memcmp(hex, b64, 8) == 0 && hex[0] == 0xef;
  check(ok, "account id: hexadecimal and base64 give the same bytes");
}

static void test_random(void)
{
  uint8_t a[16], b[16];
  bool ok = chiaki_random_bytes_crypt(a, sizeof(a)) == CHIAKI_ERR_SUCCESS && chiaki_random_bytes_crypt(b, sizeof(b)) == CHIAKI_ERR_SUCCESS;
  check(ok && memcmp(a, b, sizeof(a)) != 0, "random numbers (needed to pair)");
  ChiakiECDH ecdh;
  ok = chiaki_ecdh_init(&ecdh) == CHIAKI_ERR_SUCCESS;
  check(ok, "key exchange (needed to connect)");
  if (ok)
    chiaki_ecdh_fini(&ecdh);
}

static void *selftest_main(void *arg)
{
  (void) arg;
  trace("w", "Chiaki Wii U", APP_VERSION);
  begin("Sistema");
  test_environment();
  test_account_id();
  begin("Numeros aleatorios");
  test_random();
  begin("Hilos y esperas");
  test_threads();
  begin("Red interna");
  test_stop_pipe();
  begin("Video");
  want_video = true;
  while (want_video)
    OSSleepTicks(OSMillisecondsToTicks(10));
  begin("Sonido");
  test_audio();
  test_unit_suites();

  if (checks_failed)
    snprintf(summary, sizeof(summary), "Pruebas que han fallado: %d", checks_failed);
  else
    snprintf(summary, sizeof(summary), "Todas las pruebas han salido bien");
  app_log("selftest: %s", summary);
  trace("a", "fin:", summary);
  finished = true;
  running = false;
  return NULL;
}

bool selftest_start(const AppConfig *cfg)
{
  if (running)
    return false;
  cfg_copy = *cfg;
  finished = false;
  running = true;
  checks_failed = 0;
  stage = "";
  want_video = false;
  snprintf(summary, sizeof(summary), "Probando...");

  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, 1024 * 1024);
  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  if (pthread_create(&thread, &attr, selftest_main, NULL) != 0) {
    snprintf(summary, sizeof(summary), "No se pudo empezar");
    checks_failed = 1;
    app_log("selftest: could not start its thread");
    finished = true;
    running = false;
  }
  pthread_attr_destroy(&attr);
  return true;
}

void selftest_main_step(void)
{
  if (want_video) {
    test_video_decoder();
    want_video = false;
  }
}

const char *selftest_stage(void)
{
  return stage;
}

bool selftest_finished(void)
{
  return finished;
}

const char *selftest_summary(void)
{
  return summary;
}

int selftest_failures(void)
{
  return checks_failed;
}
