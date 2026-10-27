#include "Presets.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// ---------------------------------------------------------------------------
// The presets
//
// "vivid" is the historical look of the engine, byte for byte: same palette,
// same sky, same grade.  The others reinterpret the same world.
// ---------------------------------------------------------------------------

const std::vector<Preset>& Table() {
    static const std::vector<Preset> presets = {
        // ---- 1. Vivid: the engine's original look ------------------------
        {
            "vivid", "Vivid",
            "Saturated, sunny, warm grade - the original engine look.",
            // palette
            {
                /* grassDeep  */ {0.260f, 0.440f, 0.090f},
                /* grassLush  */ {0.460f, 0.600f, 0.130f},
                /* grassDry   */ {0.600f, 0.500f, 0.140f},
                /* dirt       */ {0.500f, 0.350f, 0.220f},
                /* stoneCool  */ {0.450f, 0.470f, 0.520f},
                /* stoneWarm  */ {0.560f, 0.540f, 0.500f},
                /* deepStone  */ {0.260f, 0.290f, 0.360f},
                /* gravel     */ {0.500f, 0.490f, 0.470f},
                /* snow       */ {0.800f, 0.850f, 0.920f},
                /* torch      */ {0.950f, 0.700f, 0.280f},
                /* glowstone  */ {1.000f, 0.890f, 0.580f},
                /* noiseScale */ 1.0f,
            },
            {0.24f, 0.53f, 0.96f}, {1.05f, 0.52f, 0.28f}, {0.045f, 0.070f, 0.170f},
            {1.05f, 0.44f, 0.16f}, {1.28f, 1.06f, 0.82f},
            /* exposure    */ 0.76f,
            /* sat contrast*/ 0.86f, 0.80f,
            /* shadow tint */ 1.00f, 0.99f, 1.06f,
            /* hilight tint*/ 1.12f, 1.02f, 0.84f,
            /* light      */ 1.35f, 1.15f, 0.35f,
            /* block col  */ {1.30f, 0.80f, 0.42f},
            /* block int  */ 1.00f,
            /* night sky  */ 0.30f,
            /* AO         */ 1.00f, 0.86f, 0.58f, 1.00f,
        },

        // ---- 2. Pastel: soft, bright, low contrast ----------------------
        {
            "pastel", "Pastel",
            "Soft pastel wash: lifted shadows, gentle saturation, bright sky.",
            {
                /* grassDeep  */ {0.330f, 0.560f, 0.270f},
                /* grassLush  */ {0.480f, 0.680f, 0.360f},
                /* grassDry   */ {0.660f, 0.660f, 0.360f},
                /* dirt       */ {0.620f, 0.520f, 0.430f},
                /* stoneCool  */ {0.560f, 0.600f, 0.680f},
                /* stoneWarm  */ {0.660f, 0.630f, 0.600f},
                /* deepStone  */ {0.400f, 0.430f, 0.520f},
                /* gravel     */ {0.620f, 0.620f, 0.620f},
                /* snow       */ {0.880f, 0.910f, 0.960f},
                /* torch      */ {1.000f, 0.830f, 0.560f},
                /* glowstone  */ {1.000f, 0.940f, 0.740f},
                /* noiseScale */ 0.80f,
            },
            {0.48f, 0.66f, 0.94f}, {1.02f, 0.70f, 0.62f}, {0.090f, 0.130f, 0.240f},
            {1.05f, 0.75f, 0.52f}, {1.20f, 1.13f, 1.03f},
            /* exposure    */ 0.94f,
            /* sat contrast*/ 0.84f, 0.62f,
            /* shadow tint */ 1.02f, 1.00f, 1.03f,
            /* hilight tint*/ 1.02f, 1.02f, 1.00f,
            /* light      */ 1.20f, 1.20f, 0.22f,
            /* block col  */ {1.25f, 0.92f, 0.62f},
            /* block int  */ 1.00f,
            /* night sky  */ 0.42f,
            /* AO         */ 0.60f, 0.92f, 0.72f, 1.00f,
        },

        // ---- 3. Cinematic: cool-warm split, heavy vignette contrast ------
        {
            "cinematic", "Cinematic",
            "Deep shadows, teal shadows against warm highlights, crisper light.",
            {
                /* grassDeep  */ {0.170f, 0.330f, 0.100f},
                /* grassLush  */ {0.360f, 0.500f, 0.140f},
                /* grassDry   */ {0.560f, 0.450f, 0.140f},
                /* dirt       */ {0.420f, 0.300f, 0.200f},
                /* stoneCool  */ {0.350f, 0.400f, 0.460f},
                /* stoneWarm  */ {0.480f, 0.450f, 0.400f},
                /* deepStone  */ {0.200f, 0.220f, 0.300f},
                /* gravel     */ {0.420f, 0.420f, 0.420f},
                /* snow       */ {0.720f, 0.780f, 0.860f},
                /* torch      */ {0.950f, 0.640f, 0.240f},
                /* glowstone  */ {1.000f, 0.850f, 0.520f},
                /* noiseScale */ 1.0f,
            },
            {0.22f, 0.40f, 0.78f}, {1.15f, 0.48f, 0.22f}, {0.020f, 0.035f, 0.090f},
            {1.20f, 0.52f, 0.18f}, {1.22f, 1.02f, 0.86f},
            /* exposure    */ 0.74f,
            /* sat contrast*/ 0.90f, 1.05f,
            /* shadow tint */ 0.90f, 1.02f, 1.20f,
            /* hilight tint*/ 1.14f, 1.02f, 0.86f,
            /* light      */ 1.45f, 1.25f, 0.45f,
            /* block col  */ {1.40f, 0.72f, 0.32f},
            /* block int  */ 1.15f,
            /* night sky  */ 0.22f,
            /* AO         */ 1.00f, 0.80f, 0.48f, 1.00f,
        },

        // ---- 4. Retrowave: neon magenta/violet night --------------------
        {
            "retro", "Retrowave",
            "Neon noons and magenta-violet nights with hot block light.",
            {
                /* grassDeep  */ {0.180f, 0.420f, 0.340f},
                /* grassLush  */ {0.270f, 0.580f, 0.400f},
                /* grassDry   */ {0.470f, 0.500f, 0.360f},
                /* dirt       */ {0.360f, 0.200f, 0.340f},
                /* stoneCool  */ {0.300f, 0.300f, 0.520f},
                /* stoneWarm  */ {0.520f, 0.360f, 0.580f},
                /* deepStone  */ {0.170f, 0.140f, 0.320f},
                /* gravel     */ {0.400f, 0.370f, 0.500f},
                /* snow       */ {0.900f, 0.840f, 0.960f},
                /* torch      */ {1.000f, 0.520f, 0.660f},
                /* glowstone  */ {1.000f, 0.750f, 0.930f},
                /* noiseScale */ 0.85f,
            },
            {0.44f, 0.34f, 0.88f}, {1.18f, 0.38f, 0.62f}, {0.070f, 0.020f, 0.160f},
            {1.30f, 0.36f, 0.50f}, {1.18f, 0.92f, 1.08f},
            /* exposure    */ 0.80f,
            /* sat contrast*/ 1.00f, 0.88f,
            /* shadow tint */ 1.05f, 0.92f, 1.16f,
            /* hilight tint*/ 1.10f, 0.98f, 1.06f,
            /* light      */ 1.30f, 1.10f, 0.50f,
            /* block col  */ {1.30f, 0.95f, 0.65f},
            /* block int  */ 1.15f,
            /* night sky  */ 0.50f,
            /* AO         */ 1.00f, 0.86f, 0.56f, 1.00f,
        },

        // ---- 5. Alpine: cool crisp daylight, dark neutral shadows -------
        {
            "alpine", "Alpine",
            "Cool, crisp, high-contrast daylight with neutral shadows.",
            {
                /* grassDeep  */ {0.200f, 0.360f, 0.220f},
                /* grassLush  */ {0.380f, 0.520f, 0.300f},
                /* grassDry   */ {0.580f, 0.560f, 0.340f},
                /* dirt       */ {0.420f, 0.340f, 0.260f},
                /* stoneCool  */ {0.480f, 0.520f, 0.600f},
                /* stoneWarm  */ {0.560f, 0.560f, 0.580f},
                /* deepStone  */ {0.240f, 0.270f, 0.340f},
                /* gravel     */ {0.520f, 0.530f, 0.550f},
                /* snow       */ {0.900f, 0.940f, 1.000f},
                /* torch      */ {1.000f, 0.760f, 0.400f},
                /* glowstone  */ {1.000f, 0.920f, 0.660f},
                /* noiseScale */ 1.0f,
            },
            {0.30f, 0.56f, 0.90f}, {0.95f, 0.62f, 0.45f}, {0.030f, 0.055f, 0.130f},
            {1.00f, 0.60f, 0.40f}, {1.30f, 1.24f, 1.16f},
            /* exposure    */ 0.82f,
            /* sat contrast*/ 0.82f, 0.95f,
            /* shadow tint */ 0.94f, 1.00f, 1.12f,
            /* hilight tint*/ 1.08f, 1.06f, 1.04f,
            /* light      */ 1.40f, 1.25f, 0.20f,
            /* block col  */ {1.30f, 0.88f, 0.52f},
            /* block int  */ 1.00f,
            /* night sky  */ 0.26f,
            /* AO         */ 1.00f, 0.84f, 0.50f, 1.00f,
        },

        // ---- 6. Noir: achromatic blue-grey, graphic contrast -----------
        {
            "noir", "Noir",
            "Near-monochrome blue-grey with hard graphic contrast and light pools.",
            {
                /* grassDeep  */ {0.22f, 0.28f, 0.30f},
                /* grassLush  */ {0.40f, 0.46f, 0.48f},
                /* grassDry   */ {0.58f, 0.60f, 0.58f},
                /* dirt       */ {0.36f, 0.34f, 0.33f},
                /* stoneCool  */ {0.42f, 0.46f, 0.52f},
                /* stoneWarm  */ {0.52f, 0.52f, 0.52f},
                /* deepStone  */ {0.20f, 0.22f, 0.26f},
                /* gravel     */ {0.46f, 0.46f, 0.47f},
                /* snow       */ {0.88f, 0.90f, 0.94f},
                /* torch      */ {1.000f, 0.880f, 0.640f},
                /* glowstone  */ {1.000f, 0.950f, 0.800f},
                /* noiseScale */ 1.0f,
            },
            {0.30f, 0.40f, 0.55f}, {0.85f, 0.55f, 0.38f}, {0.020f, 0.028f, 0.045f},
            {0.95f, 0.70f, 0.50f}, {1.20f, 1.16f, 1.08f},
            /* exposure    */ 0.72f,
            /* sat contrast*/ 0.12f, 1.15f,
            /* shadow tint */ 0.86f, 0.94f, 1.10f,
            /* hilight tint*/ 1.06f, 1.04f, 1.00f,
            /* light      */ 1.50f, 1.10f, 0.10f,
            /* block col  */ {1.30f, 1.05f, 0.72f},
            /* block int  */ 1.20f,
            /* night sky  */ 0.18f,
            /* AO         */ 1.00f, 0.80f, 0.40f, 1.00f,
        },
    };
    return presets;
}

