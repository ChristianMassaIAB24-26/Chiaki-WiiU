// H.264 decoding on the Wii U hardware decoder (h264 library).
// Adapted from moonlight-wiiu (GPL-3.0): texture layout and decoder setup follow it,
// the input side is rewritten for Chiaki's Annex-B access units.
#include "app.h"

#include <wut.h>
#include <h264/decode.h>
#include <coreinit/cache.h>
#include <coreinit/fastmutex.h>
#include <coreinit/time.h>
#include <gx2/mem.h>
#include <gx2/utils.h>

#include <malloc.h>
#include <stdio.h>
#include <string.h>

// memory requirement for the maximum supported level (level 4.2)
#define H264_MEM_REQUIREMENT (0x2200000 + 0x3ff + 0x480000)
#define H264_MEM_ALIGNMENT 0x400
#define H264_FRAME_SIZE(w, h) (((w) * (h) * 3) >> 1)
#define H264_FRAME_PITCH(w) (((w) + 0xff) & ~0xff)
#define H264_FRAME_HEIGHT(h) (((h) + 0xf) & ~0xf)

// Largest access unit we accept. IDR frames of a 10 Mbit/s stream can be a few hundred KiB.
#define DECODE_BUFFER_SIZE (2 * 1024 * 1024)
#define HEADER_BUFFER_SIZE 4096

static yuv_texture_t textures[NUM_BUFFERS];
static size_t texture_bytes;      // memory of each one
static VideoSize stream_size;     // of what is arriving
static yuv_texture_t *latest;     // decoded, not yet displayed
static yuv_texture_t *displayed;  // currently (or last) on screen
static int current_index;
static OSFastMutex frame_mutex;

static void *decoder;
static uint8_t *decode_buffer;
static uint8_t header_buffer[HEADER_BUFFER_SIZE];
static size_t header_len;

static void frame_callback(H264DecodeOutput *output) { (void) output; }

static size_t picture_bytes(const VideoSize *s)
{
  return H264_FRAME_SIZE(H264_FRAME_PITCH(s->coded_width), s->coded_height);
}

