#version 450

layout(location = 0) in vec2 vTexCoords;
layout(location = 1) in vec4 vColour;
layout(location = 2) flat in vec3 vParams;

layout(set = 0, binding = 0) uniform sampler2D uFontAtlas;

layout(location = 0) out vec4 fragColour;

float Median(float r, float g, float b)
{
    return max(min(r, g), min(max(r, g), b));
}

// Coverage of a multi-channel signed distance field texel. The edge is at 0.5; the distance
// range is converted to screen pixels so the edge is anti-aliased over about one pixel at any
// scale.
float MSDFCoverage()
{
    vec3 msd = texture(uFontAtlas, vTexCoords).rgb;
    vec2 screenTexSize = vec2(1.0) / fwidth(vTexCoords);
    float screenPxRange = max(0.5 * dot(vParams.xy, screenTexSize), 1.0);
    float screenPxDistance = screenPxRange * (Median(msd.r, msd.g, msd.b) - 0.5);
    return clamp(screenPxDistance + 0.5, 0.0, 1.0);
}

void main()
{
    float coverage = vParams.z > 0.5 ? MSDFCoverage() : texture(uFontAtlas, vTexCoords).r;
    if (coverage <= 0.0)
        discard;
    fragColour = vec4(vColour.rgb, vColour.a * coverage);
}
