// Logging for first-run diagnostics.
//
//   level 0  OSReport only (visible with a debugger / UDP log tools that hook it)
//   level 1  + sd:/wiiu/apps/chiaki/chiaki.log + UDP datagrams to port 4405 of debug_host, if it is set
//   level 2  + Chiaki's VERBOSE messages (packet hex dumps; may contain session secrets, see README)
//
// Whoever logs only copies the line to memory; a low priority thread writes it. In 0.7 each line was written to the
// card and broadcast on the network by the thread that receives the video: on a real console that took 5 to 9 ms a
// line when packets were being lost, more than 20 lines per lost frame, and the delay lost even more packets.
//
// stdout/stderr are redirected here, so every printf/fprintf in the app ends up in the log.
// UDP lines can be read with `udplogserver` (devkitPro tools) or tools/logserver.py.
#include "app.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <coreinit/context.h>
#include <coreinit/core.h>
#include <coreinit/debug.h>
#include <coreinit/exception.h>
#include <coreinit/fastmutex.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <sys/iosupport.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

AppStats g_stats;

static OSFastMutex log_mutex;
static bool mutex_ready;
static int level;
static FILE *log_file;
static int udp_fd = -1;
static struct sockaddr_in udp_addr;
static OSTime t0;

// stdout/stderr arrive in arbitrary pieces: collect them into lines
static char line_buf[768];
static size_t line_len;

// Two buffers: lines are added to one while the thread writes the other.
#define BUFFER_SIZE (48 * 1024)
#define WRITE_EVERY_MS 250
static char buffers[2][BUFFER_SIZE + 1];
static size_t buffer_len;
static int buffer_cur;
static unsigned lines_lost;      // did not fit
static OSThread writer;
static uint8_t writer_stack[64 * 1024] __attribute__((aligned(16)));
static volatile bool writer_on;

// Chiaki repeats itself when the network is bad: enough to understand what happens is enough.
#define CHIAKI_LINES_PER_SECOND 25
static int chiaki_second, chiaki_lines, chiaki_skipped;

static void emit_line(const char *text, size_t len)
{
  char out[900];
  OSTime ms = OSTicksToMilliseconds(OSGetTime() - t0);
  int n = snprintf(out, sizeof(out) - 1, "[%4u.%03u] %.*s", (unsigned) (ms / 1000), (unsigned) (ms % 1000), (int) len, text);
  if (n < 0)
    return;
  if ((size_t) n > sizeof(out) - 2)
    n = (int) sizeof(out) - 2;
  out[n] = '\n';
  out[n + 1] = '\0';

  size_t total = (size_t) n + 1;
  if (buffer_len + total + 1 > BUFFER_SIZE) {
    lines_lost++;
    return;
  }
  memcpy(buffers[buffer_cur] + buffer_len, out, total + 1);  // with its end, replaced by the next line
  buffer_len += total;
}

static void lock(void)
{
  if (mutex_ready)
    OSFastMutex_Lock(&log_mutex);
}

static void unlock(void)
{
  if (mutex_ready)
    OSFastMutex_Unlock(&log_mutex);
}

// Everything slow happens here, never with the lock held.
static void write_out(void)
{
  lock();
  char *text = buffers[buffer_cur];
  size_t len = buffer_len;
  unsigned lost = lines_lost;
  buffer_cur ^= 1;
  buffer_len = 0;
  lines_lost = 0;
  FILE *file = level > 0 ? log_file : NULL;
  int fd = level > 0 ? udp_fd : -1;
  unlock();

  if (len && file) {
    fwrite(text, 1, len, file);
    if (lost)
      fprintf(file, "(%u lines did not fit in memory)\n", lost);
    fflush(file);
  }
  for (size_t at = 0; at < len;) {  // the rest goes line by line
    char *end = memchr(text + at, '\n', len - at);
    size_t n = end ? (size_t) (end - text) + 1 - at : len - at;
    if (fd >= 0)
      sendto(fd, text + at, n, 0, (struct sockaddr *) &udp_addr, sizeof(udp_addr));
    char keep = text[at + n];
    text[at + n] = '\0';
    OSReport("%s", text + at);
    text[at + n] = keep;
    at += n;
  }
}

