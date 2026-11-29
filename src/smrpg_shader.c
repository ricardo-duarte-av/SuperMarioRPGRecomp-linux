#include "smrpg_shader.h"

#include "desktop/sdl_compat.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char kSettingsFile[] = "shaders.ini";

typedef struct Override {
  char preset[512];
  char id[64];
  float value;
} Override;

static char g_selected[512];
static Override *g_overrides;
static int g_override_count, g_override_cap;

static char *trim(char *s) {
  while (*s && isspace((unsigned char)*s)) s++;
  char *e = s + strlen(s);
  while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
  return s;
}

static char *unquote(char *s) {
  size_t n = strlen(s);
  if (n >= 2 && s[0] == '"' && s[n - 1] == '"') {
    s[n - 1] = 0;
    return s + 1;
  }
  return s;
}

static Override *find_override(const char *preset, const char *id) {
  for (int i = 0; i < g_override_count; i++)
    if (!strcmp(g_overrides[i].preset, preset) && !strcmp(g_overrides[i].id, id))
      return &g_overrides[i];
  return NULL;
}

static void set_override(const char *preset, const char *id, float value) {
  Override *o = find_override(preset, id);
  if (!o) {
    if (g_override_count == g_override_cap) {
      int cap = g_override_cap ? g_override_cap * 2 : 32;
      Override *grown = (Override *)realloc(g_overrides, sizeof(*grown) * cap);
      if (!grown) return;
      g_overrides = grown;
      g_override_cap = cap;
    }
    o = &g_overrides[g_override_count++];
    snprintf(o->preset, sizeof(o->preset), "%s", preset);
    snprintf(o->id, sizeof(o->id), "%s", id);
  }
  o->value = value;
}

static void drop_override(const char *preset, const char *id) {
  for (int i = 0; i < g_override_count; i++) {
    if (!strcmp(g_overrides[i].preset, preset) &&
        (!id || !strcmp(g_overrides[i].id, id))) {
      g_overrides[i--] = g_overrides[--g_override_count];
    }
  }
}

void smrpg_shader_settings_load(void) {
  g_selected[0] = 0;
  g_override_count = 0;
  FILE *f = fopen(kSettingsFile, "r");
  if (!f) return;
  char line[1024], section[512] = "";
  while (fgets(line, sizeof(line), f)) {
    char *s = trim(line);
    if (!*s || *s == '#' || *s == ';') continue;
    if (*s == '[') {
      char *e = strrchr(s, ']');
      if (e) *e = 0;
      snprintf(section, sizeof(section), "%s", trim(s + 1));
      continue;
    }
    char *eq = strchr(s, '=');
    if (!eq) continue;
    *eq = 0;
    char *key = trim(s), *value = unquote(trim(eq + 1));
    if (!strcmp(section, "General")) {
      if (!strcmp(key, "Shader"))
        snprintf(g_selected, sizeof(g_selected), "%s", value);
    } else if (section[0]) {
      set_override(section, key, (float)atof(value));
    }
  }
  fclose(f);
}

static int compare_overrides(const void *a, const void *b) {
  const Override *x = (const Override *)a, *y = (const Override *)b;
  int c = strcmp(x->preset, y->preset);
  return c ? c : strcmp(x->id, y->id);
}

bool smrpg_shader_settings_save(void) {
  FILE *f = fopen(kSettingsFile, "w");
  if (!f) return false;
  fprintf(f,
          "# Super Mario RPG Recomp shader settings.\n"
          "# [General] Shader is the selected preset (empty = no shader).\n"
          "# Every other section is a preset path holding the parameters\n"
          "# changed from that preset's defaults.\n\n"
          "[General]\nShader = %s\n",
          g_selected);
  qsort(g_overrides, (size_t)g_override_count, sizeof(Override), compare_overrides);
  const char *section = NULL;
  for (int i = 0; i < g_override_count; i++) {
    const Override *o = &g_overrides[i];
    if (!section || strcmp(section, o->preset)) {
      section = o->preset;
      fprintf(f, "\n[%s]\n", section);
    }
    fprintf(f, "%s = %g\n", o->id, o->value);
  }
  return fclose(f) == 0;
}

const char *smrpg_shader_selected(void) { return g_selected; }

void smrpg_shader_select(const char *path) {
  snprintf(g_selected, sizeof(g_selected), "%s", path ? path : "");
}

