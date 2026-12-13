// chiaki.conf: the settings. Everything in it can be changed from the app; editing it by hand still works.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef APP_DIR
#define APP_DIR "/vol/external01/wiiu/apps/chiaki"
#endif
#define CONFIG_PATH APP_DIR "/chiaki.conf"

typedef struct AppConfig_s {
  // A console set by hand (the app keeps the ones it pairs in consoles.conf)
  char host[128];
  char target[16];        // ps5, ps4_10, ps4_9, ps4_8
  char regist_key[17];    // ASCII credential from registration (<= 16 chars)
  uint8_t rp_key[16];     // "morning" key from registration
  bool has_rp_key;
  uint32_t pin;           // 8 digit registration PIN shown by the console
  // Account
  char account_id[40];    // 16 hex digits (as Apollo Save Tool shows it) or base64 of the 8 bytes
  char online_id[40];     // PS4 firmware < 7.0 only
  char login_pin[16];     // console login passcode; when empty the app asks for it
  // Stream
  int resolution;         // 360, 480 (the GamePad's), 540, 720 or 1080
  int fps;                // 30 or 60
  unsigned bitrate;       // kbps, 0 = preset default
  bool audio;
  bool swap_buttons;
  // Diagnostics
  int debug;              // 0 off, 1 log to the SD card, 2 plus Chiaki verbose
  char debug_host[64];    // also send the log to this computer (UDP); empty = do not
  int selftest;           // 1 = run the self-test at start; -1 (not set) and 0 = only from Options
} AppConfig;

void config_defaults(AppConfig *cfg);
bool config_load(AppConfig *cfg, const char *path);
// Updates (or appends) key=value in the file; value == NULL removes the key.
bool config_set(const char *path, const char *key, const char *value);

// 32 hex digits <-> 16 bytes
bool config_parse_hex16(const char *s, uint8_t *out);
void config_format_hex16(const uint8_t *in, char out[33]);

// The 8 bytes Remote Play expects, from either way of writing the id. The formats cannot be confused: the
// hexadecimal one always has 16 digits and the base64 one 12 characters, the last one '='.
typedef enum { ACCOUNT_ID_INVALID, ACCOUNT_ID_HEX, ACCOUNT_ID_BASE64 } AccountIdFormat;
AccountIdFormat account_id_parse(const char *s, uint8_t out[8]);
