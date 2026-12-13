// De GreenU (GPL-3.0-or-later), ver gpu.h.
#include "app.h"
#include "gpu.h"

#include "shaders/display.h" // display_gsh: shader NV12 -> RGB de moonlight-wiiu (GPL-3.0)

#include <coreinit/cache.h>
#include <gx2/draw.h>
#include <gx2/enum.h>
#include <gx2/mem.h>
#include <gx2/registers.h>
#include <gx2/sampler.h>
#include <gx2/shaders.h>
#include <gx2/texture.h>
#include <gx2/utils.h>
#include <whb/gfx.h>
#include <whb/log.h>

#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ATLAS_LADO   1024
#define RAMPA_FILAS  4
#define QUAD_FLOATS  16
#define QUAD_BYTES   (QUAD_FLOATS * sizeof(float))
#define ARENA_BYTES  (1024 * 1024) // vertices de un cuadro (16 384 rectangulos)

static WHBGfxShaderGroup sShader;
static GX2Sampler sSampler;
static GX2Texture sAtlas;    // R8: rampa + glifos
static GX2Texture sNeutro;   // R8G8: 128,128 (sin color)
static int sListo;
static int sAtlasSucio;

static uint8_t *sArena;
static uint32_t sArenaUsado;
static float *sLote;
static uint32_t sLoteQuads;
static uint32_t sLoteColor;

static float sTvW, sTvH, sDrcW, sDrcH;
static float sW, sH, sEscala, sDx;
static float sUniTv[2], sUniDrc[2];

static int crear_textura(GX2Texture *t, uint32_t w, uint32_t h, GX2SurfaceFormat formato, uint32_t compMap)
{
   memset(t, 0, sizeof(*t));
   t->surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
   t->surface.use = GX2_SURFACE_USE_TEXTURE;
   t->surface.format = formato;
   t->surface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
   t->surface.depth = 1;
   t->surface.width = w;
   t->surface.height = h;
   t->surface.mipLevels = 1;
   t->viewNumSlices = 1;
   t->viewNumMips = 1;
   t->compMap = compMap;
   GX2CalcSurfaceSizeAndAlignment(&t->surface);
   GX2InitTextureRegs(t);
   t->surface.image = memalign(t->surface.alignment, t->surface.imageSize);
   if (!t->surface.image) {
      return -1;
   }
   memset(t->surface.image, 0, t->surface.imageSize);
   return 0;
}

int gpu_iniciar(char *info, int infoLen)
{
   WHBGfxInit();
   if (!WHBGfxLoadGFDShaderGroup(&sShader, 0, display_gsh)) {
      snprintf(info, infoLen, "GX2: no se pudo cargar el shader");
      return -1;
   }
   WHBGfxInitShaderAttribute(&sShader, "in_pos", 0, 0, GX2_ATTRIB_FORMAT_FLOAT_32_32);
   WHBGfxInitShaderAttribute(&sShader, "in_texCoord", 0, 8, GX2_ATTRIB_FORMAT_FLOAT_32_32);
   if (!WHBGfxInitFetchShader(&sShader)) {
      snprintf(info, infoLen, "GX2: no se pudo preparar el fetch shader");
      return -1;
   }
   GX2InitSampler(&sSampler, GX2_TEX_CLAMP_MODE_CLAMP, GX2_TEX_XY_FILTER_MODE_LINEAR);

   if (crear_textura(&sAtlas, ATLAS_LADO, ATLAS_LADO, GX2_SURFACE_FORMAT_UNORM_R8,
                     GX2_COMP_MAP(GX2_SQ_SEL_R, GX2_SQ_SEL_0, GX2_SQ_SEL_0, GX2_SQ_SEL_1)) != 0
       || crear_textura(&sNeutro, 8, 8, GX2_SURFACE_FORMAT_UNORM_R8_G8,
                        GX2_COMP_MAP(GX2_SQ_SEL_R, GX2_SQ_SEL_G, GX2_SQ_SEL_0, GX2_SQ_SEL_1)) != 0) {
      snprintf(info, infoLen, "GX2: sin memoria para texturas");
      return -1;
   }
   // rampa: columna k = gris k (k/255 de opacidad para los rectangulos)
   uint8_t *a = sAtlas.surface.image;
   for (uint32_t y = 0; y < RAMPA_FILAS; y++) {
      for (uint32_t x = 0; x < 256; x++) {
         a[y * sAtlas.surface.pitch + x] = (uint8_t)x;
      }
   }
   memset(sNeutro.surface.image, 0x80, sNeutro.surface.imageSize);
   GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, sAtlas.surface.image, sAtlas.surface.imageSize);
   GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, sNeutro.surface.image, sNeutro.surface.imageSize);

   sArena = memalign(GX2_VERTEX_BUFFER_ALIGNMENT, ARENA_BYTES);
   if (!sArena) {
      snprintf(info, infoLen, "GX2: sin memoria para vertices");
      return -1;
   }

   GX2ColorBuffer *cb = WHBGfxGetTVColourBuffer();
   sTvW = (float)cb->surface.width;
   sTvH = (float)cb->surface.height;
   cb = WHBGfxGetDRCColourBuffer();
   sDrcW = (float)cb->surface.width;
   sDrcH = (float)cb->surface.height;
   sUniTv[0] = 1.0f / sTvW;
   sUniTv[1] = 1.0f / sTvH;
   sUniDrc[0] = 1.0f / sDrcW;
   sUniDrc[1] = 1.0f / sDrcH;

   snprintf(info, infoLen, "GX2 listo: TV %dx%d, GamePad %dx%d, atlas pitch %u", (int)sTvW, (int)sTvH, (int)sDrcW,
            (int)sDrcH, (unsigned)sAtlas.surface.pitch);
   sListo = 1;
   return 0;
}

