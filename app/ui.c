// See ui.h. The layout, the on-screen keyboard and the options panel follow GreenU (GPL-3.0-or-later), main.c.
#include "ui.h"

#include "app.h"
#include "gpu.h"
#include "texto.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PANEL  0x172230
#define PANEL2 0x24344A
#define BLUE   0x3B8EEA
#define WHITE  0xF2F5F7
#define LIGHT  0xC4CFDB
#define GRAY   0x93A2B4
#define RED    0xFF7A70
#define YELLOW 0xFFD166

// console cards: up to 4 in a row
#define CARD_W     260.0f
#define CARD_H     300.0f
#define CARD_GAP   24.0f
#define CARD_Y     170.0f
#define CARDS_SEEN 4

// rows of the pairing form
#define FORM_X    190.0f
#define FORM_W    900.0f
#define FORM_Y    336.0f
#define FORM_STEP 62.0f
#define FORM_H    54.0f

// rows of the options panel
#define OPT_Y    162.0f
#define OPT_STEP 47.0f
#define OPT_H    43.0f

#define ANSWER_Y 430.0f  // first button of a question

// on-screen keyboard: 10 columns
#define KEY_W   76.0f
#define KEY_H   50.0f
#define KEY_GAP 8.0f
#define KEYS_X  224.0f
#define KEYS_Y  372.0f

typedef enum { SCREEN_HOME, SCREEN_PAIR, SCREEN_BUSY, SCREEN_MESSAGE, SCREEN_QUESTION, SCREEN_LOGIN } Screen;
typedef enum { KB_NONE, KB_IP, KB_ACCOUNT, KB_ONLINE, KB_PIN, KB_LOGIN } KbUse;
enum { FORM_MODEL, FORM_ACCOUNT, FORM_PIN, FORM_GO, FORM_ROWS };
enum { OPT_RESOLUTION, OPT_FPS, OPT_BITRATE, OPT_AUDIO, OPT_BUTTONS, OPT_ACCOUNT, OPT_DEBUG, OPT_SELFTEST, OPT_UPDATE,
       OPT_ROWS };

static AppConfig *cfg;
static ConsoleList *list;

static struct {
  Screen screen;
  int sel;                   // console card; list->count = the "add" card
  int first;                 // first card on screen
  int console;               // the one being paired or connected
  int row;                   // pairing form
  char pin[9];
  char login_pin[16];
  bool options;
  int option;
  uint64_t forget_until;     // X twice to forget
  char title[96], detail[400], raw[160];
  char yes[40], no[40];
  int percent;
  bool can_cancel;
  bool good;                 // the message is not about a problem
  char notice[160];
  uint64_t notice_until;
  uint64_t repeat_since, repeat_last;
} ui;

static struct {
  KbUse use;
  char text[40];
  bool upper;
  bool rejected;
  int row, col;
} kb;

// ---- small helpers ---------------------------------------------------------------------

// Shortens s so it fits in `width`, with "..." at the end.
static void fit(char *out, size_t n, const char *s, float size, float width)
{
  snprintf(out, n, "%s", s);
  if (texto_ancho(size, out) <= width)
    return;
  size_t len = strlen(out);
  while (len > 0) {
    do
      len--;
    while (len > 0 && ((unsigned char) out[len] & 0xC0) == 0x80);
    if (len + 4 > n)
      continue;
    while (len > 0 && out[len - 1] == ' ')
      len--;
    memcpy(out + len, "...", 4);
    if (texto_ancho(size, out) <= width)
      return;
  }
}

static void text_fit(float x, float y, float width, float size, uint32_t color, const char *s)
{
  char buf[200];
  fit(buf, sizeof(buf), s, size, width);
  texto(x, y, size, color, buf);
}

// Centred text, one line per '\n'.
static void centered_lines(float y, float size, uint32_t color, const char *s)
{
  char line[200];
  while (*s) {
    size_t n = strcspn(s, "\n");
    snprintf(line, sizeof(line), "%.*s", (int) n, s);
    texto_centrado(640, y, size, color, line);
    y += texto_alto_linea(size);
    s += n + (s[n] == '\n');
  }
}

static bool inside(const UiInput *in, float x, float y, float w, float h)
{
  return in->tapped && in->x >= x && in->x < x + w && in->y >= y && in->y < y + h;
}

void ui_notice(const char *text, uint64_t now)
{
  snprintf(ui.notice, sizeof(ui.notice), "%s", text);
  ui.notice_until = now + 4000;
}

static void save_text(const char *key, const char *value, uint64_t now)
{
  if (!config_set(CONFIG_PATH, key, value && value[0] ? value : NULL))
    ui_notice("No se pudo guardar en la tarjeta SD", now);
}

static void save_number(const char *key, int value, uint64_t now)
{
  char buf[16];
  snprintf(buf, sizeof(buf), "%d", value);
  save_text(key, buf, now);
}

// ---- on-screen keyboard ---------------------------------------------------------------------

enum { KEY_CHAR, KEY_SHIFT, KEY_DELETE, KEY_DONE };

typedef struct {
  char c;
  int action;
  int col, width;  // in columns
} Key;

typedef struct {
  const Key *keys;
  int count;
} KeyRow;

#define ROWS 5
#define LETTERS(a, b, c, d, e, f, g, h, i, j) \
  { { a, 0, 0, 1 }, { b, 0, 1, 1 }, { c, 0, 2, 1 }, { d, 0, 3, 1 }, { e, 0, 4, 1 }, \
    { f, 0, 5, 1 }, { g, 0, 6, 1 }, { h, 0, 7, 1 }, { i, 0, 8, 1 }, { j, 0, 9, 1 } }
static const Key FULL0[] = LETTERS('1', '2', '3', '4', '5', '6', '7', '8', '9', '0');
static const Key FULL1[] = LETTERS('q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p');
static const Key FULL2[] = LETTERS('a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', '_');
static const Key FULL3[] = LETTERS('z', 'x', 'c', 'v', 'b', 'n', 'm', '+', '/', '=');
static const Key FULL4[] = { { 0, KEY_SHIFT, 0, 3 }, { '-', 0, 3, 1 }, { 0, KEY_DELETE, 4, 3 }, { 0, KEY_DONE, 7, 3 } };
static const KeyRow FULL[ROWS] = { { FULL0, 10 }, { FULL1, 10 }, { FULL2, 10 }, { FULL3, 10 }, { FULL4, 4 } };

