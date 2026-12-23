// Subsystem tests. Test bodies built by hand here never enter the ecosystem.
#include <cstdio>
#include <cstring>
#include <string>
#include "../include/ievo.h"
#include "../src/world.hpp"

using namespace ievo;

static int failures = 0;
#define CHECK(cond, ...)                                    \
    do {                                                    \
        if (!(cond)) {                                      \
            failures++;                                     \
            std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            std::printf(__VA_ARGS__);                       \
            std::printf("\n");                              \
        }                                                   \
    } while (0)

static Env flatEnv(const std::vector<float>& h) {
    Env e;
    e.heights = h.data();
    e.cells = (int)h.size();
    e.width = (float)h.size() * e.cellSize;
    e.waterLevel = -1000;
    return e;
}

static PartGene part(uint32_t id, float length, float thickness, float span) {
    PartGene p;
    p.id = id;
    p.length = length;
    p.thickness = thickness;
    p.span = span;
    p.density = 0.6f;
    return p;
}

static void testMath() {
    for (float a = -10; a < 10; a += 0.013f) {
        CHECK(std::fabs(dsin(a) - std::sin(a)) < 2e-4f, "sin(%f)", a);
        CHECK(std::fabs(wrapAngle(datan2(std::sin(a), std::cos(a)) - a)) < 5e-3f, "atan2 at %f", a);
    }
}

static void testGenomeInvariants() {
    Rng r{7};
    size_t most = 0;
    for (int i = 0; i < 300; i++) {
        Genome g = randomGenome(r);
        for (int k = 0; k < 60; k++) {
            mutate(g, r, 2.0f);
            CHECK(validGenome(g), "genome out of limits after mutation");
        }
        Body b = develop(g, {0, 2}, 1);
        most = std::max(most, b.segments.size());
        CHECK(!b.segments.empty() && (int)b.segments.size() <= kMaxSegments, "segment count %zu", b.segments.size());
        CHECK(b.joints.size() == b.segments.size() - 1, "one joint per non-root segment");
        for (size_t s = 1; s < b.segments.size(); s++)
            CHECK(b.segments[s].parent >= 0 && b.segments[s].parent < (int)s, "body must be a tree");
        CHECK(geneticDistance(g, g) < 1e-5f, "distance to self");
        Genome child = crossover(g, g, r);
        CHECK(geneticDistance(g, child) < 1e-5f, "self-crossover changes genome");
        Genome back;
        CHECK(loadGenome(saveGenome(g), back) && geneticDistance(g, back) < 1e-5f, "genome round trip");
        Brain br;
        br.build(g, (int)b.segments.size());
        CHECK(br.state.size() == b.segments.size() * (size_t)br.nodeCount, "every segment has its own module");
    }
    CHECK(most >= 8, "mutation never produced large bodies (max %zu)", most);
}

// Muscles are internal forces: without gravity, ground or air they must not move the centre of mass.
static void testMomentumConservation() {
    Rng r{11};
    std::vector<float> heights(64, -1000.0f);
    Env e = flatEnv(heights);
    e.gravity = 0;
    e.airDensity = 0;
    for (int n = 0; n < 40; n++) {
        Genome g = randomGenome(r);
        for (int k = 0; k < 20; k++) mutate(g, r, 1.5f);
        float origin = (float)(n % 3) * 115.0f;
        Body b = develop(g, {origin, 0}, 1);
        Vec2 start = b.center();
        for (int t = 0; t < 600; t++) {
            if (t % 15 == 0)
                for (auto& j : b.joints) j.target = j.rest + r.range(-1, 1) * j.range;
            stepBody(b, e, kDt, kSubsteps);
        }
        CHECK(len(b.center() - start) < 0.03f, "self-propulsion in vacuum at x=%f: drifted %f m", origin, len(b.center() - start));
    }
}

// Flailing muscles on uneven ground must not launch a body into the sky.
static void testNoLaunchExploit() {
    Rng r{23};
    std::vector<float> heights(256);
    for (size_t i = 0; i < heights.size(); i++) heights[i] = 0.8f * dsin((float)i * 0.19f) + ((i / 40) % 2 ? 0.9f : 0.0f);
    Env e = flatEnv(heights);
    float worst = 0;
    for (int n = 0; n < 60; n++) {
        Genome g = randomGenome(r);
        for (int k = 0; k < 20; k++) mutate(g, r, 1.5f);
        for (auto& p : g.parts) p.span = 0;
        Body b = develop(g, {20, 4}, 1);
        for (int t = 0; t < 900; t++) {
            if (t % 8 == 0)
                for (auto& j : b.joints) j.target = j.rest + (r.chance(0.5f) ? 1.f : -1.f) * j.range;
            stepBody(b, e, kDt, kSubsteps);
            if (t > 120) worst = std::max(worst, b.center().y - e.height(b.center().x));
        }
    }
    CHECK(worst < 3.0f, "a wingless body reached %f m above ground", worst);
}

