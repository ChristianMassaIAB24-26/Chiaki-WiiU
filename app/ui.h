// The menus: same look and way of working as GreenU, in blue. Only draws (gpu.h, texto.h) and reacts to buttons;
// what has to happen is returned as an action for app.c. Knows nothing about the Wii U, so it also runs on a
// computer (test).
#pragma once

#include "consoles.h"

#define UI_BACKGROUND 0x0E131B

enum {
  UI_A = 1, UI_B = 2, UI_X = 4, UI_Y = 8, UI_PLUS = 16,
  UI_UP = 32, UI_DOWN = 64, UI_LEFT = 128, UI_RIGHT = 256
};

typedef struct {
  uint32_t pressed, held;  // UI_*
  bool tapped;             // the GamePad screen was just touched, at x, y (1280x720)
  float x, y;
} UiInput;

typedef enum {
  UI_NONE,
  UI_CONNECT,         // to ui_console()
  UI_PAIR,            // with ui_console(), using ui_pin() and the account in the settings
  UI_FORGET,          // ui_console()
  UI_CANCEL,          // B while something is going on
  UI_LOGIN_PIN,       // ui_login_pin() was typed
  UI_SELFTEST,
  UI_SETTINGS,        // a setting changed (already saved)
  UI_UPDATE,          // look for a new version
  UI_YES,             // to ui_show_question()
} UiAction;

void ui_init(AppConfig *cfg, ConsoleList *list);
UiAction ui_update(const UiInput *in, uint64_t now);
void ui_draw(uint64_t now);

int ui_console(void);
uint32_t ui_pin(void);
const char *ui_login_pin(void);

void ui_show_home(void);
bool ui_at_home(void);
void ui_show_pair(int console, const char *error, const char *detail);  // error may be NULL
void ui_show_busy(const char *title, const char *detail, bool can_cancel);
// The end of something: A goes back to the consoles. `raw` is the technical reason, in small print.
void ui_show_message(const char *title, const char *detail, const char *raw, bool good);
// A = UI_YES, B = UI_CANCEL. `yes` and `no` say what they do; without `no` there is only A.
void ui_show_question(const char *title, const char *detail, const char *yes, const char *no);
void ui_progress(int percent);  // on the screen of ui_show_busy; -1 = not known
void ui_ask_login_pin(bool rejected);
void ui_notice(const char *text, uint64_t now);

// While playing: what goes over the picture.
typedef struct {
  const char *console;
  bool picture;        // something has been decoded already
  uint64_t since;      // when the first picture arrived (or the connection began)
  float leaving;       // 0..1
  const char *stats;   // NULL = do not show
} UiOverlay;
void ui_draw_overlay(const UiOverlay *o, uint64_t now);
