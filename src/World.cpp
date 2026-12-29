#include "World.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <limits>
#include <queue>
#include <string>

namespace
{
constexpr float kPi = 3.14159265358979323846f;
constexpr float kEye = World::eyeHeight;

inline float clamp01(float x) { return std::clamp(x, 0.0f, 1.0f); }
inline float smoothStep(float a, float b, float x)
{
    float t = clamp01((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }

// Direction table: E, W, S(+z), N(-z)
const int kDx[4] = {1, -1, 0, 0};
const int kDz[4] = {0, 0, 1, -1};

inline float yawFromDir(int dx, int dz)
{
    return std::atan2(static_cast<float>(dz), static_cast<float>(dx)) * 180.0f / kPi;
}

// ------------------------------------------------------------------ geometry builders
void appendBox(std::vector<Vertex>& out, const glm::vec3& center,
               const glm::vec3& right, const glm::vec3& up, const glm::vec3& fwd,
               float width, float height, float depth)
{
    const float hx = width * 0.5f, hy = height * 0.5f, hz = depth * 0.5f;
    auto makeV = [&](const glm::vec3& n, const glm::vec3& q) {
        Vertex v;
        v.pos = center + right * (q.x * hx) + up * (q.y * hy) + fwd * (q.z * hz);
        v.normal = n;
        v.uv = glm::vec2(0.0f);
        v.damp = 0.0f;
        return v;
    };
    auto face = [&](const glm::vec3& n, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) {
        out.push_back(makeV(n, a)); out.push_back(makeV(n, b)); out.push_back(makeV(n, c));
        out.push_back(makeV(n, a)); out.push_back(makeV(n, c)); out.push_back(makeV(n, d));
    };
    const glm::vec3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
    face(right,  { 1,-1,-1}, { 1, 1,-1}, { 1, 1, 1}, { 1,-1, 1});
    face(-right, {-1,-1, 1}, {-1, 1, 1}, {-1, 1,-1}, {-1,-1,-1});
    face(up,     {-1, 1,-1}, {-1, 1, 1}, { 1, 1, 1}, { 1, 1,-1});
    face(-up,    {-1,-1, 1}, {-1,-1,-1}, { 1,-1,-1}, { 1,-1, 1});
    face(fwd,    { 1,-1, 1}, { 1, 1, 1}, {-1, 1, 1}, {-1,-1, 1});
    face(-fwd,   {-1,-1,-1}, {-1, 1,-1}, { 1, 1,-1}, { 1,-1,-1});
    (void)X; (void)Y; (void)Z;
}

void appendEllipsoid(std::vector<Vertex>& out, const glm::vec3& center,
                     const glm::vec3& radii, const glm::vec3& right,
                     const glm::vec3& up, const glm::vec3& fwd,
                     int rings = 12, int sectors = 18)
{
    std::vector<Vertex> grid(static_cast<size_t>(rings + 1) * (sectors + 1));
    for (int r = 0; r <= rings; ++r)
    {
        float lat = -kPi * 0.5f + kPi * static_cast<float>(r) / rings;
        float cl = std::cos(lat), sl = std::sin(lat);
        for (int s = 0; s <= sectors; ++s)
        {
            float lon = 2.0f * kPi * static_cast<float>(s) / sectors;
            glm::vec3 unit(cl * std::cos(lon), sl, cl * std::sin(lon));
            glm::vec3 p(unit.x * radii.x, unit.y * radii.y, unit.z * radii.z);
            glm::vec3 nLocal(unit.x / radii.x, unit.y / radii.y, unit.z / radii.z);
            nLocal = glm::normalize(nLocal);
            Vertex v;
            v.pos = center + right * p.x + up * p.y + fwd * p.z;
            v.normal = glm::normalize(right * nLocal.x + up * nLocal.y + fwd * nLocal.z);
            v.uv = glm::vec2(0.0f);
            v.damp = 0.0f;
            grid[static_cast<size_t>(r) * (sectors + 1) + s] = v;
        }
    }
    auto g = [&](int r, int s) -> const Vertex& {
        return grid[static_cast<size_t>(r) * (sectors + 1) + s];
    };
    for (int r = 0; r < rings; ++r)
    {
        for (int s = 0; s < sectors; ++s)
        {
            out.push_back(g(r, s)); out.push_back(g(r + 1, s)); out.push_back(g(r + 1, s + 1));
            out.push_back(g(r, s)); out.push_back(g(r + 1, s + 1)); out.push_back(g(r, s + 1));
        }
    }
}

void appendCylinder(std::vector<Vertex>& out, const glm::vec3& a, const glm::vec3& b,
                    float radius, int sides = 14)
{
    glm::vec3 axis = b - a;
    float len = glm::length(axis);
    if (len < 1e-6f) return;
    axis /= len;
    glm::vec3 helper = (std::fabs(axis.y) < 0.9f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    glm::vec3 u = glm::normalize(glm::cross(axis, helper));
    glm::vec3 v = glm::cross(axis, u);
    for (int i = 0; i < sides; ++i)
    {
        float a0 = 2.0f * kPi * i / sides;
        float a1 = 2.0f * kPi * (i + 1) / sides;
        glm::vec3 n0 = std::cos(a0) * u + std::sin(a0) * v;
        glm::vec3 n1 = std::cos(a1) * u + std::sin(a1) * v;
        glm::vec3 p0 = a + n0 * radius, p1 = a + n1 * radius;
        glm::vec3 p2 = b + n1 * radius, p3 = b + n0 * radius;
        Vertex v0{p0, n0, glm::vec2(0.0f), 0.0f};
        Vertex v1{p1, n1, glm::vec2(0.0f), 0.0f};
        Vertex v2{p2, n1, glm::vec2(0.0f), 0.0f};
        Vertex v3{p3, n0, glm::vec2(0.0f), 0.0f};
        out.push_back(v0); out.push_back(v1); out.push_back(v2);
        out.push_back(v0); out.push_back(v2); out.push_back(v3);
        // caps
        Vertex c0{a, -axis, glm::vec2(0.0f), 0.0f};
        Vertex c1{b, axis, glm::vec2(0.0f), 0.0f};
        out.push_back(c0); out.push_back(v0); out.push_back(v1);
        out.push_back(c1); out.push_back(v3); out.push_back(v2);
    }
}

} // namespace

// ================================================================== small utilities

uint32_t World::nextRandom()
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return rngState;
}
int World::randomInt(int bound) { return static_cast<int>(nextRandom() % static_cast<uint32_t>(bound)); }
float World::randomFloat() { return static_cast<float>(nextRandom() >> 8) * (1.0f / 16777216.0f); }
float World::randomRange(float a, float b) { return a + (b - a) * randomFloat(); }

float HeightProfile::evaluate(float x, float z) const
{
    float u;
    switch (axis)
    {
    case 0: u = x; break;
    case 1: u = extent - x; break;
    case 2: u = z; break;
    default: u = extent - z; break;
    }
    float t1 = smoothStep(a1, a2, u);
    float t2 = smoothStep(a3, a4, u);
    return high * (1.0f - t1) + low * t2;
}

bool World::walkable(int i, int j) const
{
    if (i < 0 || j < 0 || i >= N || j >= N) return false;
    return cells[static_cast<size_t>(j) * N + i] != 0;
}

int World::openNeighbours(int i, int j) const
{
    int n = 0;
    for (int d = 0; d < 4; ++d)
        if (walkable(i + kDx[d], j + kDz[d])) ++n;
    return n;
}

float World::dampnessAt(float y) const
{
    float e = clamp01((y - profile.low) / (profile.high - profile.low));
    return clamp01(1.02f - 0.72f * e);
}

std::string World::zoneLabel(float x, float z) const
{
    float eps = 0.12f;
    float h = heightAt(x, z);
    float gx = (heightAt(x + eps, z) - heightAt(x - eps, z)) / (2.0f * eps);
    float gz = (heightAt(x, z + eps) - heightAt(x, z - eps)) / (2.0f * eps);
    float grad = std::sqrt(gx * gx + gz * gz);
    if (grad > 0.035f) return "RAMP / SLOPE";
    if (h > profile.high * 0.5f) return "UPPER GALLERY";
    if (h < profile.low * 0.5f) return "LOWER DAMP ZONE";
    return "MID PLATEAU";
}

bool World::canStand(float x, float z, float radius) const
{
    float minX = x - radius, maxX = x + radius;
    float minZ = z - radius, maxZ = z + radius;
    int i0 = static_cast<int>(std::floor(minX / S));
    int i1 = static_cast<int>(std::floor(maxX / S));
    int j0 = static_cast<int>(std::floor(minZ / S));
    int j1 = static_cast<int>(std::floor(maxZ / S));
    for (int j = j0; j <= j1; ++j)
    {
        for (int i = i0; i <= i1; ++i)
        {
            if (walkable(i, j)) continue;
            float rx0 = i * S, rx1 = (i + 1) * S;
            float rz0 = j * S, rz1 = (j + 1) * S;
            float cx = std::clamp(x, rx0, rx1);
            float cz = std::clamp(z, rz0, rz1);
            float dx = x - cx, dz = z - cz;
            if (dx * dx + dz * dz < radius * radius - 1e-6f) return false;
        }
    }

    // Freestanding scene props are solid too, so the player cannot walk
    // through the chair or the watcher figure ("不能穿模").
    float cdx = x - chairPos.x, cdz = z - chairPos.y;
    float chairReach = 0.42f + radius; // five-star base + casters + capsule
    if (cdx * cdx + cdz * cdz < chairReach * chairReach) return false;
    if (watcherCorridorCells > 0)
    {
        float wdx = x - watcherPos.x, wdz = z - watcherPos.z;
        float watcherReach = 0.30f + radius;
        if (wdx * wdx + wdz * wdz < watcherReach * watcherReach) return false;
    }
    return true;
}

float World::flickerAt(const Light& light, float time)
{
    float a = light.flicker;
    if (a <= 0.0001f) return 1.0f;
    float slow = 0.5f + 0.5f * std::sin(time * (0.8f + light.phase * 0.12f) + light.phase * 17.0f);
    float fast = 0.5f + 0.5f * std::sin(time * (5.1f + light.phase * 0.35f) + light.phase * 31.0f);
    float s = 1.0f - a * (0.050f * slow + 0.028f * fast);
    if (light.dying)
    {
        // A tired starter: intensity sinks for a moment, then recovers. No
        // blackouts and never a full-screen flash.
        float wobble = std::sin(time * 1.73f + light.phase * 11.0f) * std::sin(time * 0.61f + light.phase * 5.0f);
        float dip = smoothStep(0.50f, 0.86f, wobble);
        float jitter = 0.5f + 0.5f * std::sin(time * 21.0f + light.phase * 13.0f);
        s *= 1.0f - dip * (0.34f + 0.16f * jitter) * a;
    }
    return std::clamp(s, 0.28f, 1.0f);
}

// ================================================================== generation

void World::generate(int newSeed)
{
    seed = newSeed;
    rngState = static_cast<uint32_t>(newSeed) * 2654435761u + 0x9e3779b9u;
    if (rngState == 0) rngState = 1u;
    for (int i = 0; i < 6; ++i) nextRandom();

    lights.clear();
    fixtures.clear();
    props.clear();
    rooms.clear();
    cells.assign(static_cast<size_t>(N) * N, 0);
    stats = WorldStats{};
    exitSignLightIndex = -1;
    exitSignPos = glm::vec3(0.0f);
    doorNormal = glm::vec3(0.0f);
    watcherPos = glm::vec3(0.0f);
    watcherCorridorCells = 0;

    generateHeight();
    generateMaze();
    chooseSpawn();
    computeStats();
    choosePointsOfInterest();
    generateFixtures();
    buildWorldGeometry();
    buildChair();
    buildExitDoor();
    buildWatcher();

    // Last-resort guarantee: the spawn must never overlap a wall, chair or
    // watcher collider (relevant on seeds where a hall straddles the centre).
    if (!canStand(spawnEye.x, spawnEye.z, 0.34f))
    {
        float best = std::numeric_limits<float>::max();
        int bi = -1, bj = -1;
        for (int j = 0; j < N; ++j)
        {
            for (int i = 0; i < N; ++i)
            {
                if (!walkable(i, j)) continue;
                float x = (i + 0.5f) * S, z = (j + 0.5f) * S;
                if (!canStand(x, z, 0.34f)) continue;
                float d = std::hypot(x - spawnEye.x, z - spawnEye.z);
                if (d < best) { best = d; bi = i; bj = j; }
            }
        }
        if (bi >= 0)
        {
            spawnEye = glm::vec3((bi + 0.5f) * S, heightAt((bi + 0.5f) * S, (bj + 0.5f) * S) + kEye, (bj + 0.5f) * S);
            int bestDir = 0, bestRun = -1;
            for (int d = 0; d < 4; ++d)
            {
                if (!walkable(bi + kDx[d], bj + kDz[d])) continue;
                int run = 0, i = bi, j = bj;
                while (walkable(i + kDx[d], j + kDz[d])) { i += kDx[d]; j += kDz[d]; ++run; }
                if (run > bestRun) { bestRun = run; bestDir = d; }
            }
            spawnYaw = yawFromDir(kDx[bestDir], kDz[bestDir]);
        }
    }
}

void World::generateHeight()
{
    profile.extent = N * S;
    profile.axis = randomInt(4);
    profile.high = randomRange(1.05f, 1.55f);
    profile.low = -randomRange(1.35f, 1.95f);
    profile.a1 = profile.extent * randomRange(0.11f, 0.165f); // upper flat plateau
    profile.a2 = profile.a1 + randomRange(7.0f, 8.8f);        // ramp down to middle
    profile.a3 = profile.a2 + randomRange(21.0f, 25.5f);      // middle plateau (spawn)
    profile.a4 = profile.a3 + randomRange(7.6f, 9.4f);        // ramp down to the damp lower floor
    float limit = profile.extent * 0.94f;
    if (profile.a4 > limit)
    {
        profile.a4 = limit;
        if (profile.a3 > profile.a4 - 6.5f) profile.a3 = profile.a4 - 6.5f;
    }
}

void World::generateMaze()
{
    auto idx = [&](int i, int j) { return static_cast<size_t>(j) * N + i; };
    carveVisited.assign(static_cast<size_t>(N) * N, 0);

    struct Node { int i, j; };
    std::vector<Node> stack;
    cells[idx(1, 1)] = 1;
    carveVisited[idx(1, 1)] = 1;
    stack.push_back({1, 1});

    // Recursive backtracker (iterative) on the odd-coordinate lattice.
    while (!stack.empty())
    {
        Node cur = stack.back();
        int ci[4], cj[4], count = 0;
        const int off[4][2] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}};
        for (int k = 0; k < 4; ++k)
        {
            int ni = cur.i + off[k][0];
            int nj = cur.j + off[k][1];
            if (ni < 1 || nj < 1 || ni > N - 2 || nj > N - 2) continue;
            if (carveVisited[idx(ni, nj)]) continue;
            ci[count] = ni; cj[count] = nj; ++count;
        }
        if (count == 0) { stack.pop_back(); continue; }
        int pick = randomInt(count);
        int ni = ci[pick], nj = cj[pick];
        cells[idx((cur.i + ni) / 2, (cur.j + nj) / 2)] = 1;
        cells[idx(ni, nj)] = 1;
        carveVisited[idx(ni, nj)] = 1;
        stack.push_back({ni, nj});
    }

