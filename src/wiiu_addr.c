// Address lookups without the console's resolver: an IP needs none, only names still use it.
// (Written while looking for "Failed to parse host address", whose real cause was the session size: see wiiu_compat.h.)
#include "wiiu_compat.h"
#undef getaddrinfo
#undef freeaddrinfo
#undef getnameinfo

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { struct addrinfo ai; struct sockaddr_in sa; } Entry;

static bool parse_ipv4(const char *s, uint32_t *ip)
{
  uint32_t v = 0;
  for (int part = 0; part < 4; part++) {
    unsigned n = 0, digits = 0;
    while (*s >= '0' && *s <= '9' && digits < 3) { n = n * 10 + (unsigned) (*s++ - '0'); digits++; }
    if (!digits || n > 255 || *s != (part < 3 ? '.' : '\0'))
      return false;
    s++;
    v = v << 8 | n;
  }
  *ip = htonl(v);
  return true;
}

int chiaki_wiiu_getaddrinfo(const char *node, const char *service, const struct addrinfo *hints, struct addrinfo **res)
{
  uint32_t ip;
  if (!node || !res)
    return EAI_NONAME;
  if (!parse_ipv4(node, &ip)) {
    struct addrinfo *found = NULL;
    int r = getaddrinfo(node, service, hints, &found);
    if (r != 0)
      return r;
    const struct addrinfo *ai = found;
    while (ai && (ai->ai_family != AF_INET || !ai->ai_addr))
      ai = ai->ai_next;
    if (ai)
      ip = ((const struct sockaddr_in *) ai->ai_addr)->sin_addr.s_addr;
    freeaddrinfo(found);
    if (!ai)
      return EAI_NONAME;
  }
  Entry *e = calloc(1, sizeof(*e));
  if (!e)
    return EAI_MEMORY;
  e->sa.sin_family = AF_INET;
  e->sa.sin_addr.s_addr = ip;
  e->ai.ai_family = AF_INET;
  e->ai.ai_socktype = hints ? hints->ai_socktype : 0;
  e->ai.ai_addrlen = sizeof(e->sa);
  e->ai.ai_addr = (struct sockaddr *) &e->sa;
  *res = &e->ai;
  return 0;
}

void chiaki_wiiu_freeaddrinfo(struct addrinfo *res)
{
  free(res);  // always one Entry
}

int chiaki_wiiu_getnameinfo(const struct sockaddr *addr, socklen_t addrlen, char *host, socklen_t hostlen)
{
  if (!addr || addrlen < sizeof(struct sockaddr_in) || addr->sa_family != AF_INET)
    return EAI_FAMILY;
  uint32_t ip = ntohl(((const struct sockaddr_in *) addr)->sin_addr.s_addr);
  int n = snprintf(host, hostlen, "%u.%u.%u.%u", (unsigned) (ip >> 24), (unsigned) (ip >> 16 & 255), (unsigned) (ip >> 8 & 255),
                   (unsigned) (ip & 255));
  return n > 0 && (socklen_t) n < hostlen ? 0 : EAI_OVERFLOW;
}