static Body plate(float span) {
    Genome g;
    g.parts.push_back(part(1, 0.25f, 0.03f, span));
    return develop(g, {10, 30}, 1);
}

static void testAerodynamics() {
    std::vector<float> heights(256, 0.0f);
    Env e = flatEnv(heights);
    Body bare = plate(0), wing = plate(0.9f);
    for (int t = 0; t < 120; t++) {
        stepBody(bare, e, kDt, kSubsteps);
        stepBody(wing, e, kDt, kSubsteps);
    }
    CHECK(wing.center().y > bare.center().y + 3.0f, "membrane should slow a fall (%f vs %f)", wing.center().y,
          bare.center().y);
    // A tilted wing with a weighted nose converts height into forward distance.
    Genome g;
    g.parts.push_back(part(1, 0.2f, 0.03f, 1.0f));
    Body glider = develop(g, {20, 30}, 1);
    glider.particles[1].p = glider.particles[0].p + Vec2{-0.198f, 0.028f};
    glider.particles[1].prev = glider.particles[1].p;
    // Mass forward of the centre of pressure, as a head or nose would provide.
    glider.particles[0].mass *= 3;
    glider.particles[0].invMass = 1 / glider.particles[0].mass;
    for (auto& p : glider.particles) p.v = {5, 0};
    Vec2 start = glider.center();
    int ticks = 0;
    while (ticks < 1800 && glider.center().y > start.y - 5) {
        stepBody(glider, e, kDt, kSubsteps);
        ticks++;
    }
    float ran = std::fabs(glider.center().x - start.x);
    CHECK(std::isfinite(ran) && ran > 20.0f, "no forward travel while descending: %f", ran);
    std::printf("  glide fixture: %.1f m forward for 5 m of height in %.1f s\n", ran, (float)ticks * kDt);
}

// A winged test rig with a hand-tuned stroke shows that sustained powered flight is possible
// under these rules, and that the same rig without the stroke cannot stay up. The rig never
// enters the ecosystem.
static void testPoweredFlight() {
    std::vector<float> heights(64, -1000.0f);
    Env e = flatEnv(heights);
    float climb[2];
    for (int flapping = 0; flapping < 2; flapping++) {
        Genome g;
        PartGene wing = part(1, 0.299608f, 0.045f, 1.269190f);
        wing.density = 0.45f;
        wing.strength = 2.5f;
        wing.jointRange = 0.9f;
        PartGene tail = wing;
        tail.id = 2;
        tail.length = 0.151418f;
        tail.thickness = 0.025f;
        tail.span = 0.074615f;
        g.parts = {wing, tail};
        LinkGene link;
        link.id = 3;
        link.from = 1;
        link.to = 2;
        link.angle = -0.067679f;
        g.links = {link};
        Body b = develop(g, {8, 0}, 1);
        b.particles[0].mass *= 3.564618f;
        b.particles[0].invMass = 1 / b.particles[0].mass;
        b.mass = 0;
        for (auto& p : b.particles) {
            b.mass += p.mass;
            p.v = {6, 0};
        }
        float y0 = 0;
        for (int k = 0; k < 1500; k++) {
            float phase = kTau * 4.959697f * (float)k * kDt;
            float pitch = flapping ? 0.124690f + 0.159742f * dsin(phase - 2.248780f) : 0.124690f;
            b.joints[0].target = b.joints[0].rest + pitch;
            b.segments[0].flapTarget = flapping ? 0.030579f + 0.971628f * dsin(phase) : 0.030579f;
            stepBody(b, e, kDt, kSubsteps);
            if (k == 300) y0 = b.center().y;
        }
        climb[flapping] = (b.center().y - y0) / (1200 * kDt);
    }
    std::printf("  flight fixture: %.2f m/s flapping, %.2f m/s with wings held still\n", climb[1], climb[0]);
    CHECK(climb[1] > 0.3f, "powered flight should be possible: %f", climb[1]);
    CHECK(climb[0] < -0.3f, "a still wing must not climb: %f", climb[0]);
}

// Random frantic flapping must stay within the muscle power budget.
static void testNoFlappingExploit() {
    std::vector<float> heights(64, -1000.0f);
    Env e = flatEnv(heights);
    Rng r{31};
    float worst = -1e9f;
    for (int n = 0; n < 150; n++) {
        Genome g = randomGenome(r);
        for (int k = 0; k < 10; k++) mutate(g, r, 2.0f);
        for (auto& p : g.parts) p.span = r.range(0.2f, 1.4f);
        Body b = develop(g, {8, 0}, 1);
        float y0 = b.center().y;
        for (int t = 0; t < 600; t++) {
            if (t % 3 == 0) {
                for (auto& s : b.segments) s.flapTarget = r.chance(0.5f) ? 1.2f : -1.2f;
                for (auto& j : b.joints) j.target = j.rest + r.range(-1, 1) * j.range;
            }
            stepBody(b, e, kDt, kSubsteps);
        }
        worst = std::max(worst, (b.center().y - y0) / 10.0f);
    }
    CHECK(worst < 0.5f, "noise flapping climbed at %f m/s", worst);
}

