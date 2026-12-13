// De GreenU (GPL-3.0-or-later); aqui solo cambia gpu_video, que dibuja las texturas de decode.c.
// Dibujo 2D con la GPU (GX2 via WHBGfx) en TV y GamePad.
//
// Solo hay un shader (el de moonlight-wiiu que convierte NV12 a RGB). Para la interfaz se usa asi: el plano "Y"
// es un atlas en escala de grises (glifos de letras + una rampa 0..255 para rectangulos) y el plano "UV" es
// neutro (128,128), asi que el shader devuelve un gris c = cobertura. La mezcla de GX2 hace
//     pantalla = c * COLOR + pantalla * (1 - c)
// con COLOR = el color constante de mezcla: letras y rectangulos de cualquier color y transparencia.
//
// Coordenadas virtuales de 1280x720; se escalan a la TV (1920x1080 / 1280x720 / 854x480) y al GamePad (854x480).
#pragma once

#include <stdint.h>

#define GPU_ANCHO 1280.0f
#define GPU_ALTO  720.0f

// Llama a WHBGfxInit y prepara shader y atlas. 0 si funciono; en *info deja un texto.
int gpu_iniciar(char *info, int infoLen);
void gpu_terminar(void);

// Cada cuadro: gpu_cuadro_empezar, y para cada pantalla (0 = TV, 1 = GamePad) empezar/dibujar/terminar.
void gpu_cuadro_empezar(void);
void gpu_pantalla_empezar(int drc, uint32_t fondo);
void gpu_pantalla_terminar(int drc);
void gpu_cuadro_terminar(void);

// Pantalla actual: pixeles por unidad virtual, y conversion de coordenadas.
float gpu_escala(void);
float gpu_px_x(float x);
float gpu_px_y(float y);

// Rectangulo en coordenadas virtuales. color 0xRRGGBB, opacidad 0..1.
void gpu_rect(float x, float y, float w, float h, uint32_t color, float opacidad);

// Un cuadro de video (texturas NV12 de decode.c) en ese rectangulo virtual, sin transparencia. Lo que se dibuje
// despues queda encima. vMax: parte visible del alto (el decodificador lo redondea a 16). nuevo: es la primera vez
// que se dibuja (el decodificador escribio la memoria y la GPU no debe usar su copia vieja).
struct yuv_texture;
void gpu_video(const struct yuv_texture *t, float vMax, int nuevo, float x, float y, float w, float h);

// Para texto.c: rectangulo en pixeles de la pantalla con un pedazo del atlas (en texeles).
void gpu_quad_atlas(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t color);
// Memoria del atlas (R8) para escribir glifos; filas de 'pitch' bytes. Las filas 0-3 son la rampa.
uint8_t *gpu_atlas(uint32_t *ancho, uint32_t *alto, uint32_t *pitch);
// Avisar que se escribio en el atlas (se pasa a la GPU antes del siguiente dibujo).
void gpu_atlas_cambio(void);
