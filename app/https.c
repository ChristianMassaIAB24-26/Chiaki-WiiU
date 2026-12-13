// See https.h. TLS 1.2 by mbedTLS, checking the server's certificate; sockets as the rest of the app uses them.
#include "app.h"
#include "https.h"

#include <errno.h>
#include <netdb.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

#include <chiaki/sock.h>

#ifndef HTTPS_PORT
#define HTTPS_PORT 443
#endif
#define CONNECT_MS 10000
#define SILENCE_MS 15000     // without receiving anything
#define REDIRECTIONS 5
#define LINE_MAX_LENGTH 65536
#define HEADERS 200
#define DAY 86400            // how wrong the console's clock may be: it has no time zone, only local time

#define CANCELED (-1)        // not one of mbedTLS's errors

typedef struct {
  const HttpsOptions *o;
  int fd;
  mbedtls_ssl_context ssl;
  mbedtls_ssl_config conf;
  mbedtls_x509_crt roots;
  mbedtls_entropy_context entropy;
  mbedtls_ctr_drbg_context random;
  uint8_t buf[4096];
  size_t at, len;
  char host[128];
  char path[2048];           // the address GitHub redirects to is about 900 characters long
  char *why;
  size_t why_size;
} Https;

static bool later(const mbedtls_x509_time *a, const struct tm *b)
{
  int d[6] = { a->year - (b->tm_year + 1900), a->mon - (b->tm_mon + 1), a->day - b->tm_mday,
               a->hour - b->tm_hour, a->min - b->tm_min, a->sec - b->tm_sec };
  for (int i = 0; i < 6; i++) {
    if (d[i])
      return d[i] > 0;
  }
  return false;
}

// mbedTLS is built without dates (Chiaki needs none), so they are checked here, for every certificate of the chain.
static int check_dates(void *user, mbedtls_x509_crt *crt, int depth, uint32_t *flags)
{
  (void) user; (void) depth;
  struct tm yesterday, tomorrow;
  time_t t = time(NULL) - DAY;
  gmtime_r(&t, &yesterday);
  t += 2 * DAY;
  gmtime_r(&t, &tomorrow);
  if (later(&crt->valid_from, &tomorrow))
    *flags |= MBEDTLS_X509_BADCERT_FUTURE;
  if (!later(&crt->valid_to, &yesterday))
    *flags |= MBEDTLS_X509_BADCERT_EXPIRED;
  return 0;
}

static int net_wait(Https *h, bool write)
{
  ChiakiErrorCode err = chiaki_stop_pipe_select_single(h->o->stop, h->fd, write, SILENCE_MS);
  return err == CHIAKI_ERR_SUCCESS ? 0 : err == CHIAKI_ERR_CANCELED ? CANCELED : MBEDTLS_ERR_SSL_TIMEOUT;
}

static bool try_again(void)
{
  return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
}

static int net_send(void *user, const unsigned char *buf, size_t len)
{
  Https *h = user;
  int r = net_wait(h, true);
  if (r)
    return r;
  ssize_t n = send(h->fd, buf, len, 0);
  return n >= 0 ? (int) n : try_again() ? MBEDTLS_ERR_SSL_WANT_WRITE : MBEDTLS_ERR_NET_SEND_FAILED;
}

static int net_recv(void *user, unsigned char *buf, size_t len)
{
  Https *h = user;
  int r = net_wait(h, false);
  if (r)
    return r;
  ssize_t n = recv(h->fd, buf, len, 0);
  return n >= 0 ? (int) n : try_again() ? MBEDTLS_ERR_SSL_WANT_READ : MBEDTLS_ERR_NET_RECV_FAILED;
}

static bool our_server(const char *host)
{
  static const char OTHERS[] = ".githubusercontent.com";
  size_t n = strlen(host), m = sizeof(OTHERS) - 1;
  return !strcmp(host, "github.com") || !strcmp(host, "api.github.com") || (n > m && !strcmp(host + n - m, OTHERS));
}

