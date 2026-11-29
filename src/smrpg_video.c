#include "smrpg_video.h"

#include "smrpg_shader.h"

#include "gl_core_3_1.h"
#include "glsl_shader.h"
/* glsl_shader.c reads g_config.linear_filtering for a final pass that names
 * no filter. Nothing else in this host uses the shared desktop Config, so
 * this is the only definition. */
#include "desktop/config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Config g_config;

#if SNESRECOMP_SDL3
#define DeleteGlContext SDL_GL_DestroyContext
#else
#define DeleteGlContext SDL_GL_DeleteContext
#endif

static SDL_Window *g_window;
static SDL_GLContext g_context;
static GlslShader *g_shader;
static GlTextureWithSize g_frame;
static GLuint g_vao, g_shader_vao, g_vbo, g_program;
static GLint g_program_texture;

void SmrpgVideo_PrepareAttributes(void) {
  /* Compatibility profile: the libretro GLSL catalogue is written against
   * #version 110-130 with COMPAT_ macros, which core contexts may reject. */
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                      SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
}

static GLuint compile(GLenum type, const char *code) {
  GLuint shader = glCreateShader(type);
  glShaderSource(shader, 1, &code, NULL);
  glCompileShader(shader);
  GLint ok = 0;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[512];
    glGetShaderInfoLog(shader, sizeof(log), NULL, log);
    fprintf(stderr, "[smrpg] presenter shader: %s\n", log);
  }
  return shader;
}

static bool create_context(void) {
  g_context = SDL_GL_CreateContext(g_window);
  if (!g_context) {
    /* Drivers without a 3.3 compatibility context (macOS, some Mesa
     * builds): fall back to core. */
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    g_context = SDL_GL_CreateContext(g_window);
  }
  return g_context != NULL;
}

bool SmrpgVideo_Init(SDL_Window *window) {
  g_window = window;
  if (!create_context()) {
    fprintf(stderr, "[smrpg] OpenGL context unavailable: %s\n", SDL_GetError());
    return false;
  }
  SDL_GL_MakeCurrent(window, g_context);
  ogl_LoadFunctions();
  if (!ogl_IsVersionGEQ(3, 3)) {
    fprintf(stderr, "[smrpg] OpenGL 3.3 is required for shaders\n");
    DeleteGlContext(g_context);
    g_context = NULL;
    return false;
  }
  /* The host paces frames itself (pace_frame), as the SDL renderer did. */
  SDL_GL_SetSwapInterval(0);
  fprintf(stderr, "[smrpg] OpenGL presenter: %s / %s\n",
          (const char *)glGetString(GL_RENDERER),
          (const char *)glGetString(GL_VERSION));

  static const float kQuad[] = {
      /* x, y, u, v (v=0 is the frame's top row) */
      -1.0f, 1.0f, 0.0f, 0.0f, -1.0f, -1.0f, 0.0f, 1.0f,
      1.0f, 1.0f, 1.0f, 0.0f, 1.0f, -1.0f, 1.0f, 1.0f,
  };
  /* The preset loader points its own attributes at its own buffer; keep that
   * state off the blit VAO. */
  glGenVertexArrays(1, &g_shader_vao);
  glGenVertexArrays(1, &g_vao);
  glBindVertexArray(g_vao);
  glGenBuffers(1, &g_vbo);
  glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad, GL_STATIC_DRAW);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)0);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                        (void *)(2 * sizeof(float)));
  glEnableVertexAttribArray(1);
  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);

  GLuint vs = compile(GL_VERTEX_SHADER,
      "#version 330\n"
      "layout(location=0) in vec2 pos; layout(location=1) in vec2 uv;\n"
      "out vec2 tc; void main(){ gl_Position=vec4(pos,0.0,1.0); tc=uv; }\n");
  GLuint fs = compile(GL_FRAGMENT_SHADER,
      "#version 330\n"
      "in vec2 tc; out vec4 color; uniform sampler2D tex;\n"
      "void main(){ color=vec4(texture(tex,tc).rgb,1.0); }\n");
  g_program = glCreateProgram();
  glAttachShader(g_program, vs);
  glAttachShader(g_program, fs);
  glLinkProgram(g_program);
  glDeleteShader(vs);
  glDeleteShader(fs);
  g_program_texture = glGetUniformLocation(g_program, "tex");

  glGenTextures(1, &g_frame.gl_texture);
  return true;
}

