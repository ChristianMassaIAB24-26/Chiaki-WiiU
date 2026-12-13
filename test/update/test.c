// The updater against a made-up GitHub (server.py) and, with "real", against the real one.
#include "app.h"
#include "https.h"
#include "update.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <chiaki/stoppipe.h>

extern char fake_program[300];
extern bool fake_release, fake_dns, dns_fails;
extern int test_port;
extern time_t fake_time;
void use_roots(const char *path);

static int checks, bad;
static const char *dir;
#define CHECK(c, what) do { bool ok_ = (c); checks++; bad += !ok_; printf("%s %s\n", ok_ ? "ok  " : "FAIL", what); } while (0)

static const char *file(const char *name) { static char p[4][400]; static int i; i = (i + 1) % 4; snprintf(p[i], 400, "%s/%s", dir, name); return p[i]; }
static void put(const char *name, const char *text) { FILE *f = fopen(file(name), "wb"); fputs(text, f); fclose(f); }
static bool is(const char *name, const char *text)
{
  char buf[64] = "";
  FILE *f = fopen(file(name), "rb");
  if (!f) return text == NULL;
  fread(buf, 1, 63, f);
  fclose(f);
  return text && !strncmp(buf, text, strlen(text));
}
static UpdateState wait_for(int ms) { UpdateState s; while (((s = update_state()) == UPDATE_CHECKING || s == UPDATE_DOWNLOADING) && ms > 0) { usleep(10000); ms -= 10; } return s; }
static void scenario(const char *s)
{
  put("scenario", s);
  put("chiaki.wuhb", "old program");
  remove(file("chiaki.wuhb.new"));
  remove(file("chiaki.wuhb.old"));
}
static UpdateState check_in(const char *s) { scenario(s); update_check(); return wait_for(40000); }
static UpdateState download_in(const char *s) { if (check_in("good") != UPDATE_FOUND) return UPDATE_IDLE; scenario(s); update_download(); return wait_for(40000); }
static bool untouched(void) { return is("chiaki.wuhb", "old program") && is("chiaki.wuhb.new", NULL) && is("chiaki.wuhb.old", NULL); }

static void test_versions(void)
{
  int v[3];
  CHECK(update_parse_version("v0.8.1", v) && v[0] == 0 && v[1] == 8 && v[2] == 1, "v0.8.1");
  CHECK(update_parse_version("10.20.300", v) && v[2] == 300, "10.20.300");
  static const char *const no[] = { "", "v", "0.8", "v0.8.1-beta", "v0.8.1 ", "0.8.", "0..1", "x0.8.1", "0.8.1.2", "99999.1.1", "-1.2.3" };
  for (size_t i = 0; i < sizeof(no) / sizeof(no[0]); i++) CHECK(!update_parse_version(no[i], v), no[i]);
}

static void test_json(void)
{
  FILE *f = fopen(file("list.json"), "rb");
  static char json[1 << 20];
  size_t n = fread(json, 1, sizeof(json) - 1, f);
  fclose(f);
  Release r;
  CHECK(update_parse(json, n, &r) && r.version[0] == 9 && r.version[1] == 2 && r.version[2] == 0, "the newest is chosen, whatever the order, skipping drafts, other tags and releases without the file");
  // cut anywhere, and with any byte changed: never reads outside (AddressSanitizer), never takes half a list
  int wrong = 0;
  for (size_t i = 0; i < n; i++) {
    char *copy = malloc(i ? i : 1);
    memcpy(copy, json, i);
    wrong += update_parse(copy, i, &r) && strlen(json) - i > 2;
    free(copy);
  }
  CHECK(!wrong, "cut short anywhere, it is refused");
  srandom(1);
  for (int i = 0; i < 20000; i++) {
    char *copy = malloc(n);
    memcpy(copy, json, n);
    for (int k = 0; k < 1 + i % 4; k++) copy[random() % (long) n] = (char) random();
    update_parse(copy, n, &r);
    free(copy);
  }
  CHECK(true, "20000 damaged lists");
  memset(json, '[', sizeof(json));
  CHECK(!update_parse(json, sizeof(json), &r), "a million brackets");
}

