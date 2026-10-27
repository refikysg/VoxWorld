#pragma once

// Art presets.
//
// One preset is a complete look: the block palette, the sky time-of-day
// colours, the lighting response, the tone curve and ambient occlusion.
// Switching is instant and live (the console does it), so the same world can be
// compared in several styles without restarting.
//
// The preset is published into the frame constants, so the shaders read it
// every frame.  Anything that changes per-vertex data (palette, under-tree
// shade, AO) needs the affected chunks remeshed; WorldManager notices a preset
// change and rebuilds them over the next frames.

#include "BlockPalette.h"

#include <DirectXMath.h>
#include <cstdint>
#include <string>

struct Preset {
    const char*       id;          // console name
    const char*       name;        // display name
    const char*       description;

    // ---- Palette ---------------------------------------------------------
    Palette palette;

    // ---- Sky and time of day --------------------------------------------
    DirectX::XMFLOAT3 daySky;
    DirectX::XMFLOAT3 duskSky;
    DirectX::XMFLOAT3 nightSky;
    DirectX::XMFLOAT3 sunLow;      // key light near the horizon
    DirectX::XMFLOAT3 sunHigh;     // key light at noon

    // ---- Tone curve (applied after ACES) --------------------------------
    float exposure;
    float saturation;
    float contrast;
    float shadowTintR;             // multiply, dark end
    float shadowTintG;
    float shadowTintB;
    float highlightTintR;          // multiply, bright end
    float highlightTintG;
    float highlightTintB;

    // ---- Voxel light response -------------------------------------------
    float skyLightExponent;
    float blockLightExponent;
    float skyTintWeight;           // how much the key light colours skylight
    DirectX::XMFLOAT3 blockLightColor;
    float blockLightIntensity;     // >1 makes a torch read as a source
    float nightSkyLevel;           // skylight scale at midnight

    // ---- Surface ---------------------------------------------------------
    float aoStrength;              // 0 = off, 1 = full baked AO
    float grassShadeLift;          // how much terrace lips are lifted
    float underTreeShade;          // how dark the ground under a tree is
    float cloudLightResponse;
};

namespace Presets {

int           Count();
const Preset& At(int index);
// Case-insensitive id match; a unique prefix also matches ("cin" -> cinematic).
// -1 when unknown.
int           Find(const std::string& name);
// One line per preset with the active one marked, for the console.
std::string   List();

const Preset& Active();
int           ActiveIndex();

// Applies the preset globally: palette and renderer state.
void Apply(int index);

} // namespace Presets
