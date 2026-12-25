// Offline renderer for the knob filmstrip (Assets/Knobs/KnobFilmstrip.png).
//
// This stands in for the 3D-render step a hardware-style plugin would do in
// Blender / Cinema 4D: every frame is the same knob at a different rotation, lit by
// a light that does NOT move. Baking the frames ahead of time is what lets the
// highlights stay put while the pointer and knurling turn, which a single rotated
// image cannot do.
//
// Build and run from the repo root (macOS; needs only the system zlib):
//   clang++ -std=c++17 -O2 Tools/render_knob_filmstrip.cpp -lz -o build/render_knob_filmstrip
//   ./build/render_knob_filmstrip Assets/Knobs/KnobFilmstrip.png [preview.png]
//
// Output: a vertical strip of square RGBA frames (frame 0 at the top = minimum).
// The editor works out the frame count as height / width, so changing kFrames or
// kFrameSize here needs no code change on the plugin side; re-run, then rebuild.

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
constexpr int   kFrames     = 128;     // UAD-style strips are usually 64-128 frames
constexpr int   kFrameSize  = 192;     // px; drawn at ~85 pt, so this is ~2x art
constexpr int   kSuper      = 4;       // 4x4 supersampling for anti-aliasing
constexpr float kStartDeg   = -135.0f; // must match the slider's rotary range
constexpr float kEndDeg     =  135.0f;
constexpr float kPi         = 3.14159265358979f;

// Geometry, as fractions of the frame's half-width. The knob radius leaves room
// for the drop shadow; the editor reads kKnobRadius back as KnobFilmstrip::knobFraction.
constexpr float kKnobRadius = 0.86f;
constexpr float kCapRadius  = 0.62f;   // flat brushed cap
constexpr float kBevelOuter = 0.70f;   // chamfer from cap down to the skirt
constexpr int   kRidges     = 36;      // knurling around the skirt

