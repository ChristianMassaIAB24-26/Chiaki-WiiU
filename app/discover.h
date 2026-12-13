// Looks for PS4 / PS5 consoles on the local network. Everything runs on the caller's thread and never blocks.
#pragma once

#include "consoles.h"

#include <chiaki/log.h>

bool discover_start(ChiakiLog *log);
void discover_stop(void);
// Call every frame: asks again once per second (the whole network plus the known addresses) and takes the answers
// in. Returns true when the saved list should be written again.
bool discover_step(ConsoleList *l, uint64_t now);
// Turns on a paired console that is in rest mode.
bool discover_wake(const Console *c);
