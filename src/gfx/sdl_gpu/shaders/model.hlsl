// Model shader for the SDL GPU backend: a texture, a tint, simple
// directional lighting with an optional shadow map, and optional alpha test.
//
// Compiled with tools/compile_shaders.py into SPIR-V (Vulkan) and DXIL
// (Direct3D 12). Register spaces follow SDL GPU's rules:
//   vertex samplers   t0/s0, space0 (the frame's depth, for the flares' test)
//   vertex uniforms   b0, space1
//   fragment samplers t0/s0 .. t5/s5 (t2 a cube), space2 (combined image-samplers on Vulkan)
//   fragment uniforms b0, space3
// Vertex inputs use TEXCOORD<location>, matching gfx::Vertex.

cbuffer VertexUniforms : register(b0, space1)
{
    row_major float4x4 modelViewProjection;
    row_major float4x4 model;
    float4 vertexOptions;  // x: depth bias in depth-buffer units (already scaled), y: 1 = tree sway, 2 = tree sprite,
                           // z: 1 = the flares' occlusion test, w: 1 = cornerColours
    float4 uvTransform;    // first UV set: xy scale, zw offset
    float4 sway[4];        // gfx::Shading::Tree: sway vectors (xyz), model space
    float4 swayWeights;    // ... and their weights (the object's random vector)
    row_major float4x4 viewProjection;  // tree sprites: world to clip
    float4 spriteX;        // tree sprites: the camera's sprite axes (world); spriteX.w: the model's vertical scale
    float4 spriteY;
    float4 frameSize;      // the occlusion test: the frame's width and height in pixels
    float4 cornerColours[4];  // a unit quad's corner colours, by its UVs (0,0), (1,0), (0,1), (1,1)
};

// The frame's depth, read by the flares' occlusion test (a dummy otherwise).
[[vk::combinedImageSampler]] [[vk::binding(0, 0)]]
Texture2D<float> sceneDepth : register(t0, space0);
[[vk::combinedImageSampler]] [[vk::binding(0, 0)]]
SamplerState sceneDepthSampler : register(s0, space0);

struct VertexInput
{
    float3 position : TEXCOORD0;
    float3 normal   : TEXCOORD1;
    float4 colour   : TEXCOORD2;
    float2 uv       : TEXCOORD3;
    float2 uv2      : TEXCOORD4;
};

struct VertexOutput
{
    float4 position : SV_Position;
    float3 normal   : TEXCOORD0;
    float4 colour   : TEXCOORD1;
    float2 uv       : TEXCOORD2;
    float3 world    : TEXCOORD3;  // world-space position, for view-dependent effects
    float2 uv2      : TEXCOORD4;
    float4 clip     : TEXCOORD5;  // the clip-space position (Shading::Water reads the screen there)
    float  visible  : TEXCOORD6;  // the occlusion test's share (1 without it)
};

// The flares' visibility test: a 32 x 32-pixel point at `world`,
// depth-tested (LESS_EQUAL, no writes) against the frame; the share of its
// 1024 pixels that pass, pixels off the frame not counting. Only in the
// flares' own vertex shader (VSMain compiled with ENGSTROM_OCCLUSION,
// tools/compile_shaders.py): a texture read in a loop is what the PS Vita's
// shader compiler fails on, and every other draw is spared it.
float occlusionShare(float3 world)
{
    float4 q = mul(viewProjection, float4(world, 1.0));
    if (q.w <= 0.0) return 0.0;
    float depth = q.z / q.w;
    if (depth > 1.0) return 0.0;
    float2 ndc = q.xy / q.w;
    float2 centre = float2((ndc.x * 0.5 + 0.5) * frameSize.x, (0.5 - ndc.y * 0.5) * frameSize.y);
    float2 first = ceil(centre - 16.5);  // the pixels whose centres lie within the square
    float passed = 0.0;
    // In floats, each pixel read at its centre with the point sampler (what
    // Load reads): integer arithmetic breaks the PS Vita's shader compiler.
    for (float y = 0.0; y < 32.0; y += 1.0)
    {
        for (float x = 0.0; x < 32.0; x += 1.0)
        {
            float2 p = first + float2(x, y);
            if (any(p < 0.0) || any(p >= frameSize.xy)) continue;
            if (depth <= sceneDepth.SampleLevel(sceneDepthSampler, (p + 0.5) / frameSize.xy, 0.0)) passed += 1.0;
        }
    }
    return passed / 1024.0;
}

