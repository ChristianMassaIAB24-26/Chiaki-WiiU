// The smallest HTTPS client that can ask GitHub for a file. Only used by the updater (update.c).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <chiaki/stoppipe.h>

typedef enum {
  HTTPS_OK,
  HTTPS_CANCELED,
  HTTPS_NO_NETWORK,  // name not found, nobody answers, or it stopped answering
  HTTPS_CLOCK,       // the certificate would be good on another date: this console's is wrong
  HTTPS_NOT_TRUSTED, // whoever answered cannot prove to be the server
  HTTPS_REFUSED,     // the server said no, see `status`
  HTTPS_BROKEN,      // an answer that makes no sense, or no memory
} HttpsResult;

typedef struct {
  ChiakiStopPipe *stop;             // stops it from another thread
  size_t max;                       // larger answers are refused
  volatile uint32_t *done, *total;  // progress, may be NULL
} HttpsOptions;

// Blocks: call it from its own thread. `body` (free it) has a '\0' after its `size` bytes. `why` is the technical
// reason when it fails. Follows redirections, but only between GitHub's servers.
HttpsResult https_get(const char *url, const HttpsOptions *o, uint8_t **body, size_t *size, int *status, char *why, size_t why_size);

// The certificate authorities it trusts (ca_roots.c): text in PEM format, the size counts the '\0' at the end.
#ifndef ca_roots
extern const unsigned char ca_roots[];
#endif
size_t ca_roots_size(void);