static const Key NUM0[] = { { '1', 0, 2, 2 }, { '2', 0, 4, 2 }, { '3', 0, 6, 2 } };
static const Key NUM1[] = { { '4', 0, 2, 2 }, { '5', 0, 4, 2 }, { '6', 0, 6, 2 } };
static const Key NUM2[] = { { '7', 0, 2, 2 }, { '8', 0, 4, 2 }, { '9', 0, 6, 2 } };
static const Key NUM3[] = { { 0, KEY_DELETE, 2, 2 }, { '0', 0, 4, 2 }, { 0, KEY_DONE, 6, 2 } };
static const KeyRow NUM[ROWS - 1] = { { NUM0, 3 }, { NUM1, 3 }, { NUM2, 3 }, { NUM3, 3 } };

static const Key IP3[] = { { '.', 0, 2, 2 }, { '0', 0, 4, 2 }, { 0, KEY_DELETE, 6, 2 } };
static const Key IP4[] = { { 0, KEY_DONE, 2, 6 } };
static const KeyRow IP[ROWS] = { { NUM0, 3 }, { NUM1, 3 }, { NUM2, 3 }, { IP3, 3 }, { IP4, 1 } };

static const KeyRow *kb_rows(int *count)
{
  *count = kb.use == KB_PIN || kb.use == KB_LOGIN ? ROWS - 1 : ROWS;
  return kb.use == KB_IP ? IP : kb.use == KB_PIN || kb.use == KB_LOGIN ? NUM : FULL;
}

static size_t kb_max(void)
{
  switch (kb.use) {
    case KB_PIN: return 8;
    case KB_LOGIN: return 8;
    case KB_IP: return 15;
    case KB_ONLINE: return 16;
    default: return 18;  // 0x + 16 digits
  }
}

static const Key *key_at(const KeyRow *row, int col)
{
  for (int i = 0; i < row->count; i++) {
    if (col >= row->keys[i].col && col < row->keys[i].col + row->keys[i].width)
      return &row->keys[i];
  }
  return col < row->keys[0].col ? &row->keys[0] : &row->keys[row->count - 1];
}

static void kb_focus_done(void)
{
  int rows;
  const KeyRow *r = kb_rows(&rows);
  kb.row = rows - 1;
  kb.col = r[kb.row].keys[r[kb.row].count - 1].col;
}

static void kb_open(KbUse use, const char *text)
{
  memset(&kb, 0, sizeof(kb));
  kb.use = use;
  snprintf(kb.text, sizeof(kb.text), "%s", text);
  kb.col = key_at(&FULL[0], 0)->col;
  if (use == KB_IP || use == KB_PIN || use == KB_LOGIN)
    kb.col = NUM0[0].col;
}

static bool parse_ip(const char *s)
{
  int parts = 0;
  while (*s) {
    char *end;
    if (*s < '0' || *s > '9')
      return false;
    long v = strtol(s, &end, 10);
    if (end - s > 3 || v > 255)
      return false;
    parts++;
    if (*end == '\0')
      return parts == 4;
    if (*end != '.')
      return false;
    s = end + 1;
  }
  return false;
}

static bool kb_valid(void)
{
  uint8_t id[8];
  switch (kb.use) {
    case KB_IP: return parse_ip(kb.text);
    case KB_ACCOUNT: return account_id_parse(kb.text, id) != ACCOUNT_ID_INVALID;
    case KB_ONLINE: return strlen(kb.text) >= 3;
    case KB_PIN: return strlen(kb.text) == 8;
    case KB_LOGIN: return strlen(kb.text) >= 4;
    default: return false;
  }
}

// What is needed to pair the console under the form: 0 = everything is there.
static KbUse form_missing(void)
{
  uint8_t id[8];
  if (!strcmp(list->c[ui.console].target, "ps4_8")) {
    if (!cfg->online_id[0])
      return KB_ONLINE;
  } else if (account_id_parse(cfg->account_id, id) == ACCOUNT_ID_INVALID) {
    return KB_ACCOUNT;
  }
  return strlen(ui.pin) == 8 ? KB_NONE : KB_PIN;
}

static void open_for_form(KbUse use)
{
  kb_open(use, use == KB_ACCOUNT ? cfg->account_id : use == KB_ONLINE ? cfg->online_id : use == KB_PIN ? ui.pin : "");
}

static UiAction kb_done(uint64_t now)
{
  if (!kb_valid()) {
    ui_notice(kb.use == KB_IP ? "Esa no es una dirección IP (por ejemplo 192.168.1.50)"
              : kb.use == KB_PIN ? "El PIN tiene 8 cifras"
              : kb.use == KB_LOGIN ? "El código tiene al menos 4 cifras"
              : kb.use == KB_ONLINE ? "El ID online tiene al menos 3 letras"
                                    : "El ID son 16 cifras hexadecimales, o 12 caracteres en base64 (acaba en =)", now);
    return UI_NONE;
  }
  ui.notice_until = 0;
  KbUse use = kb.use;
  kb.use = KB_NONE;
  switch (use) {
    case KB_IP: {
      int i = consoles_add_host(list, kb.text);
      if (i < 0) {
        ui_notice("Ya no caben más consolas: olvida alguna con X", now);
        return UI_NONE;
      }
      ui.sel = i;
      if (!list->c[i].paired)
        ui_show_pair(i, NULL, NULL);
      return UI_NONE;
    }
    case KB_LOGIN:
      snprintf(ui.login_pin, sizeof(ui.login_pin), "%s", kb.text);
      return UI_LOGIN_PIN;
    case KB_ACCOUNT:
      snprintf(cfg->account_id, sizeof(cfg->account_id), "%s", kb.text);
      save_text("account_id", cfg->account_id, now);
      break;
    case KB_ONLINE:
      snprintf(cfg->online_id, sizeof(cfg->online_id), "%s", kb.text);
      save_text("online_id", cfg->online_id, now);
      break;
    case KB_PIN:
      snprintf(ui.pin, sizeof(ui.pin), "%s", kb.text);
      break;
    default:
      break;
  }
  if (ui.screen != SCREEN_PAIR || ui.options)
    return UI_NONE;

  // Pairing: go on with what is still missing. When the console has told its model nothing is left to check, so
  // typing the PIN is the last step.
  KbUse next = form_missing();
  if (next != KB_NONE) {
    open_for_form(next);
    return UI_NONE;
  }
  ui.row = FORM_GO;
  return list->c[ui.console].last_seen ? UI_PAIR : UI_NONE;
}