VertexOutput VSMain(VertexInput input)
{
    VertexOutput output;
    float3 position = input.position;
    if (vertexOptions.y == 1.0)
    {
        // Trees, after Material_TreeStandard.fxo (vs_1_1): the vertex moves
        // by its distance from the origin x its colour (a weight per axis)
        // x the weighted sum of the sway vectors.
        float3 s = swayWeights.x * sway[0].xyz + swayWeights.y * sway[1].xyz + swayWeights.z * sway[2].xyz +
                   swayWeights.w * sway[3].xyz;
        position += length(input.position) * s * input.colour.rgb;
    }
    output.position = mul(modelViewProjection, float4(position, 1.0));
    if (vertexOptions.y == 2.0)
    {
        // Tree sprites, after Material_TreeSprite.fxo (vs_1_1): the weights
        // are the vertex colour + the object's weights - 1 (no per-axis
        // factor); then, in the world, the vertex goes out along the sprite
        // axes by its second UV set x the model's scale. The depth is the
        // anchor's (oPos.zw from the unmoved vertex).
        float4 w = input.colour + swayWeights - 1.0;
        float3 s = w.x * sway[0].xyz + w.y * sway[1].xyz + w.z * sway[2].xyz + w.w * sway[3].xyz;
        position = input.position + length(input.position) * s;
        float2 offset = input.uv2 * spriteX.w;
        float3 world = mul(model, float4(position, 1.0)).xyz + spriteX.xyz * offset.x + spriteY.xyz * offset.y;
        float4 anchor = mul(modelViewProjection, float4(input.position, 1.0));
        float4 clip = mul(viewProjection, float4(world, 1.0));
        output.position = float4(clip.xy, anchor.zw);
        output.world = world;
    }
    float2 uv = input.uv * uvTransform.xy + uvTransform.zw;
    if (vertexOptions.y == 3.0)
    {
        // Crowds, after Material_CrowdSprite(Anim).fxo (vs_1_1): the corner
        // goes out from the anchor along the camera's level right axis and
        // straight up by its second UV set x the model's scale. The cell:
        // sway[0] = (X, Y, Part, animated), sway[1] = (min fps, max fps, time).
        // The static program takes its column from the alpha, its row from
        // the Part channel; the animated one its column from the channel,
        // its rate from the alpha, its row ping-ponging 0..Y-1..0 in time.
        float2 offset = input.uv2 * spriteX.w;
        float3 world = mul(model, float4(input.position, 1.0)).xyz + spriteX.xyz * offset.x + float3(0, offset.y, 0);
        output.position = mul(viewProjection, float4(world, 1.0));
        output.world = world;
        float x = sway[0].x, y = sway[0].y;
        int part = (int)sway[0].z;
        float channel = part == 0 ? input.colour.r : part == 1 ? input.colour.g : input.colour.b;
        float2 cell;
        if (sway[0].w == 0.0)
        {
            cell = float2(floor(input.colour.a * x), floor(channel * y));
        }
        else
        {
            float fps = sway[1].x + input.colour.a * (sway[1].y - sway[1].x);
            float k = floor(2.0 * frac(fps * sway[1].z / (2.0 * y)) * y);
            cell = float2(floor(channel * x), k < y ? k : 2.0 * y - 1.0 - k);
        }
        uv = (input.uv + cell) / float2(x, y);
    }
    output.clip = output.position;
    output.position.z -= vertexOptions.x * output.position.w;  // constant offset in depth after the divide
    output.normal = mul((float3x3)model, input.normal);
    output.colour = input.colour;
    if (vertexOptions.w == 1.0)
        output.colour = cornerColours[(input.uv.x > 0.5 ? 1 : 0) + (input.uv.y > 0.5 ? 2 : 0)];
    output.uv = uv;
    output.uv2 = input.uv2;
    if (vertexOptions.y != 2.0 && vertexOptions.y != 3.0) output.world = mul(model, float4(position, 1.0)).xyz;
    output.visible = 1.0;
#ifdef ENGSTROM_OCCLUSION
    if (vertexOptions.z == 1.0 && input.uv2.x > 0.0)
    {
        // The flare's test point rides in the normal; the sun shows whole
        // when any of it passes (mode 2).
        float share = occlusionShare(input.normal);
        output.visible = input.uv2.x == 2.0 ? (share > 0.0 ? 1.0 : 0.0) : share;
    }
#endif
    return output;
}

[[vk::combinedImageSampler]] [[vk::binding(0, 2)]]
Texture2D albedoTexture : register(t0, space2);
[[vk::combinedImageSampler]] [[vk::binding(0, 2)]]
SamplerState albedoSampler : register(s0, space2);
[[vk::combinedImageSampler]] [[vk::binding(1, 2)]]
Texture2D secondTexture : register(t1, space2);  // shadow map, or night-light map
[[vk::combinedImageSampler]] [[vk::binding(1, 2)]]
SamplerState secondSampler : register(s1, space2);
[[vk::combinedImageSampler]] [[vk::binding(2, 2)]]
TextureCube environmentTexture : register(t2, space2);  // FrameParams::environmentMap (black without one)
[[vk::combinedImageSampler]] [[vk::binding(2, 2)]]
SamplerState environmentSampler : register(s2, space2);
[[vk::combinedImageSampler]] [[vk::binding(3, 2)]]
Texture2D detailTexture : register(t3, space2);  // DrawCall::detailTexture (road noise), wrapped
[[vk::combinedImageSampler]] [[vk::binding(3, 2)]]
SamplerState detailSampler : register(s3, space2);
[[vk::combinedImageSampler]] [[vk::binding(4, 2)]]
Texture2D cloudTexture : register(t4, space2);  // FrameParams::cloudTexture (the cloud shadows), wrapped
[[vk::combinedImageSampler]] [[vk::binding(4, 2)]]
SamplerState cloudSampler : register(s4, space2);
[[vk::combinedImageSampler]] [[vk::binding(5, 2)]]
Texture2D reflectionTexture : register(t5, space2);  // FrameParams::water.reflection (black without one)
[[vk::combinedImageSampler]] [[vk::binding(5, 2)]]
SamplerState reflectionSampler : register(s5, space2);

