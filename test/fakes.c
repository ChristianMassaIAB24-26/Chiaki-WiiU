#include "fakes.h"

#include <arpa/inet.h>
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>

// ---- the network: discover.c and Chiaki's discovery.c are built with sendto/recvfrom pointing here --------

FakeConsole net[4];
static struct { char text[512]; char ip[32]; } queue[64];
static int queued;

ssize_t test_sendto(int s, const void *buf, size_t len, int flags, const struct sockaddr *to, socklen_t to_len)
{
  (void) s; (void) flags; (void) to_len;
  const struct sockaddr_in *a = (const struct sockaddr_in *) to;
  bool all = a->sin_addr.s_addr == htonl(INADDR_BROADCAST);
  int port = ntohs(a->sin_port);
  for (int i = 0; i < 4; i++) {
    FakeConsole *c = &net[i];
    if (!c->ip || port != (c->ps5 ? 9302 : 987) || (!all && a->sin_addr.s_addr != inet_addr(c->ip)))
      continue;
    if (!strncmp(buf, "WAKEUP", 6)) {
      c->wakeups++;
      const char *cred = strstr(buf, "user-credential:");
      c->credential = cred ? strtoull(cred + 16, NULL, 10) : 0;
    } else if (!strncmp(buf, "SRCH", 4) && strstr(buf, c->ps5 ? "00030010" : "00020020")) {
      c->searches++;
      if ((c->on || c->standby) && queued < 64) {
        snprintf(queue[queued].ip, sizeof(queue[queued].ip), "%s", c->ip);
        snprintf(queue[queued++].text, 512,
                 "HTTP/1.1 %s\nhost-id:%s\nhost-type:%s\nhost-name:%s\nhost-request-port:997\n"
                 "device-discovery-protocol-version:%s\nsystem-version:%s\n%s%s%s",
                 c->standby ? "620 Server Standby" : "200 Ok", c->id, c->ps5 ? "PS5" : "PS4", c->name,
                 c->ps5 ? "00030010" : "00020020", c->version, c->app ? "running-app-name:" : "", c->app ? c->app : "",
                 c->app ? "\n" : "");
      }
    }
  }
  return (ssize_t) len;
}

ssize_t test_recvfrom(int s, void *buf, size_t len, int flags, struct sockaddr *from, socklen_t *from_len)
{
  (void) s; (void) flags;
  if (!queued) {
    errno = EAGAIN;
    return -1;
  }
  size_t n = strlen(queue[0].text);
  if (n > len) n = len;
  memcpy(buf, queue[0].text, n);
  struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(987) };
  a.sin_addr.s_addr = inet_addr(queue[0].ip);
  memcpy(from, &a, sizeof(a));
  *from_len = sizeof(a);
  memmove(&queue[0], &queue[1], sizeof(queue[0]) * (size_t) --queued);
  return (ssize_t) n;
}

// ---- pairing ---------------------------------------------------------------------

struct FakePairing pairing;

ChiakiErrorCode chiaki_regist_start(ChiakiRegist *r, ChiakiLog *log, const ChiakiRegistInfo *info, ChiakiRegistCb cb, void *user)
{
  (void) r; (void) log; (void) user;
  memset(&pairing, 0, sizeof(pairing));
  pairing.running = true;
  pairing.info = *info;
  snprintf(pairing.host, sizeof(pairing.host), "%s", info->host);
  snprintf(pairing.online_id, sizeof(pairing.online_id), "%s", info->psn_online_id ? info->psn_online_id : "");
  pairing.cb = cb;
  return CHIAKI_ERR_SUCCESS;
}