static UiAction kb_press(const Key *k, uint64_t now)
{
  size_t len = strlen(kb.text);
  ui.notice_until = 0;  // whatever was wrong is being corrected
  switch (k->action) {
    case KEY_SHIFT:
      kb.upper = !kb.upper;
      break;
    case KEY_DELETE:
      if (len)
        kb.text[len - 1] = '\0';
      break;
    case KEY_DONE:
      return kb_done(now);
    default:
      if (len < kb_max()) {
        kb.text[len] = kb.upper && k->c >= 'a' && k->c <= 'z' ? (char) (k->c - 32) : k->c;
        kb.text[len + 1] = '\0';
        if (kb.use == KB_PIN && len + 1 == 8)
          kb_focus_done();
      }
      break;
  }
  return UI_NONE;
}

static void key_rect(int row, const Key *k, float *x, float *y, float *w)
{
  *x = KEYS_X + (float) k->col * (KEY_W + KEY_GAP);
  *y = KEYS_Y + (float) row * (KEY_H + KEY_GAP);
  *w = (float) k->width * KEY_W + (float) (k->width - 1) * KEY_GAP;
}

static UiAction kb_update(const UiInput *in, uint32_t dir, uint64_t now)
{
  int rows;
  const KeyRow *r = kb_rows(&rows);
  if (dir & UI_UP) kb.row = (kb.row + rows - 1) % rows;
  if (dir & UI_DOWN) kb.row = (kb.row + 1) % rows;
  if (dir & (UI_LEFT | UI_RIGHT)) {
    const KeyRow *row = &r[kb.row];
    int i = (int) (key_at(row, kb.col) - row->keys);
    i = (i + ((dir & UI_LEFT) ? row->count - 1 : 1)) % row->count;
    kb.col = row->keys[i].col;
  }
  for (int f = 0; f < rows && in->tapped; f++) {
    for (int i = 0; i < r[f].count; i++) {
      float x, y, w;
      key_rect(f, &r[f].keys[i], &x, &y, &w);
      if (inside(in, x, y, w, KEY_H)) {
        kb.row = f;
        kb.col = r[f].keys[i].col;
        return kb_press(&r[f].keys[i], now);
      }
    }
  }
  if (in->pressed & UI_A)
    return kb_press(key_at(&r[kb.row], kb.col), now);
  if (in->pressed & UI_PLUS)
    return kb_done(now);
  if (in->pressed & UI_Y)
    kb.upper = !kb.upper;
  if (in->pressed & UI_B) {
    size_t len = strlen(kb.text);
    ui.notice_until = 0;
    if (len) {
      kb.text[len - 1] = '\0';
    } else {
      bool login = kb.use == KB_LOGIN;
      kb.use = KB_NONE;
      if (login)
        return UI_CANCEL;
    }
  }
  return UI_NONE;
}

// One box per digit, like the code on GreenU's sign-in screen.
static void draw_digits(float y, int boxes, uint64_t now)
{
  const float w = 64, gap = 12;
  float x = 640 - ((float) boxes * w + (float) (boxes - 1) * gap) * 0.5f;
  int len = (int) strlen(kb.text);
  for (int i = 0; i < boxes; i++, x += w + gap) {
    gpu_rect(x, y, w, 80, PANEL2, 1.0f);
    gpu_rect(x, y + 76, w, 4, i < len || i == len ? BLUE : GRAY, i == len && (now / 500) % 2 ? 0.3f : i > len ? 0.4f : 1.0f);
    if (i < len) {
      char c[2] = { kb.text[i], '\0' };
      texto_centrado(x + w * 0.5f, y + 8, 50, WHITE, c);
    }
  }
}

static void draw_keyboard(uint64_t now)
{
  static const char *const TITLES[] = {
    [KB_IP] = "Dirección IP de la consola",
    [KB_ACCOUNT] = "ID de cuenta de PlayStation",
    [KB_ONLINE] = "ID online de PlayStation",
    [KB_PIN] = "PIN que muestra la consola",
    [KB_LOGIN] = "Código de acceso de la consola",
  };
  texto_centrado(640, 106, 32, WHITE, TITLES[kb.use]);

  const char *hint = "";
  uint32_t hint_color = GRAY;
  uint8_t id[8];
  switch (kb.use) {
    case KB_IP:
      hint = "Está en los ajustes de red de la PlayStation, en el estado de la conexión.";
      break;
    case KB_ACCOUNT:
      switch (account_id_parse(kb.text, id)) {
        case ACCOUNT_ID_HEX: hint = "Correcto: ID en hexadecimal"; hint_color = BLUE; break;
        case ACCOUNT_ID_BASE64: hint = "Correcto: ID en base64"; hint_color = BLUE; break;
        default: hint = "Las 16 cifras que muestra Apollo Save Tool,\no los 12 caracteres en base64 (acaba en =)."; break;
      }
      break;
    case KB_ONLINE:
      hint = "Tu nombre de usuario (solo para PS4 con firmware anterior a 7.0).";
      break;
    case KB_PIN:
      hint = !strcmp(list->c[ui.console].target, "ps5")
               ? "En la PS5: Ajustes > Sistema > Uso a distancia (Remote Play)\n> Vincular dispositivo. Deja esa pantalla abierta."
               : "En la PS4: Ajustes > Ajustes de conexión de Uso a distancia (Remote Play)\n> Añadir dispositivo. Deja esa pantalla abierta.";
      break;
    case KB_LOGIN:
      hint = kb.rejected ? "La consola no aceptó ese código. Prueba otra vez."
                         : "El usuario de la consola está protegido con un código de acceso.";
      hint_color = kb.rejected ? RED : GRAY;
      break;
    default:
      break;
  }

  if (kb.use == KB_PIN) {
    draw_digits(162, 8, now);
  } else {
    gpu_rect(KEYS_X, 172, 832, 64, PANEL2, 1.0f);
    gpu_rect(KEYS_X, 232, 832, 4, BLUE, 1.0f);
    float w = texto(KEYS_X + 20, 182, 36, WHITE, kb.text);
    if ((now / 500) % 2 == 0)
      gpu_rect(KEYS_X + 24 + w, 184, 3, 40, BLUE, 1.0f);
    if (kb.use == KB_ACCOUNT) {
      char count[8];
      snprintf(count, sizeof(count), "%d", (int) strlen(kb.text));
      texto_derecha(KEYS_X + 812, 190, 24, GRAY, count);
    }
  }
  centered_lines(262, 24, hint_color, hint);

  gpu_rect(0, 360, GPU_ANCHO, 304, PANEL, 1.0f);
  int rows;
  const KeyRow *r = kb_rows(&rows);
  for (int f = 0; f < rows; f++) {
    for (int i = 0; i < r[f].count; i++) {
      const Key *k = &r[f].keys[i];
      float x, y, w;
      key_rect(f, k, &x, &y, &w);
      bool on = f == kb.row && k == key_at(&r[kb.row], kb.col);
      gpu_rect(x, y, w, KEY_H, on ? BLUE : PANEL2, 1.0f);
      char c[2] = { kb.upper && k->c >= 'a' && k->c <= 'z' ? (char) (k->c - 32) : k->c, '\0' };
      const char *label = k->action == KEY_SHIFT ? (kb.upper ? "Minúsculas" : "Mayúsculas")
                          : k->action == KEY_DELETE ? "Borrar" : k->action == KEY_DONE ? "Listo" : c;
      float size = k->action == KEY_CHAR ? 28.0f : 22.0f;
      texto_centrado(x + w * 0.5f, y + (KEY_H - texto_alto_linea(size)) * 0.5f, size, WHITE, label);
    }
  }
}

