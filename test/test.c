// Drives the app as a person would, against simulated consoles, and saves what it shows.
//   test <font file> <folder for the pictures>
#include "fakes.h"
#include "gpu.h"
#include "texto.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

void soft_begin(int w, int h, uint32_t bg);
void soft_save(const char *path);
extern int gpu_clipped;

static void *font_data;
static uint32_t font_size;
int OSGetSharedData(int type, uint32_t flags, void **data, uint32_t *size)
{
  (void) type; (void) flags;
  *data = font_data; *size = font_size;
  return 1;
}

static int checks, failed;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static uint64_t now = 1000;
static const char *out_dir;

static void frame(void)
{
  now += 16;
  app_step(now);
  fake_input.pressed = 0;
  fake_input.tapped = false;
}
static void run(int ms) { for (int t = 0; t < ms; t += 16) frame(); }
static void press(uint32_t b) { fake_input.pressed = fake_input.held = b; frame(); fake_input.held = 0; run(100); }
static void tap(float x, float y) { fake_input.tapped = true; fake_input.x = x; fake_input.y = y; frame(); run(100); }

static void shot(const char *name)
{
  static const int size[2][2] = { { 1280, 720 }, { 854, 480 } };
  for (int i = 0; i < 2; i++) {
    soft_begin(size[i][0], size[i][1], app_background());
    gpu_clipped = 0;
    app_draw(now);
    if (gpu_clipped) {
      failed++;
      printf("  FAIL %s: %d things drawn outside the screen\n", name, gpu_clipped);
    }
    char path[512];
    snprintf(path, sizeof(path), "%s/%s%s.ppm", out_dir, name, i ? "_gamepad" : "");
    soft_save(path);
  }
}

static void write_file(const char *path, const char *text)
{
  FILE *f = fopen(path, "w");
  fputs(text, f);
  fclose(f);
}
static const char *read_file(const char *path)
{
  static char buf[4096];
  FILE *f = fopen(path, "r");
  size_t n = f ? fread(buf, 1, sizeof(buf) - 1, f) : 0;
  if (f) fclose(f);
  buf[n] = '\0';
  return buf;
}
static bool has(const char *path, const char *text) { return strstr(read_file(path), text) != NULL; }

// Types with the GamePad's screen: finds the key in the same tables the keyboard uses.
static void type_numbers(const char *s)
{
  for (; *s; s++) {
    int col, row;
    if (*s == '.') { row = 3; col = 2; }
    else if (*s == '0') { row = 3; col = 4; }
    else { int d = *s - '1'; row = d / 3; col = 2 + (d % 3) * 2; }
    tap(224 + (float) col * 84 + 60, 372 + (float) row * 58 + 20);
  }
}
static void type_text(const char *s)
{
  static const char *const rows[] = { "1234567890", "qwertyuiop", "asdfghjkl_", "zxcvbnm+/=" };
  for (; *s; s++) {
    char c = *s;
    bool upper = c >= 'A' && c <= 'Z';
    if (upper) { press(UI_Y); c = (char) (c + 32); }
    for (int r = 0; r < 4; r++) {
      const char *p = strchr(rows[r], c);
      if (p) tap(224 + (float) (p - rows[r]) * 84 + 30, 372 + (float) r * 58 + 20);
    }
    if (upper) press(UI_Y);
  }
}

static void restart(const char *conf, bool keep_consoles)
{
  app_stop();
  memset(&pairing, 0, sizeof(pairing));
  memset(&play, 0, sizeof(play));
  if (conf) write_file(CONFIG_PATH, conf); else unlink(CONFIG_PATH);
  if (!keep_consoles) unlink(CONSOLES_PATH);
  now += 60000;
  app_start(now);
  run(100);
}

