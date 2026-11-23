#version 460

// Resolve the progressive accumulation buffer: exposure, ACES filmic curve,
// sRGB encoding, and a small ordered dither.

layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D accumTex;

layout(push_constant) uniform Push {
    float exposure;
    float invSamples;
    float width;
    float height;
} pc;

vec3 aces(vec3 x) {
    x = max(x, vec3(0.0));
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

float linearToSrgb(float value) {
    float v = clamp(value, 0.0, 1.0);
    return v <= 0.0031308 ? 12.92 * v : 1.055 * pow(v, 1.0 / 2.4) - 0.055;
}

float dither(ivec2 p) {
    uint x = uint(p.x) * 1973u + uint(p.y) * 9277u + 26699u;
    x = (x ^ (x >> 16)) * 0x7feb352du;
    x = (x ^ (x >> 15)) * 0x846ca68bu;
    x = x ^ (x >> 16);
    return float(x & 0x00ffffffu) / 16777216.0;
}

void main() {
    vec2 uv = gl_FragCoord.xy / vec2(pc.width, pc.height);
    vec3 radiance = texture(accumTex, uv).rgb * pc.invSamples;
    vec3 mapped = aces(radiance * pc.exposure);
    mapped = vec3(linearToSrgb(mapped.r), linearToSrgb(mapped.g), linearToSrgb(mapped.b));
    mapped += (dither(ivec2(gl_FragCoord.xy)) - 0.5) / 255.0;
    outColor = vec4(mapped, 1.0);
}