// ---- options ---------------------------------------------------------------------

static const int RESOLUTIONS[] = { 360, 480, 540, 720, 1080 };
static const unsigned BITRATES[] = { 0, 2000, 5000, 8000, 10000, 15000 };
#define COUNT(a) ((int) (sizeof(a) / sizeof((a)[0])))

static UiAction change_option(int step, uint64_t now)
{
  switch (ui.option) {
    case OPT_RESOLUTION: {
      int i = 0;
      while (i < COUNT(RESOLUTIONS) - 1 && RESOLUTIONS[i] != cfg->resolution)
        i++;
      cfg->resolution = RESOLUTIONS[(i + step + COUNT(RESOLUTIONS)) % COUNT(RESOLUTIONS)];
      save_number("resolution", cfg->resolution, now);
      break;
    }
    case OPT_FPS:
      cfg->fps = cfg->fps == 60 ? 30 : 60;
      save_number("fps", cfg->fps, now);
      break;
    case OPT_BITRATE: {
      int i = 0;  // a value written by hand that is not in the list goes to the next one above it
      while (i < COUNT(BITRATES) - 1 && BITRATES[i] < cfg->bitrate)
        i++;
      cfg->bitrate = BITRATES[(i + step + COUNT(BITRATES)) % COUNT(BITRATES)];
      save_number("bitrate", (int) cfg->bitrate, now);
      break;
    }
    case OPT_AUDIO:
      cfg->audio = !cfg->audio;
      save_number("audio", cfg->audio, now);
      break;
    case OPT_BUTTONS:
      cfg->swap_buttons = !cfg->swap_buttons;
      save_number("swap_buttons", cfg->swap_buttons, now);
      break;
    case OPT_DEBUG:
      cfg->debug = (cfg->debug + step + 3) % 3;
      save_number("debug", cfg->debug, now);
      break;
    default:
      return UI_NONE;
  }
  return UI_SETTINGS;
}

static UiAction options_update(const UiInput *in, uint32_t dir, uint64_t now)
{
  if (dir & UI_UP) ui.option = (ui.option + OPT_ROWS - 1) % OPT_ROWS;
  if (dir & UI_DOWN) ui.option = (ui.option + 1) % OPT_ROWS;
  bool go = (in->pressed & UI_A) != 0;
  for (int i = 0; i < OPT_ROWS; i++) {
    if (inside(in, 310, OPT_Y + (float) i * OPT_STEP, 660, OPT_H)) {
      ui.option = i;
      go = true;
    }
  }
  if (go && ui.option == OPT_ACCOUNT) {
    kb_open(KB_ACCOUNT, cfg->account_id);
    return UI_NONE;
  }
  if (go && ui.option == OPT_SELFTEST) {
    ui.options = false;
    return UI_SELFTEST;
  }
  if (go && ui.option == OPT_UPDATE) {
    ui.options = false;
    return UI_UPDATE;
  }
  if (go || (dir & (UI_LEFT | UI_RIGHT)))
    return change_option((dir & UI_LEFT) ? -1 : 1, now);
  if (in->pressed & (UI_B | UI_PLUS))
    ui.options = false;
  return UI_NONE;
}

