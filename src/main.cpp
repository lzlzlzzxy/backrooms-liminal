#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <Windows.h>

#include "Camera.h"
#include "Shader.h"
#include "World.h"
#include "ProceduralTextures.h"
#include "Ui.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace
{
constexpr int kDustCount = 340;

struct Options
{
    bool seedSet = false;
    unsigned int seed = 0;
    bool capture = false;
    bool dump = false;
    bool validate = false;
    int validateCount = 200;
    bool sizeSet = false;
    int width = 1440;
    int height = 810;
    std::string shotScript;
    std::string shotDir = "shots_ppm";
};

struct AppState
{
    Camera camera{glm::vec3(0.0f, 2.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), -90.0f, 0.0f};
    World* world = nullptr;
    bool cursorCaptured = false;
    bool firstMouse = true;
    double lastX = 0.0;
    double lastY = 0.0;
    bool tabLatch = false;
    bool rLatch = false;
    bool leftLatch = false;
};
AppState gApp;

void glfwErrorCallback(int code, const char* description)
{
    std::cerr << "[GLFW] error " << code << ": " << (description ? description : "") << "\n";
}

void framebufferSizeCallback(GLFWwindow* window, int width, int height)
{
    (void)window; (void)width; (void)height;
    // The scene render target is resized lazily in the main loop.
}

void mouseCallback(GLFWwindow* window, double xpos, double ypos)
{
    AppState* st = static_cast<AppState*>(glfwGetWindowUserPointer(window));
    if (!st || !st->cursorCaptured) { if (st) { st->lastX = xpos; st->lastY = ypos; } return; }
    if (st->firstMouse) { st->lastX = xpos; st->lastY = ypos; st->firstMouse = false; return; }
    double dx = xpos - st->lastX;
    double dy = st->lastY - ypos; // screen y grows down -> pitch grows up
    st->lastX = xpos;
    st->lastY = ypos;
    if (std::fabs(dx) > 250.0 || std::fabs(dy) > 250.0) return; // ignore cursor warp spikes
    st->camera.ProcessMouseMovement(static_cast<float>(dx) * 0.62f, static_cast<float>(dy) * 0.62f);
}

void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods)
{
    (void)mods;
    AppState* st = static_cast<AppState*>(glfwGetWindowUserPointer(window));
    if (!st) return;
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_RELEASE)
    {
        st->leftLatch = false;
        if (!st->cursorCaptured)
        {
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            st->cursorCaptured = true;
            st->firstMouse = true;
        }
    }
}

void setCursorCaptured(GLFWwindow* window, bool captured)
{
    gApp.cursorCaptured = captured;
    gApp.firstMouse = true;
    glfwSetInputMode(window, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    if (captured)
    {
        double cx = 0.0, cy = 0.0;
        glfwGetCursorPos(window, &cx, &cy);
        gApp.lastX = cx; gApp.lastY = cy;
    }
}

void resetCameraToSpawn(const World& world)
{
    gApp.camera = Camera(world.spawnEye, glm::vec3(0.0f, 1.0f, 0.0f), world.spawnYaw, 0.0f);
}

void teleportCamera(const World& world, float x, float z, float yaw, float pitch)
{
    gApp.camera.Position = glm::vec3(x, world.heightAt(x, z) + World::eyeHeight, z);
    gApp.camera.Yaw = yaw;
    gApp.camera.Pitch = pitch;
    gApp.camera.ProcessMouseMovement(0.0f, 0.0f);
}

glm::vec3 flatForward(const Camera& camera)
{
    glm::vec3 f(camera.Front.x, 0.0f, camera.Front.z);
    if (glm::length(f) < 1e-5f)
    {
        float yaw = glm::radians(camera.Yaw);
        f = glm::vec3(std::cos(yaw), 0.0f, std::sin(yaw));
    }
    return glm::normalize(f);
}

// Axis-separated sliding collision. Keeps the player capsule outside every
// solid cell; shared by the live game loop and the headless self-test.
bool trySlideMove(const World& w, float& x, float& z, float dx, float dz, float radius)
{
    if (w.canStand(x + dx, z + dz, radius))
    {
        x += dx; z += dz;
        return true;
    }
    bool moved = false;
    if (w.canStand(x + dx, z, radius)) { x += dx; moved = true; }
    if (w.canStand(x, z + dz, radius)) { z += dz; moved = true; }
    return moved;
}

void updateMovement(GLFWwindow* window, float dt)
{
    AppState& st = gApp;
    Camera& cam = st.camera;
    if (!st.world) return;

    glm::vec3 front = flatForward(cam);
    glm::vec3 right = glm::normalize(glm::cross(front, glm::vec3(0.0f, 1.0f, 0.0f)));
    glm::vec3 move(0.0f);
    if (st.cursorCaptured)
    {
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) move += front;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) move -= front;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) move += right;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) move -= right;
    }
    if (glm::length(move) > 0.001f)
    {
        move = glm::normalize(move);
        bool sprint = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                      glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;
        float speed = sprint ? 5.2f : 3.2f;
        float dx = move.x * speed * dt;
        float dz = move.z * speed * dt;
        const float radius = 0.34f; // player capsule radius; walls are 0.34m away at minimum
        const World& w = *st.world;
        float x = cam.Position.x, z = cam.Position.z;
        trySlideMove(w, x, z, dx, dz, radius);
        cam.Position.x = x;
        cam.Position.z = z;
    }
    // The player always stands on the generated continuous floor height.
    // No jump / fly, therefore the eye can never leave the room or cross the ceiling.
    cam.Position.y = st.world->heightAt(cam.Position.x, cam.Position.z) + World::eyeHeight;
}

