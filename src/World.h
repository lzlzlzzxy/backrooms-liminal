#ifndef BACKROOMS_WORLD_H
#define BACKROOMS_WORLD_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include "Mesh.h"

#include <cstdint>
#include <string>
#include <vector>

// One point light. Every light corresponds to a visible ceiling luminaire or
// to the red emergency sign above the door. Nothing is an abstract fill light.
struct Light
{
    glm::vec3 position{0.0f};
    glm::vec3 color{1.0f, 0.86f, 0.62f};
    float intensity = 8.0f; // candela-like scale, attenuated in shader
    float range = 13.0f;
    float flicker = 0.15f;  // 0 = steady, 1 = badly failing tube
    float phase = 0.0f;
    bool dying = false;
    bool isExit = false;
};

struct Fixture
{
    glm::vec3 center{0.0f}; // centre of the ceiling panel (x, panelY, z)
    bool longX = true;
    int lightIndex = -1;
};

struct PropMesh
{
    Mesh mesh;
    glm::vec4 tint{1.0f};
    float specular = 0.05f;
    float shininess = 24.0f;
    bool watcher = false;
    int texture = 0; // 0 = none, 1 = EXIT sign texture
    float emission = 0.0f;
};

struct HeightProfile
{
    int axis = 0; // 0:+x, 1:-x, 2:+z, 3:-z
    float extent = 0.0f;
    float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, a4 = 0.0f;
    float high = 1.2f, low = -1.6f;

    float evaluate(float x, float z) const;
};

struct RoomInfo
{
    int i0 = 0, j0 = 0, i1 = 0, j1 = 0;
};

struct WorldStats
{
    int openCells = 0;
    int junctions = 0;
    int deadEnds = 0;
    int corridors = 0; // corridor chains between junctions / dead ends
    int turns = 0;
    int loops = 0;     // independent cycles in the walkable cell graph
    int rooms = 0;
    int fixtures = 0;
    bool connected = false;
    float maxStep = 0.0f; // maximum floor height difference between open neighbours
};

struct ScreenshotPose
{
    std::string name;
    float x = 0.0f, z = 0.0f;
    float yaw = 0.0f, pitch = 0.0f;
    float time = 0.0f;
};

class World
{
public:
    static constexpr int N = 19;
    static constexpr float S = 3.6f;
    static constexpr float wallHeight = 3.0f;
    static constexpr float eyeHeight = 1.66f;
    static constexpr float texTile = 3.6f;
    static constexpr int MAX_LIGHTS = 24;

    int seed = 0;
    HeightProfile profile;
    std::vector<unsigned char> cells; // row-major j*N+i, 1 = walkable
    std::vector<Light> lights;
    std::vector<Fixture> fixtures;
    std::vector<PropMesh> props;
    std::vector<RoomInfo> rooms;
    WorldStats stats;

    Mesh floorMesh;
    Mesh ceilingMesh;
    Mesh wallMesh;
    Mesh fixtureFrameMesh;
    Mesh panelMesh; // six vertices per fixture, in `fixtures` order

    glm::vec3 spawnEye{0.0f};
    float spawnYaw = 0.0f;

    // Points of interest (used for the low-horror props and documentation shots)
    glm::vec3 doorCenter{0.0f};
    glm::vec3 doorNormal{0.0f, 0.0f, 1.0f};
    glm::vec3 exitSignPos{0.0f};
    int exitSignLightIndex = -1;
    glm::vec3 watcherPos{0.0f};
    glm::vec3 watcherFacing{0.0f, 0.0f, 1.0f};
    int watcherCorridorCells = 0; // straight run length between viewer and figure
    glm::vec2 chairPos{0.0f};

    void generate(int newSeed);

    bool walkable(int i, int j) const;
    int openNeighbours(int i, int j) const;
    float heightAt(float x, float z) const { return profile.evaluate(x, z); }
    float dampnessAt(float y) const;
    bool canStand(float x, float z, float radius) const;
    std::string zoneLabel(float x, float z) const;
    static float flickerAt(const Light& light, float time);

private:
    void generateHeight();
    void generateMaze();
    void chooseSpawn();
    void computeStats();
    void choosePointsOfInterest();
    void generateFixtures();
    void buildWorldGeometry();
    void buildChair();
    void buildExitDoor();
    void buildWatcher();

    std::vector<unsigned char> carveVisited;
    uint32_t rngState = 1u;
    uint32_t nextRandom();
    int randomInt(int bound);
    float randomFloat();
    float randomRange(float a, float b);
};

#endif // BACKROOMS_WORLD_H