static void draw_options(void)
{
  static const char *const NAMES[OPT_ROWS] = {
    "Resolución", "Imágenes por segundo", "Calidad (bitrate)", "Sonido", "Botones", "ID de cuenta",
    "Registro para depurar", "Probar esta Wii U", "Buscar actualizaciones"
  };
  static const char *const HELP[OPT_ROWS] = {
    "La imagen que envía la consola. 1080p solo en PS4 Pro y PS5. Para empezar, 720p.",
    "60 se ve más fluido y exige más a la red Wi-Fi y a la Wii U.",
    "Cuánto ocupa el vídeo. Si la imagen se corta o se llena de cuadros, baja este valor.",
    "El sonido de la consola, por la tele y por el GamePad.",
    "Por posición: el botón de abajo (B) es Cruz. Por nombre: el botón A es Cruz.",
    "Se usa al vincular una consola. Vale el hexadecimal de Apollo Save Tool o el base64.",
    "Guarda chiaki.log en la tarjeta SD. Actívalo antes de intentar conectar si algo falla.",
    "Comprueba la red, el vídeo, el sonido y el cifrado en esta Wii U, sin conectarse a ninguna consola.",
    "Pregunta a GitHub si hay una versión nueva del programa y, si quieres, la instala. Necesita Internet.",
  };
  gpu_rect(0, 91, GPU_ANCHO, 573, 0x000000, 0.6f);
  gpu_rect(290, 100, 700, 560, PANEL, 1.0f);
  gpu_rect(290, 100, 700, 4, BLUE, 1.0f);
  texto(320, 112, 34, WHITE, "Opciones");
  for (int i = 0; i < OPT_ROWS; i++) {
    float y = OPT_Y + (float) i * OPT_STEP;
    bool on = i == ui.option;
    if (on) {
      gpu_rect(310, y, 660, OPT_H, PANEL2, 1.0f);
      gpu_rect(310, y, 6, OPT_H, BLUE, 1.0f);
    }
    texto(336, y + 9, 26, on ? WHITE : LIGHT, NAMES[i]);
    char v[64] = "";
    switch (i) {
      case OPT_RESOLUTION: snprintf(v, sizeof(v), cfg->resolution == 480 ? "<   GamePad (%dp)   >" : "<   %dp   >", cfg->resolution); break;
      case OPT_FPS: snprintf(v, sizeof(v), "<   %d   >", cfg->fps); break;
      case OPT_BITRATE:
        if (cfg->bitrate)
          snprintf(v, sizeof(v), "<   %.3g Mbps   >", (double) cfg->bitrate / 1000.0);
        else
          snprintf(v, sizeof(v), "<   Automática   >");
        break;
      case OPT_AUDIO: snprintf(v, sizeof(v), "%s", cfg->audio ? "Sí" : "No"); break;
      case OPT_BUTTONS: snprintf(v, sizeof(v), "%s", cfg->swap_buttons ? "Por nombre" : "Por posición"); break;
      case OPT_ACCOUNT: snprintf(v, sizeof(v), "%s", cfg->account_id[0] ? cfg->account_id : "Escribir"); break;
      case OPT_DEBUG: snprintf(v, sizeof(v), "<   %s   >", cfg->debug <= 0 ? "No" : cfg->debug == 1 ? "Sí" : "Detallado"); break;
      case OPT_UPDATE: snprintf(v, sizeof(v), "Tienes la %s", APP_VERSION); break;
      default: break;
    }
    texto_derecha(950, y + 9, 26, on ? BLUE : GRAY, v);
  }
  const char *help = ui.option == OPT_RESOLUTION && cfg->resolution == 480
    ? "854x480, la de la pantalla del GamePad. En pruebas: la consola decide si la acepta o envía otra."
    : HELP[ui.option];
  texto_parrafo(316, OPT_Y + OPT_ROWS * OPT_STEP + 8, 648, 20, GRAY, help);
}

// ---- the consoles ---------------------------------------------------------------------

static int cards(void)
{
  return list->count + 1;
}

static float card_x(int i)
{
  int seen = cards() < CARDS_SEEN ? cards() : CARDS_SEEN;
  float total = (float) seen * CARD_W + (float) (seen - 1) * CARD_GAP;
  return 640.0f - total * 0.5f + (float) (i - ui.first) * (CARD_W + CARD_GAP);
}

static void follow_selection(void)
{
  if (ui.sel >= cards())
    ui.sel = cards() - 1;
  if (ui.sel < ui.first)
    ui.first = ui.sel;
  if (ui.sel >= ui.first + CARDS_SEEN)
    ui.first = ui.sel - CARDS_SEEN + 1;
  if (ui.first > cards() - CARDS_SEEN)
    ui.first = cards() - CARDS_SEEN;
  if (ui.first < 0)
    ui.first = 0;
}

static UiAction choose_card(void)
{
  if (ui.sel == list->count) {
    kb_open(KB_IP, "");
    return UI_NONE;
  }
  if (!list->c[ui.sel].paired) {
    ui_show_pair(ui.sel, NULL, NULL);
    return UI_NONE;
  }
  ui.console = ui.sel;
  return UI_CONNECT;
}

static UiAction home_update(const UiInput *in, uint32_t dir, uint64_t now)
{
  int before = ui.sel;
  if (dir & UI_LEFT) ui.sel = (ui.sel + cards() - 1) % cards();
  if (dir & UI_RIGHT) ui.sel = (ui.sel + 1) % cards();
  follow_selection();
  if (ui.sel != before)
    ui.forget_until = 0;

  for (int i = ui.first; i < cards() && i < ui.first + CARDS_SEEN; i++) {
    if (inside(in, card_x(i), CARD_Y, CARD_W, CARD_H)) {
      if (i == ui.sel)
        return choose_card();  // touching the chosen one goes in, as in GreenU
      ui.sel = i;
      ui.forget_until = 0;
      return UI_NONE;
    }
  }
  if (in->pressed & UI_A)
    return choose_card();
  if (in->pressed & UI_PLUS) {
    ui.options = true;
    ui.option = 0;
    return UI_NONE;
  }
  if (ui.sel >= list->count)
    return UI_NONE;
  if (in->pressed & UI_Y)
    ui_show_pair(ui.sel, NULL, NULL);
  if (in->pressed & UI_X) {
    ui.console = ui.sel;
    if (!list->c[ui.sel].paired || now < ui.forget_until) {
      ui.forget_until = 0;
      ui.notice_until = 0;
      return UI_FORGET;
    }
    ui.forget_until = now + 3000;
    ui_notice("Presiona X otra vez para olvidar esta consola", now);
  }
  return UI_NONE;
}

