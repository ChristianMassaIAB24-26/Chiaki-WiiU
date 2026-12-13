// What the updater needs from Aroma: which file this program was opened from, and letting go of it, because while it
// runs Aroma keeps the .wuhb open. Both are in its module homebrew_rpx_loader (the one librpxloader talks to). The
// official Aroma Updater does the same before replacing its own file.
#include "app.h"

#include <string.h>

#include <coreinit/dynload.h>

static void *find(const char *name)
{
  static OSDynLoad_Module module;
  void *f = NULL;
  if (!module && OSDynLoad_Acquire("homebrew_rpx_loader", &module) != OS_DYNLOAD_OK) {
    module = NULL;
    return NULL;
  }
  return OSDynLoad_FindExport(module, OS_DYNLOAD_EXPORT_FUNC, name, &f) == OS_DYNLOAD_OK ? f : NULL;
}

bool aroma_program_path(char *out, size_t size)
{
  static const char CARD[] = "/vol/external01/";
  char path[256];
  memset(path, 0, sizeof(path));  // the module may leave it without its '\0'
  int (*get)(char *, uint32_t) = (int (*)(char *, uint32_t)) find("RL_GetPathOfRunningExecutable");
  int r = get ? get(path, sizeof(path) - 1) : -1;
  app_log("aroma: opened from '%s' (%d)", path, r);
  if (r != 0 || !path[0])
    return false;
  const char *p = path;  // from the root of the card, as documented; also accepted in full
  if (!strncmp(p, "fs:", 3))
    p += 3;
  if (!strncmp(p, CARD, sizeof(CARD) - 1))
    p += sizeof(CARD) - 1;
  p += strspn(p, "/");
  return (size_t) snprintf(out, size, "%s%s", CARD, p) < size;
}

bool aroma_release_program(void)
{
  int (*unmount)(void) = (int (*)(void)) find("RL_UnmountCurrentRunningBundle");
  int r = unmount ? unmount() : -1;
  app_log("aroma: program file released (%d)", r);
  return r == 0;
}
