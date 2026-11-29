#pragma once

/* Persists the launcher's settings (settings.ini in the working directory,
 * beside keybinds.ini / shaders.ini / rom.cfg). The shader selection lives in
 * shaders.ini (smrpg_shader.h); mods persist through the mod runtime. */

#include "recomp_launcher.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Fills defaults, then overlays settings.ini. */
void smrpg_settings_load(RecompLauncherCSettings *settings);
int smrpg_settings_save(const RecompLauncherCSettings *settings);

#ifdef __cplusplus
}
#endif