void SmrpgVideo_Shutdown(void) {
  if (!g_context) return;
  if (g_shader) GlslShader_Destroy(g_shader);
  g_shader = NULL;
  /* A history-using preset may have handed us one of its ring textures;
   * glDeleteTextures ignores names that are already gone. */
  glDeleteTextures(1, &g_frame.gl_texture);
  glDeleteProgram(g_program);
  glDeleteBuffers(1, &g_vbo);
  glDeleteVertexArrays(1, &g_vao);
  glDeleteVertexArrays(1, &g_shader_vao);
  DeleteGlContext(g_context);
  g_context = NULL;
}

void *SmrpgVideo_Context(void) { return (void *)g_context; }

static void apply_params(const SmrpgShaderInfo *info) {
  for (int i = 0; i < info->count; i++)
    SmrpgVideo_SetParam(info->params[i].id, info->params[i].value);
}

bool SmrpgVideo_LoadShader(const char *path) {
  if (!g_context) return false;
  if (g_shader) {
    GlslShader_Destroy(g_shader);
    g_shader = NULL;
    /* The ring textures went with the shader; start a fresh source. */
    glGenTextures(1, &g_frame.gl_texture);
    g_frame.width = g_frame.height = 0;
  }
  if (!path || !path[0]) return true;
  char *file = smrpg_shader_resolve(path);
  if (file) g_shader = GlslShader_CreateFromFile(file);
  free(file);
  if (!g_shader) {
    fprintf(stderr, "[smrpg] Unable to load shader %s\n", path);
    return false;
  }
  SmrpgShaderInfo info = {0};
  smrpg_shader_info_load(&info, path);
  apply_params(&info);
  smrpg_shader_info_free(&info);
  fprintf(stderr, "[smrpg] Shader: %s (%d passes)\n", path, g_shader->n_pass);
  return true;
}

bool SmrpgVideo_HasShader(void) { return g_shader != NULL; }

void SmrpgVideo_SetParam(const char *id, float value) {
  if (!g_shader) return;
  for (GlslParam *p = g_shader->first_param; p; p = p->next) {
    if (!strcmp(p->id, id)) {
      p->value = value;
      return;
    }
  }
}

void SmrpgVideo_Present(const uint8_t *pixels, int width, int height,
                        double display_aspect, bool linear,
                        SmrpgVideoOverlayFn overlay, void *overlay_ctx) {
  if (!g_context) return;
  int out_w = 0, out_h = 0;
  snesrecomp_sdl_get_drawable_size(g_window, &out_w, &out_h);

  /* A history-using preset swaps g_frame for one of its ring textures after
   * every render, so the upload always (re)specifies whatever it holds now. */
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, g_frame.gl_texture);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  if (g_frame.width == width && g_frame.height == height) {
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_BGRA,
                    GL_UNSIGNED_INT_8_8_8_8_REV, pixels);
  } else {
    /* RGB8: the PPU leaves alpha zero, and presets must read it as opaque. */
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, width, height, 0, GL_BGRA,
                 GL_UNSIGNED_INT_8_8_8_8_REV, pixels);
    g_frame.width = (uint16)width;
    g_frame.height = (uint16)height;
  }

  int draw_w = out_w, draw_h = (int)(out_w / display_aspect + 0.5);
  if (draw_h > out_h) {
    draw_h = out_h;
    draw_w = (int)(out_h * display_aspect + 0.5);
  }
  int x = (out_w - draw_w) / 2, y = (out_h - draw_h) / 2;

  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glDisable(GL_BLEND);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glViewport(0, 0, out_w, out_h);
  glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);

  if (g_shader) {
    g_config.linear_filtering = linear;
    /* Core profiles need a VAO bound for the loader's attribute setup. */
    glBindVertexArray(g_shader_vao);
    GlslShader_Render(g_shader, &g_frame, x, y, draw_w, draw_h);
    glBindVertexArray(0);
  } else {
    glViewport(x, y, draw_w, draw_h);
    GLint filter = linear ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glUseProgram(g_program);
    glUniform1i(g_program_texture, 0);
    glBindVertexArray(g_vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
    glUseProgram(0);
  }

  glViewport(0, 0, out_w, out_h);
  if (overlay) overlay(overlay_ctx);
  SDL_GL_SwapWindow(g_window);
}