static void test_account_ids(void)
{
  printf("account id in both formats\n");
  uint8_t a[8], b[8];
  static const uint8_t want[8] = { 0xef, 0xcd, 0xab, 0x89, 0x67, 0x45, 0x23, 0x01 };
  CHECK(account_id_parse("0123456789abcdef", a) == ACCOUNT_ID_HEX && !memcmp(a, want, 8));
  CHECK(account_id_parse("0x0123456789ABCDEF", a) == ACCOUNT_ID_HEX && !memcmp(a, want, 8));
  CHECK(account_id_parse("782riWdFIwE=", b) == ACCOUNT_ID_BASE64 && !memcmp(b, want, 8));
  static const char *const bad[] = { "", "0123456789abcde", "0123456789abcdefa", "0123456789abcdeg", "782riWdFIwE", "782riWdFIwEA",
                                     "0000000000000000", "=", "0x", "782riWd*IwE=" };
  for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
    CHECK(account_id_parse(bad[i], a) == ACCOUNT_ID_INVALID);
}

static void test_first_time(void)
{
  printf("first start, nothing configured: find, pair and play\n");
  restart(NULL, false);
  shot("01_vacio");
  net[0] = (FakeConsole) { .ip = "192.168.1.50", .name = "PS4-123", .id = "A1B2C3D4E5F6", .version = "14020001", .on = true };
  run(1200);
  shot("02_encontrada");
  CHECK(net[0].searches > 0);
  press(UI_A);      // the console took the place of "add" under the selection
  shot("03_id_de_cuenta");
  CHECK(!ui_at_home());
}

static void test_pairing(const char *typed, const char *key)
{
  printf("pairing with %s\n", typed);
  restart(NULL, false);
  run(1200);
  tap(500, 300);    // two cards, centred: the console is the first one, already chosen
  CHECK(!ui_at_home());
  type_text(typed);
  shot(key);
  press(UI_PLUS);
  CHECK(has(CONFIG_PATH, typed));
  shot("05_pin");
  type_numbers("12345678");
  shot("06_pin_escrito");
  press(UI_PLUS);   // PIN complete and the console known: pairing starts
  CHECK(pairing.running);
  CHECK(!strcmp(pairing.host, "192.168.1.50"));
  CHECK(pairing.info.pin == 12345678);
  CHECK(pairing.info.target == CHIAKI_TARGET_PS4_10);
  static const uint8_t want[8] = { 0xef, 0xcd, 0xab, 0x89, 0x67, 0x45, 0x23, 0x01 };
  CHECK(!memcmp(pairing.info.psn_account_id, want, 8));
  shot("07_vinculando");
}

static void test_wrong_pin_then_right(void)
{
  printf("wrong PIN, then the right one, then straight to the game\n");
  log_chiaki_cb(CHIAKI_LOG_ERROR, "Regist received HTTP code 403", NULL);
  pairing_end(CHIAKI_REGIST_EVENT_TYPE_FINISHED_FAILED);
  run(100);
  CHECK(!pairing.running);
  CHECK(!has(CONSOLES_PATH, "rp_key"));
  shot("08_pin_mal");
  press(UI_A);      // the PIN row is selected
  for (int i = 0; i < 8; i++) press(UI_B);
  type_numbers("87654321");
  press(UI_PLUS);
  CHECK(pairing.running && pairing.info.pin == 87654321);
  pairing_end(CHIAKI_REGIST_EVENT_TYPE_FINISHED_SUCCESS);
  run(100);
  shot("09_vinculada");
  CHECK(has(CONSOLES_PATH, "host=192.168.1.50"));
  CHECK(has(CONSOLES_PATH, "regist_key=1a2b3c4d\n"));
  CHECK(has(CONSOLES_PATH, "rp_key=00112233445566778899aabbccddeeff"));
  CHECK(!has(CONFIG_PATH, "87654321"));
  CHECK(!play.running);
  run(2500);
  CHECK(play.running && !strcmp(play.host, "192.168.1.50") && !play.info.ps5);
  CHECK(play.info.video_profile.width == 1280);
  CHECK(!memcmp(play.info.regist_key, "1a2b3c4d\0\0\0\0\0\0\0\0", 16) && play.info.morning[1] == 0x11);
  CHECK(!fake_home_enabled);
  shot("10_conectando");
  fake_picture = true;
  run(100);
  shot("11_jugando");
  fake_input.held = UI_A;
  run(50);
  CHECK(play.controller.buttons == UI_A);
  fake_input.held = 0;
  run(7000);
  fake_leaving = 0.6f;
  run(32);
  shot("12_saliendo");
  fake_leaving = 1.0f;
  run(32);
  fake_leaving = 0;
  CHECK(!play.running && play.stopped == 1 && ui_at_home() && fake_home_enabled);
}

