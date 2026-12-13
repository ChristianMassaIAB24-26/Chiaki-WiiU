// What the tests can decide and look at: the network, the console's answers and the state of the session.
#pragma once
#include "app.h"
#include "update.h"
#include <chiaki/opusdecoder.h>
#include <chiaki/regist.h>
#include <chiaki/session.h>

typedef struct {
  const char *ip, *name, *id, *version, *app;
  bool ps5, on, standby;       // neither on nor standby: does not answer
  int searches, wakeups;       // what it has received
  uint64_t credential;
} FakeConsole;
extern FakeConsole net[4];

extern struct FakePairing {
  bool running, stopped;
  ChiakiRegistInfo info;
  char host[64], online_id[40];
  ChiakiRegistCb cb;
} pairing;
void pairing_end(ChiakiRegistEventType type);

extern struct FakeSession {
  bool running;
  int started, stopped;
  ChiakiConnectInfo info;
  char host[64];
  char login_pin[16];
  ChiakiEventCallback cb;
  ChiakiControllerState controller;
} play;
void session_event(ChiakiEvent *e);
void session_quit(ChiakiQuitReason r, const char *text);

extern bool fake_picture;      // the decoder has a new picture
extern yuv_texture_t fake_texture;  // its size is what the console sends
extern UiInput fake_input;
extern float fake_leaving;
extern bool fake_selftest_done;
extern int fake_home_enabled;

extern struct FakeUpdate {
  UpdateState state;
  int checks, downloads, cancels, installs, percent;
  bool busy, cannot_install;
} update;
extern int fake_leaves;        // times it asked to close the app
