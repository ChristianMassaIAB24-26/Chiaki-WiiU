// See update.h. Three steps: ask GitHub which releases there are, download the .wuhb to memory and then next to the
// running one, checking it against the SHA-256 GitHub publishes, and swap the two files.
#include "app.h"
#include "https.h"
#include "update.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chiaki/stoppipe.h>
#include <chiaki/thread.h>
#include <mbedtls/sha256.h>

#define RELEASES_URL "https://api.github.com/repos/" UPDATE_REPO "/releases?per_page=10"
#define DOWNLOADS_URL "https://github.com/" UPDATE_REPO "/releases/download/"
#define LIST_MAX (1024 * 1024)
#define FILE_MIN (64 * 1024)
#define FILE_MAX (32 * 1024 * 1024)
#define LEAVE_MS 3000

static volatile UpdateState state;
static UpdateState doing;             // what the thread was started for
static bool running;                  // there is a thread to join
static volatile bool ended;           // and it has nothing left to do
static volatile bool canceled;
static ChiakiThread thread;
static ChiakiStopPipe stop;
static Release found;
static volatile uint32_t done, total;
static char program[300];             // the file to replace
static char version[40], error[320], raw[320];

// ---- what GitHub answers (JSON) ---------------------------------------------------------------------

typedef struct { const char *p, *end; bool bad; int depth; } Json;

static char peek(Json *j)
{
  while (j->p < j->end && strchr(" \t\r\n", *j->p) && *j->p)
    j->p++;
  if (j->p >= j->end || !*j->p)
    j->bad = true;
  return j->bad ? '\0' : *j->p;
}

// Without room for all of it (out may be NULL), out is left empty: half an address is of no use.
static void json_string(Json *j, char *out, size_t size)
{
  size_t n = 0;
  if (peek(j) != '"') {
    j->bad = true;
    return;
  }
  for (j->p++; j->p < j->end && *j->p != '"'; j->p++) {
    char c = *j->p;
    if (c == '\\') {
      if (++j->p >= j->end)
        break;
      c = *j->p == 'n' || *j->p == 'r' || *j->p == 't' ? ' ' : *j->p == 'u' ? '?' : *j->p;  // nothing that is used has any
    }
    if (n < size)
      out[n] = c;
    n++;
  }
  if (j->p >= j->end) {
    j->bad = true;
    n = size;
  } else {
    j->p++;
  }
  if (size)
    out[n < size ? n : 0] = '\0';
}

// for (bool first = true; json_next(j, '[', &first);) <read one element>: goes through a list, or an object with '{'
static bool json_next(Json *j, char open, bool *first)
{
  char close = open == '[' ? ']' : '}';
  char c = peek(j);
  if (*first) {
    *first = false;
    if (c != open) {
      j->bad = true;
      return false;
    }
    j->p++;
    c = peek(j);
    if (c != close)
      return !j->bad;
  } else if (c == ',') {
    j->p++;
    return true;
  } else if (c != close) {
    j->bad = true;
    return false;
  }
  j->p++;
  return false;
}

static void json_key(Json *j, char *key, size_t size)
{
  json_string(j, key, size);
  if (peek(j) != ':')
    j->bad = true;
  else
    j->p++;
}

static void json_skip(Json *j)
{
  char c = peek(j);
  if (c == '"') {
    json_string(j, NULL, 0);
  } else if (c == '[' || c == '{') {
    if (++j->depth > 32)
      j->bad = true;
    for (bool first = true; !j->bad && json_next(j, c, &first);) {
      if (c == '{')
        json_key(j, NULL, 0);
      json_skip(j);
    }
    j->depth--;
  } else {  // a number, true, false, null
    const char *from = j->p;
    while (j->p < j->end && *j->p && !strchr(",]} \t\r\n", *j->p))
      j->p++;
    if (j->p == from)
      j->bad = true;
  }
}