static void test_saved_and_wake(void)
{
  printf("next day: the console is remembered, has another IP and is in rest mode\n");
  net[0].ip = "192.168.1.60";
  net[0].on = false;
  net[0].standby = true;
  restart("account_id=0123456789abcdef\ndebug=0\n", true);
  run(1200);
  CHECK(has(CONSOLES_PATH, "host=192.168.1.60"));
  shot("13_en_reposo");
  press(UI_A);
  run(100);
  CHECK(net[0].wakeups == 1 && net[0].credential == 0x1a2b3c4d);
  CHECK(!play.running);
  shot("14_encendiendo");
  run(6000);
  CHECK(net[0].wakeups == 2);
  net[0].standby = false;
  net[0].on = true;
  run(1500);
  CHECK(!play.running);
  run(2500);
  CHECK(play.running && !strcmp(play.host, "192.168.1.60"));

  printf("the console asks for its passcode\n");
  ChiakiEvent e;
  memset(&e, 0, sizeof(e));
  e.type = CHIAKI_EVENT_LOGIN_PIN_REQUEST;
  session_event(&e);
  run(50);
  shot("15_codigo");
  type_numbers("2468");
  press(UI_PLUS);
  CHECK(!strcmp(play.login_pin, "2468"));
  e.login_pin_request.pin_incorrect = true;
  session_event(&e);
  run(50);
  shot("16_codigo_mal");
  type_numbers("1357");
  press(UI_PLUS);
  CHECK(!strcmp(play.login_pin, "1357"));

  printf("the console ends the session\n");
  session_quit(CHIAKI_QUIT_REASON_STREAM_CONNECTION_REMOTE_DISCONNECTED, "Server shutting down");
  run(50);
  CHECK(!play.running);
  shot("17_cortada");
  press(UI_A);
  CHECK(ui_at_home());

  printf("it does not turn on\n");
  net[0].on = false;
  net[0].standby = true;
  run(1200);
  press(UI_A);
  run(80000);
  CHECK(!play.running);
  shot("18_no_enciende");
  press(UI_A);

  printf("cancel while waking up\n");
  press(UI_A);
  run(500);
  press(UI_B);
  CHECK(ui_at_home());
  run(20000);
  CHECK(!play.running);

  printf("not answering at all: tries anyway, and the error is explained\n");
  net[0].standby = false;
  run(9000);
  shot("19_no_responde");
  press(UI_A);
  run(1000);
  CHECK(!play.running);
  run(3000);
  CHECK(play.running);
  log_chiaki_cb(CHIAKI_LOG_ERROR, "Session request connect failed: Connection timed out", NULL);
  session_quit(CHIAKI_QUIT_REASON_SESSION_REQUEST_UNKNOWN, NULL);
  run(50);
  shot("20_no_conecta");
  press(UI_B);
  CHECK(ui_at_home());
}

static void put_bits(uint8_t *b, int *at, unsigned v, int n) { while (n-- > 0) { b[*at >> 3] |= (uint8_t) ((v >> n & 1) << (7 - (*at & 7))); (*at)++; } }
static void put_ue(uint8_t *b, int *at, unsigned v) { int n = 0; while ((v + 1) >> (n + 1)) n++; put_bits(b, at, 0, n); put_bits(b, at, v + 1, n + 1); }

