#version 450

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float tileSeed; // integer valued, random per instance
};

layout(binding = 1) uniform sampler2D blueTexture; // tileable build-time blue noise

// pcg3d — same hash as noise.frag
uvec3 pcg3d(uvec3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    return v;
}

// One of the 8 symmetries of the square, on integer texel coordinates: exact, no resampling
ivec2 symmetry(ivec2 t, int n, uint op) {
    if ((op & 1u) != 0u) t = t.yx;
    if ((op & 2u) != 0u) t.x = n - 1 - t.x;
    if ((op & 4u) != 0u) t.y = n - 1 - t.y;
    return t;
}

void main() {
    // The seed is the blue texture tiled (and cropped at the far edges) with a random
    // symmetry per tile. One texel per physical pixel, so the blue spectrum is preserved
    // inside each tile.
    int n = textureSize(blueTexture, 0).x;
    ivec2 px = ivec2(gl_FragCoord.xy);
    ivec2 tile = px / n;
    uint op = pcg3d(uvec3(uvec2(tile), uint(tileSeed))).x & 7u;

    float v = texelFetch(blueTexture, symmetry(px - tile * n, n, op), 0).r;

    // single channel, only red persists in the R8 seed storage
    fragColor = vec4(v, 0.0, 0.0, 1.0) * qt_Opacity;
}