static bool file_exists(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return false;
  fclose(f);
  return true;
}

char *smrpg_shader_resolve(const char *path) {
  if (!path) return NULL;
  if (!strncmp(path, "assets/shaders/", 15)) {
#if SNESRECOMP_SDL3
    const char *base = SDL_GetBasePath();
#else
    char *base = SDL_GetBasePath();
#endif
    if (base) {
      size_t size = strlen(base) + strlen(path) + 1;
      char *full = (char *)malloc(size);
      if (full) {
        snprintf(full, size, "%s%s", base, path);
        if (!file_exists(full)) {
          free(full);
          full = NULL;
        }
      }
#if !SNESRECOMP_SDL3
      SDL_free(base);
#endif
      if (full) return full;
    }
  }
  size_t size = strlen(path) + 1;
  char *copy = (char *)malloc(size);
  if (copy) memcpy(copy, path, size);
  return copy;
}

static char *read_file(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  char *data = n >= 0 ? (char *)malloc((size_t)n + 1) : NULL;
  if (data) {
    size_t got = fread(data, 1, (size_t)n, f);
    data[got] = 0;
  }
  fclose(f);
  return data;
}

/* `rel` relative to the directory holding `file` (absolute `rel` as is). */
static char *sibling_path(const char *file, const char *rel) {
  if (rel[0] == '/' || rel[0] == '\\' || (rel[0] && rel[1] == ':')) {
    char *copy = (char *)malloc(strlen(rel) + 1);
    if (copy) strcpy(copy, rel);
    return copy;
  }
  const char *slash = strrchr(file, '/');
  const char *backslash = strrchr(file, '\\');
  if (backslash > slash) slash = backslash;
  size_t dir = slash ? (size_t)(slash - file + 1) : 0;
  char *out = (char *)malloc(dir + strlen(rel) + 1);
  if (!out) return NULL;
  memcpy(out, file, dir);
  strcpy(out + dir, rel);
  return out;
}

/* Next whitespace-separated token; a "quoted string" is one token. */
static char *next_token(char **s) {
  char *p = *s;
  while (*p && isspace((unsigned char)*p)) p++;
  if (!*p) {
    *s = p;
    return NULL;
  }
  char *start;
  if (*p == '"') {
    start = ++p;
    while (*p && *p != '"') p++;
  } else {
    start = p;
    while (*p && !isspace((unsigned char)*p)) p++;
  }
  if (*p) *p++ = 0;
  *s = p;
  return start;
}

static SmrpgShaderParam *find_param(SmrpgShaderInfo *info, const char *id) {
  for (int i = 0; i < info->count; i++)
    if (!strcmp(info->params[i].id, id)) return &info->params[i];
  return NULL;
}

static void scan_source(SmrpgShaderInfo *info, const char *file, int depth,
                        int *cap) {
  char *data = depth < 8 ? read_file(file) : NULL;
  if (!data) {
    if (!info->error[0])
      snprintf(info->error, sizeof(info->error), "Unable to read %s", file);
    return;
  }
  for (char *line = data, *next; line; line = next) {
    next = strchr(line, '\n');
    if (next) *next++ = 0;
    char *s = trim(line);
    if (!strncmp(s, "#include", 8)) {
      char *rest = s + 8, *name = next_token(&rest);
      if (name) {
        char *inc = sibling_path(file, name);
        if (inc) scan_source(info, inc, depth + 1, cap);
        free(inc);
      }
      continue;
    }
    if (strncmp(s, "#pragma parameter", 17)) continue;
    char *rest = s + 17;
    char *id = next_token(&rest), *label = next_token(&rest);
    char *def = next_token(&rest), *mn = next_token(&rest), *mx = next_token(&rest);
    char *step = next_token(&rest);
    if (!id || !label || !def || !mn || !mx || find_param(info, id)) continue;
    if (info->count == *cap) {
      int grown_cap = *cap ? *cap * 2 : 16;
      SmrpgShaderParam *grown = (SmrpgShaderParam *)realloc(
          info->params, sizeof(*grown) * grown_cap);
      if (!grown) break;
      info->params = grown;
      *cap = grown_cap;
    }
    SmrpgShaderParam *p = &info->params[info->count++];
    memset(p, 0, sizeof(*p));
    snprintf(p->id, sizeof(p->id), "%s", id);
    snprintf(p->label, sizeof(p->label), "%s", trim(label));
    p->def = (float)atof(def);
    p->min = (float)atof(mn);
    p->max = (float)atof(mx);
    p->step = step ? (float)atof(step) : 0.0f;
    if (p->step <= 0.0f && p->max > p->min) p->step = (p->max - p->min) / 100.0f;
  }
  free(data);
}