// How the GPU has to read the pictures in t. Main thread.
static void describe_texture(yuv_texture_t *t, const VideoSize *s)
{
  GX2Texture *yPlane = &t->yTex, *uvPlane = &t->uvTex;
  void *image = yPlane->surface.image;
  memset(yPlane, 0, sizeof(GX2Texture));
  memset(uvPlane, 0, sizeof(GX2Texture));

  // the decoder starts each line where the coded width says: the visible one is only used if it comes to the same
  uint32_t width = H264_FRAME_PITCH(s->width) == H264_FRAME_PITCH(s->coded_width) ? s->width : s->coded_width;
  uint32_t height = s->coded_height;

  yPlane->surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
  yPlane->surface.use = GX2_SURFACE_USE_TEXTURE;
  yPlane->surface.format = GX2_SURFACE_FORMAT_UNORM_R8;
  yPlane->surface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
  yPlane->surface.depth = 1;
  yPlane->surface.width = width;
  yPlane->surface.height = height;
  yPlane->surface.mipLevels = 1;
  yPlane->viewNumSlices = 1;
  yPlane->viewNumMips = 1;
  yPlane->compMap = GX2_COMP_MAP(GX2_SQ_SEL_R, GX2_SQ_SEL_0, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
  GX2CalcSurfaceSizeAndAlignment(&yPlane->surface);
  GX2InitTextureRegs(yPlane);

  uvPlane->surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
  uvPlane->surface.use = GX2_SURFACE_USE_TEXTURE;
  uvPlane->surface.format = GX2_SURFACE_FORMAT_UNORM_R8_G8;
  uvPlane->surface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
  uvPlane->surface.depth = 1;
  uvPlane->surface.width = width / 2;
  uvPlane->surface.height = height / 2;
  uvPlane->surface.mipLevels = 1;
  uvPlane->viewNumSlices = 1;
  uvPlane->viewNumMips = 1;
  uvPlane->compMap = GX2_COMP_MAP(GX2_SQ_SEL_R, GX2_SQ_SEL_G, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
  GX2CalcSurfaceSizeAndAlignment(&uvPlane->surface);
  GX2InitTextureRegs(uvPlane);

  yPlane->surface.image = image;
  uvPlane->surface.image = (uint8_t *) image + yPlane->surface.imageSize;
  t->v_max = (float) s->height / (float) s->coded_height;
  t->described = *s;
}

bool video_init(uint32_t width, uint32_t height)
{
  OSFastMutex_Init(&frame_mutex, "video");
  latest = displayed = NULL;
  current_index = 0;
  header_len = 0;
  stream_size = (VideoSize) { width, height, (width + 15) & ~15u, H264_FRAME_HEIGHT(height) };
  // The console may send another size. 720p always fits, so only a larger one than that and than what was asked does not.
  const VideoSize hd = { 1280, 720, 1280, 720 };
  texture_bytes = picture_bytes(&stream_size) > picture_bytes(&hd) ? picture_bytes(&stream_size) : picture_bytes(&hd);

  decoder = memalign(H264_MEM_ALIGNMENT, H264_MEM_REQUIREMENT);
  if (!decoder) {
    fprintf(stderr, "video: not enough memory for the decoder\n");
    return false;
  }

  int res = H264DECCheckMemSegmentation(decoder, H264_MEM_REQUIREMENT);
  if (res != 0) {
    fprintf(stderr, "video: invalid memory segmentation 0x%07X\n", res);
    return false;
  }

  res = H264DECInitParam(H264_MEM_REQUIREMENT, decoder);
  if (res != 0) {
    fprintf(stderr, "video: error initializing decoder 0x%07X\n", res);
    return false;
  }

  res = H264DECSetParam_FPTR_OUTPUT(decoder, frame_callback);
  if (res != 0) {
    fprintf(stderr, "video: error setting callback 0x%07X\n", res);
    return false;
  }

  res = H264DECSetParam_OUTPUT_PER_FRAME(decoder, 1);
  if (res != 0) {
    fprintf(stderr, "video: error setting OUTPUT_PER_FRAME 0x%07X\n", res);
    return false;
  }

  res = H264DECOpen(decoder);
  if (res != 0) {
    fprintf(stderr, "video: error opening decoder 0x%07X\n", res);
    return false;
  }

  res = H264DECBegin(decoder);
  if (res != 0) {
    fprintf(stderr, "video: error preparing decoder 0x%07X\n", res);
    return false;
  }

  for (int i = 0; i < NUM_BUFFERS; i++) {
    void *image = memalign(H264_MEM_ALIGNMENT, texture_bytes);
    textures[i].yTex.surface.image = image;
    if (!image) {
      fprintf(stderr, "video: not enough memory for textures\n");
      return false;
    }
    memset(image, 0, texture_bytes);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, image, texture_bytes);
    describe_texture(&textures[i], &stream_size);

    res = H264DECCheckMemSegmentation(image, texture_bytes);
    if (res != 0) {
      fprintf(stderr, "video: invalid texture memory segmentation 0x%07X\n", res);
      return false;
    }
  }

  decode_buffer = memalign(H264_MEM_ALIGNMENT, DECODE_BUFFER_SIZE + 64);
  if (!decode_buffer) {
    fprintf(stderr, "video: not enough memory for the bitstream buffer\n");
    return false;
  }

  return true;
}

void video_fini(void)
{
  if (decoder) {
    H264DECFlush(decoder);
    H264DECEnd(decoder);
    H264DECClose(decoder);
    free(decoder);
    decoder = NULL;
  }

  free(decode_buffer);
  decode_buffer = NULL;

  for (int i = 0; i < NUM_BUFFERS; i++) {
    free(textures[i].yTex.surface.image);
    textures[i].yTex.surface.image = NULL;
  }
  latest = displayed = NULL;
}

// Scans an Annex-B buffer for NAL unit types (H.264: low 5 bits of the first NAL byte).
static void scan_nals(const uint8_t *b, size_t n, bool *has_sps, bool *has_pps, bool *has_slice, bool *has_idr)
{
  *has_sps = *has_pps = *has_slice = *has_idr = false;
  for (size_t i = 0; i + 3 < n; i++) {
    size_t off;
    if (b[i] == 0 && b[i + 1] == 0 && b[i + 2] == 1)
      off = i + 3;
    else if (b[i] == 0 && b[i + 1] == 0 && b[i + 2] == 0 && i + 4 < n && b[i + 3] == 1)
      off = i + 4;
    else
      continue;

    uint8_t type = b[off] & 0x1f;
    if (type == 7) *has_sps = true;
    else if (type == 8) *has_pps = true;
    else if (type == 5) { *has_slice = true; *has_idr = true; }
    else if (type >= 1 && type <= 4) *has_slice = true;
    i = off;
  }
}

// Picks a texture that is neither on screen nor waiting to be displayed.
static yuv_texture_t *pick_target(void)
{
  OSFastMutex_Lock(&frame_mutex);
  yuv_texture_t *target = NULL;
  for (int n = 0; n < NUM_BUFFERS; n++) {
    current_index = (current_index + 1) % NUM_BUFFERS;
    yuv_texture_t *t = &textures[current_index];
    if (t != displayed && t != latest) {
      target = t;
      break;
    }
  }
  OSFastMutex_Unlock(&frame_mutex);
  return target;
}

bool video_sample_cb(uint8_t *buf, size_t buf_size, int32_t frames_lost, bool frame_recovered, void *user)
{
  (void) frames_lost;
  (void) frame_recovered;
  (void) user;

  if (!decoder || !decode_buffer)
    return false;

  bool has_sps, has_pps, has_slice, has_idr;
  scan_nals(buf, buf_size, &has_sps, &has_pps, &has_slice, &has_idr);

  g_stats.video_samples++;
  g_stats.video_bytes += (uint32_t) buf_size;
  if (buf_size > g_stats.video_max_au)
    g_stats.video_max_au = (uint32_t) buf_size;
  if (g_stats.video_samples <= 5)
    app_log("video: sample #%u %u bytes sps=%d pps=%d slice=%d idr=%d lost=%d recovered=%d", (unsigned) g_stats.video_samples,
            (unsigned) buf_size, has_sps, has_pps, has_slice, has_idr, (int) frames_lost, (int) frame_recovered);

  VideoSize size;
  if (has_sps && !sps_size(buf, buf_size, &size)) {
    app_log("video: the size in the stream header is not understood, %ux%u is assumed", stream_size.width, stream_size.height);
  } else if (has_sps && memcmp(&size, &stream_size, sizeof(size)) != 0) {
    app_log("video: the console sends %ux%u (coded %ux%u)%s", size.width, size.height, size.coded_width, size.coded_height,
            picture_bytes(&size) > texture_bytes ? ": too large, it will not be shown" : "");
    stream_size = size;
  }

  // Chiaki delivers the stream header (SPS/PPS) as a sample of its own. Keep it and
  // prepend it to keyframes that do not carry parameter sets themselves.
  if (!has_slice) {
    if ((has_sps || has_pps) && buf_size <= HEADER_BUFFER_SIZE) {
      memcpy(header_buffer, buf, buf_size);
      header_len = buf_size;
    }
    return true;
  }

  if (picture_bytes(&stream_size) > texture_bytes) {  // the decoder would write past the end of the texture
    g_stats.video_dropped++;
    return true;
  }

  size_t offset = 0;
  if (has_idr && !has_sps && header_len > 0) {
    memcpy(decode_buffer, header_buffer, header_len);
    offset = header_len;
  }

  if (offset + buf_size > DECODE_BUFFER_SIZE) {
    app_log("video: access unit of %u bytes does not fit", (unsigned) buf_size);
    g_stats.video_dropped++;
    return false;
  }

  memcpy(decode_buffer + offset, buf, buf_size);
  size_t total = offset + buf_size;
  DCFlushRange(decode_buffer, total);

  OSTime began = OSGetSystemTime();
  int res = H264DECSetBitstream(decoder, decode_buffer, (uint32_t) total, 0);
  if (res != 0) {
    g_stats.video_errors++;
    if (g_stats.video_errors <= 10 || g_stats.video_errors % 100 == 0)
      app_log("video: error setting bitstream 0x%07X (error #%u)", res, (unsigned) g_stats.video_errors);
    return false;
  }

  yuv_texture_t *target = pick_target();
  if (!target) {
    g_stats.video_dropped++;
    return false;
  }

  res = H264DECExecute(decoder, target->yTex.surface.image);
  uint32_t took = (uint32_t) OSTicksToMicroseconds(OSGetSystemTime() - began);
  if (took > g_stats.decode_max_us)
    g_stats.decode_max_us = took;
  if ((res & ~0xff) != 0) {
    g_stats.video_errors++;
    if (g_stats.video_errors <= 10 || g_stats.video_errors % 100 == 0)
      app_log("video: error decoding frame 0x%07X (error #%u, %u bytes, idr=%d)", res, (unsigned) g_stats.video_errors,
              (unsigned) total, has_idr);
    return false;
  }
  if (++g_stats.video_decoded == 1)
    app_log("video: first frame decoded (%u bytes, result 0x%x)", (unsigned) total, res);

  OSFastMutex_Lock(&frame_mutex);
  target->size = stream_size;
  latest = target;
  OSFastMutex_Unlock(&frame_mutex);
  return true;
}

yuv_texture_t *video_take_frame(void)
{
  OSFastMutex_Lock(&frame_mutex);
  yuv_texture_t *t = latest;
  if (t) {
    latest = NULL;
    displayed = t;
  }
  OSFastMutex_Unlock(&frame_mutex);
  if (t && memcmp(&t->size, &t->described, sizeof(t->size)) != 0)
    describe_texture(t, &t->size);
  return t;
}
