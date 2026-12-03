#pragma once

// The vitaGL backend's uniforms: what a draw hands its program, one struct
// per stage, named field for field as the shaders' uniforms
// (src/gfx/vitagl/shaders/model_vertex.cg, model_fragment.cg; programs.cpp
// finds each by its name).

namespace gfx::vitagl {

struct VertexUniforms {
    float modelViewProjection[16];  // row-major, column vectors (core::Mat4)
    float model[16];
    float vertexOptions[4];  // x: depth bias (scaled), y: 1 tree sway, 2 tree sprite, 3 crowd; w: 1 cornerColours
    float uvTransform[4];    // xy scale, zw offset
    float sway[4][4];        // trees: sway vectors; crowds: the cell's parameters
    float swayWeights[4];
    float viewProjection[16];
    float spriteX[4];  // w: the model's vertical scale
    float spriteY[4];
    float cornerColours[4][4];
    float frame[4];  // x: 1, or -1 for an off-screen frame (drawn upside down)
};

struct FragmentUniforms {
    float tint[4];
    float lightDirection[4];
    float cameraPosition[4];
    float ambient[4];
    float atmosphereLight[3][4];
    float atmosphereDir[3][4];
    float fogColour[4];  // w: 1 = fogged
    float fogParams[4];  // xyz: the camera's forward axis, w: density
    float glassFresnel[4];
    float glassFade[4];
    float paintMetallic[4];
    float paintPearl[4];
    float secondUvScale[4];
    float clipEllipse[4];
    float frameSize[4];
    float treeDiffuse[4];
    float treeAmbient[4];
    float cloudU[4];
    float cloudV[4];
    float cloudOn[4];
    float water[4];
    float waterFrame[4];
    float roadNight[4];
    float alphaRules[4];        // x: 0 = alpha written as 0, else 1; y: 1 = the draw's own environment;
                                // z: 1 = DrawCall::vertexAlpha
    float environmentInset[4];  // x: half a texel of a cube face, of its side
    float lightModel[4];        // y: DrawCall::highlight, z: fade start, w: 1 / (end - start) (0: off)
    float lightParams[4];       // DrawCall::lightParams
    float seaLayer[4];          // Shading::Sea: layer 2's tile (xy), its offset from layer 1's uv (zw)
    float seaSky[4];            // rgb: the zenith colour / 511, w: sea2b's clock
    float seaSun[4];            // rgb: SeaNoShadow's highlight colour
};

struct PresentUniforms {
    float ramp[4];  // x: the brightness exponent
};

} // namespace gfx::vitagl
