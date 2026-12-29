#ifndef BACKROOMS_UI_H
#define BACKROOMS_UI_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <string>
#include <vector>

class Shader;
class World;

// Immediate-mode HUD: coloured rectangles/triangles for panels and the
// top-right minimap, plus bitmap text drawn from a runtime-generated atlas.
class Ui
{
public:
    ~Ui();
    bool init(const std::string& shaderDir);
    void begin(int fbWidth, int fbHeight);

    void rect(float x, float y, float w, float h, const glm::vec4& color);
    void triangle(const glm::vec2& a, const glm::vec2& b, const glm::vec2& c, const glm::vec4& color);
    void text(float x, float y, float scale, const glm::vec4& color, const std::string& str);
    float textWidth(const std::string& str, float scale) const;

    void drawHud(const World& world, const glm::vec3& cameraPos, float cameraYaw,
                 float fps, unsigned int seed, float time, bool showHelp = true);
    void flush();
    void shutdown();

private:
    void buildFontAtlas();
    struct OVert { glm::vec2 pos; glm::vec4 color; };
    struct TVert { glm::vec2 pos; glm::vec2 uv; glm::vec4 color; };

    Shader* overlayShader = nullptr;
    Shader* textShader = nullptr;
    GLuint fontTex = 0;
    GLuint overlayVao = 0, overlayVbo = 0;
    GLuint textVao = 0, textVbo = 0;
    std::vector<OVert> overlayVerts;
    std::vector<TVert> textVerts;
    glm::mat4 projection{1.0f};
    int fbW = 1, fbH = 1;
    float uiScale = 1.0f;
};

#endif // BACKROOMS_UI_H