    // Extra openings -> loops, junctions and choice, instead of a pure tree.
    for (int j = 1; j <= N - 2; j += 2)
    {
        for (int i = 1; i <= N - 2; i += 2)
        {
            if (i + 2 <= N - 2 && !cells[idx(i + 1, j)] && randomFloat() < 0.30f)
                cells[idx(i + 1, j)] = 1;
            if (j + 2 <= N - 2 && !cells[idx(i, j + 1)] && randomFloat() < 0.30f)
                cells[idx(i, j + 1)] = 1;
        }
    }

    // Two or three cleared 3x3 rectangles become relatively open halls. A
    // hall is only placed where its entire 10.8 m footprint lies on a level
    // plateau, so the chair, luminaires and ceiling plane sit perfectly flat.
    auto roomIsFlat = [&](int ri, int rj) {
        float cx = (ri + 0.5f) * S, cz = (rj + 0.5f) * S;
        float hc = heightAt(cx, cz);
        float halfExtent = 1.5f * S;
        for (int a = -1; a <= 1; ++a)
        {
            for (int b = -1; b <= 1; ++b)
            {
                float x = cx + a * halfExtent, z = cz + b * halfExtent;
                if (std::fabs(heightAt(x, z) - hc) > 0.02f) return false;
            }
        }
        return true;
    };
    struct Cand { int i, j; };
    std::vector<Cand> centers;
    int roomTarget = 2 + randomInt(2);
    auto addRoom = [&](int ri, int rj) {
        centers.push_back({ri, rj});
        for (int j = rj - 1; j <= rj + 1; ++j)
            for (int i = ri - 1; i <= ri + 1; ++i)
                cells[idx(i, j)] = 1;
        RoomInfo room{ri - 1, rj - 1, ri + 1, rj + 1};
        rooms.push_back(room);
    };
    for (int attempt = 0; attempt < 900 && static_cast<int>(centers.size()) < roomTarget; ++attempt)
    {
        int ri = 3 + 2 * randomInt(7); // 3,5,...,15
        int rj = 3 + 2 * randomInt(7);
        if (!roomIsFlat(ri, rj)) continue;
        bool tooClose = false;
        for (const Cand& c : centers)
            if (std::max(std::abs(c.i - ri), std::abs(c.j - rj)) < 6) { tooClose = true; break; }
        if (tooClose) continue;
        addRoom(ri, rj);
    }
    // Deterministic fallback guarantees at least one level hall on every seed.
    if (centers.empty())
    {
        for (int rj = 3; rj <= 15 && centers.empty(); rj += 2)
            for (int ri = 3; ri <= 15 && centers.empty(); ri += 2)
                if (roomIsFlat(ri, rj)) addRoom(ri, rj);
    }
    if (centers.empty()) addRoom(9, 9); // unreachable in practice; keeps the game valid
}

