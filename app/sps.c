// The size of the picture, from the header of an H.264 stream (SPS; ITU-T H.264, 7.3.2.1.1). The console is asked for a
// size but it is the one that decides: what counts is what it says here.
#include "app.h"

typedef struct {
  const uint8_t *b;
  size_t bits, at;
  bool over;  // more was asked for than there is
} Bits;

static unsigned bit(Bits *s)
{
  if (s->at >= s->bits) {
    s->over = true;
    return 0;
  }
  unsigned v = s->b[s->at >> 3] >> (7 - (s->at & 7)) & 1;
  s->at++;
  return v;
}

static unsigned bits(Bits *s, int n)
{
  unsigned v = 0;
  while (n-- > 0)
    v = v << 1 | bit(s);
  return v;
}

static unsigned ue(Bits *s)  // Exp-Golomb
{
  int zeros = 0;
  while (!bit(s)) {
    if (s->over || ++zeros > 31) {
      s->over = true;
      return 0;
    }
  }
  return (1u << zeros) - 1 + bits(s, zeros);
}

static int se(Bits *s)
{
  unsigned v = ue(s);
  return v & 1 ? (int) (v / 2 + 1) : -(int) (v / 2);
}

static void skip_scaling_list(Bits *s, int size)
{
  int last = 8, next = 8;
  for (int i = 0; i < size && !s->over; i++) {
    if (next)
      next = (int) (((unsigned) last + (unsigned) se(s)) & 0xff);
    if (next)
      last = next;
  }
}

bool sps_size(const uint8_t *buf, size_t size, VideoSize *out)
{
  // the first SPS of an Annex-B buffer
  size_t i = 0;
  while (i + 3 < size && !(buf[i] == 0 && buf[i + 1] == 0 && buf[i + 2] == 1 && (buf[i + 3] & 0x1f) == 7))
    i++;
  if (i + 3 >= size)
    return false;
  // without the bytes added so that the contents never look like the start of something
  uint8_t raw[256];
  size_t n = 0;
  int zeros = 0;
  for (i += 4; i < size && n < sizeof(raw); i++) {
    if (zeros >= 2 && buf[i] == 3) {
      zeros = 0;
      continue;
    }
    if (zeros >= 2 && buf[i] <= 1)
      break;  // the next one starts here
    zeros = buf[i] ? 0 : zeros + 1;
    raw[n++] = buf[i];
  }

  Bits s = { raw, n * 8, 0, false };
  unsigned profile = bits(&s, 8);
  bits(&s, 16);  // constraints, level
  ue(&s);
  unsigned chroma = 1;
  if (profile == 100 || profile == 110 || profile == 122 || profile == 244 || profile == 44 || profile == 83 || profile == 86
      || profile == 118 || profile == 128 || profile == 138 || profile == 139 || profile == 134 || profile == 135) {
    chroma = ue(&s);
    if (chroma == 3)
      bit(&s);
    ue(&s);
    ue(&s);
    bit(&s);
    if (bit(&s)) {
      for (int k = 0; k < (chroma == 3 ? 12 : 8); k++) {
        if (bit(&s))
          skip_scaling_list(&s, k < 6 ? 16 : 64);
      }
    }
  }
  ue(&s);  // log2_max_frame_num
  unsigned order = ue(&s);
  if (order == 0) {
    ue(&s);
  } else if (order == 1) {
    bit(&s);
    se(&s);
    se(&s);
    for (unsigned k = ue(&s); k > 0 && !s.over; k--)
      se(&s);
  }
  ue(&s);  // reference pictures
  bit(&s);
  unsigned w = ue(&s), h = ue(&s);
  bool frames_only = bit(&s);
  if (!frames_only)
    bit(&s);
  bit(&s);
  unsigned crop[4] = { 0 };  // left, right, top, bottom
  if (bit(&s)) {
    for (int k = 0; k < 4; k++)
      crop[k] = ue(&s);
  }
  if (s.over || chroma != 1 || w > 255 || h > 255)
    return false;

  unsigned rows = frames_only ? 1 : 2;
  out->coded_width = (w + 1) * 16;
  out->coded_height = (h + 1) * 16 * rows;
  if (crop[0] > 2048 || crop[1] > 2048 || crop[2] > 2048 || crop[3] > 2048
      || (crop[0] + crop[1]) * 2 >= out->coded_width || (crop[2] + crop[3]) * 2 * rows >= out->coded_height)
    return false;
  out->width = out->coded_width - (crop[0] + crop[1]) * 2;
  out->height = out->coded_height - (crop[2] + crop[3]) * 2 * rows;
  return true;
}
