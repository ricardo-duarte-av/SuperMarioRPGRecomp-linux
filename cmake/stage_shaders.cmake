# Stages the curated libretro/glsl-shaders catalogue beside the executable.
#
#   cmake -DSRC=<glsl-shaders checkout> -DDST=<exe dir>/assets/shaders -P stage_shaders.cmake
#
# Validated at libretro/glsl-shaders a35069864b4bf30f8c8e740d57206543fb7e745e
# with tools/shader_check.c on NVIDIA and Mesa (llvmpipe). Whole category
# folders are copied because presets reference each other's passes across
# folders; what is left out is either irrelevant to a SNES picture, very large,
# or failed validation on both drivers.

if(NOT SRC OR NOT DST)
    message(FATAL_ERROR "stage_shaders.cmake needs -DSRC=... -DDST=...")
endif()

set(_categories
    anti-aliasing auto-box blurs borders cel crt cubic ddt deblur denoisers dithering
    eagle film fsr gpu handheld hqx interpolation misc motionblur nedi nnedi3
    linear ntsc omniscale pal pixel-art-scaling presets reshade sabr scalefx scalehq
    scalenx scanlines sharpen vhs windowed xbr xbrz xsal xsoft)
# Left out entirely: bezel (2.6 MB of artwork for specific screen layouts),
# procedural (demos that ignore the game), stereoscopic-3d, cut (loader
# tests), nes_raw_palette (NES only), configure (no presets).
# handheld/console-border is Game Boy-sized artwork (7.8 MB). auto-box and
# linear hold no presets but passes other presets use.

# Presets that fail to compile or render on both drivers. Their pass sources
# stay (other presets may share them); only the menu entry is dropped.
set(_blocked
    cel/presets/MMJ_Cel_Shader_3dfx.glslp      # C-style initialisers (GLSL 4.20)
    crt/phosphorlut.glslp                      # same, in blurs/blur-gauss-*
    gpu/powervr2.glslp                         # same
    pal/pal.glslp                              # non-constant array size
    xsal/xbr-lv3-2xsal-lv2-aa.glslp            # GLSL 4.20 syntax
    xsal/xbr-lv3-2xsal-lv2-aa-soft.glslp
    crt/gizmo-crt.glslp                        # mixes gl_FragColor with an
    crt/gizmo-slotmask-crt.glslp               # `out` (needs GLSL 1.10)
    presets/gizmo-crt                          # (folder of gizmo variants)
    ntsc/ntsc-xot.glslp                        # blank on Mesa
    # NES palette decoders (nes_raw_palette is not shipped; wrong on SNES)
    presets/nes-color-decoder+colorimetry+pixellate.glslp
    presets/nes-color-decoder+pixellate.glslp
    presets/tvout/gtu-famicom-240p.glslp
    presets/tvout/tvout+nes-color-decoder.glslp
    presets/tvout/tvout+ntsc-nes.glslp
    presets/tvout+interlacing/gtu-famicom-240p+interlacing.glslp
    presets/tvout+interlacing/tvout+nes-color-decoder+interlacing.glslp
    presets/tvout+interlacing/tvout+ntsc-nes+interlacing.glslp
)

file(MAKE_DIRECTORY "${DST}")
foreach(_cat IN LISTS _categories)
    if(NOT IS_DIRECTORY "${SRC}/${_cat}")
        message(WARNING "glsl-shaders: missing category ${_cat}")
        continue()
    endif()
    file(COPY "${SRC}/${_cat}" DESTINATION "${DST}"
         PATTERN ".git" EXCLUDE
         PATTERN "console-border" EXCLUDE)
endforeach()
# The pass-through pass many presets reference as ../stock.glsl. The menus
# hide it (it is not a look of its own).
file(COPY "${SRC}/stock.glsl" DESTINATION "${DST}")
foreach(_entry IN LISTS _blocked)
    file(REMOVE_RECURSE "${DST}/${_entry}")
endforeach()