static bool parse_sha256(const char *s, uint8_t out[32])
{
  if (strncmp(s, "sha256:", 7) != 0 || strlen(s) != 7 + 64)
    return false;
  for (int i = 0; i < 64; i++) {
    char c = s[7 + i];
    int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (v < 0)
      return false;
    out[i / 2] = (uint8_t) (i % 2 ? out[i / 2] | v : v << 4);
  }
  return true;
}

bool update_parse_version(const char *s, int out[3])
{
  if (*s == 'v' || *s == 'V')
    s++;
  for (int i = 0; i < 3; i++) {
    int n = 0, digits = 0;
    for (; *s >= '0' && *s <= '9' && digits < 4; s++, digits++)
      n = n * 10 + (*s - '0');
    if (!digits || *s != (i < 2 ? '.' : '\0'))
      return false;
    s++;
    out[i] = n;
  }
  return true;
}

static int compare(const int a[3], const int b[3])
{
  for (int i = 0; i < 3; i++) {
    if (a[i] != b[i])
      return a[i] > b[i] ? 1 : -1;
  }
  return 0;
}

static bool json_asset(Json *j, Release *r)
{
  char key[32], name[64] = "", digest[80] = "", number[16];
  r->url[0] = '\0';
  r->size = 0;
  for (bool first = true; json_next(j, '{', &first);) {
    json_key(j, key, sizeof(key));
    char c = peek(j);
    if (!strcmp(key, "name") && c == '"')
      json_string(j, name, sizeof(name));
    else if (!strcmp(key, "digest") && c == '"')
      json_string(j, digest, sizeof(digest));
    else if (!strcmp(key, "browser_download_url") && c == '"')
      json_string(j, r->url, sizeof(r->url));
    else {
      const char *from = j->p;
      json_skip(j);
      if (!strcmp(key, "size") && (size_t) (j->p - from) < sizeof(number)) {
        snprintf(number, sizeof(number), "%.*s", (int) (j->p - from), from);
        r->size = (uint32_t) strtoul(number, NULL, 10);
      }
    }
  }
  return !j->bad && !strcmp(name, UPDATE_FILE) && !strncmp(r->url, DOWNLOADS_URL, sizeof(DOWNLOADS_URL) - 1)
         && r->size >= FILE_MIN && r->size <= FILE_MAX && parse_sha256(digest, r->sha256);
}

bool update_parse(const char *json, size_t size, Release *newest)
{
  Json j = { .p = json, .end = json + size };
  bool any = false;
  for (bool first = true; json_next(&j, '[', &first);) {
    char key[32], tag[32] = "";
    bool has_file = false, draft = false;
    Release file, r;
    memset(&r, 0, sizeof(r));
    for (bool f = true; json_next(&j, '{', &f);) {
      json_key(&j, key, sizeof(key));
      char c = peek(&j);
      if (!strcmp(key, "tag_name") && c == '"') {
        json_string(&j, tag, sizeof(tag));
      } else if (!strcmp(key, "assets") && c == '[') {
        for (bool a = true; json_next(&j, '[', &a);) {
          memset(&file, 0, sizeof(file));
          if (json_asset(&j, &file)) {
            r = file;
            has_file = true;
          }
        }
      } else {
        if (!strcmp(key, "draft"))
          draft = c == 't';
        json_skip(&j);
      }
    }
    if (!j.bad && has_file && !draft && update_parse_version(tag, r.version)
        && (!any || compare(r.version, newest->version) > 0)) {
      *newest = r;
      any = true;
    }
  }
  return !j.bad && any;
}

// ---- in its own thread ---------------------------------------------------------------------

static void fail(const char *text, const char *why)
{
  snprintf(error, sizeof(error), "%s", text);
  snprintf(raw, sizeof(raw), "%s", why);
  app_log("update: %s | %s", text, why);
  state = UPDATE_FAILED;
}

