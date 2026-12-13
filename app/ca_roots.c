// Mozilla's list of certificate authorities, certs/cacert.pem, as it comes from https://curl.se/docs/caextract.html
// (MPL-2.0). With it the updater knows that it really is talking to GitHub.
#include "https.h"

__asm__(
  ".section .rodata.ca_roots,\"a\"\n"
  ".balign 32\n"
  ".global ca_roots\n"
  "ca_roots:\n"
  ".incbin \"cacert.pem\"\n"
  ".byte 0\n"
  ".global ca_roots_end\n"
  "ca_roots_end:\n"
  ".previous\n");

extern const unsigned char ca_roots_end[];

size_t ca_roots_size(void)
{
  return (size_t) (ca_roots_end - ca_roots);
}