void World::chooseSpawn()
{
    float center = N * S * 0.5f;
    auto pick = [&](bool requireTwo) -> std::pair<int, int> {
        int bi = -1, bj = -1;
        float best = std::numeric_limits<float>::max();
        for (int j = 0; j < N; ++j)
        {
            for (int i = 0; i < N; ++i)
            {
                if (!walkable(i, j)) continue;
                float x = (i + 0.5f) * S, z = (j + 0.5f) * S;
                if (std::fabs(heightAt(x, z)) > 0.04f) continue;
                int deg = openNeighbours(i, j);
                if (requireTwo && deg < 2) continue;
                float score = std::hypot(x - center, z - center);
                if (deg >= 3) score += 0.8f; // a dead-end spawn is less inviting
                if (score < best) { best = score; bi = i; bj = j; }
            }
        }
        return {bi, bj};
    };
    auto cell = pick(true);
    if (cell.first < 0) cell = pick(false);
    if (cell.first < 0)
    {
        // extremely defensive fallback: any open cell
        for (int j = 0; j < N && cell.first < 0; ++j)
            for (int i = 0; i < N; ++i)
                if (walkable(i, j)) { cell = {i, j}; break; }
    }
    float x = (cell.first + 0.5f) * S, z = (cell.second + 0.5f) * S;
    spawnEye = glm::vec3(x, heightAt(x, z) + kEye, z);

    int bestDir = 0, bestRun = -1;
    for (int d = 0; d < 4; ++d)
    {
        if (!walkable(cell.first + kDx[d], cell.second + kDz[d])) continue;
        int run = 0, i = cell.first, j = cell.second;
        while (walkable(i + kDx[d], j + kDz[d])) { i += kDx[d]; j += kDz[d]; ++run; }
        if (run > bestRun) { bestRun = run; bestDir = d; }
    }
    spawnYaw = yawFromDir(kDx[bestDir], kDz[bestDir]);
}

