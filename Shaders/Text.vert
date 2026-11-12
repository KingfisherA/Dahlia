#version 450

// Per vertex: unit quad corner in [-1, 1]
layout(location = 0) in vec2 aVertex;
// Per instance (one glyph), in text space: xy = top left, zw = size
layout(location = 1) in vec4 aRect;
// Per instance: atlas uv rect, xy = top left, zw = bottom right
layout(location = 2) in vec4 aUV;
layout(location = 3) in vec4 aColour;

layout(push_constant) uniform PushConstants
{
    mat4 uTransform;
    // xy = MSDF distance range / atlas size, z = 1 for MSDF atlases, 0 for coverage bitmaps
    vec4 uParams;
} pc;

layout(location = 0) out vec2 vTexCoords;
layout(location = 1) out vec4 vColour;
// Passed on so the fragment shader needs no push constants
layout(location = 2) flat out vec3 vParams;

void main()
{
    vec2 corner = (aVertex + vec2(1.0)) * 0.5;

    gl_Position = pc.uTransform * vec4(aRect.xy + corner * aRect.zw, 0.0, 1.0);
    vTexCoords = mix(aUV.xy, aUV.zw, corner);
    vColour = aColour;
    vParams = pc.uParams.xyz;
}
