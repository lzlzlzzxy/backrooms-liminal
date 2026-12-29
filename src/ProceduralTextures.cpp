#include "ProceduralTextures.h"
#include "FontData.h"

#include <cmath>
#include <algorithm>
#include <vector>

namespace
{
constexpr float kPi = 3.14159265358979323846f;

inline float clamp01(float x) { return std::clamp(x, 0.0f, 1.0f); }
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth(float a, float b, float x)
{
    float t = clamp01((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
inline float fractf(float x) { return x - std::floor(x); }

inline uint32_t hashU(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

inline float hash2(int x, int y, uint32_t seed)
{
    uint32_t h = hashU(static_cast<uint32_t>(x) * 374761393u +
                       static_cast<uint32_t>(y) * 668265263u +
                       seed * 2246822519u + 3266489917u);
    return static_cast<float>(h >> 8) * (1.0f / 16777216.0f);
}

// Value noise that wraps on a period, so every generated texture tiles.
float valueNoise(float u, float v, int periodX, int periodY, uint32_t seed)
{
    float x = u * periodX;
    float y = v * periodY;
    float xf = std::floor(x), yf = std::floor(y);
    int x0 = static_cast<int>(xf), y0 = static_cast<int>(yf);
    float fx = x - xf, fy = y - yf;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);

    auto at = [&](int ix, int iy) {
        ix = ((ix % periodX) + periodX) % periodX;
        iy = ((iy % periodY) + periodY) % periodY;
        return hash2(ix, iy, seed);
    };
    float a = at(x0, y0), b = at(x0 + 1, y0);
    float c = at(x0, y0 + 1), d = at(x0 + 1, y0 + 1);
    return mixf(mixf(a, b, fx), mixf(c, d, fx), fy);
}

float fbm(float u, float v, int periodX, int periodY, int octaves, float gain, uint32_t seed)
{
    float sum = 0.0f, amp = 0.5f, total = 0.0f;
    int px = periodX, py = periodY;
    for (int o = 0; o < octaves; ++o)
    {
        sum += amp * valueNoise(u, v, px, py, seed + static_cast<uint32_t>(o) * 101u);
        total += amp;
        amp *= gain;
        px *= 2; py *= 2;
    }
    return sum / total;
}

struct PixelSink
{
    std::vector<unsigned char> px;
    int w, h;
    PixelSink(int width, int height) : px(static_cast<size_t>(width) * height * 4), w(width), h(height) {}
    inline void set(int x, int y, float r, float g, float b, float a)
    {
        size_t i = (static_cast<size_t>(y) * w + x) * 4;
        px[i + 0] = static_cast<unsigned char>(clamp01(r) * 255.0f + 0.5f);
        px[i + 1] = static_cast<unsigned char>(clamp01(g) * 255.0f + 0.5f);
        px[i + 2] = static_cast<unsigned char>(clamp01(b) * 255.0f + 0.5f);
        px[i + 3] = static_cast<unsigned char>(clamp01(a) * 255.0f + 0.5f);
    }
};

// ---------------------------------------------------------------- wallpaper
// Yellowed damask wallpaper with vertical stripes, paper fibre, water streaks
// rising from the skirting board and damp patches that also feed the gloss map.
std::vector<unsigned char> makeWallpaper(uint32_t seed)
{
    const int W = 1024, H = 1024;
    PixelSink out(W, H);
    for (int y = 0; y < H; ++y)
    {
        float v = (y + 0.5f) / H; // v = 0 is the bottom of the wall
        for (int x = 0; x < W; ++x)
        {
            float u = (x + 0.5f) / W;

            // Base damask pattern (periodic in u and v).
            float stripe = 0.5f + 0.5f * std::sin(2.0f * kPi * (u * 24.0f + 0.12f * std::sin(2.0f * kPi * v * 2.0f)));
            float band = 0.5f + 0.5f * std::cos(2.0f * kPi * u * 4.0f);
            float mu = fractf(u * 2.0f + 0.5f) - 0.5f;
            float mv = fractf(v * 4.0f + 0.5f) - 0.5f;
            float diamond = std::fabs(mu) * 2.0f + std::fabs(mv) * 1.25f;
            float motif = smooth(0.50f, 0.38f, diamond) * (1.0f - 0.62f * smooth(0.27f, 0.16f, diamond));
            // little central leaves around each medallion
            float leaf = smooth(0.20f, 0.05f, std::sqrt(mu * mu * 4.0f + mv * mv * 9.0f));
            motif = clamp01(motif * 0.85f + leaf * 0.22f);

            float pattern = 0.935f + 0.060f * stripe + 0.035f * band + 0.075f * motif;

            // Paper fibre / paste mottling.
            float fibre = fbm(u, v, 128, 128, 3, 0.55f, seed + 3u);
            float broad = fbm(u, v, 4, 4, 4, 0.55f, seed + 7u);
            float tooth = std::sin(u * 2.0f * kPi * 260.0f) * std::sin(v * 2.0f * kPi * 260.0f);
            float lum = pattern * (0.90f + 0.16f * fibre) * (0.94f + 0.12f * broad) + tooth * 0.008f;

            // Sickly fluorescent yellow. Green is kept close to red so the
            // walls do not drift into orange/sepia under warm lamps.
            float r = 0.772f * lum;
            float g = 0.730f * lum;
            float b = 0.492f * lum;

            // Damp: broad patches, heavy at the skirting, and vertical drips.
            float patchN = fbm(u, v, 3, 3, 5, 0.55f, seed + 11u);
            float patch = smooth(0.49f, 0.67f, patchN);
            float bottomWet = smooth(0.38f, 0.02f, v) * smooth(0.32f, 0.68f, fbm(u, v, 6, 3, 4, 0.55f, seed + 31u));
            float dripN = fbm(u, v, 24, 2, 3, 0.55f, seed + 23u);
            float drips = smooth(0.58f, 0.78f, dripN) * smooth(0.22f, 0.9f, v) * (1.0f - 0.45f * smooth(0.93f, 1.0f, v));
            float tide = patch * (1.0f - patch) * 4.0f; // darker rim of old damp
            float stain = clamp01(patch * 0.62f + bottomWet * 0.62f + drips * 0.50f + tide * 0.12f);

            // Yellow-brown water stains, slightly green in the worst spots.
            r *= (1.0f - stain * 0.50f);
            g *= (1.0f - stain * 0.42f);
            b *= (1.0f - stain * 0.58f);
            float mold = smooth(0.66f, 0.82f, valueNoise(u, v, 128, 128, seed + 41u)) * smooth(0.2f, 0.8f, stain);
            r *= 1.0f - mold * 0.30f;
            g *= 1.0f - mold * 0.24f;
            b *= 1.0f - mold * 0.34f;

            float gloss = clamp01(smooth(0.50f, 0.68f, patchN) * 0.85f + bottomWet * 0.7f + drips * 0.55f);

            // Ceiling cornice: a soft dirty band under the ceiling.
            float cornice = smooth(0.960f, 0.996f, v);
            r = mixf(r, r * 0.78f, cornice);
            g = mixf(g, g * 0.78f, cornice);
            b = mixf(b, b * 0.78f, cornice);

            // Dark wooden skirting board painted into the bottom of the tile.
            if (v < 0.052f)
            {
                float grain = fbm(u, v, 48, 2, 3, 0.55f, seed + 51u);
                float board = 0.80f + 0.25f * grain;
                float topEdge = smooth(0.044f, 0.050f, v); // light catch along the top lip
                float rr = 0.185f * board + topEdge * 0.10f;
                float gg = 0.140f * board + topEdge * 0.085f;
                float bb = 0.082f * board + topEdge * 0.05f;
                float edge = smooth(0.052f, 0.045f, v);
                r = mixf(r, rr, edge);
                g = mixf(g, gg, edge);
                b = mixf(b, bb, edge);
                gloss *= 1.0f - edge * 0.75f;
            }
            out.set(x, y, r, g, b, gloss);
        }
    }
    return out.px;
}

// ---------------------------------------------------------------- carpet
// Moist, threadbare office carpet. Wet patches become dark and glossy.
std::vector<unsigned char> makeCarpet(uint32_t seed)
{
    const int W = 1024, H = 1024;
    PixelSink out(W, H);
    for (int y = 0; y < H; ++y)
    {
        float v = (y + 0.5f) / H;
        for (int x = 0; x < W; ++x)
        {
            float u = (x + 0.5f) / W;
            float broad = fbm(u, v, 3, 3, 5, 0.55f, seed + 2u);
            float medium = fbm(u, v, 24, 24, 4, 0.55f, seed + 5u);
            float pile = valueNoise(u, v, 512, 512, seed + 9u);
            float tufts = valueNoise(u, v, 192, 192, seed + 13u);
            float weave = std::sin(u * 2.0f * kPi * 170.0f) * std::sin(v * 2.0f * kPi * 170.0f);
            float fibre = 0.80f + 0.20f * pile + 0.16f * (tufts - 0.5f) + 0.035f * medium;
            float lum = (0.74f + 0.36f * broad) * fibre + weave * 0.018f;

            float r = 0.445f * lum;
            float g = 0.395f * lum;
            float b = 0.255f * lum;

            // Damp patches / standing water.
            float wetN = fbm(u, v, 4, 4, 5, 0.55f, seed + 21u);
            float wet = smooth(0.46f, 0.64f, wetN);
            float rim = smooth(0.40f, 0.48f, wetN) * (1.0f - smooth(0.48f, 0.58f, wetN));
            // soaked carpet darkens strongly and loses its saturation
            float dr = r * 0.48f + 0.018f, dg = g * 0.50f + 0.016f, db = b * 0.52f + 0.015f;
            r = mixf(r, dr, wet * 0.82f);
            g = mixf(g, dg, wet * 0.82f);
            b = mixf(b, db, wet * 0.82f);
            r *= 1.0f - rim * 0.16f; g *= 1.0f - rim * 0.16f; b *= 1.0f - rim * 0.14f;

            // Mildew speckling inside the dampest parts.
            float mould = smooth(0.62f, 0.80f, valueNoise(u, v, 96, 96, seed + 33u)) * smooth(0.4f, 0.9f, wet);
            r = mixf(r, r * 0.55f, mould * 0.6f);
            g = mixf(g, g * 0.60f, mould * 0.6f);
            b = mixf(b, b * 0.62f, mould * 0.6f);

            float gloss = clamp01(smooth(0.47f, 0.62f, wetN) * 0.96f + 0.06f * tufts * wet);
            out.set(x, y, r, g, b, gloss);
        }
    }
    return out.px;
}

// ---------------------------------------------------------------- ceiling
// 2x2 suspended acoustic tiles per texture tile with stained mineral fibre.
std::vector<unsigned char> makeCeiling(uint32_t seed)
{
    const int W = 1024, H = 1024;
    PixelSink out(W, H);
    for (int y = 0; y < H; ++y)
    {
        float v = (y + 0.5f) / H;
        for (int x = 0; x < W; ++x)
        {
            float u = (x + 0.5f) / W;
            int pu = static_cast<int>(std::floor(u * 2.0f)) & 1;
            int pv = static_cast<int>(std::floor(v * 2.0f)) & 1;
            float panelTint = 0.92f + 0.14f * hash2(pu, pv, seed + 99u);

            float clump = fbm(u, v, 24, 24, 3, 0.55f, seed + 1u);
            float pores = valueNoise(u, v, 384, 384, seed + 4u);
            // Pin-hole perforations typical of mineral-fibre tiles.
            float pinholes = smooth(0.76f, 0.90f, valueNoise(u, v, 256, 256, seed + 6u));
            float grain = 0.84f + 0.16f * clump + 0.17f * (pores - 0.5f) - pinholes * 0.22f;

            float r = 0.690f * grain * panelTint;
            float g = 0.675f * grain * panelTint;
            float b = 0.590f * grain * panelTint;

            // Long-standing water stains with tide rings.
            float stainN = fbm(u, v, 3, 3, 5, 0.55f, seed + 8u);
            float stain = smooth(0.51f, 0.72f, stainN);
            float ring = std::exp(-std::pow((stainN - 0.545f) / 0.022f, 2.0f));
            float sr = r * 0.62f + 0.075f, sg = g * 0.58f + 0.060f, sb = b * 0.46f + 0.035f;
            r = mixf(r, sr, stain * 0.78f);
            g = mixf(g, sg, stain * 0.78f);
            b = mixf(b, sb, stain * 0.78f);
            r *= 1.0f - ring * 0.20f; g *= 1.0f - ring * 0.22f; b *= 1.0f - ring * 0.24f;

            // T-bar suspension grid.
            float bu = std::fabs(fractf(u * 2.0f + 0.5f) - 0.5f) * 0.5f;
            float bv = std::fabs(fractf(v * 2.0f + 0.5f) - 0.5f) * 0.5f;
            float nearLine = std::min(bu, bv);
            float line = 1.0f - smooth(0.0045f, 0.0095f, nearLine);
            float lip = std::exp(-std::pow((nearLine - 0.016f) / 0.006f, 2.0f));
            r = mixf(r * (1.0f - lip * 0.16f), 0.260f, line);
            g = mixf(g * (1.0f - lip * 0.16f), 0.245f, line);
            b = mixf(b * (1.0f - lip * 0.16f), 0.205f, line);

            float gloss = clamp01(smooth(0.55f, 0.72f, stainN) * 0.35f);
            gloss = mixf(gloss, 0.25f, line);
            out.set(x, y, r, g, b, gloss);
        }
    }
    return out.px;
}

// ---------------------------------------------------------------- light panel
// Recessed fluorescent troffer diffuser: two glowing tubes behind prismatic
// plastic, dusty at the edges. Multiplied by the emitter strength in shader.
std::vector<unsigned char> makeLightPanel(uint32_t seed)
{
    const int W = 512, H = 128;
    PixelSink out(W, H);
    for (int y = 0; y < H; ++y)
    {
        float v = (y + 0.5f) / H;
        for (int x = 0; x < W; ++x)
        {
            float u = (x + 0.5f) / W;
            float t1 = std::exp(-std::pow((v - 0.30f) / 0.085f, 2.0f));
            float t2 = std::exp(-std::pow((v - 0.70f) / 0.085f, 2.0f));
            float b = 0.60f + 0.40f * std::max(t1, t2) + 0.06f * (t1 + t2);

            // Prismatic diffuser micro-structure.
            float prism = 0.5f + 0.5f * std::sin(2.0f * kPi * (u * 96.0f) + 0.6f * std::sin(2.0f * kPi * v * 16.0f));
            b *= 0.965f + 0.035f * prism;

            // Soft falloff near the fixture frame and grime in corners.
            float edge = smooth(0.0f, 0.075f, v) * smooth(1.0f, 0.925f, v) *
                         smooth(0.0f, 0.03f, u) * smooth(1.0f, 0.97f, u);
            b *= 0.72f + 0.28f * edge;
            float dust = fbm(u, v, 16, 8, 3, 0.55f, seed + 3u);
            b *= 0.93f + 0.07f * dust;
            // dead insect / dust specks
            float speck = smooth(0.985f, 0.999f, valueNoise(u, v, 128, 32, seed + 9u));
            b *= 1.0f - speck * 0.55f;

            float cr = mixf(1.0f, 1.0f, b);
            float cg = 0.83f + 0.11f * b; // warmer near the darker edges
            float cb = 0.58f + 0.25f * b;
            out.set(x, y, cr * b, cg * b, cb * b, 1.0f);
        }
    }
    return out.px;
}

// ---------------------------------------------------------------- EXIT sign
struct Mask
{
    int w = 0, h = 0;
    std::vector<float> value;
    Mask(int width, int height) : w(width), h(height), value(static_cast<size_t>(width) * height, 0.0f) {}
    float at(int x, int y) const
    {
        if (x < 0 || y < 0 || x >= w || y >= h) return 0.0f;
        return value[static_cast<size_t>(y) * w + x];
    }
};

Mask blurMask(const Mask& src, int radius, int passes)
{
    Mask current = src;
    for (int pass = 0; pass < passes; ++pass)
    {
        Mask next(src.w, src.h);
        const int span = radius * 2 + 1;
        for (int y = 0; y < src.h; ++y)
        {
            for (int x = 0; x < src.w; ++x)
            {
                float sum = 0.0f;
                for (int dy = -radius; dy <= radius; ++dy)
                    for (int dx = -radius; dx <= radius; ++dx)
                        sum += current.at(x + dx, y + dy);
                next.value[static_cast<size_t>(y) * src.w + x] = sum / static_cast<float>(span * span);
            }
        }
        current = std::move(next);
    }
    return current;
}

std::vector<unsigned char> makeExitSign()
{
    const int W = 384, H = 128;
    // Rasterise "EXIT" from the same 5x7 glyphs as the HUD, 8x scale.
    Mask mask(W, H);
    const int scale = 8;
    const int advance = 6 * scale;
    const char* word = "EXIT";
    const int textW = 3 * advance + 5 * scale;
    const int startX = (W - textW) / 2;
    const int startYTop = (H - 7 * scale) / 2;

    for (int i = 0; i < 4; ++i)
    {
        const GlyphDef* glyph = findGlyph(word[i]);
        if (!glyph) continue;
        for (int row = 0; row < 7; ++row)
        {
            for (int col = 0; col < 5; ++col)
            {
                if (glyph->rows[row][col] != '#') continue;
                for (int sy = 0; sy < scale; ++sy)
                {
                    for (int sx = 0; sx < scale; ++sx)
                    {
                        int px = startX + i * advance + col * scale + sx;
                        // texture rows go bottom-up, glyph row 0 is the top
                        int py = (H - 1) - (startYTop + row * scale + sy);
                        if (px >= 0 && px < W && py >= 0 && py < H)
                            mask.value[static_cast<size_t>(py) * W + px] = 1.0f;
                    }
                }
            }
        }
    }
    Mask glow = blurMask(mask, 3, 2);
    Mask wide = blurMask(mask, 6, 1);

    PixelSink out(W, H);
    for (int y = 0; y < H; ++y)
    {
        for (int x = 0; x < W; ++x)
        {
            float u = (x + 0.5f) / W, v = (y + 0.5f) / H;
            float noise = fbm(u, v, 32, 16, 3, 0.55f, 77u);
            float m = mask.at(x, y);
            float g1 = glow.at(x, y);
            float g2 = wide.at(x, y);

            // dark red enamel plate, brighter toward the centre
            float r = 0.135f + 0.060f * (1.0f - v) + noise * 0.03f;
            float g = 0.028f + 0.012f * (1.0f - v) + noise * 0.008f;
            float b = 0.022f + 0.008f * (1.0f - v) + noise * 0.006f;

            // thin illuminated border
            int border = 10;
            bool onBorder = (x >= border && x < W - border && y >= border && y < H - border) &&
                            (x < border + 4 || x >= W - border - 4 || y < border + 4 || y >= H - border - 4);
            if (onBorder) { r = mixf(r, 0.90f, 0.85f); g = mixf(g, 0.20f, 0.85f); b = mixf(b, 0.08f, 0.85f); }

            // red back-halo, then white-hot glyph cores with warm edges
            r = clamp01(r + g2 * 1.25f + g1 * 1.15f);
            g = clamp01(g + g2 * 0.22f + g1 * 0.22f);
            b = clamp01(b + g2 * 0.08f + g1 * 0.10f);
            float core = m * (0.92f + 0.08f * noise);
            r = mixf(r, 1.0f, core);
            g = mixf(g, 0.86f, core);
            b = mixf(b, 0.64f, core);
            out.set(x, y, r, g, b, 1.0f);
        }
    }
    return out.px;
}

} // namespace

void Texture::uploadRGBA(const std::vector<unsigned char>& rgba, int w, int h, bool repeat, bool nearest)
{
    width = w; height = h;
    if (!id) glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, nearest ? GL_NEAREST : GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void regenerateWorldTextures(uint32_t seed, WorldTextures& t)
{
    t.wallpaper.uploadRGBA(makeWallpaper(seed), 1024, 1024, true);
    t.carpet.uploadRGBA(makeCarpet(seed + 101u), 1024, 1024, true);
    t.ceiling.uploadRGBA(makeCeiling(seed + 211u), 1024, 1024, true);
    t.lightPanel.uploadRGBA(makeLightPanel(seed + 307u), 512, 128, false);
    t.exitSign.uploadRGBA(makeExitSign(), 384, 128, false);
}

WorldTextures generateWorldTextures(uint32_t seed)
{
    WorldTextures t;
    regenerateWorldTextures(seed, t);
    return t;
}
