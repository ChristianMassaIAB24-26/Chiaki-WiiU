// Wii U (devkitPPC + wut) compatibility shim for chiaki-lib.
// Force-included on every translation unit (-include wiiu_compat.h).
//
// The Wii U network stack (nsysnet) is IPv4-only: wut ships no AF_INET6,
// struct sockaddr_in6 or struct in6_addr. chiaki-lib mentions them in many
// places (discovery, regist, ctrl, session...). Declaring placeholder types
// lets that code compile unchanged; the IPv6 branches are never taken at
// runtime because the OS never hands out an AF_INET6 address.
#ifndef CHIAKI_WIIU_COMPAT_H
#define CHIAKI_WIIU_COMPAT_H

// The size of ChiakiSession depends on this. It is set here, for the library and the app alike, because building only
// the library with it made chiaki_session_init() wipe the app's memory behind its (smaller) session.
#ifndef CHIAKI_LIB_ENABLE_MBEDTLS
#define CHIAKI_LIB_ENABLE_MBEDTLS 1
#endif

#include <stdint.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>

#ifndef AF_INET6
#define PF_INET6 23
#define AF_INET6 PF_INET6

struct in6_addr { uint8_t s6_addr[16]; };

struct sockaddr_in6
{
	sa_family_t sin6_family;
	in_port_t sin6_port;
	uint32_t sin6_flowinfo;
	struct in6_addr sin6_addr;
	uint32_t sin6_scope_id;
};

#define INET6_ADDRSTRLEN 46
#define IN6ADDR_ANY_INIT {{0}}
static const struct in6_addr in6addr_any = IN6ADDR_ANY_INIT;
#endif

// nsysnet's recv/recvfrom can fail with EMSGSIZE forever (the datagram stays queued while select keeps
// reporting data) depending on where the caller's buffer falls in memory. Found on a real console by GreenU
// (wiiu/greenu/source/plat_wiiu.c). These wrappers receive into a 2048-aligned buffer and copy.
#ifdef __cplusplus
extern "C" {
#endif
ssize_t chiaki_wiiu_recvfrom(int s, void *buf, size_t len, int flags, struct sockaddr *addr, socklen_t *addr_len);  // UDP
ssize_t chiaki_wiiu_recv(int s, void *buf, size_t len, int flags);  // TCP
int chiaki_wiiu_getaddrinfo(const char *node, const char *service, const struct addrinfo *hints, struct addrinfo **res);
void chiaki_wiiu_freeaddrinfo(struct addrinfo *res);
int chiaki_wiiu_getnameinfo(const struct sockaddr *addr, socklen_t addrlen, char *host, socklen_t hostlen);
void chiaki_wiiu_net_waiting(void);      // the stream thread goes to wait for a packet
void chiaki_wiiu_net_received(int s);    // and has got one
int chiaki_wiiu_grow_rcvbuf(int s, char *info, size_t info_size);  // as large as the console allows; returns the size in bytes
#ifdef __cplusplus
}
#endif
#define recvfrom(s, b, l, f, a, al) chiaki_wiiu_recvfrom(s, b, l, f, a, al)
#define recv(s, b, l, f) chiaki_wiiu_recv(s, b, l, f)
#define getaddrinfo(n, s, h, r) chiaki_wiiu_getaddrinfo(n, s, h, r)  // src/wiiu_addr.c
#define freeaddrinfo(r) chiaki_wiiu_freeaddrinfo(r)
#define getnameinfo(a, al, h, hl, s, sl, f) chiaki_wiiu_getnameinfo(a, al, h, hl)

#endif // CHIAKI_WIIU_COMPAT_H
