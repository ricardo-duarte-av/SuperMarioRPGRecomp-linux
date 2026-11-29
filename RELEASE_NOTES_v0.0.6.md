Shaders arrive, and launcher settings now persist between runs.

## What's new

- **Shaders.** About 500 RetroArch GLSL presets are bundled from
  libretro/glsl-shaders: CRT-Lottes, CRT-Royale, CRT-Hyllian, CRT-Guest,
  zfast, NTSC/composite, handheld LCD looks, xBR, xBRZ, ScaleFX, HQx,
  sharp-bilinear and more. Pick one in the launcher's Display settings.
  The dropdown has search and is grouped by family.
- **Shader parameters.** The launcher's new **Settings** button lists the
  selected preset's parameters as sliders, with per-parameter defaults and
  Reset all.
- **In-game shader menu.** Press **Tab** (or the controller's Guide button)
  to change the shader and its parameters with a live preview. The game
  pauses while the menu is open; Tab or Esc closes it.
- **Settings persist.** Window scale, fullscreen, filtering, audio, sample
  rate, volume and Skip launcher are saved to `settings.ini`. Shader choices
  are saved to `shaders.ini`. Both live next to the game.
- **Settings that now take effect.** The sample rate, volume and window
  scale choices are applied; previously the game used 32040 Hz, full volume
  and a 768x576 window regardless.
- **Skip launcher works.** The game boots straight into the last ROM. Untick
  it in the Tab menu, or start with `--launcher`, to get the launcher back.
- **Custom shaders.** Drop your own `.glsl`/`.glslp` files into
  `assets/shaders` next to the game.

## Validation

- Every bundled preset loads and renders through the game's own presenter on
  NVIDIA and on Mesa (llvmpipe), checked with `tools/shader_check.c`. Presets
  that fail on both drivers, and NES-only palette presets, are left out.
- The shared GLSL loader gained three fixes (a `#version` line after a
  licence comment, `aliasN` pass names, and `PassPrev` access to the
  original frame), recovering CRT-Hyllian, xBRZ-crisp, ScaleFX and others.
  The existing shared presets still pass.
- Settings round-trip: a run with Skip launcher, window scale 2, 48000 Hz and
  volume 50 booted directly into the game and kept those values on exit.

## Known limitations

- Shaders need OpenGL 3.3. Without it, or with `SMRPG_VIDEO=sdl`, the game
  uses the previous SDL renderer with no shaders.
- Heavy multi-pass presets (CRT-Royale, NNEDI3) need a capable GPU.
- The analog deadzone and vsync settings are saved but not yet applied.
- Tab is reserved for the shader menu; a game button bound to Tab no longer
  reaches the game.