void pairing_end(ChiakiRegistEventType type)
{
  ChiakiRegisteredHost h;
  memset(&h, 0, sizeof(h));
  memcpy(h.rp_regist_key, "1a2b3c4d", 8);
  for (int i = 0; i < 16; i++)
    h.rp_key[i] = (uint8_t) (i * 17);
  static const uint8_t mac[6] = { 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6 };
  memcpy(h.server_mac, mac, 6);
  strcpy(h.server_nickname, "PS4-123");
  ChiakiRegistEvent e = { .type = type, .registered_host = type == CHIAKI_REGIST_EVENT_TYPE_FINISHED_SUCCESS ? &h : NULL };
  pairing.cb(&e, NULL);
}

void chiaki_regist_stop(ChiakiRegist *r) { (void) r; pairing.stopped = true; pairing_end(CHIAKI_REGIST_EVENT_TYPE_FINISHED_CANCELED); }
void chiaki_regist_fini(ChiakiRegist *r) { (void) r; pairing.running = false; }

// ---- session ---------------------------------------------------------------------

struct FakeSession play;

ChiakiErrorCode chiaki_session_init(ChiakiSession *s, ChiakiConnectInfo *ci, ChiakiLog *log)
{
  memset(s, 0, sizeof(*s));
  s->log = log;
  play.info = *ci;
  snprintf(play.host, sizeof(play.host), "%s", ci->host);
  play.login_pin[0] = '\0';
  return CHIAKI_ERR_SUCCESS;
}
ChiakiErrorCode chiaki_session_start(ChiakiSession *s) { play.cb = s->event_cb; play.running = true; play.started++; return CHIAKI_ERR_SUCCESS; }
ChiakiErrorCode chiaki_session_stop(ChiakiSession *s) { (void) s; play.stopped++; return CHIAKI_ERR_SUCCESS; }
ChiakiErrorCode chiaki_session_join(ChiakiSession *s) { (void) s; return CHIAKI_ERR_SUCCESS; }
void chiaki_session_fini(ChiakiSession *s) { (void) s; play.running = false; }
ChiakiErrorCode chiaki_session_set_controller_state(ChiakiSession *s, ChiakiControllerState *c) { (void) s; play.controller = *c; return CHIAKI_ERR_SUCCESS; }
ChiakiErrorCode chiaki_session_set_login_pin(ChiakiSession *s, const uint8_t *pin, size_t n)
{
  (void) s;
  snprintf(play.login_pin, sizeof(play.login_pin), "%.*s", (int) n, (const char *) pin);
  return CHIAKI_ERR_SUCCESS;
}
void chiaki_connect_video_profile_preset(ChiakiConnectVideoProfile *p, ChiakiVideoResolutionPreset r, ChiakiVideoFPSPreset f)
{
  static const unsigned size[5][3] = { { 0 }, { 640, 360, 2000 }, { 960, 540, 6000 }, { 1280, 720, 10000 }, { 1920, 1080, 15000 } };
  p->width = size[r][0]; p->height = size[r][1]; p->bitrate = size[r][2]; p->max_fps = f;
}
const char *chiaki_quit_reason_string(ChiakiQuitReason r) { (void) r; return "Unknown Session Request Error"; }
void session_event(ChiakiEvent *e) { play.cb(e, NULL); }
void session_quit(ChiakiQuitReason r, const char *text)
{
  ChiakiEvent e;
  memset(&e, 0, sizeof(e));
  e.type = CHIAKI_EVENT_QUIT;
  e.quit.reason = r;
  e.quit.reason_str = text;
  session_event(&e);
}

const char *chiaki_error_string(ChiakiErrorCode e) { (void) e; return "error"; }
ChiakiErrorCode chiaki_lib_init(void) { return CHIAKI_ERR_SUCCESS; }
void chiaki_opus_decoder_init(ChiakiOpusDecoder *d, ChiakiLog *l) { (void) d; (void) l; }
void chiaki_opus_decoder_fini(ChiakiOpusDecoder *d) { (void) d; }
void chiaki_opus_decoder_get_sink(ChiakiOpusDecoder *d, ChiakiAudioSink *s) { (void) d; memset(s, 0, sizeof(*s)); }