static void draw_card(int i, uint64_t now)
{
  float x = card_x(i), y = CARD_Y;
  bool on = i == ui.sel;
  if (on)
    gpu_rect(x - 5, y - 5, CARD_W + 10, CARD_H + 10, BLUE, 1.0f);
  gpu_rect(x, y, CARD_W, CARD_H, on ? PANEL2 : PANEL, 1.0f);

  if (i == list->count) {
    gpu_rect(x + 24 + 33, y + 28 + 12, 6, 48, on ? WHITE : GRAY, 1.0f);  // a plus sign
    gpu_rect(x + 24 + 12, y + 28 + 33, 48, 6, on ? WHITE : GRAY, 1.0f);
    texto(x + 24, y + 124, 28, on ? WHITE : LIGHT, "Añadir por IP");
    texto_parrafo(x + 24, y + 166, CARD_W - 44, 20, GRAY, "Si tu consola no aparece sola");
    if (on)
      texto(x + 24, y + 256, 20, BLUE, "A: añadir");
    return;
  }

  const Console *c = &list->c[i];
  ConsoleState st = consoles_state(c, now);
  gpu_rect(x + 24, y + 28, 100, 72, st == CONSOLE_READY ? BLUE : GRAY, st == CONSOLE_READY ? 1.0f : 0.35f);
  texto_centrado(x + 74, y + 42, 36, WHITE, target_short(c->target));
  text_fit(x + 24, y + 124, CARD_W - 44, 28, on ? WHITE : LIGHT, consoles_label(c));
  texto(x + 24, y + 166, 20, GRAY, c->host);

  uint32_t color = st == CONSOLE_READY ? BLUE : st == CONSOLE_STANDBY ? YELLOW : RED;
  const char *state = st == CONSOLE_READY ? "Encendida" : st == CONSOLE_STANDBY ? "En reposo" : "No responde";
  gpu_rect(x + 24, y + 214, 14, 14, color, 1.0f);
  texto(x + 48, y + 206, 20, LIGHT, state);
  if (on)
    texto(x + 24, y + 256, 20, BLUE, c->paired ? "A: conectar" : "A: vincular");
  else if (!c->paired)
    texto(x + 24, y + 256, 20, YELLOW, "Sin vincular");
}

static void draw_home(uint64_t now)
{
  texto(48, 106, 30, WHITE, "Tus consolas");
  static const char *const DOTS[] = { "Buscando en la red", "Buscando en la red.", "Buscando en la red..", "Buscando en la red..." };
  texto(1232 - texto_ancho(22, DOTS[3]), 112, 22, GRAY, DOTS[(now / 400) % 4]);
  for (int i = ui.first; i < cards() && i < ui.first + CARDS_SEEN; i++)
    draw_card(i, now);
  if (ui.first > 0)
    texto(20, CARD_Y + CARD_H * 0.5f - 20, 34, GRAY, "<");
  if (ui.first + CARDS_SEEN < cards())
    texto_derecha(1260, CARD_Y + CARD_H * 0.5f - 20, 34, GRAY, ">");

  char t[400];
  if (ui.sel >= list->count) {
    snprintf(t, sizeof(t), "%s", list->count
      ? "Escribe la dirección IP de la PlayStation. La Wii U y la consola tienen que estar en la misma red."
      : "Todavía no encuentro ninguna consola. Enciende la PlayStation, conéctala a la misma red que la Wii U y activa "
        "Uso a distancia (Remote Play) en sus ajustes. Si no aparece, añádela por su dirección IP.");
  } else {
    const Console *c = &list->c[ui.sel];
    ConsoleState st = consoles_state(c, now);
    if (!c->paired)
      snprintf(t, sizeof(t), "Esta consola todavía no está vinculada con la Wii U. Solo hay que hacerlo una vez: la consola "
                             "muestra un PIN de 8 cifras y se escribe aquí.");
    else if (st == CONSOLE_STANDBY)
      snprintf(t, sizeof(t), "Está en reposo: al conectar, la Wii U la enciende. Puede tardar un minuto.");
    else if (st == CONSOLE_UNSEEN)
      snprintf(t, sizeof(t), "No responde. Comprueba que esté encendida y en la misma red que la Wii U. También puedes "
                             "intentar conectar igualmente.");
    else if (c->app[0])
      snprintf(t, sizeof(t), "Ahora mismo en la consola: %s", c->app);
    else
      snprintf(t, sizeof(t), "Lista para conectar.");
  }
  texto_parrafo(48, CARD_Y + CARD_H + 34, 1184, 24, GRAY, t);
}

// ---- pairing form ---------------------------------------------------------------------

static void change_model(int step)
{
  Console *c = &list->c[ui.console];
  if (c->last_seen)
    return;  // the console itself said which one it is
  snprintf(c->target, sizeof(c->target), "%s", target_next(c->target, step));
}

static UiAction pair_update(const UiInput *in, uint32_t dir, uint64_t now)
{
  if (dir & UI_UP) ui.row = (ui.row + FORM_ROWS - 1) % FORM_ROWS;
  if (dir & UI_DOWN) ui.row = (ui.row + 1) % FORM_ROWS;
  bool go = (in->pressed & UI_A) != 0;
  for (int i = 0; i < FORM_ROWS; i++) {
    if (inside(in, FORM_X, FORM_Y + (float) i * FORM_STEP, FORM_W, FORM_H)) {
      ui.row = i;
      go = true;
    }
  }
  if (ui.row == FORM_MODEL && (go || (dir & (UI_LEFT | UI_RIGHT)))) {
    change_model((dir & UI_LEFT) ? -1 : 1);
  } else if (go && ui.row == FORM_ACCOUNT) {
    open_for_form(!strcmp(list->c[ui.console].target, "ps4_8") ? KB_ONLINE : KB_ACCOUNT);
  } else if (go && ui.row == FORM_PIN) {
    open_for_form(KB_PIN);
  } else if (go && ui.row == FORM_GO) {
    KbUse missing = form_missing();
    if (missing == KB_NONE)
      return UI_PAIR;
    open_for_form(missing);
  } else if (in->pressed & UI_B) {
    ui_show_home();
  }
  (void) now;
  return UI_NONE;
}

