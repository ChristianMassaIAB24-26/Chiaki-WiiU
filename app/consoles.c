#include "consoles.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define FORGET_MS 7000  // without an answer for this long a console no longer counts as "on"

static void copy(char *dst, size_t size, const char *src)
{
  snprintf(dst, size, "%s", src);
}

// Values go one per line: no control characters.
static void copy_clean(char *dst, size_t size, const char *src)
{
  size_t n = 0;
  for (; *src && n + 1 < size; src++) {
    if ((unsigned char) *src >= 0x20)
      dst[n++] = *src;
  }
  // do not leave half of a UTF-8 character at the end
  if (*src && ((unsigned char) *src & 0xC0) == 0x80) {
    while (n > 0 && ((unsigned char) dst[n - 1] & 0xC0) == 0x80)
      n--;
    if (n > 0)
      n--;
  }
  dst[n] = '\0';
}

bool consoles_load(ConsoleList *l, const char *path)
{
  memset(l, 0, sizeof(*l));
  FILE *f = fopen(path, "r");
  if (!f)
    return false;

  char line[256];
  Console *c = NULL;
  while (fgets(line, sizeof(line), f)) {
    line[strcspn(line, "\r\n")] = '\0';
    if (!strcmp(line, "[console]")) {
      c = l->count < MAX_CONSOLES ? &l->c[l->count++] : NULL;
      if (c)
        copy(c->target, sizeof(c->target), "ps4_10");
      continue;
    }
    char *val = strchr(line, '=');
    if (!c || !val)
      continue;
    *val++ = '\0';
    if (!strcmp(line, "name")) copy(c->name, sizeof(c->name), val);
    else if (!strcmp(line, "id")) copy(c->id, sizeof(c->id), val);
    else if (!strcmp(line, "host")) copy(c->host, sizeof(c->host), val);
    else if (!strcmp(line, "target")) copy(c->target, sizeof(c->target), val);
    else if (!strcmp(line, "regist_key")) copy(c->regist_key, sizeof(c->regist_key), val);
    else if (!strcmp(line, "rp_key")) c->paired = config_parse_hex16(val, c->rp_key);
  }
  fclose(f);

  // drop what cannot be used (a file cut short, a bad edit)
  for (int i = l->count - 1; i >= 0; i--) {
    if (!l->c[i].host[0] || !l->c[i].regist_key[0] || !l->c[i].paired)
      consoles_remove(l, i);
  }
  return true;
}

bool consoles_save(const ConsoleList *l, const char *path)
{
  FILE *f = fopen(path, "w");
  if (!f)
    return false;
  fprintf(f, "# Consolas vinculadas. Lo escribe la app; con rp_key cualquiera podria conectarse: no lo compartas.\n");
  for (int i = 0; i < l->count; i++) {
    const Console *c = &l->c[i];
    if (!c->paired)
      continue;
    char hex[33];
    config_format_hex16(c->rp_key, hex);
    fprintf(f, "\n[console]\nname=%s\nid=%s\nhost=%s\ntarget=%s\nregist_key=%s\nrp_key=%s\n",
            c->name, c->id, c->host, c->target, c->regist_key, hex);
  }
  bool ok = !ferror(f);
  return fclose(f) == 0 && ok;
}

int consoles_add_host(ConsoleList *l, const char *host)
{
  for (int i = 0; i < l->count; i++) {
    if (!strcmp(l->c[i].host, host))
      return i;
  }
  if (l->count >= MAX_CONSOLES)
    return -1;
  Console *c = &l->c[l->count];
  memset(c, 0, sizeof(*c));
  copy(c->host, sizeof(c->host), host);
  copy(c->target, sizeof(c->target), "ps4_10");
  return l->count++;
}

void consoles_remove(ConsoleList *l, int i)
{
  if (i < 0 || i >= l->count)
    return;
  memmove(&l->c[i], &l->c[i + 1], (size_t) (l->count - i - 1) * sizeof(l->c[0]));
  l->count--;
}

int consoles_keep_one(ConsoleList *l, int keep)
{
  for (int i = l->count - 1; i >= 0; i--) {
    const Console *a = &l->c[i], *b = &l->c[keep];
    if (i == keep || (strcmp(a->host, b->host) && (!b->id[0] || strcasecmp(a->id, b->id))))
      continue;
    consoles_remove(l, i);
    if (i < keep)
      keep--;
  }
  return keep;
}