// Only https://<one of GitHub's servers>/<anything printable>
static bool split_url(Https *h, const char *url)
{
  if (strncmp(url, "https://", 8) != 0)
    return false;
  url += 8;
  size_t n = strcspn(url, "/");
  if (!n || n >= sizeof(h->host) || url[n] != '/' || strlen(url + n) >= sizeof(h->path))
    return false;
  for (const char *c = url; *c; c++) {
    if (*c <= ' ' || *c > '~')
      return false;
  }
  memcpy(h->host, url, n);
  h->host[n] = '\0';
  strcpy(h->path, url + n);
  return our_server(h->host);
}

static HttpsResult failed(Https *h, int err, const char *doing)
{
  if (err == CANCELED)
    return HTTPS_CANCELED;
  snprintf(h->why, h->why_size, "%s: %s (-0x%04x)", h->host, doing, (unsigned) -err);
  if (err == MBEDTLS_ERR_SSL_TIMEOUT || err == MBEDTLS_ERR_NET_RECV_FAILED || err == MBEDTLS_ERR_NET_SEND_FAILED
      || err == MBEDTLS_ERR_SSL_CONN_EOF)
    return HTTPS_NO_NETWORK;
  return HTTPS_BROKEN;
}

static HttpsResult open_connection(Https *h)
{
  struct addrinfo hints, *res = NULL;
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  int r = getaddrinfo(h->host, NULL, &hints, &res);
  if (r != 0 || !res) {
    snprintf(h->why, h->why_size, "%s: name not found (%d)", h->host, r);
    return HTTPS_NO_NETWORK;
  }
  struct sockaddr_in to;
  memset(&to, 0, sizeof(to));
  to.sin_family = AF_INET;
  to.sin_addr = ((const struct sockaddr_in *) res->ai_addr)->sin_addr;
  to.sin_port = htons(HTTPS_PORT);
  freeaddrinfo(res);

  h->fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (h->fd < 0) {
    snprintf(h->why, h->why_size, "no socket (%d)", errno);
    return HTTPS_NO_NETWORK;
  }
  chiaki_socket_set_nonblock(h->fd, true);
  ChiakiErrorCode err = chiaki_stop_pipe_connect(h->o->stop, h->fd, (struct sockaddr *) &to, sizeof(to), CONNECT_MS);
  if (err != CHIAKI_ERR_SUCCESS) {
    snprintf(h->why, h->why_size, "%s: cannot connect: %s", h->host, chiaki_error_string(err));
    return err == CHIAKI_ERR_CANCELED ? HTTPS_CANCELED : HTTPS_NO_NETWORK;
  }

  mbedtls_ssl_init(&h->ssl);
  if ((r = mbedtls_ssl_setup(&h->ssl, &h->conf)) != 0 || (r = mbedtls_ssl_set_hostname(&h->ssl, h->host)) != 0)
    return failed(h, r, "cannot prepare TLS");
  mbedtls_ssl_set_bio(&h->ssl, h, net_send, net_recv, NULL);
  do
    r = mbedtls_ssl_handshake(&h->ssl);
  while (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE);
  if (r == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) {
    uint32_t flags = mbedtls_ssl_get_verify_result(&h->ssl);
    time_t t = time(NULL);
    struct tm now;
    gmtime_r(&t, &now);
    snprintf(h->why, h->why_size, "%s: certificate not valid (0x%x) on %04d-%02d-%02d", h->host, (unsigned) flags,
             now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);
    return flags & ~(uint32_t) (MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE) ? HTTPS_NOT_TRUSTED : HTTPS_CLOCK;
  }
  if (r != 0)
    return failed(h, r, "TLS handshake");
  app_log("https: %s, %s, %s", h->host, mbedtls_ssl_get_version(&h->ssl), mbedtls_ssl_get_ciphersuite(&h->ssl));
  h->at = h->len = 0;
  return HTTPS_OK;
}

static void close_connection(Https *h)
{
  mbedtls_ssl_free(&h->ssl);
  mbedtls_ssl_init(&h->ssl);
  if (h->fd >= 0)
    close(h->fd);
  h->fd = -1;
}

static int ssl_read(Https *h, uint8_t *buf, size_t len)
{
  int r;
  do
    r = mbedtls_ssl_read(&h->ssl, buf, len);
  while (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE);
  return r == 0 || r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY ? MBEDTLS_ERR_SSL_CONN_EOF : r;  // nothing is read past its end
}