static int writer_main(int argc, const char **argv)
{
  (void) argc;
  (void) argv;
  while (writer_on) {
    OSSleepTicks(OSMillisecondsToTicks(WRITE_EVERY_MS));
    write_out();
  }
  return 0;
}

static void feed(const char *p, size_t len)
{
  for (size_t i = 0; i < len; i++) {
    char c = p[i];
    if (c == '\r')
      continue;
    if (c == '\n' || line_len >= sizeof(line_buf) - 1) {
      emit_line(line_buf, line_len);
      line_len = 0;
      if (c == '\n')
        continue;
    }
    line_buf[line_len++] = c;
  }
}

static ssize_t log_write(struct _reent *r, void *fd, const char *ptr, size_t len)
{
  (void) r;
  (void) fd;
  lock();
  feed(ptr, len);
  unlock();
  return (ssize_t) len;
}

static const devoptab_t dotab_stdout = {
  .name = "stdout_log",
  .write_r = log_write,
};

void log_early_init(void)
{
  OSFastMutex_Init(&log_mutex, "log");
  mutex_ready = true;
  t0 = OSGetTime();

  devoptab_list[STD_OUT] = &dotab_stdout;
  devoptab_list[STD_ERR] = &dotab_stdout;
  setvbuf(stdout, NULL, _IONBF, 0);
  setvbuf(stderr, NULL, _IONBF, 0);

  writer_on = true;
  if (OSCreateThread(&writer, (OSThreadEntryPointFn) writer_main, 0, NULL, writer_stack + sizeof(writer_stack), sizeof(writer_stack), 24,
                     OS_THREAD_ATTRIB_AFFINITY_ANY)) {
    OSSetThreadName(&writer, "Log");
    OSResumeThread(&writer);
  } else {
    writer_on = false;
  }
}

void app_log(const char *fmt, ...)
{
  char buf[700];
  va_list args;
  va_start(args, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);
  if (n < 0)
    return;
  if ((size_t) n >= sizeof(buf))
    n = (int) sizeof(buf) - 1;

  lock();
  // finish any partial stdout line first so lines never interleave
  if (line_len) {
    emit_line(line_buf, line_len);
    line_len = 0;
  }
  emit_line(buf, (size_t) n);
  unlock();
}

void log_configure(int lvl, const char *udp_host)
{
  bool changed = lvl != level || !log_file;
  level = lvl;
  if (lvl <= 0)
    return;

  lock();
  if (!log_file) {
    log_file = fopen(LOG_FILE_PATH, "w");
  }

  // Only to a given computer: a broadcast takes the Wi-Fi as long as several packets of video.
  if (udp_fd < 0 && udp_host && udp_host[0]) {
    memset(&udp_addr, 0, sizeof(udp_addr));
    udp_addr.sin_family = AF_INET;
    udp_addr.sin_port = htons(LOG_UDP_PORT);
    if (inet_aton(udp_host, &udp_addr.sin_addr))
      udp_fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  }
  unlock();

  if (!changed)  // this is called after changing any of the options
    return;
  app_log("Chiaki Wii U " APP_VERSION ", log level %d: file=%s udp=%s", lvl, log_file ? "ok" : "FAILED to open",
          udp_fd >= 0 ? udp_host : "no");
}

int log_level(void)
{
  return level;
}

void log_fini(void)
{
  if (writer_on) {
    writer_on = false;
    OSJoinThread(&writer, NULL);
  }
  write_out();
  lock();
  if (line_len) {
    emit_line(line_buf, line_len);
    line_len = 0;
  }
  if (log_file) {
    fclose(log_file);
    log_file = NULL;
  }
  if (udp_fd >= 0) {
    close(udp_fd);
    udp_fd = -1;
  }
  unlock();
}

static char last_problem[160];

void log_clear_problem(void)
{
  lock();
  last_problem[0] = '\0';
  unlock();
}

void log_get_problem(char *out, size_t size)
{
  lock();
  snprintf(out, size, "%s", last_problem);
  unlock();
}

