#ifndef BACKROOMS_PROCEDURALTEXTURES_H
#define BACKROOMS_PROCEDURALTEXTURES_H

#include <glad/glad.h>
#include <vector>
#include <cstdint>

// A small wrapper around a 2D GL texture. No image files are ever loaded:
// every texel is computed at startup from periodic functions and hash noise.
struct Texture
{
    GLuint id = 0;
    int width = 0;
    int height = 0;

    void uploadRGBA(const std::vector<unsigned char>& rgba, int w, int h, bool repeat, bool nearest = false);
};

struct WorldTextures
{
    Texture wallpaper;   // RGB albedo + A = damp gloss mask
    Texture carpet;      // RGB albedo + A = puddle gloss mask
    Texture ceiling;     // acoustic tiles + T-bar grid
    Texture lightPanel;  // fluorescent diffuser (emissive)
    Texture exitSign;    // emergency EXIT sign (emissive)
};

// Seed only affects stain/noise placement so every newly generated maze has
// a slightly different "history of damp" while keeping the same art direction.
WorldTextures generateWorldTextures(uint32_t seed);
void regenerateWorldTextures(uint32_t seed, WorldTextures& into);

#endif // BACKROOMS_PROCEDURALTEXTURES_H