void World::computeStats()
{
    auto idx = [&](int i, int j) { return static_cast<size_t>(j) * N + i; };
    int startI = static_cast<int>((spawnEye.x) / S), startJ = static_cast<int>((spawnEye.z) / S);
    std::vector<unsigned char> seen(static_cast<size_t>(N) * N, 0);
    std::queue<std::pair<int, int>> q;
    q.push({startI, startJ});
    seen[idx(startI, startJ)] = 1;
    int reached = 0;
    while (!q.empty())
    {
        auto [i, j] = q.front(); q.pop();
        ++reached;
        for (int d = 0; d < 4; ++d)
        {
            int ni = i + kDx[d], nj = j + kDz[d];
            if (walkable(ni, nj) && !seen[idx(ni, nj)])
            {
                seen[idx(ni, nj)] = 1;
                q.push({ni, nj});
            }
        }
    }
    int open = 0, junctions = 0, deadEnds = 0, turns = 0, nodeDegreeSum = 0;
    int edges = 0;
    float maxStep = 0.0f;
    for (int j = 0; j < N; ++j)
    {
        for (int i = 0; i < N; ++i)
        {
            if (!walkable(i, j)) continue;
            ++open;
            int deg = openNeighbours(i, j);
            if (deg == 1) ++deadEnds;
            if (deg >= 3) ++junctions;
            if (deg != 2) nodeDegreeSum += deg;
            if (deg == 2)
            {
                bool e = walkable(i + 1, j), w = walkable(i - 1, j);
                bool s = walkable(i, j + 1), n = walkable(i, j - 1);
                if ((e || w) && (s || n)) ++turns;
            }
            for (int d : {0, 2})
            {
                int ni = i + kDx[d], nj = j + kDz[d];
                if (!walkable(ni, nj)) continue;
                ++edges;
                float h0 = heightAt((i + 0.5f) * S, (j + 0.5f) * S);
                float h1 = heightAt((ni + 0.5f) * S, (nj + 0.5f) * S);
                maxStep = std::max(maxStep, std::fabs(h1 - h0));
            }
        }
    }
    stats.openCells = open;
    stats.junctions = junctions;
    stats.deadEnds = deadEnds;
    stats.corridors = nodeDegreeSum / 2;
    stats.turns = turns;
    stats.loops = edges - open + 1;
    stats.rooms = static_cast<int>(rooms.size());
    stats.connected = (reached == open);
    stats.maxStep = maxStep;
}