void log_chiaki_cb(ChiakiLogLevel lvl, const char *msg, void *user)
{
  (void) user;
  if (lvl == CHIAKI_LOG_ERROR) {  // the first one is the cause, what follows are its consequences
    lock();
    if (!last_problem[0])
      snprintf(last_problem, sizeof(last_problem), "%.*s", (int) strcspn(msg, "\n"), msg);
    unlock();
  }
  char tag = '?';
  switch (lvl) {
    case CHIAKI_LOG_DEBUG:   tag = 'D'; break;
    case CHIAKI_LOG_INFO:    tag = 'I'; break;
    case CHIAKI_LOG_WARNING: tag = 'W'; break;
    case CHIAKI_LOG_ERROR:   tag = 'E'; break;
    case CHIAKI_LOG_VERBOSE: tag = 'V'; break;
    default: break;
  }
  int second = (int) OSTicksToSeconds(OSGetTime() - t0), skipped = 0;
  bool show = true;
  if (level < 2) {
    lock();
    if (second != chiaki_second) {
      chiaki_second = second;
      skipped = chiaki_skipped;
      chiaki_lines = chiaki_skipped = 0;
    }
    show = ++chiaki_lines <= CHIAKI_LINES_PER_SECOND;
    chiaki_skipped += !show;
    unlock();
  }
  if (skipped)
    app_log("chiaki: (%d more lines in that second)", skipped);
  if (show)
    app_log("chiaki %c: %s", tag, msg);
}

// ---- crash dump ----------------------------------------------------------------
// Runs in exception context: only OSReport and UDP are used (no file I/O, no locks).
static void crash_emit(const char *text)
{
  OSReport("%s\n", text);
  if (udp_fd >= 0) {
    char out[200];
    int n = snprintf(out, sizeof(out), "%s\n", text);
    if (n > 0)
      sendto(udp_fd, out, (size_t) n, 0, (struct sockaddr *) &udp_addr, sizeof(udp_addr));
  }
}

static BOOL crash_handler(OSContext *ctx, const char *kind)
{
  char buf[200];
  OSThread *thread = OSGetCurrentThread();
  const char *name = thread ? OSGetThreadName(thread) : NULL;
  snprintf(buf, sizeof(buf), "*** CRASH: %s in thread '%s' (core %u)", kind, name ? name : "?", (unsigned) OSGetCoreId());
  crash_emit(buf);
  snprintf(buf, sizeof(buf), "*** PC=%08x LR=%08x DAR=%08x SP=%08x", (unsigned) ctx->srr0, (unsigned) ctx->lr, (unsigned) ctx->dar,
           (unsigned) ctx->gpr[1]);
  crash_emit(buf);

  // Walk the stack: [sp] = previous sp, [prev_sp + 4] = saved LR.
  uint32_t sp = ctx->gpr[1];
  for (int depth = 0; depth < 14; depth++) {
    if (sp < 0x10000000u || sp >= 0xD0000000u || (sp & 3))
      break;
    uint32_t prev = *(uint32_t *) sp;
    if (prev <= sp || prev - sp > 0x100000u || prev >= 0xD0000000u || (prev & 3))
      break;
    uint32_t ret = *(uint32_t *) (prev + 4);
    snprintf(buf, sizeof(buf), "*** bt%-2d %08x", depth, (unsigned) ret);
    crash_emit(buf);
    sp = prev;
  }
  crash_emit("*** symbolize with: powerpc-eabi-addr2line -f -C -e chiaki.elf <addresses>");
  return FALSE;  // let the system crash handler run as usual
}

static BOOL crash_dsi(OSContext *ctx) { return crash_handler(ctx, "DSI (bad data access)"); }
static BOOL crash_isi(OSContext *ctx) { return crash_handler(ctx, "ISI (bad instruction fetch)"); }
static BOOL crash_prog(OSContext *ctx) { return crash_handler(ctx, "PROGRAM (illegal instruction/trap)"); }

void log_install_crash_handler(void)
{
  OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_DSI, crash_dsi);
  OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_ISI, crash_isi);
  OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_PROGRAM, crash_prog);
}