// ------------------------------------------------------------ offscreen scene target
class SceneTarget
{
public:
    ~SceneTarget() { destroy(); }
    bool ensure(int newW, int newH)
    {
        if (fbo && newW == w && newH == h) return true;
        destroy();
        w = newW; h = newH;
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glGenTextures(1, &colorTex);
        glBindTexture(GL_TEXTURE_2D, colorTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);
        glGenRenderbuffers(1, &depthRbo);
        glBindRenderbuffer(GL_RENDERBUFFER, depthRbo);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthRbo);
        GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (status != GL_FRAMEBUFFER_COMPLETE)
        {
            std::cerr << "[render] scene framebuffer incomplete: 0x" << std::hex << status << std::dec << "\n";
            destroy();
            return false;
        }
        return true;
    }
    void destroy()
    {
        if (fbo) { glDeleteFramebuffers(1, &fbo); fbo = 0; }
        if (colorTex) { glDeleteTextures(1, &colorTex); colorTex = 0; }
        if (depthRbo) { glDeleteRenderbuffers(1, &depthRbo); depthRbo = 0; }
        w = h = 0;
    }
    GLuint fbo = 0, colorTex = 0, depthRbo = 0;
    int w = 0, h = 0;
};

struct DustParticle
{
    glm::vec3 base;
    float phase;
};

std::string executableDirectory()
{
    char buffer[MAX_PATH];
    DWORD len = GetModuleFileNameA(nullptr, buffer, MAX_PATH);
    fs::path exePath(std::string(buffer, buffer + len));
    return exePath.parent_path().string();
}

void printWorldSummary(const World& w, unsigned int seed)
{
    std::cout << "=====================================================\n";
    std::cout << " BACKROOMS: LIMINAL DESCENT  |  seed " << seed << "\n";
    std::cout << "=====================================================\n";
    std::cout << " grid: " << World::N << " x " << World::N << " cells @ " << World::S << " m, room height " << World::wallHeight << " m\n";
    std::cout << " walkable cells: " << w.stats.openCells << "   fully connected: " << (w.stats.connected ? "YES" : "NO") << "\n";
    std::cout << " corridor chains: " << w.stats.corridors << "   junctions: " << w.stats.junctions
              << "   dead ends: " << w.stats.deadEnds << "   turns: " << w.stats.turns << "   loops: " << w.stats.loops
              << "   open halls: " << w.stats.rooms << "\n";
    std::cout << " max floor step between neighbours: " << w.stats.maxStep << " m\n";
    std::cout << " height profile: axis=" << w.profile.axis << "  upper plateau " << w.profile.high
              << " m -> middle 0 m -> lower " << w.profile.low << " m\n";
    std::cout << " ramps along [u]: " << w.profile.a1 << ".." << w.profile.a2 << " m and "
              << w.profile.a3 << ".." << w.profile.a4 << " m (u measured along profile axis)\n";
    std::cout << " lights: " << w.lights.size() << " (" << w.fixtures.size() << " fluorescent fixtures + "
              << (w.exitSignLightIndex >= 0 ? 1 : 0) << " red EXIT sign); nearest 24 uploaded per frame\n";
    std::cout << " spawn eye: (" << w.spawnEye.x << ", " << w.spawnEye.y << ", " << w.spawnEye.z << ") yaw " << w.spawnYaw << "\n";
    std::cout << " EXIT door centre: (" << w.doorCenter.x << ", " << w.doorCenter.y << ", " << w.doorCenter.z
              << ") normal (" << w.doorNormal.x << ", " << w.doorNormal.z << ")\n";
    std::cout << " watcher: (" << w.watcherPos.x << ", " << w.watcherPos.y << ", " << w.watcherPos.z
              << ") straight corridor cells " << w.watcherCorridorCells << " facing ("
              << w.watcherFacing.x << ", " << w.watcherFacing.z << ")\n";
    std::cout << " office chair cell: (" << w.chairPos.x << ", " << w.chairPos.y << ")   rooms:";
    for (const RoomInfo& r : w.rooms) std::cout << " [" << r.i0 << ".." << r.i1 << ", " << r.j0 << ".." << r.j1 << "]";
    std::cout << "\n";
}

