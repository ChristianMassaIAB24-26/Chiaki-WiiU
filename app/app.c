// What the app does: find consoles, pair them, wake them up, play. The menus are in ui.c and everything that
// needs the Wii U itself is behind app.h, so this file also runs on a computer (test).
//
// Runs on the main thread except the callbacks Chiaki fires from its own threads (video, audio, session events,
// result of the pairing).
#include "app.h"

#include "discover.h"
#include "gpu.h"
#include "update.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <chiaki/common.h>
#include <chiaki/opusdecoder.h>
#include <chiaki/random.h>
#include <chiaki/regist.h>
#include <chiaki/session.h>

#define FIND_MS 3000          // how long to wait for a console to answer before trying anyway
#define WAKE_EVERY_MS 5000
#define WAKE_MS 75000         // a PS4 takes about half a minute to leave rest mode
#define SETTLE_MS 2000        // from "on" to ready for Remote Play (also after pairing)
#define SELFTEST_MS 90000

typedef enum {
  MODE_MENU,
  MODE_SELFTEST,
  MODE_PAIRING,
  MODE_FINDING,   // is it on, in rest mode or not there?
  MODE_WAKING,
  MODE_SETTLING,
  MODE_PLAYING,   // from the moment the connection starts
  MODE_UPDATING,  // asking GitHub or downloading
  MODE_UPDATE_ASK,
  MODE_UPDATED,   // only leaving is left
} Mode;

static Mode mode;
static uint64_t mode_since;
static AppConfig cfg;
static ConsoleList consoles;
static int current;           // the console being paired, woken up or played
static ChiakiLog chiaki_log_ctx;

static ChiakiSession session;
static ChiakiOpusDecoder opus;
static ChiakiRegist regist;
static ChiakiControllerState controller;

static uint64_t last_wake;
static bool selftest_by_hand;

static struct {
  const yuv_texture_t *frame;
  bool frame_is_new;          // not sent to the GPU yet
  unsigned asked_w, asked_h;  // what the console was asked for
  unsigned width, height;     // what it sends; 0 = nothing yet
  uint64_t picture_since;
  float leaving;
  bool asking_pin;
  char stats[128];
  uint64_t stats_since;
  AppStats stats_before;
} play;

// Written by Chiaki's threads before raising the flag, read by the main loop after seeing it.
static struct {
  volatile bool quit;
  volatile int login_pin;     // 1 = asked for, 2 = the last one was wrong
  ChiakiQuitReason reason;
  char reason_text[128];
  volatile bool paired;       // the pairing ended
  ChiakiRegistEventType pair_result;
  ChiakiRegisteredHost pair_host;
} ev;

static void set_mode(Mode m, uint64_t now)
{
  mode = m;
  mode_since = now;
}

static ChiakiTarget parse_target(const char *s)
{
  if (!strcmp(s, "ps4_8"))  return CHIAKI_TARGET_PS4_8;
  if (!strcmp(s, "ps4_9"))  return CHIAKI_TARGET_PS4_9;
  if (!strcmp(s, "ps5"))    return CHIAKI_TARGET_PS5_1;
  return CHIAKI_TARGET_PS4_10;
}

static void save_consoles(uint64_t now)
{
  if (!consoles_save(&consoles, CONSOLES_PATH)) {
    app_log("consoles.conf could not be written");
    ui_notice("No se pudo guardar en la tarjeta SD", now);
  }
}

static void go_home(uint64_t now)
{
  set_mode(MODE_MENU, now);
  ui_show_home();
}

static void fail(const char *title, const char *detail, const char *raw, uint64_t now)
{
  app_log("shown: %s | %s", title, raw ? raw : "");
  set_mode(MODE_MENU, now);
  ui_show_message(title, detail, raw, false);
}

static uint32_t chiaki_level(void)
{
  return cfg.debug >= 2 ? CHIAKI_LOG_ALL
       : cfg.debug == 1 ? CHIAKI_LOG_INFO | CHIAKI_LOG_WARNING | CHIAKI_LOG_ERROR
                        : CHIAKI_LOG_WARNING | CHIAKI_LOG_ERROR;  // the errors are also shown on screen
}

// ---- pairing ---------------------------------------------------------------------