static bool get(const char *url, size_t max, uint8_t **body, size_t *size)
{
  HttpsOptions o = { .stop = &stop, .max = max, .done = &done, .total = &total };
  int status;
  char why[160];
  switch (https_get(url, &o, body, size, &status, why, sizeof(why))) {
    case HTTPS_OK:
      return true;
    case HTTPS_CANCELED:
      break;
    case HTTPS_NO_NETWORK:
      fail("No se pudo hablar con GitHub. Comprueba que la Wii U tiene conexión a Internet y vuelve a intentarlo.", why);
      break;
    case HTTPS_CLOCK:
      fail("La fecha de esta Wii U no es correcta, y sin ella no se puede comprobar que quien responde es GitHub. Corrígela en "
           "Configuración de la consola y vuelve a intentarlo.", why);
      break;
    case HTTPS_NOT_TRUSTED:
      fail("Quien ha respondido no es GitHub. Puede pasar en redes que piden iniciar sesión o que revisan el tráfico. No se ha "
           "descargado nada.", why);
      break;
    case HTTPS_REFUSED:
      fail(status == 403 || status == 429 ? "GitHub ha recibido demasiadas consultas desde tu red. Vuelve a intentarlo dentro de una hora."
                                          : "GitHub no ha dado el archivo. Vuelve a intentarlo más tarde.", why);
      break;
    default:
      fail("GitHub ha respondido algo inesperado. Vuelve a intentarlo más tarde.", why);
      break;
  }
  return false;
}

static void *check_main(void *arg)
{
  (void) arg;
  wiiu_background_thread();
  uint8_t *list;
  size_t size;
  if (get(RELEASES_URL, LIST_MAX, &list, &size)) {
    int mine[3] = { 0, 0, 0 };
    bool any = update_parse((const char *) list, size, &found);
    update_parse_version(APP_VERSION, mine);
    if (!any) {
      fail("No se ha encontrado ninguna versión para descargar en GitHub.", "no release with " UPDATE_FILE);
    } else {
      snprintf(version, sizeof(version), "%d.%d.%d", found.version[0], found.version[1], found.version[2]);
      app_log("update: this is %s, the newest is %s (%u bytes)", APP_VERSION, version, (unsigned) found.size);
      state = compare(found.version, mine) > 0 ? UPDATE_FOUND : UPDATE_NOTHING;
    }
    free(list);
  }
  __sync_synchronize();
  ended = true;
  return NULL;
}

static void beside(char *out, size_t size, const char *suffix)
{
  snprintf(out, size, "%s%s", program, suffix);
}

static bool is_good(const uint8_t *data, size_t size)
{
  uint8_t sum[32];
  return size == found.size && !memcmp(data, "WUHB", 4) && mbedtls_sha256_ret(data, size, sum, 0) == 0
         && !memcmp(sum, found.sha256, sizeof(sum));
}

// Writes the file and reads it again: what counts is what is on the card.
static bool save(const char *path, const uint8_t *data, size_t size, uint8_t *again)
{
  enum { PIECE = 128 * 1024 };
  FILE *f = fopen(path, "wb");
  if (!f)
    return false;
  bool ok = true;
  for (size_t at = 0; ok && !canceled && at < size; at += PIECE) {
    size_t n = size - at < PIECE ? size - at : PIECE;
    ok = fwrite(data + at, 1, n, f) == n;
  }
  if (fclose(f) != 0 || !ok || canceled)
    return false;
  f = fopen(path, "rb");
  if (!f)
    return false;
  size_t n = fread(again, 1, size, f);
  fclose(f);
  return n == size && is_good(again, size);
}

static void *download_main(void *arg)
{
  (void) arg;
  wiiu_background_thread();
  uint8_t *data;
  size_t size;
  if (get(found.url, found.size, &data, &size)) {
    char path[320];
    beside(path, sizeof(path), ".new");
    uint8_t *again = malloc(found.size);
    if (!is_good(data, size)) {
      fail("El archivo descargado no es el que publicó GitHub. No se ha cambiado nada: vuelve a intentarlo.", "wrong size or SHA-256");
    } else if (!again || !save(path, data, size, again)) {
      remove(path);
      if (!canceled)
        fail("No se pudo guardar el archivo nuevo en la tarjeta SD. Comprueba que tiene espacio y que no está protegida.", path);
    } else {
      app_log("update: %s is ready", path);
      state = UPDATE_READY;
    }
    free(again);
    free(data);
  }
  __sync_synchronize();
  ended = true;
  return NULL;
}