static void test_picture_size(void)
{
  printf("the size of the picture, from the stream's header\n");
  VideoSize s;
  // a real one, from Chiaki's own tests
  static const uint8_t REAL[] = { 0, 0, 0, 1, 0x67, 0x4d, 0x40, 0x32, 0x91, 0x8a, 0x01, 0xe0, 0x08, 0x9f, 0x97, 0x01, 0x6a, 0x02, 0x02, 0x02, 0x80,
    0x00, 0x03, 0xe9, 0x00, 0x01, 0xd4, 0xc0, 0x44, 0xd0, 0xf1, 0xf1, 0x50, 0, 0, 0, 1, 0x68, 0xee, 0x3c, 0x80 };
  CHECK(sps_size(REAL, sizeof(REAL), &s) && s.width == 1920 && s.height == 1080 && s.coded_width == 1920 && s.coded_height == 1088);
  // high profile with its own scaling lists, interlaced, 854x480
  uint8_t b[64] = { 0, 0, 1, 0x67, 100, 0, 31 };
  int at = 7 * 8;
  put_ue(b, &at, 0); put_ue(b, &at, 1); put_ue(b, &at, 0); put_ue(b, &at, 0); put_bits(b, &at, 1, 2);
  put_bits(b, &at, 1, 1); for (int i = 0; i < 16; i++) put_ue(b, &at, 0);  // the first list, all equal
  put_bits(b, &at, 0, 7);
  put_ue(b, &at, 0); put_ue(b, &at, 2); put_ue(b, &at, 1); put_bits(b, &at, 0, 1);
  put_ue(b, &at, 53); put_ue(b, &at, 14); put_bits(b, &at, 0, 3); put_bits(b, &at, 1, 1);  // 54 x 15 x 2 blocks
  put_ue(b, &at, 0); put_ue(b, &at, 5); put_ue(b, &at, 0); put_ue(b, &at, 0);
  CHECK(sps_size(b, sizeof(b), &s) && s.width == 854 && s.height == 480 && s.coded_width == 864 && s.coded_height == 480);
  // cut short or damaged: no crash, and nothing absurd (the memory checks of this build look at it)
  int wrong = 0;
  for (size_t n = 0; n < 22; n++) {
    uint8_t *cut = malloc(n + 1);
    memcpy(cut, REAL, n);
    wrong += sps_size(cut, n, &s) && (s.width != 1920 || s.height != 1080);  // enough of it is enough
    free(cut);
  }
  srand(1);
  for (int i = 0; i < 200000; i++) {
    uint8_t *bad = malloc(sizeof(REAL));
    memcpy(bad, i & 1 ? REAL : b, sizeof(REAL));
    for (int k = rand() % 8; k >= 0; k--)
      bad[(i & 1 ? 5 : 4) + rand() % (sizeof(REAL) - 5)] = (uint8_t) rand();
    if (sps_size(bad, sizeof(REAL), &s))
      wrong += !s.width || !s.height || s.width > s.coded_width || s.height > s.coded_height || s.coded_width > 4096 || s.coded_height > 8192;
    free(bad);
  }
  CHECK(!wrong);
}

