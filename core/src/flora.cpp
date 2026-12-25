// Plants are organisms too: they grow, compete for light and space, seed with mutation
// and die. Height, toughness and toxins protect them from grazers but slow growth.
#include <algorithm>
#include "world.hpp"

namespace ievo {
namespace {

PlantGenes wildGenes(Rng& r, const Region& region) {
    PlantGenes g;
    float u = r.uni();
    g.height = 0.06f + 0.6f * u * u;
    g.tough = r.range(0.0f, 0.3f);
    g.toxin = r.range(0.0f, 0.15f);
    g.preferred = region.temperature + r.range(-5, 5);
    g.hue = r.range(0.2f, 0.45f);
    return g;
}

PlantGenes mutatePlant(PlantGenes g, Rng& r) {
    g.height = clampf(g.height * (1 + r.gauss() * 0.12f), 0.05f, 2.4f);
    g.tough = clampf(g.tough + r.gauss() * 0.05f, 0, 1);
    g.toxin = clampf(g.toxin + r.gauss() * 0.05f, 0, 1);
    g.preferred = clampf(g.preferred + r.gauss() * 1.0f, -15, 40);
    g.hue += r.gauss() * 0.015f;
    g.hue -= std::floor(g.hue);
    return g;
}

}  // namespace

void World::buildPlants() {
    plants.clear();
    for (int bin = 0; bin < kBins; bin++) {
        float left = (float)bin * kBin;
        const Region& region = regionAt(left + kBin * 0.5f);
        int n = (int)((float)region.plantsPerBin * config.foodDensity);
        for (int i = 0; i < n; i++) {
            Plant p;
            p.x = left + rng.range(0, kBin);
            p.y = env().height(p.x);
            p.genes = wildGenes(rng, region);
            if (p.y < 0) p.genes.height = rng.range(0.1f, -p.y > 0.2f ? -p.y : 0.2f);
            p.lifespan = rng.range(500, 1300);
            p.age = rng.range(0, 400);
            p.energy = p.capacity() * rng.range(0.4f, 1.0f);
            plants.push_back(p);
        }
    }
    for (int i = 0; i < (int)(90 * config.foodDensity); i++) {
        Item s;
        s.type = ItemSpore;
        s.x = s.homeX = rng.range(0, kWorldWidth);
        s.y = env().height(s.x) + rng.range(0.8f, 4.0f);
        s.energy = 22;
        items.push_back(s);
    }
}

// Runs a few times a second with the elapsed time.
void World::updatePlants() {
    const float dt = 30 * kDt;
    Env e = env();
    std::vector<int> count((size_t)kBins, 0);
    std::vector<float> height((size_t)kBins, 0.0f);
    for (auto& p : plants) {
        int b = binOf(p.x);
        count[(size_t)b]++;
        height[(size_t)b] += p.genes.height;
    }
    for (int b = 0; b < kBins; b++) height[(size_t)b] /= (float)std::max(1, count[(size_t)b]);

    float light = 0.35f + 0.65f * daylight();
    float weather = event.type == EventDrought ? 1.0f - 0.85f * eventStrength() : 1.0f;
    size_t existing = plants.size();
    for (size_t i = 0; i < existing; i++) {
        Plant& p = plants[i];
        p.age += dt;
        float temp = temperature(p.x);
        float off = (temp - p.genes.preferred) / 18.0f;
        float fit = clampf(1.0f - off * off, 0.08f, 1.0f);
        // Taller than the neighbours means more light.
        float mean = height[(size_t)binOf(p.x)];
        float sun = 0.55f + 0.9f * p.genes.height / (p.genes.height + mean + 0.01f);
        float cost = (1.0f - 0.45f * p.genes.tough) * (1.0f - 0.45f * p.genes.toxin) / (1.0f + 0.35f * p.genes.height);
        // Water filters light, so algae grow more slowly than land plants.
        float depth = p.y < e.waterLevel ? 0.55f : 1.0f;
        float growth = 1.2f * fit * sun * cost * light * weather * depth * config.foodDensity;
        p.energy = std::min(p.capacity(), p.energy + growth * dt);
        if (event.type == EventWildfire && std::fabs(wrapDx(p.x - event.x)) < event.radius * eventStrength() &&
            p.y >= waterLevel() && rng.chance(0.03f))
            p.dead = 1;
        if (p.age > p.lifespan) p.dead = 1;
        // Seeding needs a surplus and free room.
        if (!p.dead && p.age > 40 && p.energy > 0.7f * p.capacity() && rng.chance(0.02f)) {
            float x = wrapX(p.x + rng.gauss() * 7.0f);
            int b = binOf(x);
            const Region& region = regionAt(x);
            if (count[(size_t)b] < (int)((float)region.plantsPerBin * config.foodDensity)) {
                Plant child;
                child.x = x;
                child.y = e.height(x);
                child.genes = mutatePlant(p.genes, rng);
                child.generation = p.generation + 1;
                child.lifespan = rng.range(500, 1300);
                child.energy = 0.25f * child.capacity();
                p.energy -= 0.25f * p.capacity();
                count[(size_t)b]++;
                plants.push_back(child);
            }
        }
    }
    // Wind-borne seeds bring life back to bare ground.
    for (int b = 0; b < kBins; b++) {
        if (count[(size_t)b] >= 2 || !rng.chance(0.02f)) continue;
        Plant p;
        p.x = (float)b * kBin + rng.range(0, kBin);
        p.y = e.height(p.x);
        p.genes = wildGenes(rng, regionAt(p.x));
        p.lifespan = rng.range(500, 1300);
        p.energy = 0.4f * p.capacity();
        plants.push_back(p);
    }
    plants.erase(std::remove_if(plants.begin(), plants.end(), [](const Plant& p) { return p.dead != 0; }),
                 plants.end());
}

// Carrion rots and sinks; spores (airborne food) drift with the wind and return.
void World::updateItems() {
    Env e = env();
    size_t w = 0;
    for (size_t i = 0; i < items.size(); i++) {
        Item& f = items[i];
        if (f.type == ItemMeat) {
            f.timer -= kDt;
            if (f.timer <= 0 || !f.alive) continue;
            float floor = e.height(f.x) + 0.06f;
            if (f.y > floor) f.y = std::max(floor, f.y - 1.0f * kDt);
        } else if (!f.alive) {
            f.timer -= kDt;
            if (f.timer <= 0) {
                f.alive = 1;
                f.x = wrapX(f.homeX + rng.range(-10, 10));
                f.y = e.height(f.x) + rng.range(0.8f, 4.0f);
            }
        } else {
            f.x = wrapX(f.x + e.wind.x * 0.25f * kDt);
            float floor = std::max(e.height(f.x), e.waterLevel) + 0.6f;
            if (f.y < floor) f.y = floor;
        }
        items[w++] = f;
    }
    items.resize(w);
}

}  // namespace ievo
