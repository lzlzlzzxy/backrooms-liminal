#ifndef BACKROOMS_MESH_H
#define BACKROOMS_MESH_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>
#include <cstddef>

// Every world-space vertex is built in code at generation time.
// damp: 0..1 wetness factor used to modulate the procedural gloss map.
struct Vertex
{
    glm::vec3 pos{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};
    float damp = 0.0f;
};

class Mesh
{
public:
    Mesh() = default;
    ~Mesh() { destroy(); }
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    Mesh(Mesh&& other) noexcept { moveFrom(other); }
    Mesh& operator=(Mesh&& other) noexcept
    {
        if (this != &other)
        {
            destroy();
            moveFrom(other);
        }
        return *this;
    }

    void upload(const std::vector<Vertex>& vertices, GLenum usage = GL_STATIC_DRAW)
    {
        destroy();
        count = static_cast<GLsizei>(vertices.size());
        if (count == 0) return;
        // Allow headless generation (layout dump / tests) before GLAD is loaded.
        if (glGenVertexArrays == nullptr) return;

        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                     vertices.data(), usage);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                              reinterpret_cast<const void*>(offsetof(Vertex, pos)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                              reinterpret_cast<const void*>(offsetof(Vertex, normal)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                              reinterpret_cast<const void*>(offsetof(Vertex, uv)));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                              reinterpret_cast<const void*>(offsetof(Vertex, damp)));
        glBindVertexArray(0);
    }

    // Draw the whole mesh or a sub-range (used to flicker individual lamps
    // that share one static vertex buffer).
    void draw(GLsizei first = 0, GLsizei range = -1) const
    {
        if (!vao || count == 0) return;
        if (range < 0) range = count - first;
        if (range <= 0) return;
        glBindVertexArray(vao);
        glDrawArrays(GL_TRIANGLES, first, range);
        glBindVertexArray(0);
    }

    void destroy()
    {
        if (vbo) { glDeleteBuffers(1, &vbo); vbo = 0; }
        if (vao) { glDeleteVertexArrays(1, &vao); vao = 0; }
        count = 0;
    }

    GLuint vao = 0;
    GLuint vbo = 0;
    GLsizei count = 0;

private:
    void moveFrom(Mesh& o)
    {
        vao = o.vao; vbo = o.vbo; count = o.count;
        o.vao = 0; o.vbo = 0; o.count = 0;
    }
};

#endif // BACKROOMS_MESH_H
