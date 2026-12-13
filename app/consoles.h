// The consoles the app knows: the paired ones (kept in consoles.conf) plus those answering on the network.
#pragma once

#include "config.h"

#define CONSOLES_PATH APP_DIR "/consoles.conf"
#define MAX_CONSOLES 8

typedef enum { CONSOLE_UNSEEN, CONSOLE_READY, CONSOLE_STANDBY } ConsoleState;

typedef struct {
  char name[40];        // "" until the console tells it
  char id[24];          // host-id, stable when the IP changes; "" until the console answers
  char host[64];        // IPv4 address
  char target[16];      // ps5, ps4_10, ps4_9, ps4_8
  bool paired;
  char regist_key[17];
  uint8_t rp_key[16];
  // what it last said on the network (not saved)
  ConsoleState state;
  uint64_t last_seen;   // ms, 0 = never
  char app[64];         // what is running on it
} Console;

typedef struct {
  Console c[MAX_CONSOLES];
  int count;
} ConsoleList;

// An answer to a network search (discover.c)
typedef struct {
  char name[40], id[24], host[64], target[16], app[64];
  bool standby;
} FoundConsole;

bool consoles_load(ConsoleList *l, const char *path);
bool consoles_save(const ConsoleList *l, const char *path);   // only the paired ones
// Adds the console written by hand in chiaki.conf, unless it is already there.
void consoles_import(ConsoleList *l, const AppConfig *cfg);
int consoles_add_host(ConsoleList *l, const char *host);      // index, or -1 if the list is full
void consoles_remove(ConsoleList *l, int i);
// The same console can be twice: added by its address, and paired long ago with another one.
int consoles_keep_one(ConsoleList *l, int keep);              // removes its doubles; returns its new index
void consoles_tidy(ConsoleList *l);                           // removes unpaired doubles of any other
// Takes an answer in. Returns true if something worth saving changed (a paired console moved to another IP...).
bool consoles_found(ConsoleList *l, const FoundConsole *f, uint64_t now);
ConsoleState consoles_state(const Console *c, uint64_t now);  // CONSOLE_UNSEEN when it stopped answering
const char *consoles_label(const Console *c);                 // its name, or its address

const char *target_name(const char *target);                  // "PS4 (8.0 o superior)"
const char *target_short(const char *target);                 // "PS4" / "PS5"
const char *target_next(const char *target, int step);