// ---- from the main thread ---------------------------------------------------------------------

static bool finished(void)
{
  if (running && ended) {
    __sync_synchronize();
    chiaki_thread_join(&thread, NULL);
    chiaki_stop_pipe_fini(&stop);
    running = false;
    if (canceled && state == UPDATE_READY) {  // it finished just before hearing about it
      char path[320];
      beside(path, sizeof(path), ".new");
      remove(path);
    }
  }
  return !running;
}

static bool start(void *(*run)(void *), UpdateState s)
{
  if (!finished())
    return false;
  ended = canceled = false;
  done = total = 0;
  state = doing = s;
  if (chiaki_stop_pipe_init(&stop) != CHIAKI_ERR_SUCCESS) {
    fail("La Wii U no tiene memoria suficiente.", "stop pipe");
    return true;
  }
  if (chiaki_thread_create(&thread, run, NULL) != CHIAKI_ERR_SUCCESS) {
    chiaki_stop_pipe_fini(&stop);
    fail("La Wii U no tiene memoria suficiente.", "thread");
    return true;
  }
  running = true;
  return true;
}

bool update_check(void)
{
  if (!finished())
    return false;
  canceled = false;
  size_t n = aroma_program_path(program, sizeof(program) - 8) ? strlen(program) : 0;
  if (n < 5 || strcasecmp(program + n - 5, ".wuhb") != 0) {
    fail("No se sabe desde qué archivo se ha abierto el programa, así que no se puede cambiar por otro. Solo funciona con el "
         ".wuhb abierto desde el menú de la Wii U, con Aroma al día. Siempre puedes copiar el archivo nuevo a mano.",
         "https://github.com/" UPDATE_REPO "/releases");
    return true;
  }
  return start(check_main, UPDATE_CHECKING);
}

bool update_download(void)
{
  return state == UPDATE_FOUND && start(download_main, UPDATE_DOWNLOADING);
}

void update_cancel(void)
{
  if (!finished()) {
    canceled = true;
    chiaki_stop_pipe_stop(&stop);
  }
}

UpdateState update_state(void)
{
  bool over = finished();
  return canceled ? UPDATE_IDLE : over ? state : doing;
}

int update_percent(void)
{
  uint32_t t = total;
  return doing != UPDATE_DOWNLOADING || !t ? -1 : (int) ((uint64_t) done * 100 / t);
}

const char *update_version(void) { return version; }
const char *update_error(void) { return error; }
const char *update_error_raw(void) { return raw; }

bool update_install(void)
{
  char new[320], old[320];
  beside(new, sizeof(new), ".new");
  beside(old, sizeof(old), ".old");
  if (update_state() != UPDATE_READY)
    return false;
  if (!aroma_release_program()) {
    remove(new);
    fail("Aroma no ha soltado el archivo del programa. No se ha cambiado nada: puedes copiar el nuevo a mano.", program);
    return false;
  }
  remove(old);  // from another time
  if (rename(program, old) != 0) {
    remove(new);
    fail("No se pudo cambiar el archivo del programa. Sigue estando la versión de antes.", program);
    return false;
  }
  if (rename(new, program) != 0) {
    bool back = rename(old, program) == 0;
    remove(new);
    fail(back ? "No se pudo cambiar el archivo del programa. Sigue estando la versión de antes."
              : "No se pudo cambiar el archivo del programa. La versión de antes está en la tarjeta SD con «.old» al final del nombre: "
                "quítaselo con un ordenador para poder abrirla.", back ? program : old);
    return false;
  }
  if (remove(old) != 0)
    app_log("update: %s could not be removed", old);
  app_log("update: %s is now version %s", program, version);
  state = UPDATE_IDLE;
  return true;
}

void update_stop(void)
{
  update_cancel();
  for (int ms = 0; ms < LEAVE_MS && !finished(); ms += 20)  // looking up a name cannot be stopped: then it is left behind
    usleep(20000);
}