void gpu_terminar(void)
{
   if (sListo) {
      WHBGfxFreeShaderGroup(&sShader);
   }
   free(sAtlas.surface.image);
   free(sNeutro.surface.image);
   free(sArena);
   sAtlas.surface.image = sNeutro.surface.image = NULL;
   sArena = NULL;
   sListo = 0;
   WHBGfxShutdown();
}

static void vaciar(void)
{
   if (!sLoteQuads) {
      return;
   }
   if (sAtlasSucio) {
      // glifos nuevos: sacarlos de la cache de la CPU y que la GPU no use su copia vieja
      GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, sAtlas.surface.image, sAtlas.surface.imageSize);
      sAtlasSucio = 0;
   }
   uint32_t bytes = sLoteQuads * QUAD_BYTES;
   GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, sLote, bytes);
   GX2SetBlendConstantColor((float)((sLoteColor >> 16) & 0xFF) / 255.0f, (float)((sLoteColor >> 8) & 0xFF) / 255.0f,
                            (float)(sLoteColor & 0xFF) / 255.0f, 1.0f);
   GX2SetAttribBuffer(0, bytes, 4 * sizeof(float), sLote);
   GX2DrawEx(GX2_PRIMITIVE_MODE_QUADS, 4 * sLoteQuads, 0, 1);
   sLoteQuads = 0;
}

static void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t color)
{
   if (!sListo) {
      return;
   }
   if (sLoteQuads && color != sLoteColor) {
      vaciar();
   }
   if (sArenaUsado + QUAD_BYTES > ARENA_BYTES) {
      return; // no cabe mas en este cuadro
   }
   float *a = (float *)(sArena + sArenaUsado);
   if (!sLoteQuads) {
      sLote = a;
      sLoteColor = color;
   }
   a[0] = x0;  a[1] = y0;  a[2] = u0;  a[3] = v0;
   a[4] = x1;  a[5] = y0;  a[6] = u1;  a[7] = v0;
   a[8] = x1;  a[9] = y1;  a[10] = u1; a[11] = v1;
   a[12] = x0; a[13] = y1; a[14] = u0; a[15] = v1;
   sArenaUsado += QUAD_BYTES;
   sLoteQuads++;
}

void gpu_cuadro_empezar(void)
{
   sArenaUsado = 0; // el cuadro anterior ya termino (WHBGfxFinishRender espera a la GPU)
   sLoteQuads = 0;
   WHBGfxBeginRender();
}

void gpu_pantalla_empezar(int drc, uint32_t fondo)
{
   if (drc) {
      WHBGfxBeginRenderDRC();
      sW = sDrcW;
      sH = sDrcH;
   } else {
      WHBGfxBeginRenderTV();
      sW = sTvW;
      sH = sTvH;
   }
   WHBGfxClearColor((float)((fondo >> 16) & 0xFF) / 255.0f, (float)((fondo >> 8) & 0xFF) / 255.0f,
                    (float)(fondo & 0xFF) / 255.0f, 1.0f);
   sEscala = sH / GPU_ALTO;
   sDx = (sW - GPU_ANCHO * sEscala) * 0.5f;
   if (!sListo) {
      return;
   }
   GX2SetFetchShader(&sShader.fetchShader);
   GX2SetVertexShader(sShader.vertexShader);
   GX2SetPixelShader(sShader.pixelShader);
   GX2SetPixelTexture(&sAtlas, 0);
   GX2SetPixelTexture(&sNeutro, 1);
   GX2SetPixelSampler(&sSampler, 0);
   GX2SetPixelSampler(&sSampler, 1);
   GX2SetVertexUniformReg(0, 2, drc ? sUniDrc : sUniTv);
   // pantalla = COLOR * c + pantalla * (1 - c)
   GX2SetColorControl(GX2_LOGIC_OP_COPY, 0x01, FALSE, TRUE);
   GX2SetBlendControl(GX2_RENDER_TARGET_0, GX2_BLEND_MODE_BLEND_FACTOR, GX2_BLEND_MODE_INV_SRC_COLOR,
                      GX2_BLEND_COMBINE_MODE_ADD, FALSE, GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_ZERO,
                      GX2_BLEND_COMBINE_MODE_ADD);
   GX2SetDepthOnlyControl(FALSE, FALSE, GX2_COMPARE_FUNC_ALWAYS);
}

