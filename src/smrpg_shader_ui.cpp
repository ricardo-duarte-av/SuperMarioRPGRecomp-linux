#include "smrpg_shader_ui.h"

#include "smrpg_shader.h"
#include "smrpg_video.h"

#include "imgui.h"
#include "imgui_impl_opengl3.h"
#if SNESRECOMP_SDL3
#include "imgui_impl_sdl3.h"
#define ImplSDL_InitForOpenGL ImGui_ImplSDL3_InitForOpenGL
#define ImplSDL_Shutdown ImGui_ImplSDL3_Shutdown
#define ImplSDL_NewFrame ImGui_ImplSDL3_NewFrame
#define ImplSDL_ProcessEvent ImGui_ImplSDL3_ProcessEvent
#else
#include "imgui_impl_sdl2.h"
#define ImplSDL_InitForOpenGL ImGui_ImplSDL2_InitForOpenGL
#define ImplSDL_Shutdown ImGui_ImplSDL2_Shutdown
#define ImplSDL_NewFrame ImGui_ImplSDL2_NewFrame
#define ImplSDL_ProcessEvent ImGui_ImplSDL2_ProcessEvent
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace {

/* ---- preset catalogue ---------------------------------------------------
 * Same rules as the launcher's Shader dropdown: bundled presets beside the
 * executable plus ./assets/shaders, named by a stable "assets/shaders/..."
 * path; "_private", ".dot" and the per-pass "shaders/", "resources/" and
 * "shader-files/" folders are hidden. */

struct Preset {
  std::string label, category, path;
};


/* Catalogue names are lower-case file names; restore the usual spelling of
 * the acronyms and scaler names in them ("crt-lottes" -> "CRT Lottes"). */
std::string fix_word(const std::string& w) {
    const char* const kWords[][2] = {
        {"crt", "CRT"}, {"ntsc", "NTSC"}, {"pal", "PAL"}, {"vhs", "VHS"},
        {"lcd", "LCD"}, {"gba", "GBA"}, {"gbc", "GBC"}, {"gb", "GB"},
        {"dmg", "DMG"}, {"nds", "NDS"}, {"psp", "PSP"}, {"fsr", "FSR"},
        {"gpu", "GPU"}, {"aa", "AA"}, {"fxaa", "FXAA"}, {"smaa", "SMAA"},
        {"hqx", "HQx"}, {"xbr", "xBR"}, {"xbrz", "xBRZ"}, {"sabr", "SABR"},
        {"nedi", "NEDI"}, {"ddt", "DDT"}, {"bvm", "BVM"}, {"pvm", "PVM"},
        {"rgb", "RGB"}, {"mmj", "MMJ"}, {"sgb", "SGB"}, {"sgba", "SGBA"},
        {"tv", "TV"}, {"4xbrz", "4xBRZ"}, {"5xbrz", "5xBRZ"}, {"6xbrz", "6xBRZ"},
    };
    std::string low = w;
    std::transform(low.begin(), low.end(), low.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    for (const auto& e : kWords)
        if (low == e[0]) return e[1];
    return w;
}

std::string fix_words(const std::string& s) {
    std::string out, word;
    for (char c : s) {
        if (c == ' ' || c == '/') { out += fix_word(word); out += c; word.clear(); }
        else word += c;
    }
    return out + fix_word(word);
}

std::string prettify(std::string s) {
  for (char &c : s)
    if (c == '/' || c == '_' || c == '-') c = ' ';
  bool cap = true;
  for (char &c : s) {
    if (std::isspace((unsigned char)c)) {
      cap = true;
    } else if (cap) {
      c = (char)std::toupper((unsigned char)c);
      cap = false;
    }
  }
  return fix_words(s);
}

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return (char)std::tolower(c); });
  return s;
}

bool hidden(const std::filesystem::path &rel) {
  for (const auto &part : rel.parent_path()) {
    std::string s = part.string();
    if (s.empty()) continue;
    if (s[0] == '_' || s[0] == '.' || s == "shaders" || s == "resources" ||
        s == "shader-files")
      return true;
  }
  std::string leaf = rel.filename().string();
  /* stock.glsl: the libretro catalogue's shared pass-through pass. */
  return leaf.empty() || leaf[0] == '_' || leaf[0] == '.' || rel == "stock.glsl";
}