static void test_fake(void)
{
  CHECK(check_in("good") == UPDATE_FOUND && !strcmp(update_version(), "9.2.0"), "a new version is found");
  CHECK(check_in("same") == UPDATE_NOTHING, "the same version: nothing to do");
  CHECK(check_in("older") == UPDATE_NOTHING, "only older ones: nothing to do");
  CHECK(check_in("empty") == UPDATE_FAILED, "no releases");
  CHECK(check_in("limit") == UPDATE_FAILED && strstr(update_error(), "demasiadas"), "GitHub's limit of questions");
  CHECK(check_in("chunked") == UPDATE_FOUND, "answer in chunks");
  CHECK(check_in("garbage") == UPDATE_FAILED, "not HTTP");
  CHECK(check_in("huge") == UPDATE_FAILED, "a list that is too large");
  CHECK(check_in("cut") == UPDATE_FAILED, "cut half way");
  CHECK(check_in("wrong_host") == UPDATE_FAILED && strstr(update_error(), "no es GitHub"), "certificate for another name");
  CHECK(check_in("unknown_ca") == UPDATE_FAILED && strstr(update_error(), "no es GitHub"), "certificate nobody vouches for");
  CHECK(check_in("expired") == UPDATE_FAILED && strstr(update_error(), "fecha"), "certificate that has expired");
  CHECK(check_in("tls11") == UPDATE_FAILED, "a server with only old TLS");
  fake_time = 946684800;  // what a Wii U says with its battery dead: 1-1-2000
  CHECK(check_in("good") == UPDATE_FAILED && strstr(update_error(), "fecha"), "this console's clock is wrong");
  fake_time = 0;
  fake_time = time(NULL) + 12 * 3600;
  CHECK(check_in("good") == UPDATE_FOUND, "some hours of difference are fine");
  fake_time = 0;
  dns_fails = true;
  CHECK(check_in("good") == UPDATE_FAILED && strstr(update_error(), "Internet"), "no Internet");
  dns_fails = false;
  int port = test_port;
  test_port = 1;
  CHECK(check_in("good") == UPDATE_FAILED && strstr(update_error(), "Internet"), "nobody answers");
  test_port = port;
  CHECK(update_percent() == -1, "no percentage while there is nothing to download");

  CHECK(download_in("good") == UPDATE_READY, "downloaded");
  CHECK(is("chiaki.wuhb", "old program") && is("chiaki.wuhb.new", "WUHB new program"), "the running program is still there, the new one next to it");
  CHECK(update_percent() == 100, "100 %");
  CHECK(update_install() && is("chiaki.wuhb", "WUHB new program") && is("chiaki.wuhb.new", NULL) && is("chiaki.wuhb.old", NULL), "installed, nothing left over");
  CHECK(!update_install(), "only once");
  static const char *const broken[] = { "bad_hash", "cut", "other_site", "other_repo", "plain_http", "loop", "longer", "404" };
  for (size_t i = 0; i < sizeof(broken) / sizeof(broken[0]); i++) {
    UpdateState s = download_in(broken[i]);
    char t[200];
    snprintf(t, sizeof(t), "%s: refused and nothing changed (%s)", broken[i], update_error_raw());
    CHECK(s == UPDATE_FAILED && untouched() && !update_install(), t);
  }

  CHECK(download_in("good") == UPDATE_READY, "downloaded again");
  fake_release = false;
  CHECK(!update_install() && untouched(), "Aroma does not let go of the file: nothing changes");
  fake_release = true;
  download_in("good");
  put("chiaki.wuhb.old", "from another time");
  CHECK(update_install() && is("chiaki.wuhb", "WUHB new program"), "with an .old from another time");
  download_in("good");
  remove(file("chiaki.wuhb.new"));
  CHECK(!update_install() && untouched(), "the new file disappears: the previous one comes back");
  CHECK(download_in("good") == UPDATE_READY, "downloaded once more");
  remove(file("chiaki.wuhb"));
  CHECK(!update_install() && update_state() == UPDATE_FAILED, "the program is not where it was");

  check_in("good");
  scenario("good");
  chmod(dir, 0555);
  update_download();
  CHECK(wait_for(20000) == UPDATE_FAILED && strstr(update_error(), "tarjeta"), "the card is protected");
  chmod(dir, 0755);

  check_in("good");
  scenario("slow");
  update_download();
  for (int i = 0; i < 300 && update_percent() < 20; i++) usleep(10000);
  int half = update_percent();
  update_cancel();
  CHECK(half >= 20 && half < 100 && update_state() == UPDATE_IDLE, "cancelled half way");
  for (int i = 0; i < 100 && !update_check(); i++) usleep(10000);
  put("scenario", "good");
  CHECK(wait_for(20000) == UPDATE_FOUND && untouched(), "and can be started again");
  scenario("silent");
  update_check();
  usleep(300000);
  CHECK(update_state() == UPDATE_CHECKING, "a server that says nothing: waiting");
  time_t t = time(NULL);
  update_stop();
  CHECK(time(NULL) - t <= 1, "and leaving the app does not wait for it");

  strcpy(fake_program, "");
  CHECK(update_check() && update_state() == UPDATE_FAILED, "opened from nobody knows where");
  strcpy(fake_program, "/vol/external01/wiiu/apps/chiaki/chiaki.rpx");
  CHECK(update_check() && update_state() == UPDATE_FAILED, "an .rpx is not replaced by a .wuhb");
}

static void test_real(void)
{
  fake_dns = false;
  UpdateState s = check_in("real");
  printf("     GitHub: newest %s; this is %s; %s\n", update_version(), APP_VERSION, s == UPDATE_FAILED ? update_error_raw() : "ok");
  CHECK(s == UPDATE_FOUND, "the real GitHub answers");
  scenario("real");
  update_download();
  s = wait_for(120000);
  CHECK(s == UPDATE_READY, s == UPDATE_FAILED ? update_error_raw() : "the published .wuhb is downloaded and is the one GitHub says");
  CHECK(update_install() && is("chiaki.wuhb", "WUHB"), "and installed");
}

int main(int argc, char **argv)
{
  if (argc < 4) return 2;
  dir = argv[1];
  use_roots(argv[2]);
  test_port = atoi(argv[3]);
  snprintf(fake_program, sizeof(fake_program), "%s/chiaki.wuhb", dir);
  if (argc > 4) test_real();
  else { test_versions(); test_json(); test_fake(); }
  printf("%d checks, %d failed\n", checks, bad);
  return bad != 0;
}