static void testBuoyancy() {
    std::vector<float> heights(128, -10.0f);
    Env e = flatEnv(heights);
    e.waterLevel = 0;
    for (float density : {0.5f, 1.12f}) {
        Genome g;
        g.parts.push_back(part(1, 0.3f, 0.08f, 0));
        g.parts[0].density = density;
        Body b = develop(g, {5, -3}, 1);
        for (int t = 0; t < 600; t++) stepBody(b, e, kDt, kSubsteps);
        if (density < 1) CHECK(b.center().y > -0.6f, "light tissue should float, y=%f", b.center().y);
        else CHECK(b.center().y < -3.0f, "dense tissue should sink, y=%f", b.center().y);
    }
}

static Config smallConfig(uint64_t seed, int threads) {
    Config c;
    c.seed = seed;
    c.founders = 60;
    c.threads = threads;
    return c;
}

static void testDeterminismAndSaving() {
    World a(smallConfig(5, 1)), b(smallConfig(5, 4)), other(smallConfig(6, 1));
    a.step(1500);
    b.step(1500);
    other.step(1500);
    CHECK(a.hash() == b.hash(), "thread count changed the result");
    CHECK(a.hash() != other.hash(), "seed has no effect");
    std::vector<uint8_t> saved = a.save();
    World c(smallConfig(99, 1));
    CHECK(c.load(saved), "load failed");
    a.step(900);
    c.step(900);
    CHECK(a.hash() == c.hash(), "a loaded world diverges from the original");
    saved.resize(saved.size() / 2);
    CHECK(!c.load(saved), "truncated save accepted");
    CHECK(!c.load(std::vector<uint8_t>(64, 0xff)), "garbage accepted");
}

static void testEcosystem() {
    Config cfg = smallConfig(1, 2);
    cfg.founders = 90;
    World w(cfg);
    w.step(60 * 600);
    CHECK(w.births > 100, "only %u births in ten minutes", w.births);
    CHECK((int)w.creatures.size() >= 20, "population collapsed to %zu", w.creatures.size());
    CHECK((int)w.creatures.size() <= cfg.maxPopulation, "population above cap");
    for (auto& c : w.creatures) {
        CHECK(w.records.count(c->id) == 1, "living creature without lineage record");
        uint32_t id = c->id;
        int guard = 0;
        while (id && guard++ < 100000) {
            auto it = w.records.find(id);
            CHECK(it != w.records.end(), "broken ancestry");
            if (it == w.records.end()) break;
            id = it->second.parentA;
        }
    }
    CHECK(w.records.size() < 6000, "lineage memory not pruned: %zu", w.records.size());
}

static void testCApi() {
    IEvoConfig cfg = ievo_default_config();
    cfg.founders = 30;
    IEvoWorld* w = ievo_create(&cfg);
    ievo_step(w, 300);
    IEvoBrief brief[200];
    int n = ievo_creatures(w, brief, 200);
    CHECK(n > 0, "no creatures");
    IEvoCreatureInfo info;
    CHECK(ievo_creature_info(w, brief[0].id, &info) == 1 && info.alive == 1, "info");
    char text[4000];
    CHECK(ievo_genome_text(w, brief[0].id, text, sizeof text) > 50, "genome text");
    IEvoNode nodes[64];
    IEvoLink links[128];
    int linkCount = 0;
    CHECK(ievo_brain(w, brief[0].id, 0, nodes, 64, links, 128, &linkCount) >= 30, "brain view");
    uint8_t genome[20000];
    int64_t size = ievo_export_genome(w, brief[0].id, genome, sizeof genome);
    CHECK(size > 0 && ievo_import_genome(w, genome, size, 10) != 0, "export/import");
    int64_t bytes = ievo_save(w, nullptr, 0);
    std::vector<uint8_t> data((size_t)bytes);
    ievo_save(w, data.data(), bytes);
    CHECK(ievo_load(w, data.data(), bytes) == 1, "save/load through C");
    ievo_destroy(w);
}

// Same seed, same result on every platform. CI runs this on arm64 against the value made on x86-64.
static void testGoldenHash() {
    World w(smallConfig(2026, 2));
    w.step(1200);
    unsigned long long h = w.hash();
    const unsigned long long expected = GOLDEN;
    CHECK(h == expected, "hash %llu differs from recorded %llu", h, expected);
}

int main() {
    testMath();
    testGenomeInvariants();
    testMomentumConservation();
    testNoLaunchExploit();
    testAerodynamics();
    testPoweredFlight();
    testNoFlappingExploit();
    testBuoyancy();
    testDeterminismAndSaving();
    testEcosystem();
    testCApi();
    testGoldenHash();
    std::printf(failures ? "%d FAILURES\n" : "all tests passed\n", failures);
    return failures ? 1 : 0;
}