void consoles_tidy(ConsoleList *l)
{
  for (int i = l->count - 1; i >= 0; i--) {
    bool twice = false;
    for (int j = 0; j < l->count && !l->c[i].paired; j++)
      twice |= j != i && !strcmp(l->c[i].host, l->c[j].host) && (l->c[j].paired || j < i);
    if (twice)
      consoles_remove(l, i);
  }
}

void consoles_import(ConsoleList *l, const AppConfig *cfg)
{
  if (!cfg->host[0])
    return;
  bool paired = cfg->has_rp_key && cfg->regist_key[0];
  for (int i = 0; i < l->count; i++) {
    if (!strcmp(l->c[i].host, cfg->host) || (paired && !strcmp(l->c[i].regist_key, cfg->regist_key)))
      return;  // already known (perhaps it has another IP now)
  }
  int i = consoles_add_host(l, cfg->host);
  if (i < 0)
    return;
  Console *c = &l->c[i];
  copy(c->target, sizeof(c->target), cfg->target);
  if (paired) {
    copy(c->regist_key, sizeof(c->regist_key), cfg->regist_key);
    memcpy(c->rp_key, cfg->rp_key, sizeof(c->rp_key));
    c->paired = true;
  }
}

bool consoles_found(ConsoleList *l, const FoundConsole *f, uint64_t now)
{
  int at = -1;
  for (int i = 0; i < l->count && at < 0; i++) {
    if (f->id[0] && !strcasecmp(l->c[i].id, f->id))
      at = i;
  }
  // same address: the same console only if we did not know its id yet (another one may have taken the IP)
  for (int i = 0; i < l->count && at < 0; i++) {
    if (!strcmp(l->c[i].host, f->host) && (!l->c[i].id[0] || !f->id[0]))
      at = i;
  }
  if (at < 0) {
    if (l->count >= MAX_CONSOLES)
      return false;
    at = l->count++;
    memset(&l->c[at], 0, sizeof(l->c[at]));
    copy(l->c[at].target, sizeof(l->c[at].target), "ps4_10");  // until it says what it is
  }

  Console *c = &l->c[at];
  Console old = *c;
  copy_clean(c->host, sizeof(c->host), f->host);
  if (f->id[0])
    copy_clean(c->id, sizeof(c->id), f->id);
  if (f->name[0])
    copy_clean(c->name, sizeof(c->name), f->name);
  if (f->target[0])
    copy(c->target, sizeof(c->target), f->target);
  copy_clean(c->app, sizeof(c->app), f->app);
  c->state = f->standby ? CONSOLE_STANDBY : CONSOLE_READY;
  c->last_seen = now;

  return c->paired && (strcmp(old.host, c->host) || strcmp(old.id, c->id) || strcmp(old.name, c->name)
                       || strcmp(old.target, c->target));
}

ConsoleState consoles_state(const Console *c, uint64_t now)
{
  return c->last_seen && now - c->last_seen < FORGET_MS ? c->state : CONSOLE_UNSEEN;
}

const char *consoles_label(const Console *c)
{
  return c->name[0] ? c->name : c->host;
}

static const struct { const char *key, *name; } TARGETS[] = {
  { "ps5", "PS5" },
  { "ps4_10", "PS4 (8.0 o superior)" },
  { "ps4_9", "PS4 (7.0 a 7.55)" },
  { "ps4_8", "PS4 (anterior a 7.0)" },
};
#define NUM_TARGETS ((int) (sizeof(TARGETS) / sizeof(TARGETS[0])))

static int target_index(const char *target)
{
  for (int i = 0; i < NUM_TARGETS; i++) {
    if (!strcmp(TARGETS[i].key, target))
      return i;
  }
  return 1;  // unknown: never call a PS4 a PS5
}

const char *target_name(const char *target)
{
  return TARGETS[target_index(target)].name;
}

const char *target_short(const char *target)
{
  return target_index(target) == 0 ? "PS5" : "PS4";
}

const char *target_next(const char *target, int step)
{
  return TARGETS[(target_index(target) + step + NUM_TARGETS) % NUM_TARGETS].key;
}