void gpu_pantalla_terminar(int drc)
{
   vaciar();
   if (drc) {
      WHBGfxFinishRenderDRC();
   } else {
      WHBGfxFinishRenderTV();
   }
}

void gpu_cuadro_terminar(void)
{
   WHBGfxFinishRender();
}

float gpu_escala(void)
{
   return sEscala;
}

float gpu_px_x(float x)
{
   return x * sEscala + sDx;
}

float gpu_px_y(float y)
{
   return y * sEscala;
}

void gpu_rect(float x, float y, float w, float h, uint32_t color, float opacidad)
{
   if (opacidad <= 0.0f || w <= 0.0f || h <= 0.0f) {
      return;
   }
   if (opacidad > 1.0f) {
      opacidad = 1.0f;
   }
   // centro del texel de la rampa con el gris que da esa opacidad
   float u = ((float)(int)(opacidad * 255.0f + 0.5f) + 0.5f) / (float)ATLAS_LADO;
   float v = ((float)RAMPA_FILAS * 0.5f) / (float)ATLAS_LADO;
   quad(gpu_px_x(x), gpu_px_y(y), gpu_px_x(x + w), gpu_px_y(y + h), u, v, u, v, color);
}

// ---------------------------------------------------------------- video

// Un rectangulo con texturas Y / UV (NV12), sin mezcla; despues vuelve a lo de la interfaz.
static void dibujar_nv12(GX2Texture *yTex, GX2Texture *uvTex, float x, float y, float w, float h, float u0, float v0,
                         float u1, float v1)
{
   float x0 = gpu_px_x(x), y0 = gpu_px_y(y), x1 = gpu_px_x(x + w), y1 = gpu_px_y(y + h);
   float *a = (float *)(sArena + sArenaUsado);
   sArenaUsado += QUAD_BYTES;
   a[0] = x0;  a[1] = y0;  a[2] = u0;  a[3] = v0;
   a[4] = x1;  a[5] = y0;  a[6] = u1;  a[7] = v0;
   a[8] = x1;  a[9] = y1;  a[10] = u1; a[11] = v1;
   a[12] = x0; a[13] = y1; a[14] = u0; a[15] = v1;
   GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, a, QUAD_BYTES);

   GX2SetColorControl(GX2_LOGIC_OP_COPY, 0x00, FALSE, TRUE); // sin mezcla: copiar el video
   GX2SetPixelTexture(yTex, 0);
   GX2SetPixelTexture(uvTex, 1);
   GX2SetAttribBuffer(0, QUAD_BYTES, 4 * sizeof(float), a);
   GX2DrawEx(GX2_PRIMITIVE_MODE_QUADS, 4, 0, 1);
   // de vuelta a lo de la interfaz
   GX2SetPixelTexture(&sAtlas, 0);
   GX2SetPixelTexture(&sNeutro, 1);
   GX2SetColorControl(GX2_LOGIC_OP_COPY, 0x01, FALSE, TRUE);
}

void gpu_video(const struct yuv_texture *t, float vMax, int nuevo, float x, float y, float w, float h)
{
   if (!sListo || !t || sArenaUsado + QUAD_BYTES > ARENA_BYTES) {
      return;
   }
   vaciar();
   if (nuevo) {
      GX2Invalidate(GX2_INVALIDATE_MODE_TEXTURE, t->yTex.surface.image,
                    t->yTex.surface.imageSize + t->uvTex.surface.imageSize);
   }
   dibujar_nv12((GX2Texture *)&t->yTex, (GX2Texture *)&t->uvTex, x, y, w, h, 0.0f, 0.0f, 1.0f, vMax);
}

void gpu_quad_atlas(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t color)
{
   const float k = 1.0f / (float)ATLAS_LADO;
   quad(x0, y0, x1, y1, u0 * k, v0 * k, u1 * k, v1 * k, color);
}

uint8_t *gpu_atlas(uint32_t *ancho, uint32_t *alto, uint32_t *pitch)
{
   *ancho = ATLAS_LADO;
   *alto = ATLAS_LADO;
   *pitch = sAtlas.surface.pitch;
   return sAtlas.surface.image;
}

void gpu_atlas_cambio(void)
{
   sAtlasSucio = 1;
}
