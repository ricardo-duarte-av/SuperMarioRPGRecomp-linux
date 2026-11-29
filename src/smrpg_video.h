#pragma once

/* OpenGL presentation for the desktop host: the native/widescreen ARGB frame
 * goes through an optional RetroArch-style GLSL preset (snesrecomp's shared
 * glsl_shader.c loader), then the in-game overlay draws on top. */

#include "desktop/sdl_compat.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Window flags the GL presenter needs at creation (SDL_WINDOW_OPENGL). Call
 * SmrpgVideo_PrepareAttributes() before creating the window. */
void SmrpgVideo_PrepareAttributes(void);
bool SmrpgVideo_Init(SDL_Window *window);
void SmrpgVideo_Shutdown(void);
void *SmrpgVideo_Context(void);

/* "" or NULL disables the shader. On failure the previous shader is gone,
 * the plain presenter is used and false is returned. */
bool SmrpgVideo_LoadShader(const char *path);
bool SmrpgVideo_HasShader(void);
void SmrpgVideo_SetParam(const char *id, float value);

typedef void (*SmrpgVideoOverlayFn)(void *ctx);
/* pixels: little-endian ARGB8888 (BGRA bytes), width x height, tightly
 * packed. Pass the frame on every call, even when it has not changed: a
 * history-using preset recycles the upload texture each frame.
 * display_aspect is the picture's width/height on screen. */
void SmrpgVideo_Present(const uint8_t *pixels, int width, int height,
                        double display_aspect, bool linear,
                        SmrpgVideoOverlayFn overlay, void *overlay_ctx);

#ifdef __cplusplus
}
#endif
