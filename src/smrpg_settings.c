#include "smrpg_settings.h"

#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char kSettingsFile[] = "settings.ini";

typedef struct IntSetting {
  const char *key;
  size_t offset;
  int min, max;
} IntSetting;

#define FIELD(name) offsetof(RecompLauncherCSettings, name)

static const IntSetting kInts[] = {
    {"WindowScale", FIELD(window_scale), 1, 16},
    {"Fullscreen", FIELD(fullscreen), 0, 2},
    {"IgnoreAspect", FIELD(ignore_aspect), 0, 1},
    {"LinearFilter", FIELD(linear_filter), 0, 1},
    {"IntegerScale", FIELD(integer_scale), 0, 1},
    {"VSync", FIELD(vsync), -1, 2},
    {"EnableAudio", FIELD(enable_audio), 0, 1},
    {"AudioFreq", FIELD(audio_freq), 8000, 192000},
    {"Volume", FIELD(volume), 0, 100},
    {"SkipLauncher", FIELD(skip_launcher), 0, 1},
    {"Player1Source", FIELD(player_src[0]), 0, 2},
    {"Player1Deadzone", FIELD(deadzone[0]), 0, 100},
};

static int *int_field(RecompLauncherCSettings *s, const IntSetting *e) {
  return (int *)((char *)s + e->offset);
}

static char *trim(char *s) {
  while (*s && isspace((unsigned char)*s)) s++;
  char *e = s + strlen(s);
  while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
  return s;
}

void smrpg_settings_load(RecompLauncherCSettings *settings) {
  memset(settings, 0, sizeof(*settings));
  settings->window_scale = 3;
  settings->enable_audio = 1;
  settings->audio_freq = 32040;
  settings->volume = 100;
  settings->player_src[0] = 1;
  settings->deadzone[0] = 25;

  FILE *f = fopen(kSettingsFile, "r");
  if (!f) return;
  char line[1024];
  while (fgets(line, sizeof(line), f)) {
    char *s = trim(line);
    if (!*s || *s == '#' || *s == ';' || *s == '[') continue;
    char *eq = strchr(s, '=');
    if (!eq) continue;
    *eq = 0;
    char *key = trim(s), *value = trim(eq + 1);
    for (size_t i = 0; i < sizeof(kInts) / sizeof(kInts[0]); i++) {
      if (strcmp(key, kInts[i].key)) continue;
      int v = atoi(value);
      if (v < kInts[i].min) v = kInts[i].min;
      if (v > kInts[i].max) v = kInts[i].max;
      *int_field(settings, &kInts[i]) = v;
    }
    if (!strcmp(key, "Player1Gamepad"))
      snprintf(settings->player_gamepad_guid[0],
               sizeof(settings->player_gamepad_guid[0]), "%s", value);
  }
  fclose(f);
}

int smrpg_settings_save(const RecompLauncherCSettings *settings) {
  FILE *f = fopen(kSettingsFile, "w");
  if (!f) return 0;
  fprintf(f,
          "# Super Mario RPG Recomp settings, written by the launcher.\n"
          "# Shaders live in shaders.ini, controls in keybinds.ini.\n"
          "# SkipLauncher = 1 boots straight into the game; start with\n"
          "# --launcher (or untick it in the Tab menu) to get it back.\n\n"
          "[Launcher]\n");
  RecompLauncherCSettings copy = *settings;
  for (size_t i = 0; i < sizeof(kInts) / sizeof(kInts[0]); i++)
    fprintf(f, "%s = %d\n", kInts[i].key, *int_field(&copy, &kInts[i]));
  fprintf(f, "Player1Gamepad = %s\n", settings->player_gamepad_guid[0]);
  return fclose(f) == 0;
}
