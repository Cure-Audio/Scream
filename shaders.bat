if not exist src\shaders\hlsl5 mkdir src\shaders\hlsl5
if not exist src\shaders\wgsl mkdir src\shaders\wgsl
sokol-shdc -i src\shaders\shaders.glsl -o src\shaders\hlsl5\shaders.glsl.h -l hlsl5
sokol-shdc -i modules\xvg\xvg_shaders.glsl -o src\shaders\hlsl5\xvg_shaders.glsl.h -l hlsl5
sokol-shdc -i src\shaders\shaders.glsl -o src\shaders\wgsl\shaders.glsl.h -l wgsl
sokol-shdc -i modules\xvg\xvg_shaders.glsl -o src\shaders\wgsl\xvg_shaders.glsl.h -l wgsl

shader-hotreloader.exe -i src

cmd /k