cbuffer FragmentUniforms : register(b0, space3)
{
    float4 tint;
    float4 lightDirection;  // xyz: direction the light travels, w: DrawCall::lightScale
    float4 options;         // x: alpha-test threshold (0 = off), y: gfx::DebugView (overlays: -1 =
                            // DrawCall::vertexAlpha), z: gfx::Shading,
                            // w: 1 = light with the atmosphere below
    float4 cameraPosition;  // xyz: world space
    float4 glassFresnel;    // x: front fresnel (face-on), y: side fresnel (edge-on); glass and paint
    float4 glassFade;       // x: start, y: 1 / (end - start) (0 = off), w: base opacity
    float4 paintMetallic;   // rgb: highlight colour, w: specular exponent
    float4 paintPearl;      // rgb: glancing colour, w: shininess (0 = off)
    // gfx::Atmosphere (tracks).
    float4 ambient;                // rgb
    float4 atmosphereLight[3];     // rgb: colour (may be negative)
    float4 atmosphereDir[3];       // xyz: direction the light travels
    float4 fogColour;              // rgb; w: 1 = this draw call is fogged
    float4 fogParams;              // xyz: the camera's forward axis, w: the fog's density (per cm)
    float4 secondUvScale;          // xy: UV scale of the night-light map (BuildingNight)
    float4 clipEllipse;            // overlays: xy centre, zw radii (pixels); z = 0: off
    float4 treeDiffuse;            // Shading::Tree: the lights' factor (rgb)
    float4 treeAmbient;            // ... and the ambient's (rgb)
    float4 cloudU;                 // the cloud shadows' projection: u = world . xyz + w
    float4 cloudV;                 // ... v likewise
    float4 cloudOn;                // x: 1 with a cloud texture
    float4 water;                  // Shading::Water: x front opacity, y side opacity, zw the noise's tiling
    float4 waterFrame;             // x the road's wetness, y the ripple's time, z its phase
    float4 writtenAlpha;           // x: gfx::WrittenAlpha (0 shaded, 1 zero, 2 building), y: 1 with own environment
    float4 roadNight;              // x: Shading::TarmacNight's shine (NightRoadShininess)
    float4 lightModel;             // x: gfx::Lighting, y: DrawCall::highlight, z: fade start,
                                   // w: 1 / (fade end - start) (0: no fade)
    float4 lightParams;            // DrawCall::lightParams
    float4 seaLayer;               // Shading::Sea: layer 2's tile (xy), its offset from layer 1's uv (zw)
    float4 seaSky;                 // rgb: the zenith colour / 511, w: sea2b's clock (seconds / 32)
    float4 seaSun;                 // rgb: SeaNoShadow's highlight colour
};

// DrawCall::scissorEllipse: false outside the 32-sided polygon inscribed
// in the ellipse (vertices every pi/16, as the game's stencil fans).
bool insideClipEllipse(float2 pixel)
{
    if (clipEllipse.z <= 0.0) return true;
    const float step = 3.14159265 / 16.0;
    float2 p = (pixel - clipEllipse.xy) / clipEllipse.zw;
    float angle = atan2(p.y, p.x);
    float mid = (floor(angle / step) + 0.5) * step;  // the edge's middle
    return dot(p, float2(cos(mid), sin(mid))) <= cos(step * 0.5);
}

// The shading kind (gfx::Shading). Each fragment shader variant has it as a
// constant (ENGSTROM_SHADING, tools/compile_shaders.py), so it carries only
// its own kind's code: the PS Vita's shader compiler fails on all of them in
// one shader, and other GPUs run small shaders better too.
#ifdef ENGSTROM_SHADING
#define SHADING float(ENGSTROM_SHADING)
#else
#define SHADING options.z
#endif

// A colour clamped to 0..1, a component at a time: the PS Vita's shader
// compiler crashes on a vector clamp, min or max against a constant vector
// (which saturate() on a vector becomes), not on scalar ones. The light
// loops below are unrolled ([unroll]: no loops, constant indices) and
// selects written as arithmetic for it too.
float3 clamp01(float3 v)
{
    return float3(saturate(v.x), saturate(v.y), saturate(v.z));
}

// Lit surfaces. With an atmosphere, the game's Standard Opaque formula
// (docs/formats/material-programs.md): 2 * texture * (sum of three
// directional lights * shadow map + ambient). Without one, a two-sided
// Lambert with ambient, enough to judge geometry and materials.
float3 light(float3 albedo, float3 normal, float3 shadow)
{
    float3 n = normalize(normal);
    if (options.w == 1.0)
    {
        float3 diffuse = 0.0;
        [unroll] for (int i = 0; i < 3; ++i)
            diffuse += max(dot(n, -atmosphereDir[i].xyz), 0.0) * atmosphereLight[i].rgb;
        return 2.0 * albedo * (diffuse * shadow + ambient.rgb);
    }
    float diffuse = abs(dot(n, -lightDirection.xyz));
    return albedo * (0.35 + 0.65 * diffuse * shadow);
}