void World::choosePointsOfInterest()
{
    auto idx = [&](int i, int j) { return static_cast<size_t>(j) * N + i; };
    auto straightRun = [&](int i, int j, int d) {
        int run = 0;
        int ci = i, cj = j;
        while (walkable(ci + kDx[d], cj + kDz[d])) { ci += kDx[d]; cj += kDz[d]; ++run; }
        return run;
    };

    auto isFlat = [&](int i, int j) {
        float x = (i + 0.5f) * S, z = (j + 0.5f) * S, eps = 0.2f;
        float gx = (heightAt(x + eps, z) - heightAt(x - eps, z)) / (2.0f * eps);
        float gz = (heightAt(x, z + eps) - heightAt(x, z - eps)) / (2.0f * eps);
        return std::sqrt(gx * gx + gz * gz) < 0.03f;
    };

    // ---- the misleading emergency exit: a door with a sign on a wall at the
    // far end of a corridor approach. Dead ends are preferred (eerie and
    // flush), but extra loops may leave few or none, so any open cell with a
    // solid wall directly opposite an open approach is a valid candidate.
    int exitI = -1, exitJ = -1, exitOpenDir = 0;
    float bestScore = -1e9f;
    for (int j = 0; j < N; ++j)
    {
        for (int i = 0; i < N; ++i)
        {
            if (!walkable(i, j)) continue;
            int deg = openNeighbours(i, j);
            for (int od = 0; od < 4; ++od)
            {
                if (!walkable(i + kDx[od], j + kDz[od])) continue; // approach must be open
                int wallDir = od ^ 1;
                if (walkable(i + kDx[wallDir], j + kDz[wallDir])) continue; // wall must be solid
                float h = heightAt((i + 0.5f) * S, (j + 0.5f) * S);
                int run = straightRun(i, j, od);
                bool lowPlateau = h <= profile.low + 0.03f;
                bool midPlateau = std::fabs(h) < 0.03f;
                float score = run * 8.0f;
                if (lowPlateau) score += 60.0f;       // prefer the damp lower level for the red glow
                else if (midPlateau) score += 18.0f;
                score += isFlat(i, j) ? 16.0f : -40.0f;
                if (deg == 1) score += 90.0f;       // classic dead-end presentation
                else if (deg == 2) score += 20.0f;
                if (score > bestScore) { bestScore = score; exitI = i; exitJ = j; exitOpenDir = od; }
            }
        }
    }
    if (exitI < 0)
    {
        // Ultra-rare fallback: a side wall next to any corridor cell.
        for (int j = 0; j < N && exitI < 0; ++j)
            for (int i = 0; i < N && exitI < 0; ++i)
            {
                if (!walkable(i, j)) continue;
                int od = -1, wallDir = -1;
                for (int d = 0; d < 4; ++d)
                {
                    if (od < 0 && walkable(i + kDx[d], j + kDz[d])) od = d;
                    if (wallDir < 0 && !walkable(i + kDx[d], j + kDz[d])) wallDir = d;
                }
                if (od >= 0 && wallDir >= 0) { exitI = i; exitJ = j; exitOpenDir = od; break; }
            }
    }
    if (exitI >= 0)
    {
        int wallDir = exitOpenDir ^ 1;
        float wx = (exitI + 0.5f + 0.5f * kDx[wallDir]) * S;
        float wz = (exitJ + 0.5f + 0.5f * kDz[wallDir]) * S;
        float floorY = heightAt(wx, wz);
        glm::vec3 n(-static_cast<float>(kDx[wallDir]), 0.0f, -static_cast<float>(kDz[wallDir]));
        doorCenter = glm::vec3(wx, floorY, wz);
        doorNormal = glm::normalize(n);
        exitSignPos = doorCenter + doorNormal * 0.070f + glm::vec3(0.0f, 2.37f, 0.0f);
    }

    // ---- the watcher: at the far end of a long straight corridor run. A dead
    // end is preferred; when loops remove every dead end, the far end of the
    // longest straight sight-line is used instead.
    int watchI = -1, watchJ = -1, watchOpenDir = 0, watchRun = 0;
    float watchScore = -1e9f;
    int spawnCellI = static_cast<int>(spawnEye.x / S), spawnCellJ = static_cast<int>(spawnEye.z / S);
    for (int j = 0; j < N; ++j)
    {
        for (int i = 0; i < N; ++i)
        {
            if (!walkable(i, j)) continue;
            if (i == exitI && j == exitJ) continue;
            if (i == spawnCellI && j == spawnCellJ) continue;
            int deg = openNeighbours(i, j);
            float x = (i + 0.5f) * S, z = (j + 0.5f) * S;
            float h = heightAt(x, z);
            float distSpawn = std::hypot(x - spawnEye.x, z - spawnEye.z);
            bool flat = isFlat(i, j);
            for (int od = 0; od < 4; ++od)
            {
                if (!walkable(i + kDx[od], j + kDz[od])) continue;
                int run = straightRun(i, j, od);
                float score = run * 12.0f + (h < 0.3f ? 3.0f : 0.0f) + std::min(distSpawn, 40.0f) * 0.15f;
                score += flat ? 14.0f : -30.0f;
                if (deg == 1) score += 25.0f;
                else if (deg == 2) score += 5.0f;
                score += randomFloat() * 0.5f;
                if (score > watchScore) { watchScore = score; watchI = i; watchJ = j; watchOpenDir = od; watchRun = run; }
            }
        }
    }
    if (watchI >= 0)
    {
        float x = (watchI + 0.5f) * S, z = (watchJ + 0.5f) * S;
        watcherPos = glm::vec3(x, heightAt(x, z), z);
        watcherFacing = glm::vec3(-static_cast<float>(kDx[watchOpenDir]), 0.0f, -static_cast<float>(kDz[watchOpenDir]));
        watcherCorridorCells = watchRun;
    }

    // ---- the abandoned chair: the cleared hall farthest from the exit.
    if (!rooms.empty())
    {
        int bestRoom = 0;
        float best = -1e9f;
        for (int r = 0; r < static_cast<int>(rooms.size()); ++r)
        {
            const RoomInfo& rm = rooms[r];
            float x = (rm.i0 + rm.i1 + 1) * 0.5f * S;
            float z = (rm.j0 + rm.j1 + 1) * 0.5f * S;
            float de = std::hypot(x - doorCenter.x, z - doorCenter.z);
            float dw = std::hypot(x - watcherPos.x, z - watcherPos.z);
            // A chair must stand on a level hall; strongly prefer flat rooms.
            float eps = 0.2f;
            float gx = (heightAt(x + eps, z) - heightAt(x - eps, z)) / (2.0f * eps);
            float gz = (heightAt(x, z + eps) - heightAt(x, z - eps)) / (2.0f * eps);
            bool flat = std::sqrt(gx * gx + gz * gz) < 0.02f;
            float score = std::min(de, 30.0f) + std::min(dw, 30.0f) * 0.7f + randomFloat() * 3.0f;
            if (!flat) score -= 100.0f;
            if (score > best) { best = score; bestRoom = r; }
        }
        const RoomInfo& rm = rooms[bestRoom];
        float cx = (rm.i0 + rm.i1 + 1) * 0.5f * S;
        float cz = (rm.j0 + rm.j1 + 1) * 0.5f * S;
        chairPos = glm::vec2(cx + 0.55f, cz + 0.35f);
        // Never place the chair on top of the spawn point (some seeds put a
        // hall right around the centre). Walk a ring inside the cleared room.
        auto safeChair = [&](const glm::vec2& p) {
            const float margin = 1.05f;
            if (p.x < rm.i0 * S + margin || p.x > (rm.i1 + 1) * S - margin) return false;
            if (p.y < rm.j0 * S + margin || p.y > (rm.j1 + 1) * S - margin) return false;
            return std::hypot(p.x - spawnEye.x, p.y - spawnEye.z) >= 1.55f;
        };
        if (!safeChair(chairPos))
        {
            bool found = false;
            for (float len : {1.5f, 2.1f, 2.8f})
            {
                for (int k = 0; k < 8 && !found; ++k)
                {
                    float ang = 0.78539816f * static_cast<float>(k) + 0.35f;
                    glm::vec2 cand(cx + std::cos(ang) * len, cz + std::sin(ang) * len);
                    if (safeChair(cand)) { chairPos = cand; found = true; }
                }
                if (found) break;
            }
        }
    }
    else
    {
        chairPos = glm::vec2(spawnEye.x + 4.0f, spawnEye.z + 4.0f);
    }
}

