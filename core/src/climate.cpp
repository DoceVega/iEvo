// Terrain, regions, day and night, seasons, temperature and disasters.
#include <algorithm>
#include "world.hpp"

namespace ievo {

// Seven regions with different demands, so lineages can specialise. Water and height
// separate them enough for populations to drift apart.
const Region kRegions[kBiomes] = {
    {0, 80, Meadow, 18, 5, 34, 0.36f, 0.55f, 0.24f},
    {80, 150, Lake, 16, 3, 20, 0.13f, 0.32f, 0.50f},
    {150, 220, Cliffs, 11, 7, 18, 0.48f, 0.40f, 0.34f},
    {220, 300, Snow, -2, 6, 14, 0.86f, 0.89f, 0.93f},
    {300, 340, Sea, 9, 2, 14, 0.08f, 0.22f, 0.42f},
    {340, 420, Desert, 29, 11, 14, 0.82f, 0.68f, 0.40f},
    {420, 480, Forest, 22, 4, 36, 0.16f, 0.33f, 0.18f},
};

const Region& regionAt(float x) {
    x = wrapX(x);
    for (auto& r : kRegions)
        if (x >= r.from && x < r.to) return r;
    return kRegions[0];
}

void World::buildTerrain() {
    const int cells = (int)(kWorldWidth / 0.25f);
    terrain.assign((size_t)cells, 0.3f);
    float p1 = rng.range(0, kTau);
    float p2 = rng.range(0, kTau);
    float p3 = rng.range(0, kTau);
    for (int i = 0; i < cells; i++) {
        float x = (float)i * 0.25f;
        const Region& r = regionAt(x);
        float edge = std::min(x - r.from, r.to - x);
        float h = 0.3f + 0.04f * dsin(x * 1.7f + p1);
        switch (r.biome) {
            case Meadow: h += 0.25f * clampf(edge / 8, 0, 1) * (1 + dsin(x * 0.21f + p2)); break;
            case Lake: h = 0.3f - clampf(edge / 10, 0, 1) * (2.8f + 0.4f * dsin(x * 0.4f + p2)); break;
            case Cliffs: {
                const float levels[8] = {0.3f, 0.9f, 1.6f, 2.6f, 3.4f, 1.8f, 1.1f, 0.6f};
                int step = (int)((x - r.from) / (r.to - r.from) * 8);
                h = levels[step < 0 ? 0 : step > 7 ? 7 : step];
                break;
            }
            case Snow:
                h = 0.4f + clampf(edge / 14, 0, 1) * (2.2f + 0.9f * dsin(x * 0.19f + p3) + 0.2f * dsin(x * 1.3f + p1));
                break;
            case Sea: h = 0.3f - clampf(edge / 7, 0, 1) * (4.0f + 0.5f * dsin(x * 0.3f + p3)); break;
            case Desert:
                h += clampf(edge / 8, 0, 1) * (0.7f + 0.6f * dsin(x * 0.33f + p2) + 0.15f * dsin(x * 0.9f + p3));
                break;
            case Forest: {
                float bump = dsin(x * 2.4f + p1);
                if (bump > 0.8f) h += (bump - 0.8f) * 1.8f;  // rocks and roots
                break;
            }
        }
        terrain[(size_t)i] = h;
    }
}

float World::daylight() const { return clampf(0.55f + 0.75f * dsin(time * kTau / kDayLength), 0.12f, 1.0f); }
float World::season() const { return dsin(time * kTau / kYearLength); }

float World::eventStrength() const {
    if (event.type == EventNone) return 0;
    float t = time - event.start;
    return clampf(std::min(t, event.duration - t) / 25.0f, 0, 1);
}

float World::temperature(float x) const {
    x = wrapX(x);
    const Region& r = regionAt(x);
    // Blend with the neighbouring region near a border.
    float base = r.temperature, swing = r.daySwing;
    float edge = std::min(x - r.from, r.to - x);
    if (edge < 10) {
        const Region& n = regionAt(x - r.from < r.to - x ? r.from - 1 : r.to + 1);
        float k = 0.5f * (1 - edge / 10);
        base += (n.temperature - base) * k;
        swing += (n.daySwing - swing) * k;
    }
    // Daytime warmth lags the light a little.
    float t = base + config.climate * (swing * dsin((time - 20) * kTau / kDayLength) + 7.0f * season());
    float s = eventStrength();
    if (event.type == EventColdSnap) t -= 14 * s;
    if (event.type == EventHeatwave) t += 11 * s;
    if (event.type == EventWildfire && std::fabs(wrapDx(x - event.x)) < event.radius) t += 30 * s;
    return t;
}

float World::waterLevel() const { return event.type == EventFlood ? 1.3f * eventStrength() : 0.0f; }

void pigment(const Traits& t, float& r, float& g, float& b) {
    auto channel = [&](float n) {
        float k = n + t.hue * 6;
        k -= 6 * std::floor(k / 6);
        return t.value - t.value * t.saturation * clampf(std::min(k, 4 - k), 0, 1);
    };
    r = channel(5);
    g = channel(3);
    b = channel(1);
}

float World::camouflage(const Genome& g, float x) const {
    float r, gg, b;
    pigment(g.traits, r, gg, b);
    const Region& region = regionAt(x);
    float light = 0.45f + 0.55f * daylight();
    float dr = r - region.r, dg = gg - region.g, db = b - region.b;
    float contrast = std::sqrt(dr * dr + dg * dg + db * db) * light + 0.35f * g.traits.display;
    return clampf(1.0f - contrast * 1.3f, 0.0f, 1.0f);
}

void World::comfort(const Creature& c, float& coldBelow, float& hotAbove) const {
    float fat = c.genome.traits.fat * clampf(c.energy / c.maxEnergy(), 0, 1);
    float coat = c.body.coat;
    coldBelow = 13.0f - 24.0f * coat - 7.0f * fat - 2.0f * std::min(c.body.mass, 3.0f);
    hotAbove = 32.0f - 13.0f * coat - 5.0f * fat;
}

void World::startEvent(EventType type, float x) {
    event.type = type;
    event.start = time;
    event.x = wrapX(x);
    event.radius = 35;
    float length = rng.range(150, 260);
    event.duration = type == EventWildfire ? length * 0.4f : length;
}

void World::updateClimate() {
    if (event.type != EventNone && time - event.start >= event.duration) event.type = EventNone;
    if (event.type == EventNone && config.disasters > 0 && time >= nextEvent) {
        int pick = 1 + rng.below(5);
        float x = rng.range(0, kWorldWidth);
        startEvent((EventType)pick, x);
        float gap = rng.range(500, 1100);
        nextEvent = time + event.duration + gap / config.disasters;
    }
}

}  // namespace ievo