static void draw_pair(void)
{
  const Console *c = &list->c[ui.console];
  bool online_id = !strcmp(c->target, "ps4_8");
  char t[200];
  snprintf(t, sizeof(t), "Vincular %s", consoles_label(c));
  text_fit(48, 106, 1184, 32, WHITE, t);
  texto_parrafo(48, 156, 1184, 24, GRAY, !strcmp(c->target, "ps5")
    ? "En la PS5: Ajustes > Sistema > Uso a distancia (Remote Play) > Vincular dispositivo. Aparece un PIN de 8 cifras que "
      "dura unos minutos: deja esa pantalla abierta hasta terminar."
    : "En la PS4: Ajustes > Ajustes de conexión de Uso a distancia (Remote Play) > Añadir dispositivo. Aparece un PIN de 8 "
      "cifras que dura unos minutos: deja esa pantalla abierta hasta terminar.");
  if (ui.title[0]) {
    text_fit(48, 252, 1184, 24, RED, ui.title);
    text_fit(48, 290, 1184, 18, GRAY, ui.raw);
  }

  for (int i = 0; i < FORM_ROWS; i++) {
    float y = FORM_Y + (float) i * FORM_STEP;
    bool on = i == ui.row;
    if (i == FORM_GO) {
      bool ready = form_missing() == KB_NONE;
      gpu_rect(FORM_X, y, FORM_W, FORM_H, on ? BLUE : PANEL2, 1.0f);
      texto_centrado(640, y + 11, 28, ready || on ? WHITE : GRAY, "Vincular");
      continue;
    }
    gpu_rect(FORM_X, y, FORM_W, FORM_H, on ? PANEL2 : PANEL, 1.0f);
    if (on)
      gpu_rect(FORM_X, y, 6, FORM_H, BLUE, 1.0f);
    const char *name = i == FORM_MODEL ? "Consola" : i == FORM_PIN ? "PIN" : online_id ? "ID online" : "ID de cuenta";
    texto(FORM_X + 26, y + 13, 26, on ? WHITE : LIGHT, name);
    uint32_t color = on ? BLUE : GRAY;
    if (i == FORM_MODEL) {
      snprintf(t, sizeof(t), c->last_seen ? "%s" : "<   %s   >", target_name(c->target));
    } else {
      const char *v = i == FORM_PIN ? ui.pin : online_id ? cfg->online_id : cfg->account_id;
      uint8_t id[8];
      if (!v[0]) {
        snprintf(t, sizeof(t), "Escribir");
      } else if (i == FORM_PIN) {
        snprintf(t, sizeof(t), "%.4s %.4s", v, strlen(v) > 4 ? v + 4 : "");
      } else if (!online_id && account_id_parse(v, id) == ACCOUNT_ID_INVALID) {
        snprintf(t, sizeof(t), "%s (no es válido)", v);
        color = RED;
      } else {
        snprintf(t, sizeof(t), "%s", v);
      }
    }
    texto_derecha(FORM_X + FORM_W - 26, y + 13, 26, color, t);
  }
}

// ---- everything together ---------------------------------------------------------------------

void ui_init(AppConfig *config, ConsoleList *consoles)
{
  cfg = config;
  list = consoles;
  memset(&ui, 0, sizeof(ui));
  memset(&kb, 0, sizeof(kb));
}

int ui_console(void) { return ui.console; }
uint32_t ui_pin(void) { return (uint32_t) strtoul(ui.pin, NULL, 10); }
const char *ui_login_pin(void) { return ui.login_pin; }

void ui_show_home(void)
{
  ui.screen = SCREEN_HOME;
  ui.options = false;
  kb.use = KB_NONE;
  follow_selection();
}

bool ui_at_home(void)
{
  return ui.screen == SCREEN_HOME;
}

void ui_show_pair(int console, const char *error, const char *detail)
{
  ui.screen = SCREEN_PAIR;
  ui.options = false;
  ui.console = console;
  kb.use = KB_NONE;
  snprintf(ui.title, sizeof(ui.title), "%s", error ? error : "");
  snprintf(ui.raw, sizeof(ui.raw), "%s", detail ? detail : "");
  if (error) {
    ui.row = FORM_PIN;  // what is most likely wrong
    return;
  }
  ui.pin[0] = '\0';
  ui.row = FORM_MODEL;
  // With the model known there is nothing to look at in the form: straight to typing.
  if (list->c[console].last_seen)
    open_for_form(form_missing());
}

void ui_show_busy(const char *title, const char *detail, bool can_cancel)
{
  ui.screen = SCREEN_BUSY;
  ui.options = false;
  kb.use = KB_NONE;
  ui.can_cancel = can_cancel;
  ui.percent = -1;
  snprintf(ui.title, sizeof(ui.title), "%s", title);
  snprintf(ui.detail, sizeof(ui.detail), "%s", detail ? detail : "");
  ui.raw[0] = '\0';
}

void ui_show_message(const char *title, const char *detail, const char *raw, bool good)
{
  ui_show_busy(title, detail, false);
  ui.good = good;
  ui.screen = SCREEN_MESSAGE;
  snprintf(ui.raw, sizeof(ui.raw), "%s", raw ? raw : "");
}

void ui_show_question(const char *title, const char *detail, const char *yes, const char *no)
{
  ui_show_busy(title, detail, no != NULL);
  ui.screen = SCREEN_QUESTION;
  snprintf(ui.yes, sizeof(ui.yes), "%s", yes);
  snprintf(ui.no, sizeof(ui.no), "%s", no ? no : "");
}

void ui_progress(int percent)
{
  ui.percent = percent;
}

void ui_ask_login_pin(bool rejected)
{
  ui.screen = SCREEN_LOGIN;
  ui.options = false;
  kb_open(KB_LOGIN, "");
  kb.rejected = rejected;
}

// The d-pad or the left stick, repeating while held (400 ms, then every 90 ms).
static uint32_t directions(const UiInput *in, uint64_t now)
{
  const uint32_t all = UI_UP | UI_DOWN | UI_LEFT | UI_RIGHT;
  uint32_t d = in->pressed & all;
  if (d) {
    ui.repeat_since = ui.repeat_last = now;
  } else if ((in->held & all) && now - ui.repeat_since > 400 && now - ui.repeat_last > 90) {
    ui.repeat_last = now;
    d = in->held & all;
  }
  return d;
}