void scan(const std::filesystem::path &root, std::vector<Preset> &out) {
  std::error_code ec;
  if (!std::filesystem::is_directory(root, ec)) return;
  for (std::filesystem::recursive_directory_iterator it(root, ec), end;
       !ec && it != end; it.increment(ec)) {
    if (!it->is_regular_file(ec)) continue;
    std::string ext = lower(it->path().extension().string());
    if (ext != ".glsl" && ext != ".glslp") continue;
    std::filesystem::path rel = std::filesystem::relative(it->path(), root, ec);
    if (ec) {
      ec.clear();
      continue;
    }
    if (hidden(rel)) continue;
    if (ext == ".glsl") {
      std::filesystem::path preset = it->path();
      preset.replace_extension(".glslp");
      if (std::filesystem::exists(preset, ec)) continue;
    }
    std::string path = "assets/shaders/" + rel.generic_string();
    if (std::any_of(out.begin(), out.end(),
                    [&](const Preset &p) { return p.path == path; }))
      continue;
    std::filesystem::path stem = rel.filename();
    stem.replace_extension();
    out.push_back({prettify(stem.generic_string()),
                   prettify(rel.parent_path().generic_string()), path});
  }
}

std::vector<Preset> g_presets;

void refresh_presets() {
  g_presets.clear();
  scan(std::filesystem::path("assets") / "shaders", g_presets);
#if SNESRECOMP_SDL3
  const char *base = SDL_GetBasePath();
#else
  char *base = SDL_GetBasePath();
#endif
  if (base) {
    scan(std::filesystem::path(base) / "assets" / "shaders", g_presets);
#if !SNESRECOMP_SDL3
    SDL_free(base);
#endif
  }
  std::sort(g_presets.begin(), g_presets.end(), [](const Preset &a, const Preset &b) {
    if (a.category != b.category) return a.category < b.category;
    return a.label < b.label;
  });
}

std::string display_name(const char *path) {
  if (!path || !path[0]) return "None";
  for (const Preset &p : g_presets)
    if (p.path == path) return p.category.empty() ? p.label : p.category + " / " + p.label;
  return std::filesystem::path(path).filename().string();
}

