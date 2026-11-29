# Local patches to the pinned `snesrecomp` submodule

`tools/ci/build-appimage.sh` applies every `snesrecomp-*.patch` here before
building (idempotently). Drop a patch once the upstream engine carries the fix.

- `snesrecomp-layout-test-optional-config.patch` — the shared AppImage layout
  test requires `config.ini`, which Super Mario RPG never writes. With
  `REQUIRE_CONFIG_INI=0` (set in `tools/linux-release.sh`) the config checks
  are skipped and the seeded mod catalog is used as the proof of anchored state. This
  restores the behaviour of the per-game test removed in 236a3b6.
