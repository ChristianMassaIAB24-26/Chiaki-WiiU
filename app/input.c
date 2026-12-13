// GamePad -> menu input and PlayStation controller state.
#include "app.h"

#include <string.h>

#include <vpad/input.h>
#include <coreinit/time.h>

#define PS_TOUCHPAD_MAX_X 1920
#define PS_TOUCHPAD_MAX_Y 942
#define GAMEPAD_TOUCH_WIDTH 1280
#define GAMEPAD_TOUCH_HEIGHT 720

#define HOME_HOLD_MS 3000
#define COMBO_HOLD_MS 1500  // - and + together, as in GreenU

static VPADStatus pad;
static VPADTouchData touch;
static bool was_touched;
static int8_t touch_id = -1;
static uint64_t home_since, combo_since;

void input_init(void)
{
  // nothing to start: VPADInit() is deprecated, the GamePad is already there
}

void input_set_playing(bool playing)
{
  VPADSetTVMenuInvalid(VPAD_CHAN_0, playing);
  touch_id = -1;
  home_since = combo_since = 0;
}

void input_read(void)
{
  VPADStatus now;
  VPADReadError err = VPAD_READ_SUCCESS;
  was_touched = touch.touched;
  if (VPADRead(VPAD_CHAN_0, &now, 1, &err) > 0 && err == VPAD_READ_SUCCESS) {
    pad = now;
    g_stats.input_polls++;
  } else {
    // no new sample: what was held still is, unless the GamePad itself is gone
    if (err != VPAD_READ_NO_SAMPLES)
      memset(&pad, 0, sizeof(pad));
    pad.trigger = pad.release = 0;
  }
  memset(&touch, 0, sizeof(touch));
  VPADGetTPCalibratedPointEx(VPAD_CHAN_0, VPAD_TP_1280X720, &touch, &pad.tpNormal);
  if (!pad.tpNormal.touched || touch.validity != VPAD_VALID)
    touch.touched = 0;
}

static uint32_t menu_bits(uint32_t b)
{
  static const struct { uint32_t vpad, ui; } MAP[] = {
    { VPAD_BUTTON_A, UI_A }, { VPAD_BUTTON_B, UI_B }, { VPAD_BUTTON_X, UI_X }, { VPAD_BUTTON_Y, UI_Y },
    { VPAD_BUTTON_PLUS, UI_PLUS },
    { VPAD_BUTTON_UP | VPAD_STICK_L_EMULATION_UP, UI_UP },
    { VPAD_BUTTON_DOWN | VPAD_STICK_L_EMULATION_DOWN, UI_DOWN },
    { VPAD_BUTTON_LEFT | VPAD_STICK_L_EMULATION_LEFT, UI_LEFT },
    { VPAD_BUTTON_RIGHT | VPAD_STICK_L_EMULATION_RIGHT, UI_RIGHT },
  };
  uint32_t r = 0;
  for (unsigned i = 0; i < sizeof(MAP) / sizeof(MAP[0]); i++) {
    if (b & MAP[i].vpad)
      r |= MAP[i].ui;
  }
  return r;
}

void input_menu(UiInput *in)
{
  in->pressed = menu_bits(pad.trigger);
  in->held = menu_bits(pad.hold);
  in->tapped = touch.touched && !was_touched;
  in->x = (float) touch.x;
  in->y = (float) touch.y;
}

static int16_t stick_axis(float v, bool invert)
{
  if (invert)
    v = -v;
  if (v > 1.0f) v = 1.0f;
  if (v < -1.0f) v = -1.0f;
  return (int16_t) (v * 32767.0f);
}

static float hold_progress(bool held, uint64_t *since, uint64_t now, uint64_t total)
{
  if (!held) {
    *since = 0;
    return 0.0f;
  }
  if (!*since)
    *since = now ? now : 1;
  float p = (float) (now - *since) / (float) total;
  return p > 1.0f ? 1.0f : p;
}