/* Returns true when a different preset (or None) was picked into *path. */
bool preset_combo(const char *id, std::string *path, float width) {
  bool picked = false;
  static char filter[64];
  ImGui::SetNextItemWidth(width);
  ImGui::SetNextWindowSizeConstraints(
      ImVec2(0, 0), ImVec2(FLT_MAX, ImGui::GetMainViewport()->Size.y * 0.6f));
  if (ImGui::BeginCombo(id, display_name(path->c_str()).c_str(),
                        ImGuiComboFlags_HeightLargest)) {
    if (ImGui::IsWindowAppearing()) {
      refresh_presets();
      ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##filter", "Search shaders...", filter, sizeof(filter));
    std::string needle = lower(filter);
    if (needle.empty() && ImGui::Selectable("None", path->empty())) {
      picked = !path->empty();
      path->clear();
    }
    const std::string *category = nullptr;
    for (const Preset &p : g_presets) {
      if (!needle.empty() &&
          lower(p.category + " " + p.label + " " + p.path).find(needle) == std::string::npos)
        continue;
      if (!category || *category != p.category) {
        category = &p.category;
        ImGui::SeparatorText(p.category.empty() ? "General" : p.category.c_str());
      }
      bool selected = p.path == *path;
      ImGui::PushID(p.path.c_str());
      if (ImGui::Selectable(p.label.c_str(), selected) && !selected) {
        *path = p.path;
        picked = true;
      }
      ImGui::PopID();
      if (selected && ImGui::IsWindowAppearing()) ImGui::SetScrollHereY();
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("%s", p.path.c_str());
    }
    ImGui::EndCombo();
  }
  return picked;
}

int decimals_for(float step) {
  if (step <= 0.0f || step >= 1.0f) return step >= 1.0f && std::fabs(step - std::round(step)) < 1e-4f ? 0 : 2;
  int d = (int)std::ceil(-std::log10(step) - 1e-4);
  return std::min(std::max(d, 1), 4);
}

/* The shared parameter list. Returns true when any value changed. */
bool draw_params(SmrpgShaderInfo *info) {
  bool changed = false;
  if (!info->path[0]) {
    ImGui::TextDisabled("No shader selected.");
    return false;
  }
  if (info->error[0]) ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", info->error);
  int controls = 0, modified = 0;
  for (int i = 0; i < info->count; i++) {
    const SmrpgShaderParam *p = &info->params[i];
    if (smrpg_shader_param_is_header(p)) continue;
    controls++;
    if (std::fabs(p->value - p->def) > 1e-6f) modified++;
  }
  ImGui::Text("%d pass%s, %d parameter%s", info->passes, info->passes == 1 ? "" : "es",
              controls, controls == 1 ? "" : "s");
  ImGui::SameLine();
  ImGui::BeginDisabled(modified == 0);
  float reset_w = ImGui::CalcTextSize("Reset all").x + ImGui::GetStyle().FramePadding.x * 2;
  ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(),
                                ImGui::GetContentRegionMax().x - reset_w));
  if (ImGui::Button("Reset all")) {
    smrpg_shader_info_reset(info);
    changed = true;
  }
  ImGui::EndDisabled();
  if (controls == 0) {
    ImGui::TextDisabled("This shader has no adjustable parameters.");
    return changed;
  }
  ImGui::TextDisabled("Ctrl+click a slider to type an exact value.");

  if (!ImGui::BeginTable("##params", 3,
                         ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                             ImGuiTableFlags_PadOuterX))
    return changed;
  ImGui::TableSetupColumn("Parameter", ImGuiTableColumnFlags_WidthStretch, 0.45f);
  ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.55f);
  ImGui::TableSetupColumn("##reset", ImGuiTableColumnFlags_WidthFixed,
                          ImGui::CalcTextSize("Default").x +
                              ImGui::GetStyle().FramePadding.x * 2);
  for (int i = 0; i < info->count; i++) {
    SmrpgShaderParam *p = &info->params[i];
    ImGui::PushID(i);
    ImGui::TableNextRow();
    if (smrpg_shader_param_is_header(p)) {
      ImGui::TableSetColumnIndex(0);
      std::string label = p->label;
      /* Some presets use blank or "----" entries purely as spacing. */
      if (label.find_first_not_of(" -=_:*[]") != std::string::npos)
        ImGui::TextColored(ImVec4(0.95f, 0.8f, 0.35f, 1.0f), "%s", label.c_str());
      ImGui::PopID();
      continue;
    }
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(p->label);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
      ImGui::SetTooltip("%s\nRange %g to %g, step %g, default %g", p->id, p->min,
                        p->max, p->step, p->def);
    ImGui::TableSetColumnIndex(1);
    char fmt[16];
    snprintf(fmt, sizeof(fmt), "%%.%df", decimals_for(p->step));
    float v = p->value;
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("##v", &v, p->min, p->max, fmt)) {
      smrpg_shader_info_set(info, i, v);
      changed = true;
    }
    ImGui::TableSetColumnIndex(2);
    bool is_default = std::fabs(p->value - p->def) <= 1e-6f;
    ImGui::BeginDisabled(is_default);
    if (ImGui::Button("Default")) {
      smrpg_shader_info_set(info, i, p->def);
      changed = true;
    }
    ImGui::EndDisabled();
    ImGui::PopID();
  }
  ImGui::EndTable();
  return changed;
}

/* ---- launcher popup ---------------------------------------------------- */

SmrpgShaderInfo g_launcher_info;

/* ---- in-game overlay --------------------------------------------------- */

struct Overlay {
  ImGuiContext *ctx = nullptr;
  SDL_Window *window = nullptr;
  int *linear = nullptr;
  int *skip_launcher = nullptr;
  bool open = false;
  bool dirty = false;
  std::string path;
  SmrpgShaderInfo info{};
  std::string load_error;
  ImGuiStyle base_style;
  float font_px = 40.0f;
};
Overlay g_overlay;

void overlay_select(const std::string &path) {
  g_overlay.path = path;
  g_overlay.load_error.clear();
  smrpg_shader_info_load(&g_overlay.info, path.c_str());
  if (!SmrpgVideo_LoadShader(path.c_str()))
    g_overlay.load_error =
        "This shader failed to compile on your GPU; showing the plain picture. "
        "See the console log for the compiler message.";
  smrpg_shader_select(path.c_str());
  g_overlay.dirty = true;
}

void overlay_save() {
  if (!g_overlay.dirty) return;
  smrpg_shader_settings_save();
  g_overlay.dirty = false;
}