// ---- the Wii U ---------------------------------------------------------------------

AppStats g_stats;
bool fake_picture, fake_selftest_done;
UiInput fake_input;
float fake_leaving;
int fake_home_enabled = 1;
yuv_texture_t fake_texture = { .size = { 1280, 720, 1280, 720 } };
static char problem[160];

void app_log(const char *fmt, ...)
{
  if (!getenv("VERBOSE")) return;
  va_list a;
  va_start(a, fmt); printf("    . "); vprintf(fmt, a); printf("\n"); va_end(a);
}
void log_configure(int level, const char *host) { (void) level; (void) host; }
int log_level(void) { return 0; }
void log_clear_problem(void) { problem[0] = '\0'; }
void log_get_problem(char *out, size_t n) { snprintf(out, n, "%s", problem); }
void log_chiaki_cb(ChiakiLogLevel l, const char *m, void *u) { (void) u; if (l == CHIAKI_LOG_ERROR && !problem[0]) snprintf(problem, sizeof(problem), "%s", m); app_log("chiaki: %s", m); }
bool selftest_start(const AppConfig *c) { (void) c; fake_selftest_done = false; return true; }
bool selftest_finished(void) { return fake_selftest_done; }
void selftest_main_step(void) {}
const char *selftest_stage(void) { return "Video"; }
int selftest_failures(void) { return 0; }
const char *selftest_summary(void) { return "Todas las pruebas han salido bien"; }
bool video_init(uint32_t w, uint32_t h) { (void) w; (void) h; return true; }
void video_fini(void) {}
bool video_sample_cb(uint8_t *b, size_t n, int32_t l, bool r, void *u) { (void) b; (void) n; (void) l; (void) r; (void) u; return true; }
yuv_texture_t *video_take_frame(void) { if (!fake_picture) return NULL; fake_picture = false; return &fake_texture; }
void audio_settings_cb(uint32_t c, uint32_t r, void *u) { (void) c; (void) r; (void) u; }
void audio_frame_cb(int16_t *b, size_t n, void *u) { (void) b; (void) n; (void) u; }
void audio_stop(void) {}
void input_menu(UiInput *in) { *in = fake_input; }
float input_game(ChiakiControllerState *s, bool swap) { (void) swap; s->buttons = fake_input.held; return fake_leaving; }
void input_set_playing(bool p) { (void) p; }
int wiiu_proc_in_foreground(void) { return 1; }
void wiiu_proc_set_home_enabled(int e) { fake_home_enabled = e; }

// random numbers: the real ones need the console
void chiaki_wiiu_entropy_init(void) {}
ChiakiErrorCode chiaki_random_bytes_crypt(uint8_t *b, size_t n) { while (n--) *b++ = 7; return CHIAKI_ERR_SUCCESS; }

void chiaki_wiiu_net_take(unsigned v[4]) { memset(v, 0, 4 * sizeof(*v)); }

// ---- the updater (the real one is tested in test/update) ---------------------------------------------------------

struct FakeUpdate update;
int fake_leaves;
bool update_check(void) { if (update.busy) return false; update.checks++; update.state = UPDATE_CHECKING; return true; }
bool update_download(void) { update.downloads++; update.state = UPDATE_DOWNLOADING; return true; }
void update_cancel(void) { update.cancels++; update.state = UPDATE_IDLE; }
void update_stop(void) {}
UpdateState update_state(void) { return update.state; }
int update_percent(void) { return update.percent; }
const char *update_version(void) { return "0.9.0"; }
const char *update_error(void) { return "No se pudo hablar con GitHub. Comprueba que la Wii U tiene conexión a Internet y vuelve a intentarlo."; }
const char *update_error_raw(void) { return "api.github.com: name not found (8)"; }
bool update_install(void) { update.installs++; return !update.cannot_install; }
void wiiu_proc_stop_running(void) { fake_leaves++; }