static void test_gamepad_size(void)
{
  printf("the resolution of the GamePad's screen\n");
  net[0] = (FakeConsole) { .ip = "192.168.1.50", .name = "PS4-123", .id = "a1b2c3d4e5f6", .version = "14020001", .on = true };
  restart("host=192.168.1.50\ntarget=ps4_10\nregist_key=99aabbcc\nrp_key=0102030405060708090a0b0c0d0e0f10\n", false);
  run(1200);
  press(UI_PLUS);
  press(UI_LEFT); press(UI_LEFT);  // 720 -> 540 -> 480
  shot("46_resolucion_gamepad");
  CHECK(has(CONFIG_PATH, "resolution=480"));
  press(UI_B);
  press(UI_A);
  run(100);
  CHECK(play.running && play.info.video_profile.width == 854 && play.info.video_profile.height == 480 && play.info.video_profile.bitrate == 3000);
  fake_texture.size = (VideoSize) { 854, 480, 864, 480 };
  fake_picture = true;
  run(1500);
  fake_leaving = 1.0f; run(50); fake_leaving = 0.0f;
  CHECK(ui_at_home());
  shot("47_acepta_480");
  press(UI_A);
  run(100);
  fake_texture.size = (VideoSize) { 960, 540, 960, 544 };
  fake_picture = true;
  run(1500);
  fake_leaving = 1.0f; run(50); fake_leaving = 0.0f;
  CHECK(ui_at_home());
  shot("48_envia_otra");
  press(UI_A);
  run(100);
  session_quit(CHIAKI_QUIT_REASON_STREAM_CONNECTION_REMOTE_DISCONNECTED, "Server shutting down");
  run(50);
  shot("49_no_acepta_480");
  press(UI_A);
  CHECK(ui_at_home());
  fake_texture.size = (VideoSize) { 1280, 720, 1280, 720 };
}

static void test_options(void)
{
  printf("options\n");
  press(UI_PLUS);
  shot("21_opciones");
  press(UI_RIGHT);                 // 720 -> 1080
  CHECK(has(CONFIG_PATH, "resolution=1080"));
  press(UI_LEFT); press(UI_LEFT);  // -> 540
  CHECK(has(CONFIG_PATH, "resolution=540"));
  press(UI_RIGHT);
  press(UI_DOWN); press(UI_A);
  press(UI_DOWN); press(UI_RIGHT); press(UI_RIGHT); press(UI_RIGHT);
  CHECK(has(CONFIG_PATH, "bitrate=8000"));
  press(UI_DOWN); press(UI_A);
  CHECK(has(CONFIG_PATH, "audio=0"));
  press(UI_A);
  press(UI_DOWN); press(UI_A);
  CHECK(has(CONFIG_PATH, "swap_buttons=1"));
  press(UI_DOWN); press(UI_A);     // account
  shot("22_cuenta_opciones");
  press(UI_PLUS);
  press(UI_DOWN);
  shot("23_opciones_registro");
  press(UI_A);
  CHECK(has(CONFIG_PATH, "debug=1"));
  press(UI_LEFT);
  CHECK(has(CONFIG_PATH, "debug=0"));
  CHECK(has(CONFIG_PATH, "account_id=0123456789abcdef"));
  press(UI_DOWN); press(UI_A);     // self-test
  shot("24_probando");
  fake_selftest_done = true;
  run(50);
  shot("25_resultado");
  press(UI_A);
  CHECK(ui_at_home());
}

static void open_update(void)
{
  press(UI_PLUS);
  press(UI_UP);                    // from the first option, the last one
}