// Headless validation across many seeds: checks connectivity, corridor count,
// turns/branches, ramps + flat plateaus, POIs, flat halls, collision rejection
// inside solid cells and a 600-step random walk using the same sliding mover.
int runValidation(int count)
{
    int failures = 0;
    int minCorridors = 1 << 30, minTurns = 1 << 30, minDeadEnds = 1 << 30, minJunctions = 1 << 30;
    int minRooms = 1 << 30, minFixtures = 1 << 30, minLoops = 1 << 30;
    float maxStepSeen = 0.0f;
    double totalCells = 0.0;
    int walkSteps = 0;

    for (int s = 0; s < count; ++s)
    {
        unsigned int seed = static_cast<unsigned int>(s) + 1u;
        World w;
        w.generate(static_cast<int>(seed));
        std::vector<std::string> errs;
        auto check = [&](bool cond, const char* msg) { if (!cond) errs.push_back(msg); };

        check(w.stats.connected, "layout disconnected");
        check(w.stats.corridors >= 6, "fewer than 6 corridor chains");
        check(w.stats.junctions >= 1, "no junction/branch");
        check(w.stats.turns >= 1, "no turns");
        check(w.stats.maxStep <= 1.35f, "adjacent floor step too large");
        check(w.stats.fixtures >= 2, "fewer than 2 fluorescent fixtures");
        check(w.exitSignLightIndex >= 0, "EXIT door/sign missing");
        check(w.watcherCorridorCells > 0, "watcher missing");
        check(w.watcherCorridorCells >= 2, "watcher sight-line shorter than 2 cells");
        check(glm::length(w.doorNormal) > 0.5f, "door normal invalid");
        check(w.chairPos.x > 0.0f && w.chairPos.y > 0.0f, "chair missing");
        check(w.fixtureFrameMesh.count == w.fixtures.size() * 36, "lamp housing vertex count mismatch");
        check(w.panelMesh.count == w.fixtures.size() * 6, "lamp panel vertex count mismatch");

        // flat plateaus and ramp coverage
        int nHigh = 0, nMid = 0, nLow = 0, nRamp = 0;
        for (int j = 0; j < World::N; ++j)
            for (int i = 0; i < World::N; ++i)
            {
                if (!w.walkable(i, j)) continue;
                float x = (i + 0.5f) * World::S, z = (j + 0.5f) * World::S;
                float h = w.heightAt(x, z);
                float eps = 0.2f;
                float gx = (w.heightAt(x + eps, z) - w.heightAt(x - eps, z)) / (2.0f * eps);
                float gz = (w.heightAt(x, z + eps) - w.heightAt(x, z - eps)) / (2.0f * eps);
                float g = std::sqrt(gx * gx + gz * gz);
                if (g > 0.035f) ++nRamp;
                else if (h > w.profile.high * 0.5f) ++nHigh;
                else if (h < w.profile.low * 0.5f) ++nLow;
                else ++nMid;
            }
        check(nHigh > 0, "no upper plateau cells");
        check(nMid > 0, "no level mid plateau cells");
        check(nLow > 0, "no lower plateau cells");
        check(nRamp > 0, "no ramp cells");
        check(w.profile.high > 0.5f && w.profile.low < -0.5f, "height profile lacks an up/down change");
        check(w.profile.a2 - w.profile.a1 >= 6.0f && w.profile.a4 - w.profile.a3 >= 6.0f, "ramp bands too short");

        // points of interest must stand on level ground
        for (const RoomInfo& r : w.rooms)
        {
            float cx = (r.i0 + r.i1 + 1) * 0.5f * World::S, cz = (r.j0 + r.j1 + 1) * 0.5f * World::S;
            for (int a = -1; a <= 1; a += 2)
                for (int b = -1; b <= 1; b += 2)
                    check(std::fabs(w.heightAt(cx + a * 1.5f * World::S, cz + b * 1.5f * World::S) - w.heightAt(cx, cz)) < 0.03f,
                          "open hall not level");
        }
        if (!w.rooms.empty())
        {
            float hx = w.heightAt(w.chairPos.x + 0.35f, w.chairPos.y);
            float hz = w.heightAt(w.chairPos.x, w.chairPos.y + 0.35f);
            float h0 = w.heightAt(w.chairPos.x, w.chairPos.y);
            check(std::fabs(hx - h0) < 0.01f && std::fabs(hz - h0) < 0.01f, "chair on slope");
        }

        // spawn must be valid and feet on the generated floor
        check(w.canStand(w.spawnEye.x, w.spawnEye.z, 0.34f), "spawn overlaps a wall");
        check(std::fabs(w.spawnEye.y - (w.heightAt(w.spawnEye.x, w.spawnEye.z) + World::eyeHeight)) < 0.001f, "spawn eye height wrong");

        // no solid cell centre may be stand-able
        bool solidViolation = false;
        for (int j = 0; j < World::N && !solidViolation; ++j)
            for (int i = 0; i < World::N; ++i)
                if (!w.walkable(i, j))
                {
                    if (w.canStand((i + 0.5f) * World::S, (j + 0.5f) * World::S, 0.34f)) { solidViolation = true; break; }
                }
        check(!solidViolation, "can stand inside a solid wall cell");
        check(!w.canStand(w.chairPos.x, w.chairPos.y, 0.34f), "chair has no solid collision");
        check(!w.canStand(w.watcherPos.x, w.watcherPos.z, 0.34f), "watcher has no solid collision");

        // random-walk test: same axis-sliding logic as the game loop, 600 steps of 5.2 m/s at 50 ms
        std::mt19937 rng(seed * 7919u + 17u);
        std::uniform_real_distribution<float> turn(-55.0f, 55.0f);
        float x = w.spawnEye.x, z = w.spawnEye.z, yaw = w.spawnYaw;
        const float radius = 0.34f;
        for (int step = 0; step < 600; ++step)
        {
            yaw += turn(rng) * 0.35f;
            float stepLen = (step % 23 == 0) ? 0.26f : 0.12f; // worst-case sprint frame vs normal walk frame
            float dx = std::cos(glm::radians(yaw)) * stepLen;
            float dz = std::sin(glm::radians(yaw)) * stepLen;
            trySlideMove(w, x, z, dx, dz, radius);
            if (!w.canStand(x, z, radius)) { errs.push_back("random walk left walkable space"); break; }
            float eye = w.heightAt(x, z) + World::eyeHeight;
            if (!std::isfinite(eye) || eye < -5.0f || eye > 10.0f) { errs.push_back("eye height out of range"); break; }
            ++walkSteps;
        }

        minCorridors = std::min(minCorridors, w.stats.corridors);
        minTurns = std::min(minTurns, w.stats.turns);
        minDeadEnds = std::min(minDeadEnds, w.stats.deadEnds);
        minJunctions = std::min(minJunctions, w.stats.junctions);
        minRooms = std::min(minRooms, static_cast<int>(w.rooms.size()));
        minFixtures = std::min(minFixtures, w.stats.fixtures);
        minLoops = std::min(minLoops, w.stats.loops);
        maxStepSeen = std::max(maxStepSeen, w.stats.maxStep);
        totalCells += w.stats.openCells;

        if (!errs.empty())
        {
            ++failures;
            std::cout << "FAIL seed " << seed << ":";
            for (size_t k = 0; k < errs.size() && k < 5; ++k) std::cout << " [" << errs[k] << "]";
            std::cout << "\n";
        }
    }
    std::cout << "================ LAYOUT SELF-TEST ================\n";
    std::cout << "seeds tested: " << count << "   failed: " << failures << "\n";
    std::cout << "min corridors: " << minCorridors << "  min junctions: " << minJunctions
              << "  min turns: " << minTurns << "  min dead ends: " << minDeadEnds
              << "  min loops: " << minLoops << "  min halls: " << minRooms << "  min fixtures: " << minFixtures << "\n";
    std::cout << "avg walkable cells: " << (totalCells / std::max(1, count)) << "   max adjacent floor step: " << maxStepSeen << " m\n";
    std::cout << "random-walk steps executed: " << walkSteps << " (" << count << " seeds x 600)\n";
    std::cout << (failures == 0 ? "RESULT: ALL CONSTRAINTS PASSED\n" : "RESULT: FAILURES PRESENT\n");
    return failures == 0 ? 0 : 1;
}