int g_active = 0;

} // namespace

int Presets::Count() { return static_cast<int>(Table().size()); }

const Preset& Presets::At(int index) {
    if (index < 0 || index >= Count()) return Table()[0];
    return Table()[static_cast<size_t>(index)];
}

int Presets::Find(const std::string& name) {
    std::string needle = name;
    for (char& c : needle) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    for (int i = 0; i < Count(); ++i) {
        std::string id = At(i).id;
        for (char& c : id) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (id == needle) return i;
    }
    // Prefix match ("cin" -> cinematic) only when it is unambiguous.
    int match = -1;
    int matches = 0;
    for (int i = 0; i < Count(); ++i) {
        std::string id = At(i).id;
        for (char& c : id) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (id.rfind(needle, 0) == 0) {
            match = i;
            ++matches;
        }
    }
    return matches == 1 ? match : -1;
}

std::string Presets::List() {
    std::string out;
    for (int i = 0; i < Count(); ++i) {
        const Preset& p = At(i);
        out += (i == g_active) ? "  * " : "    ";
        char line[256];
        std::snprintf(line, sizeof(line), "%-10s %s\n", p.id, p.description);
        out += line;
    }
    return out;
}

const Preset& Presets::Active() { return At(g_active); }

int Presets::ActiveIndex() { return g_active; }

void Presets::Apply(int index) {
    if (index < 0) index = 0;
    if (index >= Count()) index = Count() - 1;
    g_active = index;
    BlockPalette::SetActive(Active().palette);
}
