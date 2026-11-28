// Present shader for the SDL GPU backend: copies the finished frame to the
// window through the game's BRIGHTNESS gamma ramp (gfx::Device::setBrightness).
// The game loads a hardware ramp, for each 8-bit level i,
//   ramp[i] = min((256 i)^g, 65535) / 65535,  g = 1 + (brightness - 0.5) x 0.15,
// so this reads the frame's level and puts that through the same curve.
//
// Register spaces as model.hlsl: fragment samplers t0/s0 space2, fragment
// uniforms b0 space3. No vertex input: one triangle over the screen.

cbuffer PresentUniforms : register(b0, space3)
{
    float4 ramp;  // x: the exponent g
};

[[vk::combinedImageSampler]] [[vk::binding(0, 2)]]
Texture2D<float4> frame : register(t0, space2);
[[vk::combinedImageSampler]] [[vk::binding(0, 2)]]
SamplerState frameSampler : register(s0, space2);

struct VertexOutput
{
    float4 position : SV_Position;
    float2 uv       : TEXCOORD0;
};

VertexOutput VSMain(uint id : SV_VertexID)
{
    // (0,0), (2,0), (0,2) in uv: a triangle covering the screen. Compared,
    // not bit-masked: integer bit operations break the PS Vita's shader
    // compiler.
    VertexOutput o;
    o.uv = float2(id == 1 ? 2.0 : 0.0, id == 2 ? 2.0 : 0.0);
    o.position = float4(o.uv.x * 2.0 - 1.0, 1.0 - o.uv.y * 2.0, 0.0, 1.0);
    return o;
}

float4 PSMain(VertexOutput input) : SV_Target
{
    float4 c = frame.Sample(frameSampler, input.uv);
    // The neutral brightness (g = 1) shows the frame as drawn, as the blit
    // does where there is one; no pow() for every pixel (the PS Vita always
    // presents through here).
    if (ramp.x == 1.0) return float4(c.rgb, 1.0);
    float3 level = round(saturate(c.rgb) * 255.0);
    float3 out_ = min(pow(256.0 * level, ramp.x), 65535.0) / 65535.0;
    return float4(out_, 1.0);
}