void dumpLayout(const World& w)
{
    std::cout << "\nASCII layout (j rows 0..18 from top, i columns 0..18): # solid, . open, S spawn, E exit, W watcher, C chair\n";
    int si = static_cast<int>(w.spawnEye.x / World::S), sj = static_cast<int>(w.spawnEye.z / World::S);
    int wi = static_cast<int>(w.watcherPos.x / World::S), wj = static_cast<int>(w.watcherPos.z / World::S);
    int ci = static_cast<int>(w.chairPos.x / World::S), cj = static_cast<int>(w.chairPos.y / World::S);
    int ei = static_cast<int>((w.doorCenter.x + w.doorNormal.x * 0.5f) / World::S);
    int ej = static_cast<int>((w.doorCenter.z + w.doorNormal.z * 0.5f) / World::S);
    for (int j = 0; j < World::N; ++j)
    {
        std::string row;
        for (int i = 0; i < World::N; ++i)
        {
            char c = w.walkable(i, j) ? '.' : '#';
            if (i == ci && j == cj && w.walkable(i, j)) c = 'C';
            if (i == wi && j == wj && w.walkable(i, j)) c = 'W';
            if (i == ei && j == ej && w.walkable(i, j)) c = 'E';
            if (i == si && j == sj && w.walkable(i, j)) c = 'S';
            row.push_back(c);
        }
        std::cout << " " << row << "\n";
    }
    std::cout << "fixtures:\n";
    for (const Fixture& f : w.fixtures)
    {
        const Light& l = w.lights[f.lightIndex];
        std::printf("  cell (%2d,%2d) panel (%.2f,%.2f,%.2f) %s lightI %.2f flick %.2f%s%s\n",
                    static_cast<int>(f.center.x / World::S), static_cast<int>(f.center.z / World::S),
                    f.center.x, f.center.z, l.position.y, f.longX ? "X" : "Z", l.intensity, l.flicker,
                    l.dying ? " DYING" : "", l.isExit ? " EXIT" : "");
    }
}

bool parseOptions(int argc, char** argv, Options& opt)
{
    for (int i = 1; i < argc; ++i)
    {
        std::string a = argv[i];
        auto need = [&](const char* name) -> std::string {
            if (i + 1 >= argc) { std::cerr << "Missing value after " << name << "\n"; return std::string(); }
            return argv[++i];
        };
        if (a == "--seed") { opt.seedSet = true; opt.seed = static_cast<unsigned int>(std::strtoul(need("--seed").c_str(), nullptr, 10)); }
        else if (a == "--capture" || a == "--shot-script") { opt.capture = true; opt.shotScript = need("--shot-script"); }
        else if (a == "--shot-dir") { opt.shotDir = need("--shot-dir"); }
        else if (a == "--dump") { opt.dump = true; }
        else if (a == "--validate") { opt.validate = true; opt.validateCount = std::max(1, std::atoi(need("--validate").c_str())); }
        else if (a == "--width") { opt.width = std::max(640, std::atoi(need("--width").c_str())); opt.sizeSet = true; }
        else if (a == "--height") { opt.height = std::max(360, std::atoi(need("--height").c_str())); opt.sizeSet = true; }
        else if (a == "--help" || a == "-h")
        {
            std::cout << "Backrooms: Liminal Descent - procedural OpenGL low-horror walk\n"
                      << "Usage: BackroomsLiminal [--seed N] [--width W] [--height H]\n"
                      << "       BackroomsLiminal --seed N --dump\n"
                      << "       BackroomsLiminal --validate N\n"
                      << "       BackroomsLiminal --seed N --shot-script poses.txt --shot-dir out [--width 1600 --height 900]\n"
                      << "Controls: WASD move, mouse look, Shift run, R new randomized layout, Tab release cursor, Esc quit.\n";
            return false;
        }
        else { std::cerr << "Unknown argument: " << a << "\n"; return false; }
    }
    return true;
}

bool readPoseScript(const std::string& path, std::vector<ScreenshotPose>& poses)
{
    std::ifstream f(path);
    if (!f) { std::cerr << "Cannot open pose script: " << path << "\n"; return false; }
    std::string line;
    while (std::getline(f, line))
    {
        auto first = line.find_first_not_of(" \t\r\n");
        if (first == std::string::npos || line[first] == '#') continue;
        std::istringstream ss(line);
        ScreenshotPose p;
        if (!(ss >> p.name >> p.x >> p.z >> p.yaw >> p.pitch >> p.time))
        {
            std::cerr << "Bad pose line: " << line << "\n";
            continue;
        }
        poses.push_back(p);
    }
    return !poses.empty();
}

bool writePPM(const std::string& filename, const std::vector<unsigned char>& pixels, int w, int h)
{
    std::ofstream f(filename, std::ios::binary);
    if (!f) return false;
    f << "P6\n" << w << " " << h << "\n255\n";
    for (int y = h - 1; y >= 0; --y)
        f.write(reinterpret_cast<const char*>(pixels.data() + static_cast<size_t>(y) * w * 3), static_cast<std::streamsize>(w) * 3);
    return static_cast<bool>(f);
}

