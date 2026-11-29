#pragma once

/* Shader selection + per-preset parameter overrides (shaders.ini, next to the
 * other launcher state in the working directory), and the parameter metadata
 * of a RetroArch-style .glsl/.glslp preset. No GL here: the launcher's
 * Settings popup uses this before any game context exists. */

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SmrpgShaderParam {
  char id[64];
  char label[128];
  float def;   /* the preset's value, or the #pragma default */
  float min, max, step;
  float value; /* current value: a saved override, else def */
} SmrpgShaderParam;

typedef struct SmrpgShaderInfo {
  char path[512]; /* as selected (stable "assets/shaders/..." for bundled) */
  int count;
  SmrpgShaderParam *params;
  int passes;
  char error[256];
} SmrpgShaderInfo;

/* A param whose range is empty is a "[ SECTION ]" label, not a control. */
static inline bool smrpg_shader_param_is_header(const SmrpgShaderParam *p) {
  return p->max <= p->min;
}

void smrpg_shader_settings_load(void);
bool smrpg_shader_settings_save(void);
const char *smrpg_shader_selected(void);
void smrpg_shader_select(const char *path);

/* Parses `path`'s parameters and applies the saved overrides. Returns false
 * (with info->error set) when the preset or one of its passes is unreadable. */
bool smrpg_shader_info_load(SmrpgShaderInfo *info, const char *path);
void smrpg_shader_info_free(SmrpgShaderInfo *info);
/* Records a new value (clamped, snapped to step) as this preset's override. */
void smrpg_shader_info_set(SmrpgShaderInfo *info, int index, float value);
/* Drops every override of this preset. */
void smrpg_shader_info_reset(SmrpgShaderInfo *info);

/* Maps a stable "assets/shaders/..." path to a readable file: the copy
 * beside the executable first (inside the AppImage mount), then the working
 * directory. Other paths are returned unchanged. Caller frees. */
char *smrpg_shader_resolve(const char *path);

#ifdef __cplusplus
}
#endif
