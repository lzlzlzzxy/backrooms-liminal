#include "Ui.h"
#include "Shader.h"
#include "FontData.h"
#include "World.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <vector>

namespace
{
constexpr int kAtlasCols = 16;
constexpr int kAtlasRows = 4;
constexpr int kCellW = 8;
constexpr int kCellH = 8;

glm::vec4 darker(const glm::vec4& c, float k)
{
    return glm::vec4(c.r * k, c.g * k, c.b * k, c.a);
}
} // namespace

Ui::~Ui()
{
    shutdown();
}

bool Ui::init(const std::string& shaderDir)
{
    overlayShader = new Shader((shaderDir + "/overlay.vert").c_str(), (shaderDir + "/overlay.frag").c_str());
    textShader = new Shader((shaderDir + "/text.vert").c_str(), (shaderDir + "/text.frag").c_str());

    glGenVertexArrays(1, &overlayVao);
    glGenBuffers(1, &overlayVbo);
    glBindVertexArray(overlayVao);
    glBindBuffer(GL_ARRAY_BUFFER, overlayVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(OVert) * 6, nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(OVert), reinterpret_cast<const void*>(offsetof(OVert, pos)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(OVert), reinterpret_cast<const void*>(offsetof(OVert, color)));

    glGenVertexArrays(1, &textVao);
    glGenBuffers(1, &textVbo);
    glBindVertexArray(textVao);
    glBindBuffer(GL_ARRAY_BUFFER, textVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(TVert) * 6, nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(TVert), reinterpret_cast<const void*>(offsetof(TVert, pos)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(TVert), reinterpret_cast<const void*>(offsetof(TVert, uv)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(TVert), reinterpret_cast<const void*>(offsetof(TVert, color)));
    glBindVertexArray(0);

    buildFontAtlas();
    return overlayShader && textShader && fontTex != 0;
}

void Ui::shutdown()
{
    if (fontTex) { glDeleteTextures(1, &fontTex); fontTex = 0; }
    if (overlayVbo) { glDeleteBuffers(1, &overlayVbo); overlayVbo = 0; }
    if (overlayVao) { glDeleteVertexArrays(1, &overlayVao); overlayVao = 0; }
    if (textVbo) { glDeleteBuffers(1, &textVbo); textVbo = 0; }
    if (textVao) { glDeleteVertexArrays(1, &textVao); textVao = 0; }
    delete overlayShader; overlayShader = nullptr;
    delete textShader; textShader = nullptr;
}

void Ui::buildFontAtlas()
{
    const int atlasW = kAtlasCols * kCellW;
    const int atlasH = kAtlasRows * kCellH;
    std::vector<unsigned char> pixels(static_cast<size_t>(atlasW) * atlasH, 0);

    for (int g = 0; g < static_cast<int>(sizeof(kGlyphs) / sizeof(kGlyphs[0])); ++g)
    {
        int cellX = g % kAtlasCols;
        int cellYTop = g / kAtlasCols; // row from top
        // GL texture row 0 is the bottom. Put cell (0,0) at the bottom-left and
        // fill glyph rows so that row 0 ends up at the top of its cell.
        int cellBottomY = atlasH - (cellYTop + 1) * kCellH;
        const GlyphDef& glyph = kGlyphs[g];
        for (int row = 0; row < 7; ++row)
        {
            int localY = 7 - row; // 7 = top pixel of the 8 high cell
            for (int col = 0; col < 5; ++col)
            {
                if (glyph.rows[row][col] != '#') continue;
                int px = cellX * kCellW + col;
                int py = cellBottomY + localY;
                pixels[static_cast<size_t>(py) * atlasW + px] = 255;
            }
        }
    }

    glGenTextures(1, &fontTex);
    glBindTexture(GL_TEXTURE_2D, fontTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, atlasW, atlasH, 0, GL_RED, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Ui::begin(int fbWidth, int fbHeight)
{
    fbW = std::max(1, fbWidth);
    fbH = std::max(1, fbHeight);
    uiScale = static_cast<float>(fbH) / 900.0f;
    projection = glm::ortho(0.0f, static_cast<float>(fbW), static_cast<float>(fbH), 0.0f, -1.0f, 1.0f);
    overlayVerts.clear();
    textVerts.clear();
}

void Ui::rect(float x, float y, float w, float h, const glm::vec4& color)
{
    OVert a{{x, y}, color}, b{{x + w, y}, color}, c{{x + w, y + h}, color}, d{{x, y + h}, color};
    overlayVerts.push_back(a); overlayVerts.push_back(b); overlayVerts.push_back(c);
    overlayVerts.push_back(a); overlayVerts.push_back(c); overlayVerts.push_back(d);
}

void Ui::triangle(const glm::vec2& a, const glm::vec2& b, const glm::vec2& c, const glm::vec4& color)
{
    overlayVerts.push_back({a, color});
    overlayVerts.push_back({b, color});
    overlayVerts.push_back({c, color});
}

float Ui::textWidth(const std::string& str, float scale) const
{
    if (str.empty()) return 0.0f;
    return (static_cast<float>(str.size()) * 6.0f - 2.0f) * scale;
}

void Ui::text(float x, float y, float scale, const glm::vec4& color, const std::string& str)
{
    float penX = x;
    const float atlasW = static_cast<float>(kAtlasCols * kCellW);
    const float atlasH = static_cast<float>(kAtlasRows * kCellH);
    for (char raw : str)
    {
        char ch = raw;
        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
        const GlyphDef* glyph = findGlyph(ch);
        if (glyph)
        {
            int g = static_cast<int>(glyph - kGlyphs);
            int cellX = g % kAtlasCols;
            int cellYTop = g / kAtlasCols;
            float u0 = static_cast<float>(cellX * kCellW) / atlasW;
            float u1 = static_cast<float>((cellX + 1) * kCellW) / atlasW;
            // cellYTop counts from the top of the atlas image, v grows upward
            float vTop = 1.0f - static_cast<float>(cellYTop * kCellH) / atlasH;
            float vBottom = 1.0f - static_cast<float>((cellYTop + 1) * kCellH) / atlasH;
            float x0 = penX, x1 = penX + kCellW * scale;
            float y0 = y, y1 = y + kCellH * scale;
            TVert a{{x0, y0}, {u0, vTop}, color};
            TVert b{{x1, y0}, {u1, vTop}, color};
            TVert c{{x1, y1}, {u1, vBottom}, color};
            TVert d{{x0, y1}, {u0, vBottom}, color};
            // top-left origin screen: (x0,y0) is the top edge -> vTop
            textVerts.push_back(a); textVerts.push_back(b); textVerts.push_back(c);
            textVerts.push_back(a); textVerts.push_back(c); textVerts.push_back(d);
        }
        penX += 6.0f * scale;
    }
}

void Ui::drawHud(const World& world, const glm::vec3& cameraPos, float cameraYaw,
                 float fps, unsigned int seed, float time, bool showHelp)
{
    const float s = uiScale;
    const float pad = 26.0f * s;
    const glm::vec4 ink(0.955f, 0.905f, 0.775f, 0.97f);
    const glm::vec4 amber(1.0f, 0.80f, 0.43f, 1.0f);
    const glm::vec4 muted(0.76f, 0.72f, 0.60f, 0.92f);
    const glm::vec4 panel(0.030f, 0.028f, 0.023f, 0.74f);

    const float fontScale = std::max(2.0f, std::round(2.0f * s));
    const float titleScale = fontScale * 1.5f;

    // ------------------------------------------------------------ top-left telemetry
    const float panelW = 612.0f * s, panelH = 108.0f * s;
    rect(pad, pad, panelW, panelH, panel);
    rect(pad, pad, 3.0f * s, panelH, glm::vec4(0.96f, 0.72f, 0.32f, 0.95f));
    rect(pad + 3.0f * s, pad, panelW - 3.0f * s, 1.0f * s, glm::vec4(0.96f, 0.72f, 0.32f, 0.35f));

    text(pad + 18.0f * s, pad + 11.0f * s, titleScale, amber, "BACKROOMS // LIMINAL DESCENT");
    char line[160];
    std::snprintf(line, sizeof(line), "FPS %5.1f   XYZ %.2f %.2f %.2f", fps, cameraPos.x, cameraPos.y, cameraPos.z);
    text(pad + 20.0f * s, pad + 43.0f * s, fontScale, ink, line);

    std::string zone = world.zoneLabel(cameraPos.x, cameraPos.z);
    std::snprintf(line, sizeof(line), "SEED %u   %s   TUBES %02d", seed, zone.c_str(), static_cast<int>(world.fixtures.size()));
    text(pad + 20.0f * s, pad + 69.0f * s, fontScale, muted, line);

    // ------------------------------------------------------------ bottom-left controls
    if (showHelp)
    {
        const char* controls = "WASD MOVE   MOUSE LOOK   SHIFT RUN   R NEW SEED   TAB CURSOR   ESC QUIT";
        float tw = textWidth(controls, fontScale);
        float by = static_cast<float>(fbH) - 54.0f * s;
        rect(pad, by, tw + 28.0f * s, 32.0f * s, glm::vec4(0.030f, 0.028f, 0.023f, 0.58f));
        rect(pad, by, 2.0f * s, 32.0f * s, glm::vec4(0.96f, 0.72f, 0.32f, 0.65f));
        text(pad + 14.0f * s, by + 8.0f * s, fontScale, muted, controls);
    }

    // ------------------------------------------------------------ top-right minimap
    const float inner = 238.0f * s;
    const float border = 8.0f * s;
    const float header = 27.0f * s;
    const float outerW = inner + 2.0f * border;
    const float outerH = header + inner + 2.0f * border;
    const float outerX = static_cast<float>(fbW) - pad - outerW;
    const float outerY = pad;
    rect(outerX, outerY, outerW, outerH, glm::vec4(0.030f, 0.028f, 0.023f, 0.78f));
    rect(outerX, outerY, outerW, 1.0f * s, glm::vec4(0.96f, 0.72f, 0.32f, 0.40f));
    rect(outerX, outerY + outerH - 1.0f * s, outerW, 1.0f * s, glm::vec4(0.96f, 0.72f, 0.32f, 0.40f));
    rect(outerX, outerY, 1.0f * s, outerH, glm::vec4(0.96f, 0.72f, 0.32f, 0.40f));
    rect(outerX + outerW - 1.0f * s, outerY, 1.0f * s, outerH, glm::vec4(0.96f, 0.72f, 0.32f, 0.40f));
    text(outerX + border + 2.0f * s, outerY + 7.0f * s, fontScale, amber, "MINIMAP // LEVEL 0");
    const float mapX = outerX + border;
    const float mapY = outerY + header + border;

    const float worldSize = World::N * World::S;
    const float cellPx = inner / static_cast<float>(World::N);
    const float gap = std::max(0.5f, 0.75f * s);

    for (int j = 0; j < World::N; ++j)
    {
        for (int i = 0; i < World::N; ++i)
        {
            if (!world.walkable(i, j)) continue;
            float cx = (i + 0.5f) * World::S, cz = (j + 0.5f) * World::S;
            float h = world.heightAt(cx, cz);
            float e = std::clamp((h - world.profile.low) / (world.profile.high - world.profile.low), 0.0f, 1.0f);
            glm::vec4 c;
            if (e < 0.5f)
            {
                float t = e / 0.5f;
                c = glm::mix(glm::vec4(0.24f, 0.35f, 0.37f, 0.92f), glm::vec4(0.62f, 0.56f, 0.38f, 0.94f), t);
            }
            else
            {
                float t = (e - 0.5f) / 0.5f;
                c = glm::mix(glm::vec4(0.62f, 0.56f, 0.38f, 0.94f), glm::vec4(0.90f, 0.79f, 0.52f, 0.96f), t);
            }
            // Highlight the inclined sections so the ramps can be read at a glance.
            float eps = 0.25f;
            float gx = (world.heightAt(cx + eps, cz) - world.heightAt(cx - eps, cz)) / (2 * eps);
            float gz = (world.heightAt(cx, cz + eps) - world.heightAt(cx, cz - eps)) / (2 * eps);
            if (std::sqrt(gx * gx + gz * gz) > 0.035f)
                c = glm::mix(c, glm::vec4(0.98f, 0.60f, 0.26f, 0.96f), 0.42f);
            rect(mapX + i * cellPx + gap * 0.5f, mapY + j * cellPx + gap * 0.5f,
                 cellPx - gap, cellPx - gap, c);
        }
    }

    // Lamps: warm dots for tubes, red dot for the emergency sign light.
    for (const Fixture& f : world.fixtures)
    {
        float mx = mapX + (f.center.x / worldSize) * inner;
        float mz = mapY + (f.center.z / worldSize) * inner;
        float d = 2.2f * s;
        rect(mx - d, mz - d, d * 2.0f, d * 2.0f, glm::vec4(1.0f, 0.94f, 0.72f, 0.72f));
    }
    for (const Light& l : world.lights)
    {
        if (!l.isExit) continue;
        float mx = mapX + (l.position.x / worldSize) * inner;
        float mz = mapY + (l.position.z / worldSize) * inner;
        float d = 3.2f * s;
        rect(mx - d, mz - d, d * 2.0f, d * 2.0f, glm::vec4(1.0f, 0.22f, 0.12f, 0.95f));
    }

    // Player arrow: points along the horizontal look direction.
    const float yawRad = cameraYaw * 3.14159265358979323846f / 180.0f;
    const glm::vec2 forward(std::cos(yawRad), std::sin(yawRad));
    const glm::vec2 side(-forward.y, forward.x);
    glm::vec2 pp(mapX + (cameraPos.x / worldSize) * inner, mapY + (cameraPos.z / worldSize) * inner);
    float tipLen = 9.5f * s, tailLen = 4.5f * s, wing = 5.0f * s;
    glm::vec2 tip = pp + forward * tipLen;
    glm::vec2 left = pp - forward * tailLen + side * wing;
    glm::vec2 right = pp - forward * tailLen - side * wing;
    // dark outline first
    glm::vec2 otip = pp + forward * (tipLen + 2.5f * s);
    glm::vec2 oleft = pp - forward * (tailLen + 2.0f * s) + side * (wing + 2.2f * s);
    glm::vec2 oright = pp - forward * (tailLen + 2.0f * s) - side * (wing + 2.2f * s);
    triangle(otip, oleft, oright, glm::vec4(0.02f, 0.02f, 0.018f, 0.92f));
    triangle(tip, left, right, glm::vec4(1.0f, 0.86f, 0.38f, 1.0f));
    // small direction echo: a faint pulse ring centre dot
    float pulse = 0.5f + 0.5f * std::sin(time * 2.0f);
    rect(pp.x - 1.5f * s, pp.y - 1.5f * s, 3.0f * s, 3.0f * s, glm::vec4(1.0f, 0.93f, 0.65f, 0.72f + 0.2f * pulse));

    // Legend under the map.
    float legendY = outerY + outerH + 8.0f * s;
    rect(outerX, legendY, outerW, 26.0f * s, glm::vec4(0.030f, 0.028f, 0.023f, 0.58f));
    rect(outerX + 9.0f * s, legendY + 9.0f * s, 8.0f * s, 8.0f * s, glm::vec4(0.98f, 0.60f, 0.26f, 0.96f));
    text(outerX + 22.0f * s, legendY + 6.0f * s, fontScale, muted, "RAMP = ORANGE");

    // ------------------------------------------------------------ tiny crosshair
    float cx = fbW * 0.5f, cy = fbH * 0.5f;
    float cs = 1.8f * s;
    rect(cx - cs, cy - cs, cs * 2.0f, cs * 2.0f, glm::vec4(1.0f, 0.94f, 0.78f, 0.32f));
}

void Ui::flush()
{
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    if (!overlayVerts.empty() && overlayShader)
    {
        overlayShader->use();
        glUniformMatrix4fv(glGetUniformLocation(overlayShader->ID, "uProjection"), 1, GL_FALSE, &projection[0][0]);
        glBindVertexArray(overlayVao);
        glBindBuffer(GL_ARRAY_BUFFER, overlayVbo);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(overlayVerts.size() * sizeof(OVert)), overlayVerts.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(overlayVerts.size()));
    }
    if (!textVerts.empty() && textShader)
    {
        textShader->use();
        glUniformMatrix4fv(glGetUniformLocation(textShader->ID, "uProjection"), 1, GL_FALSE, &projection[0][0]);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, fontTex);
        glUniform1i(glGetUniformLocation(textShader->ID, "uFont"), 0);
        glBindVertexArray(textVao);
        glBindBuffer(GL_ARRAY_BUFFER, textVbo);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(textVerts.size() * sizeof(TVert)), textVerts.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(textVerts.size()));
    }
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    overlayVerts.clear();
    textVerts.clear();
}
