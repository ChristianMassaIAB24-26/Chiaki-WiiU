// Minimal key=value configuration file reader/writer.
#include "config.h"

#include <chiaki/base64.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

void config_defaults(AppConfig *cfg)
{
  memset(cfg, 0, sizeof(*cfg));
  strcpy(cfg->target, "ps5");
  cfg->resolution = 720;
  cfg->fps = 30;
  cfg->audio = true;
  cfg->selftest = -1;
}

static void trim(char *s)
{
  size_t n = strlen(s);
  while (n > 0 && isspace((unsigned char) s[n - 1]))
    s[--n] = '\0';
  size_t lead = 0;
  while (s[lead] && isspace((unsigned char) s[lead]))
    lead++;
  if (lead)
    memmove(s, s + lead, strlen(s + lead) + 1);
}

static void copy_str(char *dst, size_t dst_size, const char *src)
{
  snprintf(dst, dst_size, "%s", src);
}

bool config_parse_hex16(const char *s, uint8_t *out)
{
  if (strlen(s) != 32)
    return false;
  for (int i = 0; i < 16; i++) {
    unsigned v;
    char tmp[3] = { s[i * 2], s[i * 2 + 1], 0 };
    char *end = NULL;
    v = (unsigned) strtoul(tmp, &end, 16);
    if (!end || *end != '\0')
      return false;
    out[i] = (uint8_t) v;
  }
  return true;
}

void config_format_hex16(const uint8_t *in, char out[33])
{
  for (int i = 0; i < 16; i++)
    snprintf(out + i * 2, 3, "%02x", in[i]);
}

AccountIdFormat account_id_parse(const char *s, uint8_t out[8])
{
  if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
    s += 2;
  size_t len = strlen(s);

  if (len == 16 && strspn(s, "0123456789abcdefABCDEF") == 16) {
    // Hexadecimal shows the id as a number; Remote Play wants its bytes starting with the lowest one.
    uint64_t v = strtoull(s, NULL, 16);
    for (int i = 0; i < 8; i++)
      out[i] = (uint8_t) (v >> (8 * i));
    return v ? ACCOUNT_ID_HEX : ACCOUNT_ID_INVALID;
  }

  if (len == 12 && s[11] == '=') {
    uint8_t buf[9];
    size_t size = sizeof(buf);
    if (chiaki_base64_decode(s, len, buf, &size) == CHIAKI_ERR_SUCCESS && size == 8) {
      memcpy(out, buf, 8);
      return ACCOUNT_ID_BASE64;
    }
  }
  return ACCOUNT_ID_INVALID;
}

bool config_load(AppConfig *cfg, const char *path)
{
  FILE *f = fopen(path, "r");
  if (!f)
    return false;

  char line[256];
  while (fgets(line, sizeof(line), f)) {
    trim(line);
    if (line[0] == '\0' || line[0] == '#')
      continue;
    char *eq = strchr(line, '=');
    if (!eq)
      continue;
    *eq = '\0';
    char *key = line;
    char *val = eq + 1;
    trim(key);
    trim(val);

    if (!strcmp(key, "host")) copy_str(cfg->host, sizeof(cfg->host), val);
    else if (!strcmp(key, "target")) copy_str(cfg->target, sizeof(cfg->target), val);
    else if (!strcmp(key, "regist_key")) copy_str(cfg->regist_key, sizeof(cfg->regist_key), val);
    else if (!strcmp(key, "rp_key")) cfg->has_rp_key = config_parse_hex16(val, cfg->rp_key);
    else if (!strcmp(key, "account_id")) copy_str(cfg->account_id, sizeof(cfg->account_id), val);
    else if (!strcmp(key, "online_id")) copy_str(cfg->online_id, sizeof(cfg->online_id), val);
    else if (!strcmp(key, "pin")) cfg->pin = (uint32_t) strtoul(val, NULL, 10);
    else if (!strcmp(key, "login_pin")) copy_str(cfg->login_pin, sizeof(cfg->login_pin), val);
    else if (!strcmp(key, "resolution")) cfg->resolution = atoi(val);
    else if (!strcmp(key, "fps")) cfg->fps = atoi(val);
    else if (!strcmp(key, "bitrate")) cfg->bitrate = (unsigned) strtoul(val, NULL, 10);
    else if (!strcmp(key, "audio")) cfg->audio = atoi(val) != 0;
    else if (!strcmp(key, "swap_buttons")) cfg->swap_buttons = atoi(val) != 0;
    else if (!strcmp(key, "debug")) cfg->debug = atoi(val);
    else if (!strcmp(key, "debug_host")) copy_str(cfg->debug_host, sizeof(cfg->debug_host), val);
    else if (!strcmp(key, "selftest")) cfg->selftest = atoi(val) != 0;
  }
  fclose(f);

  if (cfg->resolution != 360 && cfg->resolution != 480 && cfg->resolution != 540 && cfg->resolution != 720 && cfg->resolution != 1080)
    cfg->resolution = 720;
  if (cfg->fps != 30 && cfg->fps != 60)
    cfg->fps = 30;
  return true;
}

bool config_set(const char *path, const char *key, const char *value)
{
  // Read the whole file (it is tiny), rewrite it with the key replaced.
  char *content = NULL;
  size_t size = 0;
  FILE *f = fopen(path, "r");
  if (f) {
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (len < 0 || len > 64 * 1024) {
      fclose(f);
      return false;
    }
    content = malloc((size_t) len + 1);
    if (!content) {
      fclose(f);
      return false;
    }
    size = fread(content, 1, (size_t) len, f);
    content[size] = '\0';
    fclose(f);
  }

  FILE *out = fopen(path, "w");
  if (!out) {
    free(content);
    return false;
  }

  size_t key_len = strlen(key);
  bool written = false;
  const char *p = content ? content : "";
  while (*p) {
    const char *nl = strchr(p, '\n');
    size_t line_len = nl ? (size_t) (nl - p) : strlen(p);
    const char *q = p;
    while (q < p + line_len && (*q == ' ' || *q == '\t'))
      q++;
    bool match = (size_t) (p + line_len - q) > key_len && !strncmp(q, key, key_len);
    if (match) {
      const char *after = q + key_len;
      while (after < p + line_len && (*after == ' ' || *after == '\t'))
        after++;
      match = after < p + line_len && *after == '=';
    }
    if (match) {
      if (value && !written) {
        fprintf(out, "%s=%s\n", key, value);
        written = true;
      }
    } else {
      fwrite(p, 1, line_len, out);
      fputc('\n', out);
    }
    p += line_len + (nl ? 1 : 0);
  }
  if (value && !written)
    fprintf(out, "%s=%s\n", key, value);

  fclose(out);
  free(content);
  return true;
}