static void regist_cb(ChiakiRegistEvent *event, void *user)
{
  (void) user;
  if (event->type == CHIAKI_REGIST_EVENT_TYPE_FINISHED_SUCCESS && event->registered_host)
    ev.pair_host = *event->registered_host;
  ev.pair_result = event->type;
  __sync_synchronize();
  ev.paired = true;
}

static void start_pairing(int i, uint32_t pin, uint64_t now)
{
  const Console *c = &consoles.c[i];
  current = i;

  ChiakiRegistInfo info;
  memset(&info, 0, sizeof(info));
  info.target = parse_target(c->target);
  info.host = c->host;
  info.pin = pin;
  if (info.target == CHIAKI_TARGET_PS4_8) {
    info.psn_online_id = cfg.online_id;
  } else if (account_id_parse(cfg.account_id, info.psn_account_id) == ACCOUNT_ID_INVALID) {
    ui_show_pair(i, "El ID de cuenta no es válido", NULL);
    return;
  }

  app_log("pairing with %s (%s)", c->host, c->target);
  log_clear_problem();
  ev.paired = false;
  ChiakiErrorCode err = chiaki_regist_start(&regist, &chiaki_log_ctx, &info, regist_cb, NULL);
  if (err != CHIAKI_ERR_SUCCESS) {
    ui_show_pair(i, "No se pudo empezar a vincular", chiaki_error_string(err));
    return;
  }
  set_mode(MODE_PAIRING, now);
  char title[80];
  snprintf(title, sizeof(title), "Vinculando %s", consoles_label(c));
  ui_show_busy(title, "Deja abierta en la consola la pantalla del PIN.", true);
}

static void finish_pairing(uint64_t now)
{
  chiaki_regist_fini(&regist);
  __sync_synchronize();
  app_log("pairing: result %d", (int) ev.pair_result);

  if (ev.pair_result == CHIAKI_REGIST_EVENT_TYPE_FINISHED_CANCELED) {
    go_home(now);
    return;
  }
  if (ev.pair_result != CHIAKI_REGIST_EVENT_TYPE_FINISHED_SUCCESS) {
    char raw[160];
    log_get_problem(raw, sizeof(raw));
    set_mode(MODE_MENU, now);
    ui_show_pair(current, "No se pudo vincular. Mira si la consola muestra otro PIN y si el ID de cuenta es correcto.", raw);
    return;
  }

  Console *c = &consoles.c[current];
  const ChiakiRegisteredHost *h = &ev.pair_host;
  memset(c->regist_key, 0, sizeof(c->regist_key));
  memcpy(c->regist_key, h->rp_regist_key, sizeof(h->rp_regist_key));
  memcpy(c->rp_key, h->rp_key, sizeof(c->rp_key));
  c->paired = true;
  if (!c->id[0])  // the id a console announces on the network is its MAC address
    snprintf(c->id, sizeof(c->id), "%02X%02X%02X%02X%02X%02X", h->server_mac[0], h->server_mac[1], h->server_mac[2],
             h->server_mac[3], h->server_mac[4], h->server_mac[5]);
  if (!c->name[0])
    snprintf(c->name, sizeof(c->name), "%.*s", (int) sizeof(h->server_nickname), h->server_nickname);
  memset(&ev.pair_host, 0, sizeof(ev.pair_host));
  current = consoles_keep_one(&consoles, current);
  save_consoles(now);
  if (cfg.pin) {  // it was written in chiaki.conf and no longer works
    cfg.pin = 0;
    config_set(CONFIG_PATH, "pin", NULL);
  }

  set_mode(MODE_SETTLING, now);
  ui_show_busy("Consola vinculada", "Conectando...", true);
}

static void forget(int i, uint64_t now)
{
  if (i < 0 || i >= consoles.count)
    return;
  Console c = consoles.c[i];
  consoles_remove(&consoles, i);
  if (c.paired)
    save_consoles(now);
  // the settings may have the same console written by hand: it would come back at the next start
  if (!strcmp(cfg.host, c.host) || (c.paired && !strcmp(cfg.regist_key, c.regist_key))) {
    config_set(CONFIG_PATH, "host", NULL);
    if (cfg.regist_key[0]) {
      config_set(CONFIG_PATH, "regist_key", NULL);
      config_set(CONFIG_PATH, "rp_key", NULL);
    }
    cfg.host[0] = cfg.regist_key[0] = '\0';
    cfg.has_rp_key = false;
  }
  ui_show_home();
}

