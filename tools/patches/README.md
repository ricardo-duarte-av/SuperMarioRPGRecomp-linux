# Local patches to the pinned submodules

`tools/ci/build-appimage.sh` applies every `snesrecomp-*.patch` and
`recomp-ui-*.patch` here to the matching submodule before building
(idempotently). For a local build, apply them once by hand:

```sh
git -C snesrecomp apply ../tools/patches/snesrecomp-glsl-loader-fixes.patch
git -C recomp-ui  apply ../tools/patches/recomp-ui-shader-settings.patch
```

Drop a patch once the upstream repo carries the change.

- `snesrecomp-layout-test-optional-config.patch` — the shared AppImage layout
  test requires `config.ini`, which Super Mario RPG never writes. With
  `REQUIRE_CONFIG_INI=0` (set in `tools/linux-release.sh`) the config checks
  are skipped and the seeded mod catalog is used as the proof of anchored state. This
  restores the behaviour of the per-game test removed in 236a3b6.
- `snesrecomp-glsl-loader-fixes.patch` — the shared GLSL preset loader
  (`runner/src/desktop/glsl_shader.c`): hoists a `#version` line that follows a
  licence comment (CRT-Hyllian and others failed to compile), binds
  `aliasN` pass names and `PassPrev<N>` = original input (xBRZ-crisp, ScaleFX
  and blur-fill rendered black), and widens the uniform-name buffer for long
  alias names.
- `recomp-ui-shader-settings.patch` — the launcher's Shader row: a host
  callback (`GameInfo.draw_shader_settings`) behind a new **Settings** button,
  a search box and per-folder grouping in the dropdown, listing the presets
  bundled beside the executable (inside the AppImage mount) as well as
  `./assets/shaders`, and a cached directory scan instead of one per frame.