void World::generateFixtures()
{
    std::vector<Vertex> frames;
    std::vector<Vertex> panels;
    std::vector<unsigned char> placed(static_cast<size_t>(N) * N, 0);

    auto addFixture = [&](int i, int j) {
        size_t id = static_cast<size_t>(j) * N + i;
        if (placed[id]) return;
        placed[id] = 1;

        float cx = (i + 0.5f) * S, cz = (j + 0.5f) * S;
        float floorY = heightAt(cx, cz);
        float ceilY = floorY + wallHeight;
        int ew = (walkable(i + 1, j) ? 1 : 0) + (walkable(i - 1, j) ? 1 : 0);
        int ns = (walkable(i, j + 1) ? 1 : 0) + (walkable(i, j - 1) ? 1 : 0);
        bool longX;
        if (ew > ns) longX = true;
        else if (ns > ew) longX = false;
        else longX = ((i + j) % 2 == 0);

        // Tilt the luminaire with the ceiling tangent plane. The floor follows
        // a continuous height field, so panels on ramps must follow the slope
        // instead of cutting through the sloped ceiling.
        const float eps = 0.08f;
        float gx = (heightAt(cx + eps, cz) - heightAt(cx - eps, cz)) / (2.0f * eps);
        float gz = (heightAt(cx, cz + eps) - heightAt(cx, cz - eps)) / (2.0f * eps);
        glm::vec3 tanX = glm::normalize(glm::vec3(1.0f, gx, 0.0f));
        glm::vec3 tanZ = glm::normalize(glm::vec3(0.0f, gz, 1.0f));
        glm::vec3 downN = glm::normalize(glm::cross(tanX, tanZ)); // points down for a height field
        glm::vec3 upN = -downN;
        tanZ = glm::normalize(glm::cross(tanX, upN)); // re-orthogonalise the basis
        glm::vec3 ceilCentre(cx, ceilY, cz);

        float hl = 0.86f, hs = 0.20f;
        float frL = hl + 0.06f, frS = hs + 0.055f;
        appendBox(frames, ceilCentre + downN * 0.014f, tanX, upN, tanZ,
                  longX ? frL * 2.0f : frS * 2.0f, 0.026f, longX ? frS * 2.0f : frL * 2.0f);

        // Panel vertices, centred just below the frame. Facing along the ceiling normal.
        glm::vec3 panelCentre = ceilCentre + downN * 0.034f;
        glm::vec3 p0, p1, p2, p3;
        if (longX)
        {
            p0 = panelCentre - tanX * hl - tanZ * hs; p1 = panelCentre + tanX * hl - tanZ * hs;
            p2 = panelCentre + tanX * hl + tanZ * hs; p3 = panelCentre - tanX * hl + tanZ * hs;
        }
        else
        {
            p0 = panelCentre - tanZ * hl - tanX * hs; p1 = panelCentre + tanZ * hl - tanX * hs;
            p2 = panelCentre + tanZ * hl + tanX * hs; p3 = panelCentre - tanZ * hl + tanX * hs;
        }
        auto pv = [&](const glm::vec3& p, float u, float v) {
            Vertex vv; vv.pos = p; vv.normal = downN; vv.uv = glm::vec2(u, v); vv.damp = 0.0f; return vv;
        };
        panels.push_back(pv(p0, 0, 0)); panels.push_back(pv(p1, 1, 0)); panels.push_back(pv(p2, 1, 1));
        panels.push_back(pv(p0, 0, 0)); panels.push_back(pv(p2, 1, 1)); panels.push_back(pv(p3, 0, 1));

        Light l;
        l.position = panelCentre + downN * 0.55f;
        l.range = 13.0f;
        l.phase = randomFloat() * 2.0f * kPi;
        float r1 = randomFloat(), r2 = randomFloat();
        if (floorY <= profile.low + 0.03f)
        {
            // lower damp zone: colder, weaker, failing tubes
            l.color = glm::vec3(0.82f, 0.90f, 0.74f);
            l.intensity = 5.0f * (0.95f + 0.10f * r1);
            l.flicker = 0.36f + 0.30f * r1;
            l.dying = r2 < 0.42f;
        }
        else if (floorY >= profile.high - 0.03f)
        {
            l.color = glm::vec3(1.0f, 0.92f, 0.72f);
            l.intensity = 7.9f * (0.95f + 0.10f * r1);
            l.flicker = 0.06f + 0.12f * r1;
            l.dying = false;
        }
        else
        {
            l.color = glm::vec3(1.0f, 0.90f, 0.70f);
            l.intensity = 7.05f * (0.95f + 0.10f * r1);
            l.flicker = 0.12f + 0.20f * r1;
            l.dying = r2 < 0.10f;
        }
        (void)floorY;
        int lightIndex = static_cast<int>(lights.size());
        lights.push_back(l);
        Fixture f;
        f.center = panelCentre;
        f.longX = longX;
        f.lightIndex = lightIndex;
        fixtures.push_back(f);
    };

    for (int j = 0; j < N; ++j)
        for (int i = 0; i < N; ++i)
            if (walkable(i, j) && ((i + j) % 2 == 0))
                addFixture(i, j);
    for (const RoomInfo& rm : rooms)
    {
        int ci = (rm.i0 + rm.i1) / 2, cj = (rm.j0 + rm.j1) / 2;
        if (walkable(ci, cj)) addFixture(ci, cj);
    }

    // Guarantee at least two obviously failing tubes in the lower zone.
    int dyingCount = 0;
    for (const Light& l : lights) if (l.dying) ++dyingCount;
    for (int k = 0; k < static_cast<int>(lights.size()) && dyingCount < 2; ++k)
    {
        if (lights[k].isExit || lights[k].dying) continue;
        if (lights[k].position.y < 0.0f + wallHeight * 0.5f)
        {
            lights[k].dying = true;
            lights[k].flicker = std::max(lights[k].flicker, 0.55f);
            ++dyingCount;
        }
    }

    // Dedicated red light for the EXIT sign above the door.
    if (exitSignLightIndex < 0 && (doorNormal.x != 0.0f || doorNormal.z != 0.0f))
    {
        Light e;
        e.position = doorCenter + doorNormal * 0.42f + glm::vec3(0.0f, 2.27f, 0.0f);
        e.color = glm::vec3(1.0f, 0.21f, 0.11f);
        e.intensity = 2.9f;
        e.range = 5.6f;
        e.flicker = 0.08f;
        e.phase = 1.7f;
        e.isExit = true;
        e.dying = false;
        exitSignLightIndex = static_cast<int>(lights.size());
        lights.push_back(e);
    }

    stats.fixtures = static_cast<int>(fixtures.size());
    fixtureFrameMesh.upload(frames);
    panelMesh.upload(panels);
}