float input_game(ChiakiControllerState *s, bool swap_buttons)
{
  uint32_t h = pad.hold;
  uint32_t b = 0;

#define MAP(v, f) do { if (h & (v)) b |= (f); } while (0)
  // Position based: bottom = Cross, right = Circle, left = Square, top = Triangle.
  if (!swap_buttons) {
    MAP(VPAD_BUTTON_B, CHIAKI_CONTROLLER_BUTTON_CROSS);
    MAP(VPAD_BUTTON_A, CHIAKI_CONTROLLER_BUTTON_MOON);
    MAP(VPAD_BUTTON_Y, CHIAKI_CONTROLLER_BUTTON_BOX);
    MAP(VPAD_BUTTON_X, CHIAKI_CONTROLLER_BUTTON_PYRAMID);
  } else {
    // Label based: A = Cross, B = Circle, X = Square, Y = Triangle.
    MAP(VPAD_BUTTON_A, CHIAKI_CONTROLLER_BUTTON_CROSS);
    MAP(VPAD_BUTTON_B, CHIAKI_CONTROLLER_BUTTON_MOON);
    MAP(VPAD_BUTTON_X, CHIAKI_CONTROLLER_BUTTON_BOX);
    MAP(VPAD_BUTTON_Y, CHIAKI_CONTROLLER_BUTTON_PYRAMID);
  }
  MAP(VPAD_BUTTON_LEFT,    CHIAKI_CONTROLLER_BUTTON_DPAD_LEFT);
  MAP(VPAD_BUTTON_RIGHT,   CHIAKI_CONTROLLER_BUTTON_DPAD_RIGHT);
  MAP(VPAD_BUTTON_UP,      CHIAKI_CONTROLLER_BUTTON_DPAD_UP);
  MAP(VPAD_BUTTON_DOWN,    CHIAKI_CONTROLLER_BUTTON_DPAD_DOWN);
  MAP(VPAD_BUTTON_L,       CHIAKI_CONTROLLER_BUTTON_L1);
  MAP(VPAD_BUTTON_R,       CHIAKI_CONTROLLER_BUTTON_R1);
  MAP(VPAD_BUTTON_STICK_L, CHIAKI_CONTROLLER_BUTTON_L3);
  MAP(VPAD_BUTTON_STICK_R, CHIAKI_CONTROLLER_BUTTON_R3);
  MAP(VPAD_BUTTON_PLUS,    CHIAKI_CONTROLLER_BUTTON_OPTIONS);
  MAP(VPAD_BUTTON_MINUS,   CHIAKI_CONTROLLER_BUTTON_SHARE);
  MAP(VPAD_BUTTON_TV,      CHIAKI_CONTROLLER_BUTTON_PS);
#undef MAP

  s->l2_state = (h & VPAD_BUTTON_ZL) ? 0xff : 0x00;
  s->r2_state = (h & VPAD_BUTTON_ZR) ? 0xff : 0x00;

  // L + R + ZL + ZR at once is the PS button too (the same gesture as GreenU's Guide button); the game does not
  // see those four meanwhile.
  const uint32_t shoulders = VPAD_BUTTON_L | VPAD_BUTTON_R | VPAD_BUTTON_ZL | VPAD_BUTTON_ZR;
  if ((h & shoulders) == shoulders) {
    b &= ~(uint32_t) (CHIAKI_CONTROLLER_BUTTON_L1 | CHIAKI_CONTROLLER_BUTTON_R1);
    s->l2_state = s->r2_state = 0;
    b |= CHIAKI_CONTROLLER_BUTTON_PS;
  }

  // Wii U sticks have up = positive, PlayStation expects up = negative.
  s->left_x  = stick_axis(pad.leftStick.x, false);
  s->left_y  = stick_axis(pad.leftStick.y, true);
  s->right_x = stick_axis(pad.rightStick.x, false);
  s->right_y = stick_axis(pad.rightStick.y, true);

  // The touch screen acts as the touchpad: a finger down is a touch (and a click).
  if (touch.touched) {
    uint16_t x = (uint16_t) ((uint32_t) touch.x * PS_TOUCHPAD_MAX_X / GAMEPAD_TOUCH_WIDTH);
    uint16_t y = (uint16_t) ((uint32_t) touch.y * PS_TOUCHPAD_MAX_Y / GAMEPAD_TOUCH_HEIGHT);
    if (x >= PS_TOUCHPAD_MAX_X) x = PS_TOUCHPAD_MAX_X - 1;
    if (y >= PS_TOUCHPAD_MAX_Y) y = PS_TOUCHPAD_MAX_Y - 1;
    if (touch_id < 0)
      touch_id = chiaki_controller_state_start_touch(s, x, y);
    else
      chiaki_controller_state_set_touch_pos(s, (uint8_t) touch_id, x, y);
    b |= CHIAKI_CONTROLLER_BUTTON_TOUCHPAD;
  } else if (touch_id >= 0) {
    chiaki_controller_state_stop_touch(s, (uint8_t) touch_id);
    touch_id = -1;
  }

  uint64_t now = OSTicksToMilliseconds(OSGetTime());
  const uint32_t leave = VPAD_BUTTON_MINUS | VPAD_BUTTON_PLUS;
  bool combo = (h & leave) == leave;
  if (combo)
    b &= ~(uint32_t) (CHIAKI_CONTROLLER_BUTTON_OPTIONS | CHIAKI_CONTROLLER_BUTTON_SHARE);
  s->buttons = b;

  float p = hold_progress(combo, &combo_since, now, COMBO_HOLD_MS);
  float q = hold_progress((h & VPAD_BUTTON_HOME) != 0, &home_since, now, HOME_HOLD_MS);
  return p > q ? p : q;
}