// What does not fit in `line` is dropped: some of GitHub's headers take thousands of characters, none of those matter.
static int read_line(Https *h, char *line, size_t size)
{
  size_t n = 0, seen = 0;
  for (;;) {
    if (h->at == h->len) {
      int r = ssl_read(h, h->buf, sizeof(h->buf));
      if (r < 0)
        return r;
      h->at = 0;
      h->len = (size_t) r;
    }
    char c = (char) h->buf[h->at++];
    if (c == '\n')
      break;
    if (++seen > LINE_MAX_LENGTH)
      return MBEDTLS_ERR_SSL_BUFFER_TOO_SMALL;
    if (n + 1 < size)
      line[n++] = c;
  }
  while (n && line[n - 1] == '\r')
    n--;
  line[n] = '\0';
  return 0;
}

static int read_exactly(Https *h, uint8_t *out, size_t n)
{
  while (n) {
    int r = (int) (h->len - h->at);
    if (r) {
      if ((size_t) r > n)
        r = (int) n;
      memcpy(out, h->buf + h->at, (size_t) r);
      h->at += (size_t) r;
    } else if ((r = ssl_read(h, out, n)) < 0) {
      return r;
    }
    out += r;
    n -= (size_t) r;
    if (h->o->done)
      *h->o->done += (uint32_t) r;
  }
  return 0;
}

static HttpsResult read_body(Https *h, bool chunked, long length, uint8_t **body, size_t *size)
{
  char line[64];
  size_t have = 0;
  uint8_t *b = NULL;
  int r;
  if (h->o->done)
    *h->o->done = 0;
  if (h->o->total)
    *h->o->total = chunked ? 0 : (uint32_t) length;
  do {
    unsigned long n = (unsigned long) length;
    if (chunked) {
      if ((r = read_line(h, line, sizeof(line))) != 0)
        goto error;
      char *end;
      n = strtoul(line, &end, 16);
      if (end == line || (*end && *end != ';' && *end != ' ')) {
        r = MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
        goto error;
      }
    }
    if (n > h->o->max - have) {
      snprintf(h->why, h->why_size, "%s: the answer is too large", h->host);
      free(b);
      return HTTPS_BROKEN;
    }
    uint8_t *more = realloc(b, have + n + 1);
    if (!more) {
      snprintf(h->why, h->why_size, "no memory");
      free(b);
      return HTTPS_BROKEN;
    }
    b = more;
    if ((r = read_exactly(h, b + have, n)) != 0)
      goto error;
    have += n;
    if (!chunked || !n)  // the last chunk is empty
      break;
    if ((r = read_line(h, line, sizeof(line))) != 0)
      goto error;
  } while (true);
  b[have] = '\0';
  *body = b;
  *size = have;
  return HTTPS_OK;
error:
  free(b);
  return failed(h, r, "reading the answer");
}

// One request. A redirection leaves the new address in host and path, and *status says so.
static HttpsResult ask(Https *h, uint8_t **body, size_t *size, int *status)
{
  HttpsResult res = open_connection(h);
  if (res != HTTPS_OK)
    return res;

  char *line = malloc(sizeof(h->path) + 512);
  if (!line)
    return HTTPS_BROKEN;
  size_t line_size = sizeof(h->path) + 512;
  int n = snprintf(line, line_size,
                   "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: Chiaki-WiiU/" APP_VERSION "\r\nAccept: */*\r\n"
                   "Accept-Encoding: identity\r\nConnection: close\r\n\r\n", h->path, h->host);
  for (int sent = 0; sent < n;) {
    int r = mbedtls_ssl_write(&h->ssl, (const unsigned char *) line + sent, (size_t) (n - sent));
    if (r > 0)
      sent += r;
    else if (r != MBEDTLS_ERR_SSL_WANT_READ && r != MBEDTLS_ERR_SSL_WANT_WRITE) {
      res = failed(h, r, "asking");
      goto end;
    }
  }

  int r = read_line(h, line, line_size);
  if (r != 0) {
    res = failed(h, r, "waiting for the answer");
    goto end;
  }
  if (strncmp(line, "HTTP/1.", 7) != 0 || strlen(line) < 12 || (*status = atoi(line + 9)) < 100) {
    snprintf(h->why, h->why_size, "%s: not an HTTP answer", h->host);
    res = HTTPS_BROKEN;
    goto end;
  }
  bool chunked = false, moved = false, good_address = false;
  long length = -1;
  for (int i = 0; ; i++) {
    if ((r = i < HEADERS ? read_line(h, line, line_size) : MBEDTLS_ERR_SSL_BAD_INPUT_DATA) != 0) {
      res = failed(h, r, "reading the headers");
      goto end;
    }
    if (!line[0])
      break;
    char *v = strchr(line, ':');
    if (!v)
      continue;
    *v++ = '\0';
    v += strspn(v, " \t");
    if (!strcasecmp(line, "content-length"))
      length = strtol(v, NULL, 10);
    else if (!strcasecmp(line, "transfer-encoding"))
      chunked = strcasestr(v, "chunked") != NULL;
    else if (!strcasecmp(line, "location") && *status >= 300 && *status < 400) {
      moved = true;
      good_address = split_url(h, v);
    }
  }
  if (moved) {
    if (!good_address) {
      snprintf(h->why, h->why_size, "sent to a server that is not GitHub's");
      res = HTTPS_NOT_TRUSTED;
    }
  } else if (*status != 200) {
    snprintf(h->why, h->why_size, "%s: HTTP %d", h->host, *status);
    res = HTTPS_REFUSED;
  } else if (!chunked && length < 0) {
    snprintf(h->why, h->why_size, "%s: an answer without size", h->host);
    res = HTTPS_BROKEN;
  } else {
    res = read_body(h, chunked, length, body, size);
  }
end:
  free(line);
  return res;
}