// ---- playing ---------------------------------------------------------------------

static void event_cb(ChiakiEvent *event, void *user)
{
  (void) user;
  if (event->type != CHIAKI_EVENT_VIDEO_FEC_FAILURE)  // many per second when the network is bad; counted in the statistics
    app_log("session event type=%d", (int) event->type);
  switch (event->type) {
    case CHIAKI_EVENT_LOGIN_PIN_REQUEST:
      if (cfg.login_pin[0] && !event->login_pin_request.pin_incorrect)
        chiaki_session_set_login_pin(&session, (const uint8_t *) cfg.login_pin, strlen(cfg.login_pin));
      else
        ev.login_pin = event->login_pin_request.pin_incorrect ? 2 : 1;
      break;
    case CHIAKI_EVENT_QUIT:
      ev.reason = event->quit.reason;
      snprintf(ev.reason_text, sizeof(ev.reason_text), "%s", event->quit.reason_str ? event->quit.reason_str : "");
      __sync_synchronize();
      ev.quit = true;
      break;
    default:
      break;
  }
}

static unsigned auto_bitrate(int resolution, int fps)
{
  unsigned kbps = resolution == 360 ? 2000 : resolution == 480 ? 3000 : resolution == 540 ? 3500 : resolution == 1080 ? 8000 : 5000;
  return fps == 60 ? kbps * 3 / 2 : kbps;
}

static void start_playing(uint64_t now)
{
  const Console *c = &consoles.c[current];
  ChiakiVideoResolutionPreset preset = cfg.resolution == 360 ? CHIAKI_VIDEO_RESOLUTION_PRESET_360p
                                       : cfg.resolution == 540 ? CHIAKI_VIDEO_RESOLUTION_PRESET_540p
                                       : cfg.resolution == 1080 ? CHIAKI_VIDEO_RESOLUTION_PRESET_1080p
                                                                : CHIAKI_VIDEO_RESOLUTION_PRESET_720p;
  ChiakiConnectInfo ci;
  memset(&ci, 0, sizeof(ci));
  ci.ps5 = chiaki_target_is_ps5(parse_target(c->target));
  ci.host = c->host;
  chiaki_connect_video_profile_preset(&ci.video_profile, preset,
                                      cfg.fps == 60 ? CHIAKI_VIDEO_FPS_PRESET_60 : CHIAKI_VIDEO_FPS_PRESET_30);
  if (cfg.resolution == 480) {  // the GamePad's screen. Sony's own clients never ask for it: the console may send another
    ci.video_profile.width = 854;
    ci.video_profile.height = 480;
  }
  ci.video_profile.codec = CHIAKI_CODEC_H264;  // the only one the Wii U decodes, also on PS5
  // Chiaki's own choice (10 Mbps for 720p) is for faster Wi-Fi than the Wii U's, which is also 2.4 GHz only.
  ci.video_profile.bitrate = cfg.bitrate ? cfg.bitrate : auto_bitrate(cfg.resolution, cfg.fps);
  ci.video_profile_auto_downgrade = false;
  ci.audio_video_disabled = cfg.audio ? CHIAKI_NONE_DISABLED : CHIAKI_AUDIO_DISABLED;
  ci.packet_loss_max = 0.05;
  ci.enable_idr_on_fec_failure = true;
  // regist_key is a 16 byte field, not necessarily NUL terminated (as in the Switch client)
  memcpy(ci.regist_key, c->regist_key, strnlen(c->regist_key, sizeof(ci.regist_key)));
  memcpy(ci.morning, c->rp_key, sizeof(ci.morning));

  unsigned width = ci.video_profile.width, height = ci.video_profile.height;
  app_log("connecting: host=%s ps5=%d %ux%u@%u %ukbps audio=%d", c->host, (int) ci.ps5, width, height,
          (unsigned) ci.video_profile.max_fps, (unsigned) ci.video_profile.bitrate, (int) cfg.audio);

  memset((void *) &g_stats, 0, sizeof(g_stats));
  memset(&play, 0, sizeof(play));
  play.asked_w = width;
  play.asked_h = height;
  play.stats_since = now;
  ev.quit = false;
  ev.login_pin = 0;
  log_clear_problem();

  if (!video_init(width, height)) {
    video_fini();
    fail("No se pudo preparar el vídeo", "La Wii U no tiene memoria suficiente para esta resolución. Prueba con una más baja en Opciones.",
         NULL, now);
    return;
  }
  ChiakiErrorCode err = chiaki_session_init(&session, &ci, &chiaki_log_ctx);
  if (err != CHIAKI_ERR_SUCCESS) {
    video_fini();
    fail("No se pudo empezar la conexión", "Vuelve a intentarlo.", chiaki_error_string(err), now);
    return;
  }

  chiaki_opus_decoder_init(&opus, &chiaki_log_ctx);
  if (cfg.audio) {
    ChiakiAudioSink sink;
    chiaki_opus_decoder_set_cb(&opus, audio_settings_cb, audio_frame_cb, NULL);
    chiaki_opus_decoder_get_sink(&opus, &sink);
    chiaki_session_set_audio_sink(&session, &sink);
  }
  chiaki_session_set_video_sample_cb(&session, video_sample_cb, NULL);
  chiaki_session_set_event_cb(&session, event_cb, NULL);
  chiaki_controller_state_set_idle(&controller);

  err = chiaki_session_start(&session);
  if (err != CHIAKI_ERR_SUCCESS) {
    chiaki_session_fini(&session);
    chiaki_opus_decoder_fini(&opus);
    video_fini();
    fail("No se pudo empezar la conexión", "Vuelve a intentarlo.", chiaki_error_string(err), now);
    return;
  }

  set_mode(MODE_PLAYING, now);
  play.picture_since = now;
  input_set_playing(true);
  wiiu_proc_set_home_enabled(0);
}