struct Vec3
{
    float x, y, z;
    Vec3 operator+ (Vec3 o) const { return { x + o.x, y + o.y, z + o.z }; }
    Vec3 operator- (Vec3 o) const { return { x - o.x, y - o.y, z - o.z }; }
    Vec3 operator* (float s) const { return { x * s, y * s, z * s }; }
    float dot (Vec3 o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3 normalised() const { const float l = std::sqrt (dot (*this)); return { x / l, y / l, z / l }; }
};

struct RGBA { float r = 0, g = 0, b = 0, a = 0; };

float clamp01 (float v) { return std::min (1.0f, std::max (0.0f, v)); }

float smoothstep (float e0, float e1, float v)
{
    const float t = clamp01 ((v - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

// Cheap deterministic hash noise, used for the brushed-metal rings.
float hash1 (int n)
{
    uint32_t h = (uint32_t) n * 747796405u + 2891336453u;
    h = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
    return (float) ((h >> 22u) ^ h) / 4294967295.0f;
}

float ringNoise (float r)
{
    const float f = r * 900.0f;
    const int   i = (int) std::floor (f);
    const float t = f - (float) i;
    return hash1 (i) * (1.0f - t) + hash1 (i + 1) * t;
}

// Light from above and a little to the left (screen y points down). It never
// rotates with the knob: that is the whole point of a pre-rendered strip.
const Vec3 kLight = Vec3 { -0.35f, -0.65f, 0.68f }.normalised();
const Vec3 kView  { 0.0f, 0.0f, 1.0f };
const Vec3 kHalf  = (kLight + kView).normalised();

// Shade one sample of the knob surface at (px, py) in knob-radius units.
// knobAngle is the knob's rotation in radians (0 = pointer straight up).
RGBA shadeKnob (float px, float py, float knobAngle)
{
    const float r = std::sqrt (px * px + py * py);
    if (r > kKnobRadius)
        return {};

    const float rn  = r / kKnobRadius;                 // 0..1 across the knob
    const float phi = std::atan2 (px, -py);            // 0 = up, clockwise positive
    const float local = phi - knobAngle;               // angle in the knob's own frame
    const Vec3 radial  = r > 1e-5f ? Vec3 { px / r, py / r, 0.0f } : Vec3 { 0, 0, 0 };
    const Vec3 tangent { -radial.y, radial.x, 0.0f };

    Vec3  normal { 0.0f, 0.0f, 1.0f };
    Vec3  albedo { 0.085f, 0.095f, 0.115f };          // dark anodised aluminium
    float specStrength = 0.55f;
    float specPower    = 60.0f;
    bool  brushed      = false;

    const float capR   = kCapRadius / kKnobRadius;
    const float bevelR = kBevelOuter / kKnobRadius;

    if (rn < capR)
    {
        // Slightly dished cap with concentric brushing.
        normal = (Vec3 { 0, 0, 1 } - radial * (0.10f * rn / capR)).normalised();
        const float n = ringNoise (rn);
        albedo = Vec3 { 0.115f, 0.125f, 0.145f } * (0.92f + 0.16f * n);
        brushed = true;
        specStrength = 0.9f;
    }
    else if (rn < bevelR)
    {
        // Chamfer falling away from the cap: catches a bright rim of light.
        normal = (radial * 0.85f + Vec3 { 0, 0, 1 }).normalised();
        albedo = { 0.16f, 0.17f, 0.19f };
        specStrength = 1.1f;
        specPower = 35.0f;
    }
    else
    {
        // Knurled skirt: a cone sloping outward, with ridges that turn with the
        // knob. The ridge profile tilts the normal tangentially.
        const float ridge = std::sin (local * (float) kRidges);
        const float edge  = smoothstep (0.93f, 1.0f, rn);   // rounded outer lip
        normal = (radial * (0.45f + 1.6f * edge) + tangent * (0.55f * ridge)
                  + Vec3 { 0, 0, 1 }).normalised();
        albedo = Vec3 { 0.075f, 0.082f, 0.098f } * (0.9f + 0.2f * (0.5f + 0.5f * ridge));
        specStrength = 0.6f;
        specPower = 24.0f;
    }

    const float diffuse = std::max (0.0f, normal.dot (kLight));
    float spec = 0.0f;

    if (brushed)
    {
        // Anisotropic highlight (Kajiya-Kay) for concentric brushing: produces the
        // radial "cone" of light typical of machined knob caps.
        const float th = tangent.dot (kHalf);
        spec = std::pow (std::sqrt (std::max (0.0f, 1.0f - th * th)), 90.0f) * 0.55f
             + std::pow (std::max (0.0f, normal.dot (kHalf)), 140.0f) * 0.35f;
    }
    else
    {
        spec = std::pow (std::max (0.0f, normal.dot (kHalf)), specPower);
    }

    // Fake environment: brighter "sky" above, darker floor below.
    const float env = 0.5f - 0.5f * normal.y;

    Vec3 c = albedo * (0.35f + 0.9f * diffuse) + Vec3 { 1.0f, 1.0f, 1.0f } * (spec * specStrength)
           + Vec3 { 0.05f, 0.06f, 0.08f } * env;

    // Ambient occlusion where the cap meets the bevel and at the base of the skirt.
    const float ao = 1.0f - 0.35f * std::exp (-std::pow ((rn - bevelR) * 40.0f, 2.0f));
    c = c * ao;

    // Painted pointer line on the bevel and skirt (kept off the centre, where the
    // editor draws the value read-out).
    const float along  = px * std::sin (knobAngle) - py * std::cos (knobAngle); // distance along pointer
    const float across = px * std::cos (knobAngle) + py * std::sin (knobAngle);
    const float halfW  = 0.032f;
    if (along > 0.0f && rn > 0.66f && rn < 0.965f && std::fabs (across) < halfW)
    {
        const float paintLight = 0.75f + 0.25f * diffuse;
        c = Vec3 { 0.90f, 0.95f, 1.0f } * paintLight + Vec3 { 1, 1, 1 } * (spec * 0.25f);
    }

    return { clamp01 (c.x), clamp01 (c.y), clamp01 (c.z), 1.0f };
}

// Soft drop shadow, fixed in place (it belongs to the light, not the knob).
float shadowAlpha (float px, float py)
{
    const float d = std::sqrt (px * px + (py - 0.06f) * (py - 0.06f));
    return 0.6f * (1.0f - smoothstep (kKnobRadius - 0.04f, kKnobRadius + 0.13f, d));
}

void renderFrame (float knobAngle, uint8_t* dest, int stride)
{
    const float half = kFrameSize * 0.5f;

    for (int y = 0; y < kFrameSize; ++y)
    {
        uint8_t* row = dest + (size_t) y * (size_t) stride;

        for (int x = 0; x < kFrameSize; ++x)
        {
            // Accumulate premultiplied colour over the supersample grid.
            float pr = 0, pg = 0, pb = 0, pa = 0;

            for (int sy = 0; sy < kSuper; ++sy)
                for (int sx = 0; sx < kSuper; ++sx)
                {
                    const float fx = ((float) x + ((float) sx + 0.5f) / kSuper - half) / half;
                    const float fy = ((float) y + ((float) sy + 0.5f) / kSuper - half) / half;

                    const RGBA k = shadeKnob (fx, fy, knobAngle);
                    const float sa = shadowAlpha (fx, fy) * (1.0f - k.a);

                    pr += k.r * k.a;
                    pg += k.g * k.a;
                    pb += k.b * k.a;
                    pa += k.a + sa;   // shadow is black, so it only adds alpha
                }

            const float inv = 1.0f / (float) (kSuper * kSuper);
            pr *= inv; pg *= inv; pb *= inv; pa *= inv;

            // PNG wants straight (un-premultiplied) alpha.
            const float a = clamp01 (pa);
            const float un = a > 1e-5f ? 1.0f / a : 0.0f;
            row[x * 4 + 0] = (uint8_t) std::lround (clamp01 (pr * un) * 255.0f);
            row[x * 4 + 1] = (uint8_t) std::lround (clamp01 (pg * un) * 255.0f);
            row[x * 4 + 2] = (uint8_t) std::lround (clamp01 (pb * un) * 255.0f);
            row[x * 4 + 3] = (uint8_t) std::lround (a * 255.0f);
        }
    }
}

//------------------------------------------------------------------------------
// Minimal PNG writer (8-bit RGBA, no interlace) on top of zlib.
void putU32 (std::vector<uint8_t>& out, uint32_t v)
{
    out.push_back ((uint8_t) (v >> 24)); out.push_back ((uint8_t) (v >> 16));
    out.push_back ((uint8_t) (v >> 8));  out.push_back ((uint8_t) v);
}

void writeChunk (std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data)
{
    putU32 (out, (uint32_t) data.size());
    const size_t typeStart = out.size();
    out.insert (out.end(), type, type + 4);
    out.insert (out.end(), data.begin(), data.end());
    const uLong crc = crc32 (0L, out.data() + typeStart, (uInt) (out.size() - typeStart));
    putU32 (out, (uint32_t) crc);
}

bool writePng (const std::string& path, int width, int height, const std::vector<uint8_t>& rgba)
{
    // Each scanline is prefixed with a filter byte; "Sub" (1) compresses the
    // smooth gradients noticeably better than no filter.
    const size_t stride = (size_t) width * 4;
    std::vector<uint8_t> raw;
    raw.reserve ((stride + 1) * (size_t) height);

    for (int y = 0; y < height; ++y)
    {
        const uint8_t* src = rgba.data() + (size_t) y * stride;
        raw.push_back (1);
        for (size_t i = 0; i < stride; ++i)
            raw.push_back ((uint8_t) (src[i] - (i >= 4 ? src[i - 4] : 0)));
    }

    uLongf zSize = compressBound ((uLong) raw.size());
    std::vector<uint8_t> z (zSize);
    if (compress2 (z.data(), &zSize, raw.data(), (uLong) raw.size(), 9) != Z_OK)
        return false;
    z.resize (zSize);

    std::vector<uint8_t> out { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
    std::vector<uint8_t> ihdr;
    putU32 (ihdr, (uint32_t) width);
    putU32 (ihdr, (uint32_t) height);
    ihdr.insert (ihdr.end(), { 8, 6, 0, 0, 0 });   // 8-bit, RGBA, deflate, adaptive, no interlace
    writeChunk (out, "IHDR", ihdr);
    writeChunk (out, "IDAT", z);
    writeChunk (out, "IEND", {});

    FILE* f = std::fopen (path.c_str(), "wb");
    if (f == nullptr)
        return false;
    const bool ok = std::fwrite (out.data(), 1, out.size(), f) == out.size();
    std::fclose (f);
    return ok;
}
} // namespace

int main (int argc, char** argv)
{
    const std::string path = argc > 1 ? argv[1] : "Assets/Knobs/KnobFilmstrip.png";
    const int width  = kFrameSize;
    const int height = kFrameSize * kFrames;
    std::vector<uint8_t> pixels ((size_t) width * (size_t) height * 4, 0);

    for (int f = 0; f < kFrames; ++f)
    {
        const float t = (float) f / (float) (kFrames - 1);
        const float deg = kStartDeg + t * (kEndDeg - kStartDeg);
        renderFrame (deg * kPi / 180.0f,
                     pixels.data() + (size_t) f * (size_t) kFrameSize * (size_t) width * 4,
                     width * 4);
    }

    if (! writePng (path, width, height, pixels))
    {
        std::fprintf (stderr, "Failed to write %s\n", path.c_str());
        return 1;
    }

    std::printf ("Wrote %s (%d frames of %dx%d)\n", path.c_str(), kFrames, kFrameSize, kFrameSize);

    // Optional second argument: a contact sheet of five frames side by side over
    // the editor's panel colour, for eyeballing the strip without loading the plugin.
    if (argc > 2)
    {
        const std::array<int, 5> picks { 0, kFrames / 4, kFrames / 2, 3 * kFrames / 4, kFrames - 1 };
        const int sheetW = kFrameSize * (int) picks.size();
        std::vector<uint8_t> sheet ((size_t) sheetW * (size_t) kFrameSize * 4);

        for (size_t p = 0; p < picks.size(); ++p)
            for (int y = 0; y < kFrameSize; ++y)
                for (int x = 0; x < kFrameSize; ++x)
                {
                    const uint8_t* s = pixels.data()
                                     + (((size_t) picks[p] * kFrameSize + (size_t) y) * (size_t) width + (size_t) x) * 4;
                    uint8_t* d = sheet.data() + ((size_t) y * (size_t) sheetW + p * kFrameSize + (size_t) x) * 4;
                    const float a = s[3] / 255.0f;
                    const uint8_t bg[3] = { 0x0d, 0x10, 0x18 };   // ParticlePalette::panelFill
                    for (int c = 0; c < 3; ++c)
                        d[c] = (uint8_t) std::lround (s[c] * a + bg[c] * (1.0f - a));
                    d[3] = 255;
                }

        if (! writePng (argv[2], sheetW, kFrameSize, sheet))
            return 1;
        std::printf ("Wrote preview %s\n", argv[2]);
    }

    return 0;
}
