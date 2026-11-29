#pragma once

/* Dear ImGui surfaces for shader selection and parameters: the launcher's
 * Shader "Settings" popup, and the in-game overlay (Tab). */

#include "desktop/sdl_compat.h"

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* RecompLauncherCGameInfo.draw_shader_settings: draws inside the launcher's
 * own ImGui frame. */
void smrpg_shader_ui_launcher_settings(void *ctx, const char *shader_path);

/* In-game overlay. linear_filter and skip_launcher are the host's launcher
 * settings, read and written by the menu (either may be NULL). */
bool SmrpgOverlay_Init(SDL_Window *window, void *gl_context, int *linear_filter,
                       int *skip_launcher);
void SmrpgOverlay_Shutdown(void);
bool SmrpgOverlay_IsOpen(void);
void SmrpgOverlay_SetOpen(bool open);
/* True when the event belongs to the overlay (the game must not see it). */
bool SmrpgOverlay_ProcessEvent(const SDL_Event *event);
/* True while a text field has focus (Tab/Esc then belong to it). */
bool SmrpgOverlay_WantsText(void);
/* SmrpgVideoOverlayFn: draws the menu into the current GL framebuffer. */
void SmrpgOverlay_Render(void *ctx);

#ifdef __cplusplus
}
#endif