static void stop_playing(void)
{
  chiaki_session_stop(&session);
  chiaki_session_join(&session);
  chiaki_session_fini(&session);
  chiaki_opus_decoder_fini(&opus);
  audio_stop();
  play.frame = NULL;
  video_fini();
  input_set_playing(false);
  wiiu_proc_set_home_enabled(1);
}

static void explain_end(uint64_t now)
{
  const char *title = "Se cortó la conexión";
  const char *text = "Comprueba que la consola sigue encendida y que la Wii U tiene buena señal Wi-Fi.";
  switch (ev.reason) {
    case CHIAKI_QUIT_REASON_STOPPED:
      go_home(now);
      return;
    case CHIAKI_QUIT_REASON_SESSION_REQUEST_CONNECTION_REFUSED:
    case CHIAKI_QUIT_REASON_CTRL_CONNECTION_REFUSED:
      title = "La consola rechazó la conexión";
      text = "Suele pasar cuando Uso a distancia (Remote Play) está desactivado en los ajustes de la consola, o si acaba de "
             "encenderse. Actívalo, espera unos segundos y vuelve a intentarlo.";
      break;
    case CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_IN_USE:
      title = "Uso a distancia ya está en marcha";
      text = "Hay otro dispositivo conectado a la consola. Desconéctalo y vuelve a intentarlo. Si acabas de salir, espera unos "
             "segundos.";
      break;
    case CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_CRASH:
      title = "Uso a distancia falló en la consola";
      text = "La propia consola dice que su programa de Uso a distancia se cerró por un error. Reinicia la consola y vuelve a "
             "intentarlo.";
      break;
    case CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_VERSION_MISMATCH:
      title = "La versión de la consola no coincide";
      text = "El modelo elegido no es el de esta consola. Presiona Y sobre ella, elige el modelo correcto y vuelve a vincularla.";
      break;
    case CHIAKI_QUIT_REASON_SESSION_REQUEST_UNKNOWN:
    case CHIAKI_QUIT_REASON_CTRL_UNKNOWN:
    case CHIAKI_QUIT_REASON_CTRL_CONNECT_FAILED:
      title = "No se pudo conectar";
      text = "Comprueba que la consola está encendida y en la misma red. Si la consola responde pero nunca conecta, presiona Y "
             "sobre ella para volver a vincularla.";
      break;
    case CHIAKI_QUIT_REASON_STREAM_CONNECTION_REMOTE_SHUTDOWN:
      title = "La consola se apagó";
      text = "Se apagó o entró en reposo mientras jugabas.";
      break;
    case CHIAKI_QUIT_REASON_STREAM_CONNECTION_REMOTE_DISCONNECTED:
      title = "La consola cerró la conexión";
      text = "Puede ser porque alguien la está usando, o porque otro dispositivo se conectó.";
      break;
    default:
      break;
  }
  if (cfg.resolution == 480 && !play.height && ev.reason >= CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN) {
    title = "No llegó ninguna imagen";
    text = "Puede que esta consola no acepte la resolución del GamePad. Elige 540p en Opciones, que es la más parecida, y vuelve "
           "a intentarlo.";
  }
  char raw[320], problem[160];
  log_get_problem(problem, sizeof(problem));
  snprintf(raw, sizeof(raw), "%s%s%s%s%s", chiaki_quit_reason_string(ev.reason), ev.reason_text[0] ? " - " : "", ev.reason_text,
           problem[0] ? " - " : "", problem);
  fail(title, text, raw, now);
}

