// What update.c and https.c get from the rest of the app, replaced for the tests.
#include "app.h"
#include "https.h"

#include <netdb.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include <mbedtls/entropy_poll.h>

char fake_program[300];
bool fake_release = true;
static unsigned char *roots;
static size_t roots_len;

void app_log(const char *fmt, ...)
{
  if (!getenv("VERBOSE")) return;
  va_list a;
  va_start(a, fmt); printf("    . "); vprintf(fmt, a); printf("\n"); va_end(a);
}
const char *chiaki_error_string(ChiakiErrorCode e) { static char t[16]; snprintf(t, sizeof(t), "error %d", (int) e); return t; }
void wiiu_background_thread(void) {}
bool aroma_program_path(char *out, size_t n) { snprintf(out, n, "%s", fake_program); return fake_program[0] != '\0'; }
bool aroma_release_program(void) { return fake_release; }

int mbedtls_hardware_poll(void *data, unsigned char *out, size_t len, size_t *olen)
{
  (void) data;
  arc4random_buf(out, len);
  *olen = len;
  return 0;
}

void use_roots(const char *path)
{
  FILE *f = fopen(path, "rb");
  free(roots);
  roots = calloc(1, 1 << 20);
  roots_len = f ? fread(roots, 1, (1 << 20) - 1, f) + 1 : 1;
  if (f) fclose(f);
}
const unsigned char *test_roots(void) { return roots; }
size_t ca_roots_size(void) { return roots_len; }

// every name is this computer, unless told otherwise
bool fake_dns = true, dns_fails;
#undef getaddrinfo
int test_getaddrinfo(const char *host, const char *service, const struct addrinfo *hints, struct addrinfo **res)
{
  return dns_fails ? EAI_NONAME : getaddrinfo(fake_dns ? "127.0.0.1" : host, service, hints, res);
}
int test_port = 443;
time_t fake_time;
#undef time
time_t test_time(time_t *t) { (void) t; return fake_time ? fake_time : time(NULL); }
