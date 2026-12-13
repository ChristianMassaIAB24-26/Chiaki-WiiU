// gpu.h drawn by the CPU into a picture, so the menus can be looked at on a computer.
#include "gpu.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ATLAS 1024
static uint8_t atlas[ATLAS * ATLAS];
static float *screen;   // RGB
static int W, H;
int gpu_clipped;        // rectangles drawn outside the screen

void soft_begin(int w, int h, uint32_t bg)
{
  W = w; H = h;
  for (int y = 0; y < 4; y++)
    for (int x = 0; x < 256; x++)
      atlas[y * ATLAS + x] = (uint8_t) x;
  free(screen);
  screen = malloc(sizeof(float) * 3 * (size_t) w * (size_t) h);
  for (int i = 0; i < w * h; i++) {
    screen[i * 3] = (float) ((bg >> 16) & 255);
    screen[i * 3 + 1] = (float) ((bg >> 8) & 255);
    screen[i * 3 + 2] = (float) (bg & 255);
  }
}

void soft_save(const char *path)
{
  FILE *f = fopen(path, "wb");
  fprintf(f, "P6\n%d %d\n255\n", W, H);
  for (int i = 0; i < W * H * 3; i++)
    fputc((int) (screen[i] + 0.5f), f);
  fclose(f);
}

static void blend(int x, int y, uint32_t color, float a)
{
  if (x < 0 || y < 0 || x >= W || y >= H)
    return;
  float *p = &screen[(y * W + x) * 3];
  for (int k = 0; k < 3; k++)
    p[k] = p[k] * (1 - a) + (float) ((color >> (16 - 8 * k)) & 255) * a;
}

float gpu_escala(void) { return (float) H / GPU_ALTO; }
float gpu_px_x(float x) { return x * gpu_escala() + ((float) W - GPU_ANCHO * gpu_escala()) * 0.5f; }
float gpu_px_y(float y) { return y * gpu_escala(); }

void gpu_rect(float x, float y, float w, float h, uint32_t color, float a)
{
  if (x < -0.5f || y < -0.5f || x + w > GPU_ANCHO + 0.5f || y + h > GPU_ALTO + 0.5f)
    gpu_clipped++;
  if (a > 1) a = 1;
  for (int j = (int) lroundf(gpu_px_y(y)); j < (int) lroundf(gpu_px_y(y + h)); j++)
    for (int i = (int) lroundf(gpu_px_x(x)); i < (int) lroundf(gpu_px_x(x + w)); i++)
      blend(i, j, color, a);
}

void gpu_quad_atlas(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t color)
{
  (void) u1; (void) v1;
  if (x0 < -1 || y0 < -1 || x1 > (float) W + 1 || y1 > (float) H + 1)
    gpu_clipped++;
  for (int j = 0; j < (int) (y1 - y0); j++)
    for (int i = 0; i < (int) (x1 - x0); i++)
      blend((int) x0 + i, (int) y0 + j, color, (float) atlas[((int) v0 + j) * ATLAS + (int) u0 + i] / 255.0f);
}

// any picture will do: a landscape of colour bands
void gpu_video(const struct yuv_texture *t, float v_max, int is_new, float x, float y, float w, float h)
{
  (void) t; (void) v_max; (void) is_new;
  for (int i = 0; i < 12; i++)
    gpu_rect(x + w * (float) i / 12, y, w / 12, h, (uint32_t) (0x203040 + i * 0x0C0806), 1);
}

uint8_t *gpu_atlas(uint32_t *w, uint32_t *h, uint32_t *pitch)
{
  *w = *h = *pitch = ATLAS;
  return atlas;
}
void gpu_atlas_cambio(void) {}