void apply_scale(float out_h) {
  float scale = std::min(std::max(out_h / 720.0f, 1.0f), 3.0f);
#if SNESRECOMP_SDL3
  float dpi = SDL_GetWindowDisplayScale(g_overlay.window);
  if (dpi > scale) scale = std::min(dpi, 3.0f);
#endif
  ImGuiStyle &style = ImGui::GetStyle();
  style = g_overlay.base_style;
  style.ScaleAllSizes(scale);
  ImGui::GetIO().FontGlobalScale = 18.0f * scale / g_overlay.font_px;
}

}  // namespace

extern "C" void smrpg_shader_ui_launcher_settings(void *, const char *shader_path) {
  if (!shader_path) shader_path = "";
  if (strcmp(g_launcher_info.path, shader_path) != 0 || ImGui::IsWindowAppearing()) {
    refresh_presets();
    smrpg_shader_info_load(&g_launcher_info, shader_path);
  }
  ImGui::TextUnformatted(display_name(shader_path).c_str());
  ImGui::TextDisabled("%s", shader_path);
  ImGui::TextWrapped("Changes are saved immediately. Press Tab in game to adjust "
                     "them with a live preview.");
  ImGui::Separator();
  if (draw_params(&g_launcher_info)) smrpg_shader_settings_save();
}

extern "C" bool SmrpgOverlay_Init(SDL_Window *window, void *gl_context, int *linear,
                                  int *skip_launcher) {
  IMGUI_CHECKVERSION();
  ImGuiContext *previous = ImGui::GetCurrentContext();
  g_overlay.ctx = ImGui::CreateContext();
  ImGui::SetCurrentContext(g_overlay.ctx);
  ImGuiIO &io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;

#if SNESRECOMP_SDL3
  const char *base = SDL_GetBasePath();
#else
  char *base = SDL_GetBasePath();
#endif
  std::string font = std::string(base ? base : "") + "assets/fonts/LatoLatin-Regular.ttf";
#if !SNESRECOMP_SDL3
  SDL_free(base);
#endif
  std::error_code ec;
  if (!std::filesystem::exists(font, ec) ||
      !io.Fonts->AddFontFromFileTTF(font.c_str(), g_overlay.font_px)) {
    ImFontConfig cfg;
    cfg.SizePixels = g_overlay.font_px;
    io.Fonts->AddFontDefault(&cfg);
  }

  ImGui::StyleColorsDark();
  ImGuiStyle &style = ImGui::GetStyle();
  style.WindowRounding = 8.0f;
  style.FrameRounding = 4.0f;
  style.GrabRounding = 4.0f;
  style.PopupRounding = 6.0f;
  style.WindowPadding = ImVec2(14, 12);
  style.ItemSpacing = ImVec2(8, 7);
  style.Colors[ImGuiCol_WindowBg].w = 0.94f;
  g_overlay.base_style = style;

  if (!ImplSDL_InitForOpenGL(window, gl_context) || !ImGui_ImplOpenGL3_Init("#version 330")) {
    ImGui::DestroyContext(g_overlay.ctx);
    g_overlay.ctx = nullptr;
    ImGui::SetCurrentContext(previous);
    return false;
  }
  g_overlay.window = window;
  g_overlay.linear = linear;
  g_overlay.skip_launcher = skip_launcher;
  g_overlay.path = smrpg_shader_selected();
  smrpg_shader_info_load(&g_overlay.info, g_overlay.path.c_str());
  return true;
}

extern "C" void SmrpgOverlay_Shutdown(void) {
  if (!g_overlay.ctx) return;
  overlay_save();
  ImGui::SetCurrentContext(g_overlay.ctx);
  ImGui_ImplOpenGL3_Shutdown();
  ImplSDL_Shutdown();
  ImGui::DestroyContext(g_overlay.ctx);
  g_overlay.ctx = nullptr;
  smrpg_shader_info_free(&g_overlay.info);
}

extern "C" bool SmrpgOverlay_IsOpen(void) { return g_overlay.ctx && g_overlay.open; }

extern "C" void SmrpgOverlay_SetOpen(bool open) {
  if (!g_overlay.ctx || g_overlay.open == open) return;
  g_overlay.open = open;
  if (open) {
    refresh_presets();
    if (!g_overlay.path.empty() && !SmrpgVideo_HasShader() && g_overlay.load_error.empty())
      g_overlay.load_error = "This shader failed to load; showing the plain picture.";
  } else {
    overlay_save();
  }
}