static void update_stats(uint64_t now)
{
  uint64_t ms = now - play.stats_since;
  if (ms < 1000)
    return;
  AppStats s = g_stats, *b = &play.stats_before;
  float sec = (float) ms / 1000.0f;
  snprintf(play.stats, sizeof(play.stats), "%ux%u  recibidos %.0f  vistos %.0f fps  %.1f Mbps  errores %u  audio perdido %u",
           play.width, play.height, (double) ((float) (s.video_samples - b->video_samples) / sec),
           (double) ((float) (s.frames_shown - b->frames_shown) / sec),
           (double) ((float) (s.video_bytes - b->video_bytes) * 8.0f / sec / 1e6f),
           (unsigned) (s.video_errors + s.video_dropped), (unsigned) s.audio_dropped);
  *b = s;
  play.stats_since = now;
  unsigned net[4];
  chiaki_wiiu_net_take(net);
  g_stats.decode_max_us = 0;
  if (log_level() > 0)
    app_log("stats: video samples=%u (%u KB, max AU %u) decoded=%u shown=%u errors=%u dropped=%u | audio frames=%u dropped=%u "
            "resync=%u | input=%u | net packets=%u wait max=%u ms away max=%u ms waiting=%u KB loss=%.0f%% | decode max=%u ms",
            (unsigned) s.video_samples, (unsigned) (s.video_bytes / 1024), (unsigned) s.video_max_au,
            (unsigned) s.video_decoded, (unsigned) s.frames_shown, (unsigned) s.video_errors, (unsigned) s.video_dropped,
            (unsigned) s.audio_frames, (unsigned) s.audio_dropped, (unsigned) s.audio_resync, (unsigned) s.input_polls, net[0],
            net[1] / 1000, net[2] / 1000, net[3] / 1024, session.stream_connection.congestion_control.packet_loss * 100.0,
            (unsigned) s.decode_max_us / 1000);
}

static void play_step(uint64_t now)
{
  bool leave = false;
  if (play.asking_pin) {
    UiInput in;
    input_menu(&in);
    UiAction a = ui_update(&in, now);
    if (a == UI_LOGIN_PIN) {
      const char *pin = ui_login_pin();
      chiaki_session_set_login_pin(&session, (const uint8_t *) pin, strlen(pin));
      play.asking_pin = false;
    }
    leave = a == UI_CANCEL;
  } else {
    play.leaving = input_game(&controller, cfg.swap_buttons);
    chiaki_session_set_controller_state(&session, &controller);
    leave = play.leaving >= 1.0f;
  }

  if (ev.login_pin) {
    ui_ask_login_pin(ev.login_pin == 2);
    ev.login_pin = 0;
    play.asking_pin = true;
  }

  const yuv_texture_t *f = video_take_frame();
  if (f) {
    if (!play.frame) {
      app_log("stream: first picture on screen, %ux%u", f->size.width, f->size.height);
      play.picture_since = now;
    }
    play.frame = f;
    play.width = f->size.width;
    play.height = f->size.height;
    play.frame_is_new = true;
    g_stats.frames_shown++;
  }
  update_stats(now);

  if (leave || ev.quit) {
    __sync_synchronize();
    bool by_itself = ev.quit;
    app_log("stream: stopping (%s)", by_itself ? "session ended" : "user");
    stop_playing();
    if (by_itself)
      explain_end(now);
    else
      go_home(now);
    if (!by_itself && play.height && play.height != play.asked_h) {
      char t[120];
      snprintf(t, sizeof(t), "La consola envió la imagen a %ux%u, no a %ux%u", play.width, play.height, play.asked_w, play.asked_h);
      ui_notice(t, now);
    }
  }
}

