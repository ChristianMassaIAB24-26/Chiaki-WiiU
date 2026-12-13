#include "discover.h"

#include <chiaki/discovery.h>

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>

#ifndef __WIIU__
#include <fcntl.h>
#endif

#define ASK_EVERY_MS 1000

// Exported by discovery.c but not declared in its header.
ChiakiErrorCode chiaki_discovery_srch_response_parse(ChiakiDiscoveryHost *response, struct sockaddr *addr, char *addr_buf,
                                                     size_t addr_buf_size, char *buf, size_t buf_size);

static ChiakiDiscovery disc;
static bool running;
static uint64_t last_ask;
static bool told;

bool discover_start(ChiakiLog *log)
{
  if (running)
    return true;
  if (chiaki_discovery_init(&disc, log, AF_INET) != CHIAKI_ERR_SUCCESS)
    return false;
#ifdef __WIIU__
  int on = 1;
  bool ok = setsockopt(disc.socket, SOL_SOCKET, SO_NONBLOCK, &on, sizeof(on)) == 0;
#else
  bool ok = fcntl(disc.socket, F_SETFL, O_NONBLOCK) != -1;
#endif
  if (!ok) {  // a blocking socket would freeze the menu
    chiaki_discovery_fini(&disc);
    return false;
  }
  last_ask = 0;
  running = true;
  return true;
}

void discover_stop(void)
{
  if (running)
    chiaki_discovery_fini(&disc);
  running = false;
}

static void ask(in_addr_t ip, bool ps5)
{
  struct sockaddr_in a;
  memset(&a, 0, sizeof(a));
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = ip;
  a.sin_port = htons(ps5 ? CHIAKI_DISCOVERY_PORT_PS5 : CHIAKI_DISCOVERY_PORT_PS4);

  ChiakiDiscoveryPacket p;
  memset(&p, 0, sizeof(p));
  p.cmd = CHIAKI_DISCOVERY_CMD_SRCH;
  p.protocol_version = (char *) (ps5 ? CHIAKI_DISCOVERY_PROTOCOL_VERSION_PS5 : CHIAKI_DISCOVERY_PROTOCOL_VERSION_PS4);

  // Straight to the socket: chiaki_discovery_send() would log an error every second while the network is down.
  char buf[256];
  int len = chiaki_discovery_packet_fmt(buf, sizeof(buf), &p);
  if (len > 0 && len < (int) sizeof(buf))
    sendto(disc.socket, buf, (size_t) len + 1, 0, (struct sockaddr *) &a, sizeof(a));
}

static const char *target_key(ChiakiDiscoveryHost *h)
{
  // the console says it itself; the version only tells the PS4 firmwares apart
  if (h->host_type && !strcasecmp(h->host_type, "PS5"))
    return "ps5";
  if (!h->system_version)
    return chiaki_discovery_host_is_ps5(h) ? "ps5" : h->host_type && !strcasecmp(h->host_type, "PS4") ? "ps4_10" : "";
  if (h->host_type && !strcasecmp(h->host_type, "PS4") && atoi(h->system_version) >= 8000000)
    return "ps4_10";
  switch (chiaki_discovery_host_system_version_target(h)) {
    case CHIAKI_TARGET_PS5_UNKNOWN:
    case CHIAKI_TARGET_PS5_1: return "ps5";
    case CHIAKI_TARGET_PS4_10: return "ps4_10";
    case CHIAKI_TARGET_PS4_9: return "ps4_9";
    case CHIAKI_TARGET_PS4_8: return "ps4_8";
    default: return "";
  }
}

bool discover_step(ConsoleList *l, uint64_t now)
{
  if (!running)
    return false;

  if (!last_ask || now - last_ask >= ASK_EVERY_MS) {
    last_ask = now;
    ask(htonl(INADDR_BROADCAST), false);
    ask(htonl(INADDR_BROADCAST), true);
    for (int i = 0; i < l->count; i++) {  // directly too: some routers do not pass broadcasts on
      struct in_addr ip;
      if (inet_aton(l->c[i].host, &ip))
        ask(ip.s_addr, !strcmp(l->c[i].target, "ps5"));
    }
  }

  bool save = false;
  for (int n = 0; n < 16; n++) {
    char buf[1024];
    struct sockaddr_in from;
    socklen_t from_len = sizeof(from);
    ssize_t r = recvfrom(disc.socket, buf, sizeof(buf) - 1, 0, (struct sockaddr *) &from, &from_len);
    if (r <= 0)
      break;
    buf[r] = '\0';

    ChiakiDiscoveryHost h;
    char addr[64];
    if (chiaki_discovery_srch_response_parse(&h, (struct sockaddr *) &from, addr, sizeof(addr), buf, (size_t) r) != CHIAKI_ERR_SUCCESS
        || h.state == CHIAKI_DISCOVERY_HOST_STATE_UNKNOWN || !h.host_addr)
      continue;

    FoundConsole f;
    memset(&f, 0, sizeof(f));
    snprintf(f.host, sizeof(f.host), "%s", h.host_addr);
    snprintf(f.name, sizeof(f.name), "%s", h.host_name ? h.host_name : "");
    snprintf(f.id, sizeof(f.id), "%s", h.host_id ? h.host_id : "");
    snprintf(f.app, sizeof(f.app), "%s", h.running_app_name ? h.running_app_name : "");
    snprintf(f.target, sizeof(f.target), "%s", target_key(&h));
    f.standby = h.state == CHIAKI_DISCOVERY_HOST_STATE_STANDBY;
    int before = l->count;
    save |= consoles_found(l, &f, now);
    if (l->count > before || !told) {
      told = true;
      CHIAKI_LOGI(disc.log, "found %s: host-type=%s system-version=%s protocol=%s -> %s", f.host, h.host_type ? h.host_type : "-",
                  h.system_version ? h.system_version : "-",
                  h.device_discovery_protocol_version ? h.device_discovery_protocol_version : "-", f.target);
    }
  }
  return save;
}

bool discover_wake(const Console *c)
{
  if (!running || !c->regist_key[0])
    return false;
  uint64_t credential = strtoull(c->regist_key, NULL, 16);
  return chiaki_discovery_wakeup(disc.log, &disc, c->host, credential, !strcmp(c->target, "ps5")) == CHIAKI_ERR_SUCCESS;
}