extern "C" bool SmrpgOverlay_WantsText(void) {
  if (!g_overlay.ctx || !g_overlay.open) return false;
  ImGui::SetCurrentContext(g_overlay.ctx);
  return ImGui::GetIO().WantTextInput;
}

extern "C" bool SmrpgOverlay_ProcessEvent(const SDL_Event *event) {
  if (!g_overlay.ctx) return false;
  ImGui::SetCurrentContext(g_overlay.ctx);
  ImplSDL_ProcessEvent(event);
  if (!g_overlay.open) return false;
  switch (event->type) {
    case SDL_KEYDOWN:
    case SDL_KEYUP:
    case SDL_TEXTINPUT:
    case SDL_MOUSEMOTION:
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
    case SDL_MOUSEWHEEL:
    case SDL_CONTROLLERBUTTONDOWN:
    case SDL_CONTROLLERBUTTONUP:
    case SDL_CONTROLLERAXISMOTION:
      return true;
    default:
      return false;
  }
}

extern "C" void SmrpgOverlay_Render(void *) {
  if (!g_overlay.ctx || !g_overlay.open) return;
  ImGui::SetCurrentContext(g_overlay.ctx);
  int out_w = 0, out_h = 0;
  snesrecomp_sdl_get_drawable_size(g_overlay.window, &out_w, &out_h);
  apply_scale((float)out_h);
  ImGui_ImplOpenGL3_NewFrame();
  ImplSDL_NewFrame();
  ImGui::NewFrame();

  const ImGuiViewport *vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(std::min(vp->Size.x * 0.9f, std::max(vp->Size.x * 0.6f, 640.0f)),
                                  vp->Size.y * 0.85f),
                           ImGuiCond_Always);
  bool keep_open = true;
  if (ImGui::Begin("Shaders", &keep_open,
                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
    if (ImGui::IsWindowAppearing()) ImGui::SetWindowFocus();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Shader");
    ImGui::SameLine();
    const ImGuiStyle &st = ImGui::GetStyle();
    float reload_w = ImGui::CalcTextSize("Reload").x + st.FramePadding.x * 2;
    std::string picked = g_overlay.path;
    if (preset_combo("##preset", &picked,
                     ImGui::GetContentRegionAvail().x - reload_w - st.ItemSpacing.x))
      overlay_select(picked);
    ImGui::SameLine();
    ImGui::BeginDisabled(g_overlay.path.empty());
    if (ImGui::Button("Reload")) overlay_select(g_overlay.path);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
      ImGui::SetTooltip("Recompile the preset from disk (for shader authors).");

    if (g_overlay.linear) {
      bool linear = *g_overlay.linear != 0;
      if (ImGui::Checkbox("Bilinear filtering", &linear)) *g_overlay.linear = linear;
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("Smooths the picture without a shader, and the final pass "
                          "of presets that do not choose a filter.");
    }
    if (g_overlay.skip_launcher) {
      bool skip = *g_overlay.skip_launcher != 0;
      ImGui::SameLine(0, ImGui::GetFontSize() * 2);
      if (ImGui::Checkbox("Skip launcher on start", &skip)) *g_overlay.skip_launcher = skip;
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("Boot straight into the game next time. Untick to get the "
                          "launcher back (or start with --launcher).");
    }
    if (!g_overlay.load_error.empty())
      ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", g_overlay.load_error.c_str());

    ImGui::SeparatorText("Parameters");
    float footer = ImGui::GetTextLineHeightWithSpacing() + st.ItemSpacing.y;
    ImGui::BeginChild("##params_scroll", ImVec2(0, -footer), ImGuiChildFlags_NavFlattened);
    if (draw_params(&g_overlay.info)) {
      for (int i = 0; i < g_overlay.info.count; i++)
        SmrpgVideo_SetParam(g_overlay.info.params[i].id, g_overlay.info.params[i].value);
      g_overlay.dirty = true;
    }
    ImGui::EndChild();
    ImGui::TextDisabled("Tab or Esc closes this menu. The game is paused while it is open.");
  }
  ImGui::End();
  if (!keep_open) SmrpgOverlay_SetOpen(false);

  ImGui::Render();
  ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}