// ---- from choosing a console to playing ---------------------------------------------------------------------

static void connect_to(int i, uint64_t now)
{
  current = i;
  if (consoles_state(&consoles.c[i], now) == CONSOLE_READY) {
    start_playing(now);
    return;
  }
  char title[80];
  snprintf(title, sizeof(title), "Buscando %s", consoles_label(&consoles.c[i]));
  ui_show_busy(title, "", true);
  set_mode(MODE_FINDING, now);
}

static void start_waking(uint64_t now)
{
  char title[80];
  snprintf(title, sizeof(title), "Encendiendo %s", consoles_label(&consoles.c[current]));
  ui_show_busy(title, "Estaba en modo de reposo. Puede tardar un minuto.", true);
  set_mode(MODE_WAKING, now);
  last_wake = 0;
}

static void waking_step(uint64_t now)
{
  const Console *c = &consoles.c[current];
  if (consoles_state(c, now) == CONSOLE_READY) {
    set_mode(MODE_SETTLING, now);
  } else if (now - mode_since > WAKE_MS) {
    fail("La consola no se encendió",
         !strcmp(c->target, "ps5")
           ? "En la PS5: Ajustes > Sistema > Ahorro de energía > Funciones disponibles en modo de reposo, y activa «Mantener "
             "conectada a Internet» y «Permitir encender la PS5 desde la red». También puedes encenderla a mano."
           : "En la PS4: Ajustes > Ajustes de ahorro de energía > Establecer funciones disponibles en modo de reposo, y activa "
             "«Mantenerse conectado a Internet» y «Permitir encendido de PS4 desde la red». También puedes encenderla a mano.",
         NULL, now);
  } else if (!last_wake || now - last_wake > WAKE_EVERY_MS) {
    last_wake = now;
    bool sent = discover_wake(c);
    app_log("wake-up sent to %s: %s", c->host, sent ? "ok" : "FAILED");
  }
}

static void start_selftest(bool by_hand, uint64_t now)
{
  if (!selftest_start(&cfg)) {
    ui_notice("Las pruebas anteriores todavía no han terminado", now);
    return;
  }
  selftest_by_hand = by_hand;
  set_mode(MODE_SELFTEST, now);
  ui_show_busy("Probando esta Wii U", "Red, vídeo, sonido y cifrado. Se oye un pitido corto. Tarda unos segundos.", false);
}

// chiaki.conf with host, account and pin: pair without asking anything, as the first version did.
static bool pair_from_config(uint64_t now)
{
  uint8_t id[8];
  if (!cfg.pin || !cfg.host[0])
    return false;
  for (int i = 0; i < consoles.count; i++) {
    const Console *c = &consoles.c[i];
    if (!strcmp(c->host, cfg.host) && !c->paired
        && (!strcmp(c->target, "ps4_8") ? cfg.online_id[0] != '\0' : account_id_parse(cfg.account_id, id) != ACCOUNT_ID_INVALID)) {
      uint32_t pin = cfg.pin;  // it only lasts a few minutes: never try the same one again at the next start
      cfg.pin = 0;
      config_set(CONFIG_PATH, "pin", NULL);
      start_pairing(i, pin, now);
      return mode == MODE_PAIRING;
    }
  }
  return false;
}