UiAction ui_update(const UiInput *in, uint64_t now)
{
  uint32_t dir = directions(in, now);
  if (kb.use != KB_NONE)
    return kb_update(in, dir, now);
  if (ui.options)
    return options_update(in, dir, now);
  switch (ui.screen) {
    case SCREEN_HOME:
      return home_update(in, dir, now);
    case SCREEN_PAIR:
      return pair_update(in, dir, now);
    case SCREEN_BUSY:
      return ui.can_cancel && (in->pressed & UI_B) ? UI_CANCEL : UI_NONE;
    case SCREEN_QUESTION:
      for (int i = 0; i < (ui.can_cancel ? 2 : 1); i++) {
        if (inside(in, 340, ANSWER_Y + (float) i * 72, 600, 58))
          return i ? UI_CANCEL : UI_YES;
      }
      return (in->pressed & UI_A) ? UI_YES : ui.can_cancel && (in->pressed & UI_B) ? UI_CANCEL : UI_NONE;
    case SCREEN_MESSAGE:
      if ((in->pressed & (UI_A | UI_B)) || in->tapped)
        ui_show_home();
      return UI_NONE;
    default:
      return UI_NONE;
  }
}

static void draw_dots(float y, uint64_t now)
{
  int active = (int) (now / 250) % 3;
  for (int i = 0; i < 3; i++)
    gpu_rect(600.0f + (float) i * 32.0f, y, 16.0f, 16.0f, BLUE, i == active ? 1.0f : 0.25f);
}

void ui_draw(uint64_t now)
{
  gpu_rect(0, 0, GPU_ANCHO, 88, PANEL, 1.0f);
  gpu_rect(0, 88, GPU_ANCHO, 3, BLUE, 1.0f);
  float w = texto(48, 16, 46, BLUE, "Chiaki");
  texto(48 + w + 18, 32, 24, GRAY, "Juega a tu PlayStation en la Wii U");

  const char *keys = "";
  switch (ui.screen) {
    case SCREEN_HOME: {
      const Console *c = ui.sel < list->count ? &list->c[ui.sel] : NULL;
      draw_home(now);
      keys = !c ? "A: añadir     +: opciones"
             : c->paired ? "A: conectar     Y: volver a vincular     X: olvidar     +: opciones"
                         : "A: vincular     X: quitar     +: opciones";
      break;
    }
    case SCREEN_PAIR:
      if (kb.use == KB_NONE)
        draw_pair();
      keys = "A: elegir     B: volver";
      break;
    case SCREEN_BUSY:
      texto_centrado(640, 220, 38, WHITE, ui.title);
      centered_lines(300, 26, LIGHT, ui.detail);
      if (ui.percent >= 0) {
        char t[16];
        gpu_rect(340, 412, 600, 16, PANEL2, 1.0f);
        gpu_rect(340, 412, 6.0f * (float) (ui.percent > 100 ? 100 : ui.percent), 16, BLUE, 1.0f);
        snprintf(t, sizeof(t), "%d %%", ui.percent);
        texto_centrado(640, 442, 26, LIGHT, t);
      } else {
        draw_dots(420, now);
      }
      keys = ui.can_cancel ? "B: cancelar" : "";
      break;
    case SCREEN_MESSAGE:
      texto_centrado(640, 150, 38, ui.good ? BLUE : RED, ui.title);
      texto_parrafo(140, 230, 1000, 26, LIGHT, ui.detail);
      if (ui.raw[0])
        texto_parrafo(140, 470, 1000, 20, GRAY, ui.raw);
      texto_centrado(640, 580, 28, WHITE, "Presiona A para volver");
      keys = "A: volver";
      break;
    case SCREEN_QUESTION: {
      texto_centrado(640, 150, 38, BLUE, ui.title);
      texto_parrafo(140, 230, 1000, 26, LIGHT, ui.detail);
      char t[60];
      for (int i = 0; i < (ui.can_cancel ? 2 : 1); i++) {
        float y = ANSWER_Y + (float) i * 72;
        gpu_rect(340, y, 600, 58, i ? PANEL2 : BLUE, 1.0f);
        snprintf(t, sizeof(t), "%s: %s", i ? "B" : "A", i ? ui.no : ui.yes);
        texto_centrado(640, y + 13, 28, WHITE, t);
      }
      break;
    }
    case SCREEN_LOGIN:
      break;
  }
  if (ui.options && kb.use == KB_NONE) {
    draw_options();
    keys = "A: cambiar     B: volver";
  }
  if (kb.use != KB_NONE) {
    gpu_rect(0, 91, GPU_ANCHO, 573, UI_BACKGROUND, 1.0f);
    draw_keyboard(now);
    keys = kb.use == KB_ACCOUNT || kb.use == KB_ONLINE ? "A: escribir     B: borrar     Y: mayúsculas     +: listo"
                                                       : "A: escribir     B: borrar     +: listo";
  }

  gpu_rect(0, 664, GPU_ANCHO, 56, PANEL, 1.0f);
  texto(48, 676, 24, GRAY, keys);
  if (ui.screen == SCREEN_HOME && kb.use == KB_NONE)
    texto_derecha(1232, 676, 24, GRAY, "HOME: salir");

  if (now < ui.notice_until) {
    float y = kb.use != KB_NONE ? 298 : 594;  // never over the keys
    gpu_rect(120, y, 1040, 54, 0x000000, 0.9f);
    char t[200];
    fit(t, sizeof(t), ui.notice, 24, 1010);
    texto_centrado(640, y + 12, 24, YELLOW, t);
  }
}

void ui_draw_overlay(const UiOverlay *o, uint64_t now)
{
  if (!o->picture) {
    char t[120];
    snprintf(t, sizeof(t), "Conectando con %s...", o->console);
    texto_centrado(640, 310, 32, LIGHT, t);
    draw_dots(380, now);
  }
  if (o->leaving > 0.0f) {
    gpu_rect(340, 300, 600, 120, 0x000000, 0.8f);
    texto_centrado(640, 318, 28, WHITE, "Saliendo...");
    gpu_rect(380, 376, 520, 14, PANEL2, 1.0f);
    gpu_rect(380, 376, 520 * (o->leaving > 1.0f ? 1.0f : o->leaving), 14, BLUE, 1.0f);
  } else if (!o->picture || now - o->since < 6000) {
    gpu_rect(300, 640, 680, 52, 0x000000, 0.7f);
    texto_centrado(640, 651, 24, LIGHT, "Mantén - y + para salir");
  }
  if (o->stats) {
    float tw = texto_ancho(18, o->stats);
    gpu_rect(16, 16, tw + 24, 36, 0x000000, 0.65f);
    texto(28, 22, 18, WHITE, o->stats);
  }
}
