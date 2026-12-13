// Included before everything: points the updater at the fakes.
#pragma once
#include <netdb.h>
#include <stddef.h>
#include <time.h>
extern int test_port;
const unsigned char *test_roots(void);
int test_getaddrinfo(const char *host, const char *service, const struct addrinfo *hints, struct addrinfo **res);
time_t test_time(time_t *t);
#define HTTPS_PORT test_port
#define ca_roots (test_roots())
#define getaddrinfo test_getaddrinfo
#define time(t) test_time(t)