static void selftest_step(uint64_t now)
{
  static const char *shown;
  selftest_main_step();
  bool late = now - mode_since > SELFTEST_MS;
  if (!selftest_finished() && !late) {
    if (selftest_stage() != shown) {
      shown = selftest_stage();
      ui_show_busy("Probando esta Wii U", shown, false);
    }
    return;
  }
  shown = NULL;
  if (late)
    app_log("selftest: still running after %d s, continuing anyway", SELFTEST_MS / 1000);
  const char *result = late ? "Las pruebas no terminaron" : selftest_summary();
  if (selftest_by_hand) {
    set_mode(MODE_MENU, now);
    ui_show_message("Resultado de las pruebas", result,
                    log_level() > 0 ? "El detalle está en sd:/wiiu/apps/chiaki/chiaki.log"
                                    : "Para ver el detalle, activa el registro en Opciones y repite las pruebas.",
                    !late && selftest_failures() == 0);
    return;
  }
  go_home(now);
  ui_notice(result, now);
  pair_from_config(now);
}

// ---- updating the program ---------------------------------------------------------------------

static void start_update(uint64_t now)
{
  if (!update_check()) {
    ui_notice("Espera unos segundos: todavía se está cancelando lo anterior", now);
    return;
  }
  set_mode(MODE_UPDATING, now);
  ui_show_busy("Buscando una versión nueva", "Preguntando a GitHub...", true);
}

static void answer_yes(uint64_t now)
{
  if (mode == MODE_UPDATED) {
    wiiu_proc_stop_running();
  } else if (mode == MODE_UPDATE_ASK && update_download()) {
    char title[80];
    snprintf(title, sizeof(title), "Descargando la versión %s", update_version());
    set_mode(MODE_UPDATING, now);
    ui_show_busy(title, "No apagues la consola ni saques la tarjeta SD.", true);
  }
}

static void update_step(uint64_t now)
{
  char title[80];
  switch (update_state()) {
    case UPDATE_DOWNLOADING:
      ui_progress(update_percent());
      break;
    case UPDATE_NOTHING:
      set_mode(MODE_MENU, now);
      ui_show_message("No hay ninguna versión nueva", "Ya tienes la última: la " APP_VERSION ".", NULL, true);
      break;
    case UPDATE_FOUND:
      snprintf(title, sizeof(title), "Hay una versión nueva: la %s", update_version());
      set_mode(MODE_UPDATE_ASK, now);
      ui_show_question(title, "Tienes la " APP_VERSION ". Se descarga de GitHub y sustituye a la que hay en la tarjeta SD. Tus "
                              "consolas vinculadas y tus opciones se conservan.", "actualizar", "ahora no");
      break;
    case UPDATE_READY:
      if (update_install()) {
        snprintf(title, sizeof(title), "Actualizado a la versión %s", update_version());
        set_mode(MODE_UPDATED, now);
        ui_show_question(title, "Para usarla hay que cerrar el programa y volver a abrirlo desde el menú de la Wii U.",
                         "cerrar el programa", NULL);
        break;
      }
      // fallthrough
    case UPDATE_FAILED:
      fail("No se pudo actualizar", update_error(), update_error_raw(), now);
      break;
    default:
      break;
  }
}

static void menu_step(uint64_t now)
{
  if (ui_at_home())
    consoles_tidy(&consoles);
  UiInput in;
  input_menu(&in);
  switch (ui_update(&in, now)) {
    case UI_CONNECT:
      connect_to(ui_console(), now);
      break;
    case UI_PAIR:
      start_pairing(ui_console(), ui_pin(), now);
      break;
    case UI_FORGET:
      forget(ui_console(), now);
      break;
    case UI_SELFTEST:
      start_selftest(true, now);
      break;
    case UI_SETTINGS:
      log_configure(cfg.debug, cfg.debug_host);
      chiaki_log_set_level(&chiaki_log_ctx, chiaki_level());
      break;
    case UI_CANCEL:
      if (mode == MODE_PAIRING) {
        chiaki_regist_stop(&regist);  // it ends with a CANCELED event
        break;
      }
      if (mode == MODE_UPDATING)
        update_cancel();
      go_home(now);
      break;
    case UI_UPDATE:
      start_update(now);
      break;
    case UI_YES:
      answer_yes(now);
      break;
    default:
      break;
  }
}