typedef struct KeyValue {
  char key[64];
  char value[512];
} KeyValue;

static float clamp_param(const SmrpgShaderParam *p, float v) {
  if (smrpg_shader_param_is_header(p)) return p->def;
  if (v < p->min) v = p->min;
  if (v > p->max) v = p->max;
  return v;
}

bool smrpg_shader_info_load(SmrpgShaderInfo *info, const char *path) {
  smrpg_shader_info_free(info);
  snprintf(info->path, sizeof(info->path), "%s", path ? path : "");
  if (!info->path[0]) return true;
  char *file = smrpg_shader_resolve(info->path);
  if (!file) return false;

  int cap = 0;
  size_t len = strlen(file);
  KeyValue *kv = NULL;
  int kv_count = 0, kv_cap = 0;
  if (len >= 5 && !strcmp(file + len - 5, ".glsl")) {
    info->passes = 1;
    scan_source(info, file, 0, &cap);
  } else {
    char *data = read_file(file);
    if (!data) {
      snprintf(info->error, sizeof(info->error), "Unable to read %s", info->path);
      free(file);
      return false;
    }
    for (char *line = data, *next; line; line = next) {
      next = strchr(line, '\n');
      if (next) *next++ = 0;
      char *hash = strchr(line, '#');
      if (hash) *hash = 0;
      char *eq = strchr(line, '=');
      if (!eq) continue;
      *eq = 0;
      if (kv_count == kv_cap) {
        kv_cap = kv_cap ? kv_cap * 2 : 32;
        KeyValue *grown = (KeyValue *)realloc(kv, sizeof(*grown) * kv_cap);
        if (!grown) break;
        kv = grown;
      }
      snprintf(kv[kv_count].key, sizeof(kv[kv_count].key), "%s", trim(line));
      snprintf(kv[kv_count].value, sizeof(kv[kv_count].value), "%s",
               unquote(trim(eq + 1)));
      kv_count++;
    }
    free(data);
    for (int i = 0; i < kv_count; i++)
      if (!strcmp(kv[i].key, "shaders")) info->passes = atoi(kv[i].value);
    for (int pass = 0; pass < info->passes; pass++) {
      char want[16];
      snprintf(want, sizeof(want), "shader%d", pass);
      for (int i = 0; i < kv_count; i++) {
        if (strcmp(kv[i].key, want)) continue;
        char *src = sibling_path(file, kv[i].value);
        if (src) scan_source(info, src, 0, &cap);
        free(src);
        break;
      }
    }
    if (info->passes <= 0)
      snprintf(info->error, sizeof(info->error), "%s is not a GLSL preset",
               info->path);
  }

  for (int i = 0; i < info->count; i++) {
    SmrpgShaderParam *p = &info->params[i];
    for (int k = 0; k < kv_count; k++)
      if (!strcmp(kv[k].key, p->id)) p->def = (float)atof(kv[k].value);
    p->def = clamp_param(p, p->def);
    Override *o = find_override(info->path, p->id);
    p->value = o ? clamp_param(p, o->value) : p->def;
  }
  free(kv);
  free(file);
  return info->error[0] == 0;
}

void smrpg_shader_info_free(SmrpgShaderInfo *info) {
  free(info->params);
  memset(info, 0, sizeof(*info));
}

void smrpg_shader_info_set(SmrpgShaderInfo *info, int index, float value) {
  if (index < 0 || index >= info->count) return;
  SmrpgShaderParam *p = &info->params[index];
  if (smrpg_shader_param_is_header(p)) return;
  if (p->step > 0.0f) value = p->min + roundf((value - p->min) / p->step) * p->step;
  value = clamp_param(p, value);
  p->value = value;
  if (fabsf(value - p->def) <= fabsf(p->step) * 0.001f + 1e-6f)
    drop_override(info->path, p->id);
  else
    set_override(info->path, p->id, value);
}

void smrpg_shader_info_reset(SmrpgShaderInfo *info) {
  drop_override(info->path, NULL);
  for (int i = 0; i < info->count; i++) info->params[i].value = info->params[i].def;
}