// The three lights by the normal, as the vertex shaders sum them.
float3 lights(float3 n)
{
    float3 sum = 0.0;
    [unroll] for (int i = 0; i < 3; ++i)
        sum += max(dot(n, -atmosphereDir[i].xyz), 0.0) * atmosphereLight[i].rgb;
    return sum;
}

// Textured's other lightings (gfx::Lighting), with an atmosphere; their
// vertex colours reach the pixel stage clamped to 0..1, as Direct3D 9's do.
float4 programLight(float4 colour, VertexOutput input, float3 shadow)
{
    float3 n = normalize(input.normal);
    if (lightModel.x == 1.0)
    {
        // Clamped (Standard Alpha Test, Standard Fade-Out): the lights
        // clamped, then the ambient; Fade-Out's alpha fades by the view's
        // depth along the camera's forward axis.
        colour.rgb = 2.0 * colour.rgb * (clamp01(lights(n)) * shadow + ambient.rgb);
        float depth = dot(input.world - cameraPosition.xyz, fogParams.xyz);
        colour.a *= 1.0 - saturate((depth - lightModel.z) * lightModel.w);
    }
    else if (lightModel.x == 2.0)
    {
        colour.rgb *= shadow;  // ShadowOnly: the texture x the shadow map
    }
    else if (lightModel.x == 3.0)
    {
        colour.rgb = 2.0 * colour.rgb * clamp01(ambient.rgb * lightParams.rgb);  // Ambient (AmbientLit)
    }
    else if (lightModel.x == 5.0 || lightModel.x == 6.0 || lightModel.x == 7.0)
    {
        // Shiny (Shiny Opaque) and Reflected (Shiny Unlit Opaque): the
        // environment along the reflected view.
        float3 toCamera = normalize(cameraPosition.xyz - input.world);
        float4 environment = environmentTexture.Sample(environmentSampler, reflect(-toCamera, n));
        if (lightModel.x == 6.0)
        {
            colour.rgb *= environment.rgb;
        }
        else
        {
            float facing = saturate(dot(n, toCamera));
            float f = saturate(facing * lightParams.x + (1.0 - facing) * lightParams.y);
            float k = saturate((f + saturate(4.0 * environment.a * f)) * (1.0 - colour.a));
            float3 lit = 2.0 * colour.rgb * clamp01(ambient.rgb + lights(n));
            colour.rgb = clamp01(k * environment.rgb + (1.0 - k) * lit);
            if (lightModel.x == 7.0)
            {
                // Window (Building): the Opacity faded towards 1 by view depth,
                // and to 1 where the texture is opaque.
                float depth = dot(input.world - cameraPosition.xyz, fogParams.xyz);
                float fade = saturate((depth - lightModel.z) * lightModel.w);
                colour.a = lerp(lerp(lightParams.z, 1.0, fade), 1.0, colour.a);
            }
        }
    }
    else
    {
        // Specular (Specular Opaque): light 1's Blinn highlight (D3D's lit():
        // none where the surface faces away from the light) in the specular
        // colour inside the clamp, and x Specular Highlight added after it.
        float3 toLight = -atmosphereDir[0].xyz;
        float3 halfVector = normalize(normalize(cameraPosition.xyz - input.world) + toLight);
        float nh = dot(n, halfVector);
        float s = dot(n, toLight) > 0.0 && nh > 0.0 ? pow(nh, lightParams.w) : 0.0;
        colour.rgb = 2.0 * colour.rgb * clamp01(ambient.rgb + lights(n) + s * lightParams.rgb) +
                     saturate(s * lightModel.y);
    }
    return colour;
}

// BuildingOpaque by day (Material_BuildingOpaque, BuildingOpaque2b): where
// the texture's alpha is below 1 (windows) up to half its static
// environment, reflected along a view rippled by the noise (x 0.012); alpha
// = the environment's alpha x that share (its fresnel constants are never
// set on PC: 0). Then the colour x the noise's green at uv x 8 (0.94..1.06)
// and x the cloud shadows (cloud.g x 0.7 + 0.5, read 0.05 x red further
// along). Without an environment of its own the colour stays and the alpha
// counts 1. No shadow map.
float4 buildingByDay(float4 colour, float alpha, VertexOutput input)
{
    float3 n = normalize(input.normal);
    float3 lit = options.w == 1.0 ? 2.0 * colour.rgb * clamp01(ambient.rgb + lights(n)) : light(colour.rgb, n, 1.0);
    float share = (1.0 - alpha) * 0.5;
    float4 environment = 1.0;
    if (writtenAlpha.y == 1.0)
    {
        float3 toCamera = normalize(cameraPosition.xyz - input.world);
        float3 ripple = detailTexture.Sample(detailSampler, input.uv).rgb * 2.0 - 0.5;
        environment = environmentTexture.Sample(environmentSampler, reflect(-toCamera, n) + ripple * 0.012);
        lit = clamp01(lerp(lit, environment.rgb, share));
    }
    if (options.w == 1.0)
    {
        lit *= detailTexture.Sample(detailSampler, input.uv * 8.0).g * 0.12 + 0.94;
        if (cloudOn.x == 1.0)
        {
            float2 cloudUv = float2(dot(input.world, cloudU.xyz) + cloudU.w, dot(input.world, cloudV.xyz) + cloudV.w);
            lit *= cloudTexture.Sample(cloudSampler, cloudUv + lit.r * 0.05).g * 0.7 + 0.5;
        }
    }
    return float4(lit, saturate(environment.a * share));
}