// ---- the whole thing ---------------------------------------------------------------------

void app_start(uint64_t now)
{
  mkdir(APP_DIR, 0777);  // the app may have been copied somewhere else on the card
  config_defaults(&cfg);
  bool found = config_load(&cfg, CONFIG_PATH);
  log_configure(cfg.debug, cfg.debug_host);
  app_log("config: %s %dp%d bitrate=%u audio=%d swap=%d debug=%d selftest=%d account=%d", found ? "loaded" : "not found",
          cfg.resolution, cfg.fps, cfg.bitrate, (int) cfg.audio, (int) cfg.swap_buttons, cfg.debug, cfg.selftest,
          (int) (cfg.account_id[0] != '\0'));

  consoles_load(&consoles, CONSOLES_PATH);
  consoles_import(&consoles, &cfg);
  app_log("consoles known: %d", consoles.count);
  ui_init(&cfg, &consoles);
  go_home(now);

  chiaki_log_init(&chiaki_log_ctx, chiaki_level(), log_chiaki_cb, NULL);
  chiaki_wiiu_entropy_init();
  uint8_t probe[4];
  if (chiaki_random_bytes_crypt(probe, sizeof(probe)) != CHIAKI_ERR_SUCCESS)
    app_log("no random numbers: pairing cannot work");
  ChiakiErrorCode err = chiaki_lib_init();
  if (err != CHIAKI_ERR_SUCCESS) {
    fail("No se pudo iniciar Chiaki", "Cierra la app y vuelve a abrirla.", chiaki_error_string(err), now);
    return;
  }
  if (!discover_start(&chiaki_log_ctx)) {
    app_log("discovery could not be started");
    ui_notice("No se puede buscar en la red: añade la consola por su IP", now);
  }

  if (cfg.selftest > 0)  // only on request: a test that hangs must not do so at every start
    start_selftest(false, now);
  else
    pair_from_config(now);
}

void app_step(uint64_t now)
{
  if (mode == MODE_PLAYING) {
    play_step(now);
    return;
  }

  if (discover_step(&consoles, now))
    save_consoles(now);
  menu_step(now);

  switch (mode) {  // menu_step may have changed it
    case MODE_SELFTEST:
      selftest_step(now);
      break;
    case MODE_PAIRING:
      if (ev.paired)
        finish_pairing(now);
      break;
    case MODE_FINDING: {
      ConsoleState st = consoles_state(&consoles.c[current], now);
      if (st == CONSOLE_STANDBY)
        start_waking(now);
      else if (st == CONSOLE_READY || now - mode_since > FIND_MS)
        start_playing(now);
      break;
    }
    case MODE_WAKING:
      waking_step(now);
      break;
    case MODE_SETTLING:
      if (now - mode_since > SETTLE_MS)
        start_playing(now);
      break;
    case MODE_UPDATING:
      update_step(now);
      break;
    default:
      break;
  }
}

uint32_t app_background(void)
{
  return mode == MODE_PLAYING && !play.asking_pin ? 0x000000 : UI_BACKGROUND;
}

void app_draw(uint64_t now)
{
  if (mode != MODE_PLAYING || play.asking_pin) {
    ui_draw(now);
    return;
  }
  if (play.frame)
    gpu_video(play.frame, play.frame->v_max, play.frame_is_new, 0, 0, GPU_ANCHO, GPU_ALTO);
  play.frame_is_new = false;  // once is enough for both screens
  UiOverlay o = {
    .console = consoles_label(&consoles.c[current]),
    .picture = play.frame != NULL,
    .since = play.picture_since,
    .leaving = play.leaving,
    .stats = cfg.debug > 0 && play.stats[0] ? play.stats : NULL,
  };
  ui_draw_overlay(&o, now);
}

void app_stop(void)
{
  if (mode == MODE_PLAYING) {
    if (wiiu_proc_in_foreground())
      stop_playing();
    else  // switched off while playing: the decoder does not answer in the background, the system frees it
      chiaki_session_stop(&session);
  } else if (mode == MODE_PAIRING) {
    chiaki_regist_stop(&regist);
    chiaki_regist_fini(&regist);
  }
  update_stop();
  discover_stop();
  mode = MODE_MENU;
}