void World::buildWorldGeometry()
{
    std::vector<Vertex> floorV, ceilV, wallV;
    auto cornerH = [&](float x, float z) { return heightAt(x, z); };
    auto normalAt = [&](float x, float z, bool ceiling) {
        float eps = 0.06f;
        float gx = (heightAt(x + eps, z) - heightAt(x - eps, z)) / (2.0f * eps);
        float gz = (heightAt(x, z + eps) - heightAt(x, z - eps)) / (2.0f * eps);
        if (ceiling) return glm::normalize(glm::vec3(gx, -1.0f, gz));
        return glm::normalize(glm::vec3(-gx, 1.0f, -gz));
    };
    auto wv = [&](const glm::vec3& p, const glm::vec3& n, float u, float v, float damp) {
        Vertex out; out.pos = p; out.normal = n; out.uv = glm::vec2(u, v); out.damp = damp; return out;
    };

    for (int j = 0; j < N; ++j)
    {
        for (int i = 0; i < N; ++i)
        {
            if (!walkable(i, j)) continue;
            float x0 = i * S, x1 = (i + 1) * S;
            float z0 = j * S, z1 = (j + 1) * S;
            float y00 = cornerH(x0, z0), y10 = cornerH(x1, z0), y11 = cornerH(x1, z1), y01 = cornerH(x0, z1);

            // ---- floor: continuous height field, sampled at the four corners.
            glm::vec3 f00(x0, y00, z0), f10(x1, y10, z0), f11(x1, y11, z1), f01(x0, y01, z1);
            Vertex fa = wv(f00, normalAt(x0, z0, false), x0 / texTile, z0 / texTile, dampnessAt(y00));
            Vertex fb = wv(f01, normalAt(x0, z1, false), x0 / texTile, z1 / texTile, dampnessAt(y01));
            Vertex fc = wv(f11, normalAt(x1, z1, false), x1 / texTile, z1 / texTile, dampnessAt(y11));
            Vertex fd = wv(f10, normalAt(x1, z0, false), x1 / texTile, z0 / texTile, dampnessAt(y10));
            floorV.push_back(fa); floorV.push_back(fb); floorV.push_back(fc);
            floorV.push_back(fa); floorV.push_back(fc); floorV.push_back(fd);

            // ---- ceiling: same height field shifted up by the room height.
            glm::vec3 c00(x0, y00 + wallHeight, z0), c10(x1, y10 + wallHeight, z0);
            glm::vec3 c11(x1, y11 + wallHeight, z1), c01(x0, y01 + wallHeight, z1);
            Vertex ca = wv(c00, normalAt(x0, z0, true), x0 / texTile, z0 / texTile, dampnessAt(y00) * 0.55f);
            Vertex cb = wv(c01, normalAt(x0, z1, true), x0 / texTile, z1 / texTile, dampnessAt(y01) * 0.55f);
            Vertex cc = wv(c11, normalAt(x1, z1, true), x1 / texTile, z1 / texTile, dampnessAt(y11) * 0.55f);
            Vertex cd = wv(c10, normalAt(x1, z0, true), x1 / texTile, z0 / texTile, dampnessAt(y10) * 0.55f);
            ceilV.push_back(ca); ceilV.push_back(cb); ceilV.push_back(cc);
            ceilV.push_back(ca); ceilV.push_back(cc); ceilV.push_back(cd);

            // ---- walls wherever a walkable cell borders a solid one.
            for (int d = 0; d < 4; ++d)
            {
                if (walkable(i + kDx[d], j + kDz[d])) continue;
                float ax, az, bx, bz;
                glm::vec3 n;
                if (d == 0)      { ax = x1; az = z0; bx = x1; bz = z1; n = {-1, 0, 0}; }
                else if (d == 1) { ax = x0; az = z0; bx = x0; bz = z1; n = { 1, 0, 0}; }
                else if (d == 2) { ax = x0; az = z1; bx = x1; bz = z1; n = {0, 0, -1}; }
                else             { ax = x0; az = z0; bx = x1; bz = z0; n = {0, 0,  1}; }
                float hA = cornerH(ax, az), hB = cornerH(bx, bz);
                float dA = dampnessAt(hA) * 0.96f, dB = dampnessAt(hB) * 0.96f;
                Vertex a0 = wv({ax, hA, az}, n, 0.0f, 0.0f, dA);
                Vertex b0 = wv({bx, hB, bz}, n, 1.0f, 0.0f, dB);
                Vertex b1 = wv({bx, hB + wallHeight, bz}, n, 1.0f, 1.0f, dB * 0.62f);
                Vertex a1 = wv({ax, hA + wallHeight, az}, n, 0.0f, 1.0f, dA * 0.62f);
                wallV.push_back(a0); wallV.push_back(b0); wallV.push_back(b1);
                wallV.push_back(a0); wallV.push_back(b1); wallV.push_back(a1);
            }
        }
    }
    floorMesh.upload(floorV);
    ceilingMesh.upload(ceilV);
    wallMesh.upload(wallV);
}

void World::buildChair()
{
    float h = heightAt(chairPos.x, chairPos.y);
    glm::vec3 origin(chairPos.x, h, chairPos.y);
    float yaw = randomRange(-0.9f, 0.9f) + 0.6f;
    glm::vec3 cRight(std::cos(yaw), 0.0f, -std::sin(yaw));
    glm::vec3 cFwd(std::sin(yaw), 0.0f, std::cos(yaw));
    glm::vec3 up(0, 1, 0);

    std::vector<Vertex> fabric, metal, plastic;
    auto at = [&](float lx, float ly, float lz) { return origin + cRight * lx + up * ly + cFwd * lz; };

    // seat and backrest (faded rust-coloured fabric)
    appendBox(fabric, at(0, 0.475f, 0.0f), cRight, up, cFwd, 0.46f, 0.085f, 0.46f);
    appendBox(fabric, at(0, 0.825f, -0.205f), cRight, up, cFwd, 0.43f, 0.42f, 0.075f);
    // back bracket
    appendBox(metal, at(0, 0.575f, -0.20f), cRight, up, cFwd, 0.24f, 0.11f, 0.055f);
    // gas lift
    appendCylinder(metal, at(0, 0.085f, 0), at(0, 0.44f, 0), 0.036f, 14);
    // five-star base and casters
    for (int k = 0; k < 5; ++k)
    {
        float a = 2.0f * kPi * static_cast<float>(k) / 5.0f + 0.25f;
        glm::vec3 dir = cRight * std::cos(a) + cFwd * std::sin(a);
        glm::vec3 side = -cRight * std::sin(a) + cFwd * std::cos(a);
        appendBox(metal, origin + dir * 0.18f + up * 0.067f, dir, up, side, 0.34f, 0.042f, 0.058f);
        appendEllipsoid(plastic, origin + dir * 0.345f + up * 0.036f, glm::vec3(0.038f, 0.036f, 0.033f),
                        cRight, up, cFwd, 6, 10);
    }
    // small hub
    appendCylinder(metal, at(0, 0.075f, 0), at(0, 0.14f, 0), 0.062f, 14);
    // arm rests: supports and pads
    for (float sx : {-1.0f, 1.0f})
    {
        appendBox(plastic, at(sx * 0.275f, 0.585f, -0.02f), cRight, up, cFwd, 0.035f, 0.16f, 0.05f);
        appendBox(plastic, at(sx * 0.285f, 0.675f, 0.00f), cRight, up, cFwd, 0.06f, 0.045f, 0.36f);
    }

    auto pushProp = [&](std::vector<Vertex>& v, glm::vec4 tint, float spec, float shine) {
        if (v.empty()) return;
        PropMesh pm;
        pm.mesh.upload(v);
        pm.tint = tint; pm.specular = spec; pm.shininess = shine;
        props.push_back(std::move(pm));
    };
    pushProp(fabric, glm::vec4(0.40f, 0.17f, 0.135f, 1.0f), 0.06f, 18.0f);
    pushProp(metal, glm::vec4(0.115f, 0.115f, 0.12f, 1.0f), 0.42f, 42.0f);
    pushProp(plastic, glm::vec4(0.075f, 0.072f, 0.07f, 1.0f), 0.20f, 28.0f);
}