float4 shade(VertexOutput input)
{
    float4 texel = albedoTexture.Sample(albedoSampler, input.uv);
    float4 colour = texel * tint;
    if (SHADING == 1.0)
    {
        // Car paint, after Material_CarBody_Paint_NoReflect.fxo (ps_2_x) and
        // the Car Body program (docs/formats/material-programs.md): the base
        // colour shifts to the pearlescent colour at glancing angles; the
        // environment is reflected by a fresnel between side and front,
        // raised where the environment's alpha is bright; metallic paint adds
        // a highlight; the Paint Work texture lays panel lines over it by its
        // alpha; the moving cloud shadows scale the light by cloud.g x 0.7 +
        // 0.5; the Scratch texture over the Paint Work by its alpha x the
        // vertex alpha (the damage); the reflection's direction is
        // jittered by the flake noise (DrawCall::secondTexture, tiled 32
        // times over the UV, no mips): (noise - 0.5) x 0.04.
        float4 scratch = detailTexture.Sample(detailSampler, input.uv);
        float scratched = saturate(scratch.a * input.colour.a);
        texel = float4(lerp(texel.rgb, scratch.rgb, scratched), saturate(texel.a + scratched));
        float3 n = normalize(input.normal);
        float3 toCamera = normalize(cameraPosition.xyz - input.world);
        float facing = saturate(dot(n, toCamera));
        float3 base = tint.rgb;
        if (paintPearl.w > 0.0) base = lerp(paintPearl.rgb, base, pow(facing, paintPearl.w));
        float diffuse = saturate(dot(n, -lightDirection.xyz)) * lightDirection.w;
        float lighting = 0.35 + 0.65 * diffuse;
        if (cloudOn.x == 1.0)
        {
            float2 cloudUv = float2(dot(input.world, cloudU.xyz) + cloudU.w, dot(input.world, cloudV.xyz) + cloudV.w);
            lighting *= cloudTexture.Sample(cloudSampler, cloudUv).g * 0.7 + 0.5;
        }
        float3 halfVector = normalize(toCamera - lightDirection.xyz);
        float specular = pow(saturate(dot(n, halfVector)), max(paintMetallic.w, 1.0)) * lightDirection.w;
        float3 flakes = secondTexture.Sample(secondSampler, input.uv * 32.0).rgb - 0.5;
        float4 environment = environmentTexture.Sample(environmentSampler, reflect(-toCamera, n) + flakes * 0.04);
        float fresnel = saturate(lerp(glassFresnel.y, glassFresnel.x, facing));
        fresnel = saturate(fresnel + saturate(environment.a * fresnel * 4.0));
        float3 lit = base * lighting + environment.rgb * fresnel * lighting + paintMetallic.rgb * specular;
        return float4(lerp(lit, texel.rgb * lighting, texel.a), 1.0);
    }
    else if (SHADING == 2.0)
    {
        // Car glass, after Material_CarGlass.fxo (docs/formats/effects.md):
        // colour as paint; opacity = fresnel between side and front by how
        // directly the glass faces the camera, raised to 1 by the
        // environment's alpha; the environment is reflected where the glass
        // texture is clear; alpha adds the texture's alpha and a distance
        // fade towards opaque. The Scratch texture over it by its alpha x the
        // vertex alpha (the damage), all four channels.
        float4 scratch = detailTexture.Sample(detailSampler, input.uv);
        float4 pane = float4(lerp(tint.rgb, texel.rgb, texel.a), texel.a);
        texel = saturate(lerp(pane, scratch, saturate(scratch.a * input.colour.a)));
        float3 toCameraFull = cameraPosition.xyz - input.world;
        float3 toCamera = normalize(toCameraFull);
        float3 n = normalize(input.normal);
        float facing = abs(dot(n, toCamera));
        float4 environment = environmentTexture.Sample(environmentSampler, reflect(-toCamera, n));
        float opacity = lerp(glassFresnel.y, glassFresnel.x, facing);
        opacity = lerp(opacity, 1.0, environment.a);
        float3 glass = texel.rgb;
        glass = lerp(glass, environment.rgb, (1.0 - texel.a) * opacity);
        float fade = saturate((length(toCameraFull) - glassFade.x) * glassFade.y);
        float fadeOpacity = fade + (1.0 - fade) * glassFade.w;
        colour = float4(glass, saturate(opacity + texel.a + fadeOpacity));
    }
    else if (SHADING == 5.0)
    {
        // Night buildings, after Material_BuildingOpaqueNight.fxo
        // (BuildingOpaqueNight2b): the lit building where the texture's alpha
        // is 1, its night-light map (lit windows, uv / Light-Tile) where the
        // alpha is 0, saturated, x the noise's alpha at uv x 0.2 + 0.6.
        float3 n = normalize(input.normal);
        float3 lit = options.w == 1.0 ? 2.0 * texel.rgb * tint.rgb * clamp01(ambient.rgb + lights(n))
                                      : light(texel.rgb * tint.rgb, n, 1.0);
        float3 windows = secondTexture.Sample(secondSampler, input.uv * secondUvScale.xy).rgb;
        float patches = detailTexture.Sample(detailSampler, input.uv * 0.2).a + 0.6;
        // Alpha: the lit windows' blue x 3.
        return float4(clamp01(lerp(windows, lit, texel.a)) * patches, saturate((1.0 - texel.a) * windows.b * 3.0));
    }
    else if (SHADING == 6.0 && options.w == 1.0)
    {
        // Roads, after Material_Tarmac.fxo's technique road3 (ps_3_0;
        // docs/formats/effects.md): road noise at two world scales brightens
        // the texture; the vertex lights (ambient + three lights) times the
        // shadow map, plus the ambient again unshadowed (g_psAmbientColor);
        // a highlight from the first light, exponent 12 where the texture's
        // alpha is at most 0.75 and 4.5 above, coloured (0.8, 0.8, 0.7) x 3 x
        // shadow x alpha. The moving cloud shadows (cloudcast.dds, projected
        // along the sun) scale the shadow map: (cloud.g x 0.7 + 0.5) x 1.25.
        float3 n = normalize(input.normal);
        float3 shadow = secondTexture.Sample(secondSampler, input.uv2).rgb;
        float fine = detailTexture.Sample(detailSampler, input.world.xz * 0.0225).g * 0.16 + 0.02;
        if (cloudOn.x == 1.0)
        {
            float2 cloudUv = float2(dot(input.world, cloudU.xyz) + cloudU.w, dot(input.world, cloudV.xyz) + cloudV.w);
            shadow *= (cloudTexture.Sample(cloudSampler, cloudUv + float2(fine * 0.025, 0.0)).g * 0.7 + 0.5) * 1.25;
        }
        float coarse = detailTexture.Sample(detailSampler, input.world.xz * 0.000321428583).g * 0.2;
        float3 vertexLight = ambient.rgb;
        [unroll] for (int i = 0; i < 3; ++i)
            vertexLight += max(dot(n, -atmosphereDir[i].xyz), 0.0) * atmosphereLight[i].rgb;
        float3 diffuse = vertexLight * shadow + ambient.rgb;
        float3 halfVector = normalize(normalize(input.world - cameraPosition.xyz) + atmosphereDir[0].xyz);
        float exponent = lerp(4.5, 12.0, step(texel.a, 0.75));  // 12 up to 0.75, else 4.5 (no ?:, clamp01)
        float highlight = saturate(pow(max(dot(-n, halfVector), 0.0), exponent));
        float3 specular = shadow * float3(0.8, 0.8, 0.7) * highlight * texel.a * 3.0;
        float3 road = diffuse * (texel.rgb * tint.rgb + fine + coarse) + specular;
        // Alpha, as road3 computes it: 2 x the texture's alpha x the lit blue.
        return float4(road, saturate(2.0 * texel.a * road.b));
    }
    else if (SHADING == 7.0 && options.w == 1.0)
    {
        // Trees, after Material_TreeStandard.fxo: the vertex colour (oD0) is
        // the three lights x the diffuse factor + the ambient x the ambient
        // factor, clamped to 1; the stage doubles texture x that (MODULATE2X)
        // and takes the texture's alpha. No shadow map.
        if (options.x > 0.0 && texel.a < options.x) discard;
        float3 n = normalize(input.normal);
        float3 lights = 0.0;
        [unroll] for (int i = 0; i < 3; ++i)
            lights += max(dot(n, -atmosphereDir[i].xyz), 0.0) * atmosphereLight[i].rgb;
        float3 vertexColour = clamp01(lights * treeDiffuse.rgb + ambient.rgb * treeAmbient.rgb);
        return float4(2.0 * texel.rgb * vertexColour, texel.a);
    }
    else if (SHADING == 8.0)
    {
        // Puddles, after Material_Water.fxo's SM2 techniques (Water2x;
        // docs/formats/effects.md, "Water"): the mirrored scene read at the
        // pixel's own screen place (projective, D3D's y down), the place and
        // its w moved by a noise scrolling in world space; opacity = the
        // mask's alpha x the noise texture's blue x the wetness x between the
        // side and front opacity, f = (1 - 2 n.v)^2 towards the front. The
        // reflection is brightened by 1 + 4 x its alpha (the sky's
        // luminosity, the streaks, the buildings' glints).
        float4 n = detailTexture.Sample(detailSampler, float2(0.002 * input.world.x + 0.002,
                                                              0.002 * input.world.z + waterFrame.y)) - 0.5;
        float4 c = input.clip;
        float2 scaler = float2(30.0 * sin(waterFrame.z) + 70.0, 40.0 * cos(waterFrame.z) + 60.0);
        float2 p = float2(0.5 * (c.x + c.w), 0.5 * (c.w - c.y)) + n.xy * scaler.x;
        float w = c.w + n.w * scaler.y;
        float4 mirrored = reflectionTexture.Sample(reflectionSampler, p / w);
        float3 reflection = mirrored.rgb * (1.0 + 4.0 * mirrored.a);
        float3 v = normalize(cameraPosition.xyz - input.world);
        float d = saturate(dot(v, normalize(input.normal)));
        float f = saturate((1.0 - 2.0 * d) * (1.0 - 2.0 * d));
        float opacity = waterFrame.x * (f * water.x + (1.0 - f) * water.y);
        float mask = texel.a * secondTexture.Sample(secondSampler, input.uv * water.zw).b;
        return float4(reflection, mask * opacity);
    }
    else if (SHADING == 9.0 && options.w == 1.0)
    {
        // Night roads, after Material_TarmacNight.fxo's road3 (ps_3_0): the
        // vertex lights (ambient + three lights) plus the ambient again, x the
        // shadow map, x 2 x the texture; where the texture's alpha is below 1
        // the frame's mirror, read at the pixel's screen place moved by the
        // camber function (world.xz x 0.0065, centred) x 29.5 (1 - a), times
        // camber.z x (0.1 + (1 - a) / 2) x the shine x 8, saturated. Alpha:
        // the texture's x the blue x 4. (Dry routes have no mirror: black.)
        float3 n = normalize(input.normal);
        float3 shadow = secondTexture.Sample(secondSampler, input.uv2).rgb;
        float3 vertexLight = ambient.rgb;
        [unroll] for (int i = 0; i < 3; ++i)
            vertexLight += max(dot(n, -atmosphereDir[i].xyz), 0.0) * atmosphereLight[i].rgb;
        float3 camber = detailTexture.Sample(detailSampler, input.world.xz * 0.0065).rgb - 0.5;
        float rough = 1.0 - texel.a;
        float4 c = input.clip;
        float2 p = float2(0.5 * (c.x + c.w), 0.5 * (c.w - c.y)) + camber.xy * (29.5 * rough);
        float3 mirrored = reflectionTexture.Sample(reflectionSampler, p / c.w).rgb;
        float3 shine = clamp01(mirrored * roadNight.x * camber.z * (0.5 * rough + 0.1) * 8.0);
        float3 road = 2.0 * texel.rgb * tint.rgb * shadow * (vertexLight + ambient.rgb) + shine;
        return float4(road, saturate(texel.a * road.b * 4.0));
    }
    else if (SHADING == 11.0)
    {
        // Chrome: where the texture is clear, the environment (x colour,
        // doubled); where opaque, the texture lit as the vertex lights do.
        float3 n = normalize(input.normal);
        float3 toCamera = normalize(cameraPosition.xyz - input.world);
        float3 environment = environmentTexture.Sample(environmentSampler, reflect(-toCamera, n)).rgb;
        // (The vertex light, ambient included, reaches the pixel clamped.)
        float3 lit = options.w == 1.0 ? 2.0 * texel.rgb * clamp01(ambient.rgb + lights(n))
                                      : light(texel.rgb, n, float3(1, 1, 1));
        return float4(lerp(2.0 * environment * tint.rgb, lit, texel.a), texel.a);
    }
    else if (SHADING == 12.0)
    {
        // The projected car shadow (Material_BlurredShadow): the vertex
        // colour; alpha its alpha x the mean blue of four taps half a texel
        // of the 256-square silhouette apart.
        const float o = 0.5 / 256.0;
        float b = albedoTexture.Sample(albedoSampler, input.uv + float2(-o, -o)).b +
                  albedoTexture.Sample(albedoSampler, input.uv + float2(-o, o)).b +
                  albedoTexture.Sample(albedoSampler, input.uv + float2(o, o)).b +
                  albedoTexture.Sample(albedoSampler, input.uv + float2(o, -o)).b;
        return float4(input.colour.rgb, input.colour.a * b * 0.25);
    }
    else if (SHADING == 13.0 && options.w == 1.0)
    {
        // The sea (Material_SeaShadow, Material_SeaNoShadow; docs/formats/
        // material-programs.md, "Track programs"). N unnormalised, as the
        // effects' cNormal2World x normal.
        float3 N = input.normal;
        float3 V = normalize(cameraPosition.xyz - input.world);
        if (lightModel.x == 0.0)
        {
            // sea2b: the noise, scrolled by the clock, ripples the normal; the
            // frame's environment along the reflection mixed with the texture by
            // (1 - n'.y) x facing^3, lit by the shadow map + the ambient / 255,
            // x a noise term read at the cloud projection; alpha its blue.
            float T = seaSky.w;
            float f = saturate(dot(N, V));
            float4 n1 = detailTexture.Sample(detailSampler, input.uv + float2(0.0, 1.01 * T));
            float4 n2 = detailTexture.Sample(detailSampler, 3.5 * input.uv + T * float2(0.21, 1.581));
            float2 w = 0.4 * (float2(saturate(n1.r), saturate(n1.g)) - 0.5) * (n2.rg - 0.5);
            float3 rippled = normalize(N + 104.0 * float3(w.x, 0.0, w.y));
            float2 cloudUv = float2(dot(input.world, cloudU.xyz) + cloudU.w, dot(input.world, cloudV.xyz) + cloudV.w);
            float c = detailTexture.Sample(detailSampler, cloudUv + 0.1 * rippled.xz).g;
            float3 shadow = secondTexture.Sample(secondSampler, input.uv2 + 0.1 * rippled.xz).rgb;
            float3 R = 2.0 * N * dot(N, V) - V;
            float3 environment = environmentTexture.Sample(environmentSampler, R - 0.05 * rippled).rgb;
            float ny = saturate(rippled.y);
            float k = (1.0 - ny) * f * f * f;
            float3 sea = (0.6 * c * ny + 0.2) * (shadow + ambient.rgb * (511.0 / 255.0)) *
                         (k * texel.rgb + (1.0 - k) * environment);
            return float4(sea, sea.b);
        }
        // SeaNoShadow: the texture twice (the second layer tiled and scrolled
        // on its own), combined overlay-style, tinted by the zenith colour; the
        // shadowed night effect x the shadow map; then a highlight towards the
        // sun: (2 N.H - 1) x both layers' alpha, H between the view and the sun.
        float4 t1 = albedoTexture.Sample(albedoSampler, input.uv * seaLayer.xy + seaLayer.zw);
        float3 a = clamp01(texel.rgb * t1.rgb);
        float3 b = clamp01((1.0 - texel.rgb) * (1.0 - t1.rgb));
        float3 m = clamp01(a * (1.0 - b) + (1.0 - a) * a);
        m = m * m + (1.0 - m) * seaSky.rgb;
        if (lightModel.x == 2.0) m *= secondTexture.Sample(secondSampler, input.uv2).rgb;
        float3 H = normalize(V - atmosphereDir[0].xyz);
        float r = dot(clamp(N, -1.0, 1.0), H);
        float highlight = saturate((2.0 * r - 1.0) * texel.a * t1.a);
        return float4(m + highlight * seaSun.rgb, 0.0);
    }
    else if (SHADING == 10.0)
    {
        // Crowds: 2 x texture x the ambient x the Ambient-Multiplier (tint.r), saturated.
        if (options.x > 0.0 && texel.a < options.x) discard;
        return float4(2.0 * texel.rgb * clamp01(ambient.rgb * tint.r), texel.a);
    }
    else if (SHADING == 3.0 || SHADING == 4.0)
    {
        // Prelit (lighting in the vertex colour) and Unlit: no light applied.
        if (SHADING == 3.0) colour *= input.colour;
        if (SHADING == 3.0 && options.y < 0.0) colour.a = input.colour.a;  // DrawCall::vertexAlpha
        if (options.x > 0.0 && colour.a < options.x) discard;
        return colour;
    }
    if (options.x > 0.0 && colour.a < options.x)
    {
        discard;
    }
    if (writtenAlpha.x == 2.0) return buildingByDay(colour, texel.a, input);
    // The shadow map (white without one) darkens the diffuse light only.
    float3 shadow = secondTexture.Sample(secondSampler, input.uv2).rgb;
    if (options.w == 1.0 && lightModel.x != 0.0)
        colour = programLight(colour, input, shadow);
    else
        colour.rgb = light(colour.rgb, input.normal, shadow);
    return colour;
}

