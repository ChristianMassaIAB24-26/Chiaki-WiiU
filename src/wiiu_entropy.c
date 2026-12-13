// Random numbers for mbedTLS on the Wii U (MBEDTLS_ENTROPY_HARDWARE_ALT).
//
// Without this mbedTLS has no entropy source at all, every request for random bytes fails and nothing can be
// paired. wut offers no system generator, so the pool is fed with the timing jitter of the scheduler and of
// memory accesses, plus the clock. Enough for playing at home; it is not a certified generator.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <coreinit/mutex.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>

#include <mbedtls/entropy.h>
#include <mbedtls/entropy_poll.h>
#include <mbedtls/sha512.h>

#define FIRST_SAMPLES 256
#define MORE_SAMPLES 8

static uint8_t pool[64];
static volatile uint32_t walk[4096];
static uint32_t counter;
static int seeded;
static OSMutex mutex;
static int mutex_ready;

static int stir(int samples, int sleep)
{
  struct {
    uint8_t pool[64];
    uint32_t tick[FIRST_SAMPLES];
    OSTime wall, uptime;
    uint32_t counter;
    const void *thread, *stack;
  } in;
  memset(&in, 0, sizeof(in));
  memcpy(in.pool, pool, sizeof(pool));
  uint32_t at = (uint32_t) OSGetTick();
  for (int i = 0; i < samples; i++) {
    if (sleep)
      OSSleepTicks(OSMicrosecondsToTicks(50 + (at & 63)));
    for (int k = 0; k < 32; k++) {
      at = at * 1664525u + 1013904223u + walk[(at >> 8) & 4095];
      walk[(at >> 16) & 4095] ^= at;
    }
    in.tick[i] = (uint32_t) OSGetTick() ^ at;
    at ^= in.tick[i];
  }
  in.wall = OSGetTime();
  in.uptime = OSGetSystemTime();
  in.counter = ++counter;
  in.thread = OSGetCurrentThread();
  in.stack = &in;
  return mbedtls_sha512_ret((const unsigned char *) &in, sizeof(in), pool, 0);
}

// Called once from the main thread before any other thread asks for random bytes.
void chiaki_wiiu_entropy_init(void)
{
  if (!mutex_ready) {
    OSInitMutex(&mutex);
    mutex_ready = 1;
  }
}

int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len, size_t *olen)
{
  (void) data;
  *olen = 0;
  chiaki_wiiu_entropy_init();
  OSLockMutex(&mutex);
  int err = 0;
  if (!seeded) {
    err = stir(FIRST_SAMPLES, 1);
    seeded = err == 0;
  }
  while (!err && *olen < len) {
    err = stir(MORE_SAMPLES, 0);
    if (err)
      break;
    // hand out a hash of the pool, never the pool itself
    uint8_t out[64], in[65];
    memcpy(in, pool, 64);
    in[64] = 0x5a;
    err = mbedtls_sha512_ret(in, sizeof(in), out, 0);
    size_t n = len - *olen < sizeof(out) ? len - *olen : sizeof(out);
    if (!err) {
      memcpy(output + *olen, out, n);
      *olen += n;
    }
  }
  OSUnlockMutex(&mutex);
  return err ? MBEDTLS_ERR_ENTROPY_SOURCE_FAILED : 0;
}