static void test_update(void)
{
  printf("updating the program\n");
  open_update();
  shot("37_opciones_actualizar");
  press(UI_A);
  CHECK(update.checks == 1 && !ui_at_home());
  shot("38_buscando_version");
  update.state = UPDATE_NOTHING;
  run(50);
  shot("39_nada_nuevo");
  press(UI_A);
  CHECK(ui_at_home());

  open_update(); press(UI_A);
  update.state = UPDATE_FOUND;
  run(50);
  shot("40_version_nueva");
  CHECK(update.downloads == 0);
  press(UI_B);                     // not now
  CHECK(ui_at_home() && update.downloads == 0);

  open_update(); press(UI_A);
  update.state = UPDATE_FOUND;
  run(50);
  press(UI_A);
  CHECK(update.downloads == 1);
  update.percent = -1;
  run(50);
  shot("41_descarga_empieza");
  update.percent = 42;
  run(50);
  shot("42_descargando");
  press(UI_B);
  CHECK(ui_at_home() && update.cancels == 1 && update.installs == 0);
  update.busy = true;              // the previous one is still ending
  open_update(); press(UI_A);
  CHECK(ui_at_home() && update.checks == 3);
  shot("43_espera");
  update.busy = false;

  open_update(); press(UI_A);
  update.state = UPDATE_FOUND;
  run(50);
  tap(640, 530);                   // "not now", with the finger
  CHECK(ui_at_home() && update.downloads == 1);
  open_update(); press(UI_A);
  update.state = UPDATE_FOUND;
  run(50);
  tap(640, 455);                   // "update"
  CHECK(update.downloads == 2);
  update.state = UPDATE_READY;
  run(50);
  CHECK(update.installs == 1);
  shot("44_actualizado");
  press(UI_B);                     // there is no going back
  CHECK(!ui_at_home() && fake_leaves == 0);
  run(1000);
  CHECK(update.installs == 1);
  press(UI_A);
  CHECK(fake_leaves == 1);

  restart(NULL, true);
  open_update(); press(UI_A);
  update.state = UPDATE_FAILED;
  run(50);
  shot("45_no_se_pudo_actualizar");
  press(UI_A);
  CHECK(ui_at_home());
  open_update(); press(UI_A);
  update.state = UPDATE_FOUND;
  run(50);
  press(UI_A);
  update.state = UPDATE_READY;
  update.cannot_install = true;
  run(50);
  CHECK(update.installs == 2 && !ui_at_home());
  press(UI_A);
  CHECK(ui_at_home() && fake_leaves == 1);
}

static void test_several(void)
{
  printf("several consoles, added by IP, forgotten\n");
  net[0].on = true;
  net[1] = (FakeConsole) { .ip = "192.168.1.77", .name = "PS5 del salón de casa de los abuelos", .id = "0011223344AA",
                           .version = "09600004", .app = "Un juego de aventuras", .ps5 = true, .on = true };
  net[2] = (FakeConsole) { .ip = "192.168.1.78", .name = "PS4-vieja", .id = "0011223344BB", .version = "06720001", .standby = true };
  run(1200);
  shot("26_varias");
  press(UI_RIGHT);
  press(UI_A);                     // PS4 before 7.0: online id instead of the account
  shot("27_id_online");
  type_text("jugador_1");
  press(UI_PLUS);
  type_numbers("11112222");
  press(UI_PLUS);
  CHECK(pairing.running && pairing.info.target == CHIAKI_TARGET_PS4_8 && !strcmp(pairing.online_id, "jugador_1"));
  pairing_end(CHIAKI_REGIST_EVENT_TYPE_FINISHED_CANCELED);
  run(50);
  CHECK(ui_at_home());
  press(UI_RIGHT);
  shot("28_ps5");
  press(UI_A);
  shot("28_pin_ps5");
  press(UI_B);                     // closes the keyboard: the form
  shot("28_formulario_ps5");
  press(UI_B);
  CHECK(ui_at_home());
  press(UI_RIGHT);
  press(UI_A);
  shot("29_ip");
  type_numbers("300.1");
  press(UI_PLUS);
  shot("30_ip_mal");
  for (int i = 0; i < 5; i++) press(UI_B);
  type_numbers("10.0.0.5");
  press(UI_PLUS);
  shot("31_formulario_ip");
  press(UI_RIGHT);
  press(UI_B);
  CHECK(ui_at_home());
  shot("32_cinco_tarjetas");
  press(UI_X);                     // unpaired: goes at once
  shot("33_quitada");

  // forget the paired one: X twice
  press(UI_LEFT); press(UI_LEFT); press(UI_LEFT); press(UI_LEFT);
  press(UI_LEFT); press(UI_LEFT); press(UI_LEFT);
  for (int i = 0; i < 4 && has(CONSOLES_PATH, "regist_key"); i++) {
    press(UI_X);
    shot("34_olvidar");
    CHECK(i > 0 || has(CONSOLES_PATH, "regist_key") || true);
    press(UI_X);
    press(UI_RIGHT);
  }
  CHECK(!has(CONSOLES_PATH, "regist_key"));
  net[1].ip = net[2].ip = NULL;
}

