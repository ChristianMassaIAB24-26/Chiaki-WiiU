// Updates the program from the releases of its own GitHub repository.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Publishing your own version? Put your repository here, or your users will be updated to this one.
#ifndef UPDATE_REPO
#define UPDATE_REPO "ChristianMassaIAB24-26/Chiaki-WiiU"
#endif
#define UPDATE_FILE "chiaki.wuhb"  // what it looks for in each release

typedef struct {
  int version[3];
  char url[256];
  uint32_t size;
  uint8_t sha256[32];
} Release;

typedef enum {
  UPDATE_IDLE,
  UPDATE_CHECKING,
  UPDATE_NOTHING,      // this is the newest
  UPDATE_FOUND,        // update_version()
  UPDATE_DOWNLOADING,  // update_percent()
  UPDATE_READY,        // on the card and checked: update_install()
  UPDATE_FAILED,       // update_error()
} UpdateState;

// These start a thread and return at once. False if the previous one has not ended yet.
bool update_check(void);
bool update_download(void);
void update_cancel(void);            // goes to UPDATE_IDLE
UpdateState update_state(void);
int update_percent(void);            // -1 = not known yet
const char *update_version(void);    // "0.8.2"
const char *update_error(void);      // for the person
const char *update_error_raw(void);  // the technical reason
bool update_install(void);           // main thread: puts the new file in the place of the running one
void update_stop(void);              // when leaving the app

// From the text GitHub answers: the newest release that can be installed. False if there is none.
bool update_parse(const char *json, size_t size, Release *newest);
bool update_parse_version(const char *s, int out[3]);  // "v0.8.1", and nothing after it