void World::buildExitDoor()
{
    glm::vec3 up(0, 1, 0);
    glm::vec3 n = glm::normalize(doorNormal);
    glm::vec3 r = glm::normalize(glm::cross(up, n));
    glm::vec3 base = doorCenter;

    std::vector<Vertex> panelV, frameV, brassV;

    // Painted institutional green door leaf.
    appendBox(panelV, base + n * 0.032f + up * 1.018f, r, up, n, 0.94f, 2.036f, 0.048f);
    // Frame jambs and lintel.
    appendBox(frameV, base + r * 0.512f + n * 0.018f + up * 1.06f, r, up, n, 0.095f, 2.12f, 0.095f);
    appendBox(frameV, base - r * 0.512f + n * 0.018f + up * 1.06f, r, up, n, 0.095f, 2.12f, 0.095f);
    appendBox(frameV, base + n * 0.018f + up * 2.10f, r, up, n, 1.12f, 0.10f, 0.095f);
    // Brass kick plate, escutcheon and lever.
    appendBox(brassV, base + n * 0.064f + up * 0.21f, r, up, n, 0.82f, 0.20f, 0.012f);
    appendBox(brassV, base + r * 0.34f + n * 0.072f + up * 1.02f, r, up, n, 0.085f, 0.24f, 0.022f);
    appendBox(brassV, base + r * 0.275f + n * 0.115f + up * 1.035f, r, up, n, 0.19f, 0.034f, 0.04f);

    auto pushProp = [&](std::vector<Vertex>& v, glm::vec4 tint, float spec, float shine) {
        if (v.empty()) return;
        PropMesh pm;
        pm.mesh.upload(v);
        pm.tint = tint; pm.specular = spec; pm.shininess = shine;
        props.push_back(std::move(pm));
    };
    pushProp(panelV, glm::vec4(0.155f, 0.275f, 0.225f, 1.0f), 0.14f, 46.0f);
    pushProp(frameV, glm::vec4(0.105f, 0.078f, 0.048f, 1.0f), 0.22f, 30.0f);
    pushProp(brassV, glm::vec4(0.60f, 0.46f, 0.21f, 1.0f), 0.58f, 58.0f);

    // Emissive EXIT sign plate.
    glm::vec3 center = exitSignPos;
    float hw = 0.34f, hh = 0.115f;
    std::vector<Vertex> signV;
    auto sv = [&](const glm::vec3& p, float u, float v) {
        Vertex out; out.pos = p; out.normal = n; out.uv = glm::vec2(u, v); out.damp = 0.0f; return out;
    };
    Vertex s0 = sv(center - r * hw - up * hh, 0.0f, 0.0f);
    Vertex s1 = sv(center + r * hw - up * hh, 1.0f, 0.0f);
    Vertex s2 = sv(center + r * hw + up * hh, 1.0f, 1.0f);
    Vertex s3 = sv(center - r * hw + up * hh, 0.0f, 1.0f);
    signV.push_back(s0); signV.push_back(s1); signV.push_back(s2);
    signV.push_back(s0); signV.push_back(s2); signV.push_back(s3);
    PropMesh signProp;
    signProp.mesh.upload(signV);
    signProp.tint = glm::vec4(1.0f);
    signProp.specular = 0.0f;
    signProp.texture = 1;
    signProp.emission = 1.55f;
    props.push_back(std::move(signProp));
}

void World::buildWatcher()
{
    glm::vec3 up(0, 1, 0);
    glm::vec3 fwd = watcherFacing;
    fwd.y = 0.0f;
    if (glm::length(fwd) < 1e-4f) fwd = glm::vec3(0, 0, 1);
    fwd = glm::normalize(fwd);
    glm::vec3 right = glm::normalize(glm::cross(up, fwd));
    glm::vec3 origin = watcherPos;

    auto at = [&](float lx, float ly, float lz) { return origin + right * lx + up * ly + fwd * lz; };
    std::vector<Vertex> verts;

    // Very tall, thin, faceless dark figure. Only ever seen from far away in
    // fog; it dissolves smoothly as the player comes closer (handled in main).
    appendEllipsoid(verts, at(0.0f, 1.33f, 0.0f), glm::vec3(0.205f, 0.45f, 0.135f), right, up, fwd, 14, 18); // torso
    appendEllipsoid(verts, at(0.0f, 1.58f, 0.0f), glm::vec3(0.28f, 0.13f, 0.13f), right, up, fwd, 10, 16);    // shoulders
    appendCylinder(verts, at(0.0f, 1.64f, 0.0f), at(0.0f, 1.76f, 0.02f), 0.050f, 12);                           // neck
    appendEllipsoid(verts, at(0.0f, 1.875f, 0.035f), glm::vec3(0.108f, 0.148f, 0.12f), right, up, fwd, 12, 16); // head
    appendEllipsoid(verts, at(0.0f, 0.925f, 0.0f), glm::vec3(0.19f, 0.16f, 0.13f), right, up, fwd, 10, 16);   // hips
    for (float sx : {-1.0f, 1.0f})
    {
        appendEllipsoid(verts, at(sx * 0.105f, 0.48f, 0.0f), glm::vec3(0.073f, 0.47f, 0.085f), right, up, fwd, 12, 14); // legs
        appendEllipsoid(verts, at(sx * 0.105f, 0.045f, 0.075f), glm::vec3(0.072f, 0.046f, 0.16f), right, up, fwd, 6, 12); // feet
        appendEllipsoid(verts, at(sx * 0.29f, 1.145f, 0.012f), glm::vec3(0.052f, 0.48f, 0.064f), right, up, fwd, 12, 12); // arms
        appendEllipsoid(verts, at(sx * 0.30f, 0.675f, 0.03f), glm::vec3(0.044f, 0.095f, 0.046f), right, up, fwd, 8, 12); // hands
    }

    PropMesh pm;
    pm.mesh.upload(verts);
    pm.tint = glm::vec4(0.019f, 0.019f, 0.022f, 1.0f);
    pm.specular = 0.05f;
    pm.shininess = 26.0f;
    pm.watcher = true;
    props.push_back(std::move(pm));
}