struct RenderResources
{
    GLuint quadVao = 0, quadVbo = 0;
    GLuint dustVao = 0, dustVbo = 0;
    WorldTextures textures;
    std::vector<DustParticle> dust;
    std::mt19937 dustRng;
};

void createQuad(RenderResources& rr)
{
    const float verts[] = {-1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f};
    glGenVertexArrays(1, &rr.quadVao);
    glGenBuffers(1, &rr.quadVbo);
    glBindVertexArray(rr.quadVao);
    glBindBuffer(GL_ARRAY_BUFFER, rr.quadVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), reinterpret_cast<void*>(0));
    glBindVertexArray(0);
}

void createDust(RenderResources& rr)
{
    glGenVertexArrays(1, &rr.dustVao);
    glGenBuffers(1, &rr.dustVbo);
    glBindVertexArray(rr.dustVao);
    glBindBuffer(GL_ARRAY_BUFFER, rr.dustVbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(kDustCount) * 4 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    glBindVertexArray(0);

    rr.dustRng.seed(0xD057u);
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    rr.dust.resize(kDustCount);
    for (DustParticle& p : rr.dust)
        p.base = glm::vec3(dist(rr.dustRng) * 26.0f, dist(rr.dustRng), dist(rr.dustRng) * 26.0f);
    rr.dustRng.seed(0xD057u + 99u);
    for (DustParticle& p : rr.dust) p.phase = dist(rr.dustRng) * 6.2831853f;
}

void reloadDust(RenderResources& rr, uint32_t seed)
{
    (void)seed;
    // Dust distribution stays fixed; the world seed is represented by the lamps it drifts through.
}

struct FrameContext
{
    Camera* camera = nullptr;
    World* world = nullptr;
    RenderResources* rr = nullptr;
    SceneTarget* target = nullptr;
    Shader* worldShader = nullptr;
    Shader* glowShader = nullptr;
    Shader* postShader = nullptr;
    Shader* dustShader = nullptr;
    Ui* ui = nullptr;
    float animTime = 0.0f;
    float fps = 60.0f;
    unsigned int seed = 0;
    bool postEnabled = true;
};

void setLightUniforms(Shader& shader, const std::vector<Light>& lights, const std::vector<float>& factors,
                      const glm::vec3& cameraPos, std::vector<float>& pos, std::vector<float>& col,
                      std::vector<float>& intensity, std::vector<float>& range)
{
    int count = static_cast<int>(lights.size());
    std::vector<int> order(count);
    for (int i = 0; i < count; ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        return glm::dot(lights[a].position - cameraPos, lights[a].position - cameraPos) <
               glm::dot(lights[b].position - cameraPos, lights[b].position - cameraPos);
    });
    int n = std::min(count, World::MAX_LIGHTS);
    pos.assign(World::MAX_LIGHTS * 3, 0.0f);
    col.assign(World::MAX_LIGHTS * 3, 0.0f);
    intensity.assign(World::MAX_LIGHTS, 0.0f);
    range.assign(World::MAX_LIGHTS, 1.0f);
    for (int k = 0; k < n; ++k)
    {
        const Light& l = lights[order[k]];
        pos[k * 3 + 0] = l.position.x; pos[k * 3 + 1] = l.position.y; pos[k * 3 + 2] = l.position.z;
        col[k * 3 + 0] = l.color.r; col[k * 3 + 1] = l.color.g; col[k * 3 + 2] = l.color.b;
        intensity[k] = l.intensity * factors[order[k]];
        range[k] = l.range;
    }
    glUniform1i(glGetUniformLocation(shader.ID, "uLightCount"), n);
    glUniform3fv(glGetUniformLocation(shader.ID, "uLightPos[0]"), n, pos.data());
    glUniform3fv(glGetUniformLocation(shader.ID, "uLightColor[0]"), n, col.data());
    glUniform1fv(glGetUniformLocation(shader.ID, "uLightIntensity[0]"), n, intensity.data());
    glUniform1fv(glGetUniformLocation(shader.ID, "uLightRange[0]"), n, range.data());
}

