#!/bin/sh
mkdir -p src/shaders/metal src/shaders/wgsl
sokol-shdc -i src/shaders/shaders.glsl -o src/shaders/metal/shaders.glsl.h -l metal_macos
sokol-shdc -i modules/xvg/xvg_shaders.glsl -o src/shaders/metal/xvg_shaders.glsl.h -l metal_macos
sokol-shdc -i src/shaders/shaders.glsl -o src/shaders/wgsl/shaders.glsl.h -l wgsl
sokol-shdc -i modules/xvg/xvg_shaders.glsl -o src/shaders/wgsl/xvg_shaders.glsl.h -l wgsl

shader-hotreloader -i src