HttpsResult https_get(const char *url, const HttpsOptions *o, uint8_t **body, size_t *size, int *status, char *why, size_t why_size)
{
  *body = NULL;
  *size = 0;
  *status = 0;
  snprintf(why, why_size, "no memory");
  Https *h = calloc(1, sizeof(*h));
  if (!h)
    return HTTPS_BROKEN;
  h->o = o;
  h->fd = -1;
  h->why = why;
  h->why_size = why_size;
  mbedtls_ssl_init(&h->ssl);
  mbedtls_ssl_config_init(&h->conf);
  mbedtls_x509_crt_init(&h->roots);
  mbedtls_entropy_init(&h->entropy);
  mbedtls_ctr_drbg_init(&h->random);

  HttpsResult res = HTTPS_BROKEN;
  int r;
  if (!split_url(h, url)) {
    snprintf(why, why_size, "not one of GitHub's addresses");
  } else if ((r = mbedtls_ctr_drbg_seed(&h->random, mbedtls_entropy_func, &h->entropy, NULL, 0)) != 0) {
    snprintf(why, why_size, "no random numbers (-0x%04x)", (unsigned) -r);
  } else if ((r = mbedtls_x509_crt_parse(&h->roots, ca_roots, ca_roots_size())) < 0) {  // > 0: how many it did not understand
    snprintf(why, why_size, "no certificate authorities (-0x%04x)", (unsigned) -r);
  } else if ((r = mbedtls_ssl_config_defaults(&h->conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                              MBEDTLS_SSL_PRESET_DEFAULT)) != 0) {
    snprintf(why, why_size, "cannot prepare TLS (-0x%04x)", (unsigned) -r);
  } else {
    mbedtls_ssl_conf_min_version(&h->conf, MBEDTLS_SSL_MAJOR_VERSION_3, MBEDTLS_SSL_MINOR_VERSION_3);  // TLS 1.2
    mbedtls_ssl_conf_authmode(&h->conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&h->conf, &h->roots, NULL);
    mbedtls_ssl_conf_verify(&h->conf, check_dates, NULL);
    mbedtls_ssl_conf_rng(&h->conf, mbedtls_ctr_drbg_random, &h->random);
    for (int i = 0; ; i++) {
      res = ask(h, body, size, status);
      close_connection(h);
      if (res != HTTPS_OK || *body)
        break;
      if (i == REDIRECTIONS) {
        snprintf(why, why_size, "too many redirections");
        res = HTTPS_BROKEN;
        break;
      }
    }
  }
  mbedtls_ssl_free(&h->ssl);
  mbedtls_ssl_config_free(&h->conf);
  mbedtls_x509_crt_free(&h->roots);
  mbedtls_ctr_drbg_free(&h->random);
  mbedtls_entropy_free(&h->entropy);
  free(h);
  return res;
}
