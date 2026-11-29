/* Loads GLSL presets through the game's own OpenGL presenter in a hidden
 * window, renders a synthetic SNES-sized frame a few times and reports, per
 * preset, whether it compiled, raised a GL error, or produced a blank image.
 *
 *   smrpg_shader_check [--size WxH] preset.glslp...   (paths as the game
 *                                                      stores them)
 * Output: one "<STATUS>\t<path>\t<detail>" line per preset, STATUS one of
 * OK, COMPILE, GLERROR, BLANK. Exit code is the number of failures (capped).
 *
 * Use it to vet a catalogue on more than one driver, e.g. Mesa's software
 * rasteriser:  LIBGL_ALWAYS_SOFTWARE=1 __GLX_VENDOR_LIBRARY_NAME=mesa
 *              SDL_VIDEODRIVER=x11 smrpg_shader_check ... */
#include "smrpg_shader.h"
#include "smrpg_video.h"

#include "gl_core_3_1.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { kW = 256, kH = 224 };

/* util.c's fatal path. */
void Die(const char *error) {
  fprintf(stderr, "fatal: %s\n", error);
  exit(3);
}

static uint8_t g_frame[kW * kH * 4];
static int g_out_w = 1024, g_out_h = 768;
static double g_mean, g_spread;

static void make_frame(int t) {
  for (int y = 0; y < kH; y++) {
    for (int x = 0; x < kW; x++) {
      uint8_t *p = &g_frame[(y * kW + x) * 4];
      int checker = ((x >> 3) ^ (y >> 3) ^ (t >> 4)) & 1;
      p[0] = (uint8_t)(checker ? 40 : (x * 255 / kW));  /* B */
      p[1] = (uint8_t)(y * 255 / kH);                   /* G */
      p[2] = (uint8_t)(checker ? 230 : 60);             /* R */
      p[3] = 0;                                         /* PPU leaves A=0 */
    }
  }
}

static void measure(void *ctx) {
  (void)ctx;
  int w = g_out_w / 2, h = g_out_h / 2;
  uint8_t *buf = (uint8_t *)malloc((size_t)w * h * 4);
  if (!buf) return;
  glReadPixels(g_out_w / 4, g_out_h / 4, w, h, GL_RGBA, GL_UNSIGNED_BYTE, buf);
  double sum = 0, sum2 = 0;
  size_t n = (size_t)w * h;
  for (size_t i = 0; i < n; i++) {
    double l = 0.3 * buf[i * 4] + 0.59 * buf[i * 4 + 1] + 0.11 * buf[i * 4 + 2];
    sum += l;
    sum2 += l * l;
  }
  g_mean = sum / n;
  g_spread = sqrt(fmax(0.0, sum2 / n - g_mean * g_mean));
  free(buf);
}

int main(int argc, char **argv) {
  int first = 1;
  if (argc > 2 && !strcmp(argv[1], "--size")) {
    sscanf(argv[2], "%dx%d", &g_out_w, &g_out_h);
    first = 3;
  }
  if (!snesrecomp_sdl_init(SDL_INIT_VIDEO)) {
    fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    return 2;
  }
  SmrpgVideo_PrepareAttributes();
  SDL_Window *window = snesrecomp_sdl_create_window(
      "shader check", g_out_w, g_out_h, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
  if (!window || !SmrpgVideo_Init(window)) {
    fprintf(stderr, "no GL window: %s\n", SDL_GetError());
    return 2;
  }
  snesrecomp_sdl_get_drawable_size(window, &g_out_w, &g_out_h);
  int failures = 0;
  for (int i = first; i < argc; i++) {
    const char *path = argv[i];
    while (glGetError() != GL_NO_ERROR) {}
    const char *status = "OK";
    char detail[128] = "";
    if (!SmrpgVideo_LoadShader(path)) {
      status = "COMPILE";
    } else {
      GLenum err = GL_NO_ERROR;
      for (int f = 0; f < 6; f++) {
        make_frame(f);
        SmrpgVideo_Present(g_frame, kW, kH, 4.0 / 3.0, false, measure, NULL);
        GLenum e = glGetError();
        if (e != GL_NO_ERROR && err == GL_NO_ERROR) err = e;
      }
      snprintf(detail, sizeof(detail), "mean=%.1f spread=%.1f", g_mean, g_spread);
      if (err != GL_NO_ERROR) {
        status = "GLERROR";
        snprintf(detail, sizeof(detail), "0x%04x", err);
      } else if (g_mean < 2.0 || g_spread < 1.0) {
        status = "BLANK";
      }
    }
    if (strcmp(status, "OK")) failures++;
    printf("%s\t%s\t%s\n", status, path, detail);
    fflush(stdout);
  }
  SmrpgVideo_LoadShader("");
  SmrpgVideo_Shutdown();
  SDL_DestroyWindow(window);
  SDL_Quit();
  return failures > 100 ? 100 : failures;
}