float4 PSMain(VertexOutput input) : SV_Target
{
    if (!insideClipEllipse(input.position.xy)) discard;
    // Debug views (gfx::DebugView) for checking what the GPU receives.
    if (options.y == 1.0) return float4(normalize(input.normal) * 0.5 + 0.5, 1.0);
    if (options.y == 2.0) return float4(frac(input.uv), 0.0, 1.0);
    if (options.y == 3.0) return float4(input.colour.rgb, 1.0);
    if (options.y == 4.0) return float4(secondTexture.Sample(secondSampler, input.uv2).rgb, 1.0);
    if (options.y == 5.0) return float4(frac(input.uv2), 0.0, 1.0);

    float4 colour = shade(input);
    colour.a *= input.visible;                  // the flares' occlusion test
    if (writtenAlpha.x == 1.0) colour.a = 0.0;  // after shade(): alpha tests have run
    if (fogColour.w == 1.0)
    {
        // The game's exponential fog by the view's depth (D3D table fog,
        // D3DFOG_EXP): the share 1 - exp(-density x depth).
        float depth = max(dot(input.world - cameraPosition.xyz, fogParams.xyz), 0.0);
        float amount = 1.0 - exp(-fogParams.w * depth);
        colour.rgb = lerp(colour.rgb, fogColour.rgb, amount);
    }
    return colour;
}