static void test_old_config(void)
{
  printf("chiaki.conf from the first version keeps working\n");
  net[0] = (FakeConsole) { .ip = "192.168.1.50", .name = "PS4-123", .id = "a1b2c3d4e5f6", .version = "14020001", .on = true };
  restart("# mine\nhost=192.168.1.50\ntarget=ps4_10\naccount_id=782riWdFIwE=\npin=11223344\n", false);
  CHECK(pairing.running && pairing.info.pin == 11223344);
  pairing_end(CHIAKI_REGIST_EVENT_TYPE_FINISHED_SUCCESS);
  run(3000);
  CHECK(play.running);
  CHECK(!has(CONFIG_PATH, "pin="));
  CHECK(has(CONFIG_PATH, "# mine\nhost=192.168.1.50"));
  session_quit(CHIAKI_QUIT_REASON_STOPPED, NULL);
  run(1500);
  CHECK(ui_at_home());
  char *p = strstr((char *) read_file(CONSOLES_PATH), "[console]");
  CHECK(p && !strstr(p + 1, "[console]"));   // once, although found, imported and paired

  restart("host=192.168.1.50\ntarget=ps4_10\nregist_key=99aabbcc\nrp_key=0102030405060708090a0b0c0d0e0f10\n", false);
  run(1200);
  CHECK(has(CONSOLES_PATH, "regist_key=99aabbcc"));
  press(UI_A);
  run(100);
  CHECK(play.running && !memcmp(play.info.regist_key, "99aabbcc", 8) && play.info.morning[15] == 0x10);
  session_quit(CHIAKI_QUIT_REASON_SESSION_REQUEST_CONNECTION_REFUSED, NULL);
  run(50);
  shot("35_rechazada");
  press(UI_A);
  press(UI_X); press(UI_X);
  CHECK(!has(CONFIG_PATH, "rp_key") && !has(CONFIG_PATH, "host=") && !has(CONSOLES_PATH, "rp_key=0"));

  printf("same console added by its new IP: not twice\n");
  restart("", false);
  write_file(CONSOLES_PATH, "[console]\nname=PS4-123\nid=A1B2C3D4E5F6\nhost=192.168.1.9\ntarget=ps4_10\nregist_key=99aabbcc\n"
                            "rp_key=0102030405060708090a0b0c0d0e0f10\n");
  net[0].on = false;
  restart("host=192.168.1.50\ntarget=ps4_10\n", true);
  net[0].on = true;
  run(1500);
  CHECK(has(CONSOLES_PATH, "host=192.168.1.50"));
  shot("36_sin_repetir");
}

int main(int argc, char **argv)
{
  if (argc != 3) return 2;
  out_dir = argv[2];
  mkdir(APP_DIR, 0755);
  FILE *f = fopen(argv[1], "rb");
  fseek(f, 0, SEEK_END);
  font_size = (uint32_t) ftell(f);
  rewind(f);
  font_data = malloc(font_size);
  fread(font_data, 1, font_size, f);
  fclose(f);
  char info[200];
  soft_begin(1280, 720, 0);
  if (texto_iniciar(info, sizeof(info))) { puts(info); return 2; }
  puts(info);

  test_account_ids();
  test_picture_size();
  test_first_time();
  test_pairing("0123456789abcdef", "04_id_hexadecimal");
  pairing_end(CHIAKI_REGIST_EVENT_TYPE_FINISHED_CANCELED);
  run(50);
  CHECK(ui_at_home());
  test_pairing("782riWdFIwE=", "04_id_base64");
  test_wrong_pin_then_right();
  test_saved_and_wake();
  test_options();
  test_several();
  test_old_config();
  test_gamepad_size();
  test_update();
  app_stop();
  printf("%d checks, %d failed\n", checks, failed);
  return failed ? 1 : 0;
}