void renderFrame(FrameContext& ctx)
{
    GLFWwindow* window = glfwGetCurrentContext();
    if (!window) return;
    int fbw = 0, fbh = 0;
    glfwGetFramebufferSize(window, &fbw, &fbh);
    if (fbw <= 0 || fbh <= 0) return;
    if (!ctx.target->ensure(fbw, fbh)) return;

    World& world = *ctx.world;
    Camera& cam = *ctx.camera;
    RenderResources& rr = *ctx.rr;

    // Light factors for this instant (local, bounded flicker; no full-screen effects).
    std::vector<float> factors(world.lights.size(), 1.0f);
    for (size_t i = 0; i < world.lights.size(); ++i)
        factors[i] = World::flickerAt(world.lights[i], ctx.animTime);

    const glm::vec3 fogColor(0.068f, 0.062f, 0.044f);
    const glm::vec3 ambientColor(0.090f, 0.088f, 0.066f);
    const float floorY = cam.Position.y - World::eyeHeight;
    float lowFactor = std::clamp(-floorY / std::max(0.01f, std::fabs(world.profile.low)), 0.0f, 1.0f);
    float fogDensity = 0.034f + 0.014f * lowFactor;

    glm::mat4 view = cam.GetViewMatrix();
    glm::mat4 projection = glm::perspective(glm::radians(cam.Zoom), static_cast<float>(fbw) / static_cast<float>(fbh), 0.045f, 130.0f);

    // ---------------------------------------------------------------- 1) lit scene -> FBO
    glBindFramebuffer(GL_FRAMEBUFFER, ctx.target->fbo);
    glViewport(0, 0, fbw, fbh);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glClearColor(fogColor.r, fogColor.g, fogColor.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    Shader& ws = *ctx.worldShader;
    ws.use();
    ws.setMat4("uView", view);
    ws.setMat4("uProjection", projection);
    ws.setVec3("uViewPos", cam.Position);
    ws.setVec3("uAmbientColor", ambientColor);
    ws.setVec3("uFogColor", fogColor);
    ws.setFloat("uFogDensity", fogDensity);
    ws.setInt("uTexture", 0);
    std::vector<float> lp, lc, li, lr;
    setLightUniforms(ws, world.lights, factors, cam.Position, lp, lc, li, lr);
    glActiveTexture(GL_TEXTURE0);

    auto bindTex = [&](const Texture& t) { glBindTexture(GL_TEXTURE_2D, t.id); };
    auto material = [&](int useTexture, const glm::vec4& tint, float spec, float shine, float emission, float fade) {
        ws.setInt("uUseTexture", useTexture);
        ws.setVec4("uTint", tint);
        ws.setFloat("uSpecular", spec);
        ws.setFloat("uShininess", shine);
        ws.setFloat("uEmissive", emission);
        ws.setFloat("uFade", fade);
    };

    // carpet / walls / ceiling
    material(1, glm::vec4(1.0f), 0.055f, 56.0f, 0.0f, 1.0f);
    bindTex(rr.textures.carpet); world.floorMesh.draw();
    material(1, glm::vec4(1.0f), 0.05f, 30.0f, 0.0f, 1.0f);
    bindTex(rr.textures.wallpaper); world.wallMesh.draw();
    material(1, glm::vec4(1.0f), 0.028f, 22.0f, 0.0f, 1.0f);
    bindTex(rr.textures.ceiling); world.ceilingMesh.draw();

    // lamp housings
    material(0, glm::vec4(0.135f, 0.115f, 0.080f, 1.0f), 0.20f, 32.0f, 0.0f, 1.0f);
    world.fixtureFrameMesh.draw();

    // props: chair, door, sign, watcher
    const float signPulse = 0.95f + 0.05f * std::sin(ctx.animTime * 1.8f);
    for (const PropMesh& prop : world.props)
    {
        float fade = 1.0f;
        if (prop.watcher)
        {
            if (world.watcherCorridorCells <= 0) continue;
            glm::vec3 figureCentre = world.watcherPos + glm::vec3(0.0f, 1.15f, 0.0f);
            float d = glm::distance(cam.Position, figureCentre);
            fade = std::clamp((d - 6.5f) / (13.5f - 6.5f), 0.0f, 1.0f);
            fade = fade * fade * (3.0f - 2.0f * fade);
            if (fade <= 0.002f) continue;
        }
        if (prop.texture == 1)
        {
            material(1, prop.tint, prop.specular, prop.shininess, prop.emission * signPulse, fade);
            bindTex(rr.textures.exitSign);
        }
        else
        {
            material(0, prop.tint, prop.specular, prop.shininess, 0.0f, fade);
        }
        prop.mesh.draw();
    }

    // fluorescent panels: one sub-range per fixture so each can flicker independently
    bindTex(rr.textures.lightPanel);
    for (size_t i = 0; i < world.fixtures.size(); ++i)
    {
        const Fixture& f = world.fixtures[i];
        const Light& l = world.lights[f.lightIndex];
        float fac = factors[f.lightIndex];
        glm::vec3 tintCol = glm::mix(glm::vec3(1.0f), l.color * 1.12f, 0.55f);
        material(1, glm::vec4(tintCol, 1.0f), 0.0f, 8.0f, 1.32f * fac + 0.04f, 1.0f);
        world.panelMesh.draw(static_cast<GLsizei>(i) * 6, 6);
    }

    // ---------------------------------------------------------------- 2) additive halos + dust
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDepthMask(GL_FALSE);

    Shader& gs = *ctx.glowShader;
    gs.use();
    gs.setMat4("uView", view);
    gs.setMat4("uProjection", projection);
    gs.setVec3("uRight", cam.Right);
    gs.setVec3("uUp", cam.Up);
    glm::vec3 glowUp = cam.Up;
    glBindVertexArray(rr.quadVao);
    for (size_t i = 0; i < world.fixtures.size(); ++i)
    {
        const Fixture& f = world.fixtures[i];
        const Light& l = world.lights[f.lightIndex];
        float fac = factors[f.lightIndex];
        float dist = glm::distance(cam.Position, f.center);
        float fogAtten = std::exp(-fogDensity * dist * 0.72f);
        glm::vec3 center = f.center - glowUp * 0.16f;
        gs.setVec3("uCenter", center);
        gs.setVec3("uColor", l.color);
        gs.setFloat("uIntensity", fac * 0.33f * fogAtten);
        gs.setFloat("uSize", 0.95f);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    if (world.exitSignLightIndex >= 0)
    {
        const Light& el = world.lights[world.exitSignLightIndex];
        float dist = glm::distance(cam.Position, world.exitSignPos);
        float fogAtten = std::exp(-fogDensity * dist * 0.72f);
        gs.setVec3("uCenter", world.exitSignPos + world.doorNormal * 0.06f);
        gs.setVec3("uColor", glm::vec3(1.0f, 0.20f, 0.10f));
        gs.setFloat("uIntensity", 0.62f * fogAtten);
        gs.setFloat("uSize", 0.62f);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    // Dust motes: drift deterministically with animTime; wrap around the camera.
    std::vector<float> dustData(static_cast<size_t>(kDustCount) * 4);
    const float box = 26.0f, half = 13.0f;
    const float camFloor = cam.Position.y - World::eyeHeight;
    for (int i = 0; i < kDustCount; ++i)
    {
        const DustParticle& dp = rr.dust[i];
        float bx = dp.base.x + 0.38f * std::sin(ctx.animTime * 0.17f + dp.phase) + ctx.animTime * 0.032f;
        float bz = dp.base.z + 0.38f * std::cos(ctx.animTime * 0.13f + dp.phase * 1.31f) - ctx.animTime * 0.017f;
        float relX = bx - cam.Position.x;
        relX -= box * std::floor((relX + half) / box);
        float relZ = bz - cam.Position.z;
        relZ -= box * std::floor((relZ + half) / box);
        float px = cam.Position.x + relX;
        float pz = cam.Position.z + relZ;
        float yFrac = dp.base.y + 0.012f * std::sin(ctx.animTime * 0.21f + dp.phase) + ctx.animTime * 0.006f;
        yFrac -= std::floor(yFrac);
        float py = camFloor + 0.18f + yFrac * 2.55f;
        glm::vec3 p(px, py, pz);
        float b = 0.0f;
        for (size_t li = 0; li < world.lights.size(); ++li)
        {
            const Light& l = world.lights[li];
            glm::vec3 dv = l.position - p;
            float dist = glm::length(dv);
            float ratio = std::clamp(1.0f - std::pow(dist / l.range, 4.0f), 0.0f, 1.0f);
            b += factors[li] * l.intensity * ratio * ratio / (dist * dist + 0.55f);
        }
        dustData[i * 4 + 0] = p.x;
        dustData[i * 4 + 1] = p.y;
        dustData[i * 4 + 2] = p.z;
        dustData[i * 4 + 3] = std::clamp(b * 0.085f, 0.0f, 1.35f);
    }
    Shader& ds = *ctx.dustShader;
    ds.use();
    ds.setMat4("uView", view);
    ds.setMat4("uProjection", projection);
    ds.setVec3("uDustColor", glm::vec3(1.0f, 0.90f, 0.72f));
    glBindVertexArray(rr.dustVao);
    glBindBuffer(GL_ARRAY_BUFFER, rr.dustVbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(dustData.size() * sizeof(float)), dustData.data());
    glDrawArrays(GL_POINTS, 0, kDustCount);
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    // ---------------------------------------------------------------- 3) post-process -> default framebuffer
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fbw, fbh);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    if (ctx.postEnabled)
    {
        Shader& ps = *ctx.postShader;
        ps.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, ctx.target->colorTex);
        ps.setInt("uScene", 0);
        ps.setFloat("uTime", ctx.animTime);
        ps.setFloat("uExposure", 1.14f);
        ps.setFloat("uVignette", 0.38f);
        ps.setFloat("uGrain", 0.035f);
        glBindVertexArray(rr.quadVao);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    else
    {
        // debug path without post: blit is not necessary for normal use
        glClearColor(fogColor.r, fogColor.g, fogColor.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    }

    // ---------------------------------------------------------------- 4) HUD / minimap
    ctx.ui->begin(fbw, fbh);
    ctx.ui->drawHud(world, cam.Position, cam.Yaw, ctx.fps, ctx.seed, ctx.animTime, true);
    ctx.ui->flush();
}

void makeUpdatedTitle(GLFWwindow* window, const World& world, const Camera& cam, float fps, unsigned int seed)
{
    char title[256];
    std::snprintf(title, sizeof(title), "Backrooms // Seed %u | FPS %.1f | XYZ (%.2f, %.2f, %.2f)",
                  seed, fps, cam.Position.x, cam.Position.y, cam.Position.z);
    glfwSetWindowTitle(window, title);
}

unsigned int freshSeed()
{
    std::random_device rd;
    auto now = std::chrono::high_resolution_clock::now().time_since_epoch();
    uint64_t ns = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
    unsigned int s = static_cast<unsigned int>(rd()) ^ static_cast<unsigned int>(ns) ^ static_cast<unsigned int>(ns >> 32);
    return s;
}

} // namespace

int main(int argc, char** argv)
{
    Options opt;
    if (!parseOptions(argc, argv, opt)) return 0;
    if (!opt.seedSet) opt.seed = freshSeed();
    if (opt.capture && !opt.sizeSet) { opt.width = 1600; opt.height = 900; }

    if (opt.dump)
    {
        World w;
        w.generate(static_cast<int>(opt.seed));
        printWorldSummary(w, opt.seed);
        dumpLayout(w);
        return 0;
    }
    if (opt.validate) return runValidation(opt.validateCount);

    glfwSetErrorCallback(glfwErrorCallback);
    if (!glfwInit())
    {
        std::cerr << "Failed to initialize GLFW\n";
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, opt.capture ? GLFW_FALSE : GLFW_TRUE);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_FALSE);

    GLFWwindow* window = glfwCreateWindow(opt.width, opt.height, "Backrooms // Liminal Descent", nullptr, nullptr);
    if (!window)
    {
        std::cerr << "Failed to create a GLFW OpenGL 3.3 core window\n";
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSetWindowUserPointer(window, &gApp);
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);
    glfwSetCursorPosCallback(window, mouseCallback);
    glfwSetMouseButtonCallback(window, mouseButtonCallback);
    glfwSwapInterval(opt.capture ? 0 : 1);

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress)))
    {
        std::cerr << "Failed to initialize GLAD\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }
    std::cout << "OpenGL " << glGetString(GL_VERSION) << " | " << glGetString(GL_RENDERER) << "\n";

    const std::string shaderDir = executableDirectory() + "/shaders";
    std::unique_ptr<Shader> worldShader, glowShader, postShader, dustShader;
    try
    {
        worldShader = std::make_unique<Shader>((shaderDir + "/world.vert").c_str(), (shaderDir + "/world.frag").c_str());
        glowShader = std::make_unique<Shader>((shaderDir + "/glow.vert").c_str(), (shaderDir + "/glow.frag").c_str());
        postShader = std::make_unique<Shader>((shaderDir + "/post.vert").c_str(), (shaderDir + "/post.frag").c_str());
        dustShader = std::make_unique<Shader>((shaderDir + "/dust.vert").c_str(), (shaderDir + "/dust.frag").c_str());
    }
    catch (const std::exception& e)
    {
        std::cerr << "Shader initialisation exception: " << e.what() << "\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    Ui ui;
    if (!ui.init(shaderDir)) { std::cerr << "Failed to initialise UI resources\n"; glfwDestroyWindow(window); glfwTerminate(); return 1; }

    RenderResources rr;
    createQuad(rr);
    createDust(rr);

    World world;
    world.generate(static_cast<int>(opt.seed));
    regenerateWorldTextures(opt.seed, rr.textures);
    printWorldSummary(world, opt.seed);
    gApp.world = &world;
    resetCameraToSpawn(world);
    gApp.camera.Zoom = 62.0f; // wider first-person field of view (vertical, degrees)
    gApp.camera.MovementSpeed = 3.2f;

    SceneTarget target;
    FrameContext ctx;
    ctx.camera = &gApp.camera;
    ctx.world = &world;
    ctx.rr = &rr;
    ctx.target = &target;
    ctx.worldShader = worldShader.get();
    ctx.glowShader = glowShader.get();
    ctx.postShader = postShader.get();
    ctx.dustShader = dustShader.get();
    ctx.ui = &ui;
    ctx.seed = opt.seed;
    ctx.animTime = 0.0f;

    // ---------------------------------------------------------------- automated screenshot mode
    if (opt.capture)
    {
        std::vector<ScreenshotPose> poses;
        if (!readPoseScript(opt.shotScript, poses))
        {
            std::cerr << "No poses to capture.\n";
            glfwDestroyWindow(window);
            glfwTerminate();
            return 1;
        }
        std::error_code ec;
        fs::create_directories(opt.shotDir, ec);
        double prev = glfwGetTime();
        float fps = 60.0f;
        for (const ScreenshotPose& pose : poses)
        {
            teleportCamera(world, pose.x, pose.z, pose.yaw, pose.pitch);
            ctx.animTime = pose.time;
            ctx.fps = 60.0f;
            for (int warm = 0; warm < 4; ++warm)
            {
                double t0 = glfwGetTime();
                renderFrame(ctx);
                double t1 = glfwGetTime();
                float inst = static_cast<float>(1.0 / std::max(1e-5, t1 - t0));
                fps = fps * 0.6f + inst * 0.4f;
                glfwPollEvents();
            }
            ctx.fps = fps;
            // Render the final frame, read the back buffer, then swap.
            renderFrame(ctx);
            glFinish();
            int fbw = 0, fbh = 0;
            glfwGetFramebufferSize(window, &fbw, &fbh);
            std::vector<unsigned char> pixels(static_cast<size_t>(fbw) * fbh * 3);
            glReadBuffer(GL_BACK);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, fbw, fbh, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
            std::string outPath = (fs::path(opt.shotDir) / (pose.name + ".ppm")).string();
            bool ok = writePPM(outPath, pixels, fbw, fbh);
            glfwSwapBuffers(window);
            std::cout << (ok ? "[shot] " : "[shot-FAIL] ") << outPath << "  " << fbw << "x" << fbh
                      << "  cam=(" << gApp.camera.Position.x << ", " << gApp.camera.Position.y << ", " << gApp.camera.Position.z
                      << ")  yaw=" << pose.yaw << " pitch=" << pose.pitch << "\n";
        }
        glfwDestroyWindow(window);
        glfwTerminate();
        return 0;
    }

    // ---------------------------------------------------------------- interactive loop
    setCursorCaptured(window, true);
    double lastTime = glfwGetTime();
    double lastTitleTime = 0.0;
    float fps = 60.0f;
    float titleFps = 60.0f;

    while (!glfwWindowShouldClose(window))
    {
        double now = glfwGetTime();
        float dt = static_cast<float>(std::min(0.05, std::max(0.0001, now - lastTime)));
        lastTime = now;
        ctx.animTime += dt;
        ctx.fps = fps;

        glfwPollEvents();

        // Tab: release / recapture the mouse cursor. Clicking the window also recaptures.
        if (glfwGetKey(window, GLFW_KEY_TAB) == GLFW_PRESS)
        {
            if (!gApp.tabLatch)
            {
                gApp.tabLatch = true;
                setCursorCaptured(window, !gApp.cursorCaptured);
            }
        }
        else gApp.tabLatch = false;

        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
            glfwSetWindowShouldClose(window, true);

        // R: generate a completely new random layout + textures.
        if (glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS)
        {
            if (!gApp.rLatch)
            {
                gApp.rLatch = true;
                unsigned int newSeed = freshSeed();
                world.generate(static_cast<int>(newSeed));
                regenerateWorldTextures(newSeed, rr.textures);
                ctx.seed = newSeed;
                printWorldSummary(world, newSeed);
                resetCameraToSpawn(world);
                gApp.camera.Zoom = 62.0f;
                ctx.animTime = 0.0f;
                setCursorCaptured(window, true);
            }
        }
        else gApp.rLatch = false;

        updateMovement(window, dt);
        renderFrame(ctx);
        glfwSwapBuffers(window);

        double after = glfwGetTime();
        float inst = static_cast<float>(1.0 / std::max(1e-5, after - now));
        fps = fps * 0.90f + inst * 0.10f;
        if (now - lastTitleTime > 0.25)
        {
            lastTitleTime = now;
            titleFps = fps;
            makeUpdatedTitle(window, world, gApp.camera, titleFps, ctx.seed);
        }
    }

    ui.shutdown();
    target.destroy();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
