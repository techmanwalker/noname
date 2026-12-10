#version 450

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
};

layout(binding = 1) uniform sampler2D blueTexture; // tileable build-time blue noise

void main() {
    // The seed is the blue texture tiled (and cropped at the far edges). One texel per
    // physical pixel and no resampling, so the blue spectrum is preserved.
    int n = textureSize(blueTexture, 0).x;
    ivec2 px = ivec2(gl_FragCoord.xy);

    float v = texelFetch(blueTexture, px % n, 0).r;

    // single channel, only red persists in the R8 seed storage
    fragColor = vec4(v, 0.0, 0.0, 1.0) * qt_Opacity;
}
