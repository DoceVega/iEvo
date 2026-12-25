// World lifecycle: creation, birth, death, species and the main loop.
#include "world.hpp"
#include <algorithm>
#include <cstring>

namespace ievo {
namespace {

constexpr float kCompatibility = 2.4f;  // genetic distance that separates species and mates

int seedKey(const Creature& c) {
    int n = (int)c.body.segments.size();
    int size = n <= 2 ? 0 : n <= 4 ? 1 : n <= 7 ? 2 : 3;
    int wing = c.body.membraneArea < 0.005f ? 0 : c.body.membraneArea < 0.08f ? 1 : 2;
    float t = c.behaviour.observed > 1 ? c.behaviour.observed : 1;
    int habitat = c.behaviour.water / t > 0.5f ? 1 : c.behaviour.air / t > 0.3f ? 2 : 0;
    // One niche per region as well, so the bank does not forget cold or desert lineages.
    return size + 4 * wing + 12 * habitat + 36 * (int)regionAt(c.center.x).biome;
}

}  // namespace


World::World(const Config& c) : config(c) {
    rng.s = c.seed * 0x9E3779B97F4A7C15ull + 12345;
    pool_.reset(new Pool(c.threads));
    buildTerrain();
    buildPlants();
    for (int i = 0; i < config.founders; i++) {
        Genome g = randomGenome(rng);
        float x = rng.range(0, kWorldWidth);
        spawn(g, x, 0, 0, 0, 0, -1, 1.0f);
        randomFounders++;
    }
}

Env World::env() const {
    Env e;
    e.heights = terrain.data();
    e.cells = (int)terrain.size();
    e.cellSize = 0.25f;
    e.width = kWorldWidth;
    e.waterLevel = waterLevel();
    e.wind = {config.wind * 1.5f * dsin(time * kTau / 240.0f), 0};
    e.thermalFrom = 155;
    e.thermalTo = 215;
    e.thermal = config.wind * 1.2f * daylight();
    return e;
}

Creature* World::find(uint32_t id) {
    for (auto& c : creatures)
        if (c->id == id) return c.get();
    return nullptr;
}

Creature* World::spawn(const Genome& g, float x, uint32_t parentA, uint32_t parentB, uint32_t generation,
                       uint32_t mutations, float energy, float growth) {
    std::unique_ptr<Creature> c(new Creature());
    c->id = nextId++;
    c->parentA = parentA;
    c->parentB = parentB;
    c->generation = generation;
    c->mutations = mutations;
    c->genome = g;
    c->growth = growth;
    c->facing = rng.chance(0.5f) ? 1 : -1;
    c->body = develop(g, {0, 0}, growth);
    // Mirror the rest pose for left-facing creatures, then drop onto the ground.
    if (c->facing < 0) {
        for (auto& p : c->body.particles) p.p.x = -p.p.x;
        for (auto& j : c->body.joints) { j.rest = -j.rest; j.target = j.rest; j.lastAngle = j.rest; }
    }
    Env e = env();
    float lift = -1e9f;
    for (auto& p : c->body.particles) {
        float need = e.height(x + p.p.x) - (p.p.y - p.radius);
        if (need > lift) lift = need;
    }
    for (auto& p : c->body.particles) {
        p.p.x += x;
        p.p.y += lift + 0.03f;
        p.prev = p.p;
    }
    c->center = c->body.center();
    c->lastX = c->center.x;
    c->brain.build(g, (int)c->body.segments.size());
    c->msgUp.assign(c->body.segments.size(), 0.0f);
    c->msgDown.assign(c->body.segments.size(), 0.0f);
    c->energy = energy < 0 ? c->maxEnergy() * 0.6f : energy;
    c->lifespan = rng.range(320, 520);
    c->clock = rng.uni();
    c->cooldown = rng.range(4, 10);
    uint32_t parentSpecies = 0;
    auto it = records.find(parentA);
    if (it != records.end()) {
        it->second.childRecords++;
        parentSpecies = it->second.species;
    }
    assignSpecies(*c, parentSpecies);
    Record r;
    r.id = c->id;
    r.parentA = parentA;
    r.parentB = parentB;
    r.species = c->species;
    r.generation = generation;
    r.mutations = mutations;
    r.birth = time;
    r.genome = g;
    records[r.id] = std::move(r);
    Creature* out = c.get();
    creatures.push_back(std::move(c));
    return out;
}

void World::assignSpecies(Creature& c, uint32_t parentSpecies) {
    Species* found = nullptr;
    for (auto& s : species)
        if (s.id == parentSpecies && geneticDistance(c.genome, s.representative) < kCompatibility) found = &s;
    if (!found)
        for (auto& s : species)
            if (s.living > 0 && geneticDistance(c.genome, s.representative) < kCompatibility) { found = &s; break; }
    if (!found) {
        Species s;
        s.id = nextSpecies++;
        s.parent = parentSpecies;
        s.birth = time;
        s.hue = std::fmod((float)s.id * 0.618034f, 1.0f);
        s.representative = c.genome;
        species.push_back(std::move(s));
        found = &species.back();
    }
    found->living++;
    found->total++;
    found->extinct = -1;
    c.species = found->id;
}

void World::releaseRecord(uint32_t id) {
    while (id) {
        auto it = records.find(id);
        if (it == records.end() || it->second.death < 0 || it->second.childRecords > 0) return;
        uint32_t parent = it->second.parentA;
        records.erase(it);
        auto p = records.find(parent);
        if (p == records.end()) return;
        p->second.childRecords--;
        id = parent;
    }
}

void World::kill(Creature& c, Cause cause) {
    if (c.dead) return;
    c.dead = 1;
    deaths++;
    died[cause]++;
    for (auto& s : species)
        if (s.id == c.species && s.living > 0 && --s.living == 0) s.extinct = time;
    // Carrion keeps energy in the ecosystem.
    if (std::isfinite(c.center.x) && std::isfinite(c.center.y)) {
        Item f;
        f.type = ItemMeat;
        f.x = f.homeX = wrapX(c.center.x);
        f.y = c.center.y;
        f.energy = 0.3f * std::max(c.energy, 0.0f) + 12.0f * c.body.mass;
        f.timer = 60;
        items.push_back(f);
    }
    // Which kinds of mutation went along with reproductive success?
    for (int k = 0; k < kMutationKinds; k++)
        if (c.mutations & (1u << k)) { mutationStats[k].deaths++; mutationStats[k].offspring += (float)c.offspring; }
    if (c.parentA && !(c.mutations & ~(uint32_t)MutSexual)) {
        mutationStats[kMutationKinds].deaths++;
        mutationStats[kMutationKinds].offspring += (float)c.offspring;
    }
    if (c.offspring > 0 && std::isfinite(c.center.x)) {
        int key = seedKey(c);
        float score = (float)c.offspring + c.age * 0.001f;
        bool placed = false;
        for (auto& e : bank)
            if (e.key == key) {
                placed = true;
                if (score >= e.score) { e.score = score; e.genome = c.genome; }
                else e.score *= 0.995f;
            }
        if (!placed) bank.push_back({key, score, c.genome});
    }
    auto it = records.find(c.id);
    if (it != records.end()) {
        it->second.death = time;
        it->second.cause = cause;
        it->second.offspring = c.offspring;
        releaseRecord(c.id);
    }
}

void World::buildGrids() {
    plantGrid_.assign(kBins, {});
    itemGrid_.assign(kBins, {});
    creatureGrid_.assign(kBins, {});
    for (size_t i = 0; i < plants.size(); i++) plantGrid_[(size_t)binOf(plants[i].x)].push_back((int)i);
    for (size_t i = 0; i < items.size(); i++)
        if (items[i].alive) itemGrid_[(size_t)binOf(items[i].x)].push_back((int)i);
    for (size_t i = 0; i < creatures.size(); i++) {
        creatures[i]->center = creatures[i]->body.center();
        creatures[i]->hidden = camouflage(creatures[i]->genome, creatures[i]->center.x);
        creatureGrid_[(size_t)binOf(creatures[i]->center.x)].push_back((int)i);
    }
}

void World::reproduce(Creature& c) {
    const Traits& t = c.genome.traits;
    if (c.dead || c.growth < 0.95f || c.age < 8 || c.cooldown > 0 || c.sick > 0) return;
    if (c.energy < t.threshold * c.maxEnergy()) return;
    if ((int)creatures.size() >= config.maxPopulation) return;
    Creature* mate = nullptr;
    if (config.sexual) {
        // Nearby and compatible; choosy parents favour showy partners.
        float best = -1e9f;
        int home = binOf(c.center.x);
        for (int k = -1; k <= 1; k++)
            for (int i : creatureGrid_[(size_t)((home + k + kBins) % kBins)]) {
                Creature& o = *creatures[(size_t)i];
                if (&o == &c || o.dead || o.age < 8 || o.energy < o.maxEnergy() * 0.35f) continue;
                float dx = wrapDx(o.center.x - c.center.x), dy = o.center.y - c.center.y;
                float d2 = dx * dx + dy * dy;
                if (d2 >= 25 || geneticDistance(c.genome, o.genome) >= kCompatibility) continue;
                float score = 3.0f * t.choosy * o.genome.traits.display - d2 / 25.0f;
                if (score > best) { best = score; mate = &o; }
            }
    }
    Genome g = mate ? crossover(c.genome, mate->genome, rng) : c.genome;
    uint32_t mutations = mutate(g, rng, config.mutationRate);
    if (mate) { mutations |= MutSexual; crossovers++; }
    float share = c.energy * t.invest;
    c.energy -= share;
    c.cooldown = 10;
    c.offspring++;
    births++;
    if (mate) {
        mate->offspring++;
        auto m = records.find(mate->id);
        if (m != records.end()) m->second.offspring = mate->offspring;
    }
    auto r = records.find(c.id);
    if (r != records.end()) r->second.offspring = c.offspring;
    uint32_t generation = std::max(c.generation, mate ? mate->generation : 0u) + 1;
    Creature* child = spawn(g, wrapX(c.center.x + rng.range(-0.8f, 0.8f)), c.id, mate ? mate->id : 0,
                            generation, mutations, 1.0f, 0.6f);
    child->energy = std::min(child->maxEnergy(), share * 0.9f);
    // Morphological innovation protection: a changed body gets time to adapt before
    // paying full running costs.
    if (config.juvenileGrace && (mutations & (MutNewPart | MutNewLink | MutLostLink))) child->grace = 30;
}

// Extinction guard. Reseeds mostly from a bank of past breeders, one per niche.
void World::refill() {
    int missing = config.minPopulation - (int)creatures.size();
    for (int i = 0; i < std::min(missing, 2); i++) {
        float x = rng.range(0, kWorldWidth);
        if (config.seedBank && !bank.empty() && rng.chance(0.75f)) {
            Genome g = bank[(size_t)rng.below((int)bank.size())].genome;
            uint32_t m = mutate(g, rng, config.mutationRate);
            spawn(g, x, 0, 0, 0, m, -1, 1.0f);
            reseeds++;
        } else {
            spawn(randomGenome(rng), x, 0, 0, 0, 0, -1, 1.0f);
            randomFounders++;
        }
    }
}

void World::step(int n) {
    for (int it = 0; it < n; it++) {
        updateClimate();
        buildGrids();
        bool think = (tick & 1) == 0;
        pool_->run((int)creatures.size(), [&](int i) { senseAndAct(*creatures[(size_t)i], think); });
        collide();
        for (size_t i = 0; i < creatures.size(); i++)
            if (!creatures[i]->dead) interact(*creatures[i]);
        if (tick % 30 == 0) updateDisease();
        size_t existing = creatures.size();
        for (size_t i = 0; i < existing; i++) reproduce(*creatures[i]);
        creatures.erase(std::remove_if(creatures.begin(), creatures.end(),
                                       [](const std::unique_ptr<Creature>& c) { return c->dead != 0; }),
                        creatures.end());
        updateItems();
        if (tick % 30 == 15) updatePlants();
        if (tick % 30 == 0) refill();
        time += kDt;
        tick++;
        if (tick % 600 == 0) {
            history.push_back(measure());
            if (history.size() > 1024) {
                size_t w = 0;
                for (size_t i = 0; i < history.size(); i += 2) history[w++] = history[i];
                history.resize(w);
            }
            // Forget the oldest extinct species once the list grows large.
            for (size_t i = 0; i < species.size() && species.size() > 300;) {
                if (species[i].living == 0) species.erase(species.begin() + (long)i);
                else i++;
            }
        }
    }
}

const char* World::behaviourName(const Creature& c) {
    const Behaviour& b = c.behaviour;
    if (b.observed < 5) return "too young to say";
    float speed = b.distance / b.observed;
    if (b.water / b.observed > 0.6f) return speed > 0.15f ? "swimming" : "drifting in water";
    if (b.longestAir > 2.0f && b.airClimb > 0.5f) return "gaining height airborne";
    if (b.longestAir > 1.2f) return "long airborne phases";
    if (b.air / b.observed > 0.12f && speed > 0.2f) return "hopping / bounding";
    if (speed > 0.6f) return "fast ground movement";
    if (speed > 0.12f) return "crawling / walking";
    return "mostly stationary";
}

Sample World::measure() const {
    Sample s{};
    s.time = time;
    s.population = (float)creatures.size();
    s.births = (float)births;
    s.deaths = (float)deaths;
    for (auto& sp : species)
        if (sp.living > 0) s.species++;
    std::vector<uint32_t> plans;
    for (auto& c : creatures) {
        s.segments += (float)c->body.segments.size();
        s.mass += c->body.adultMass;
        s.membrane += c->body.membraneArea;
        s.diet += c->genome.traits.diet;
        float t = std::max(c->behaviour.observed, 1.0f);
        s.airborne += c->behaviour.air / t;
        s.aquatic += c->behaviour.water / t;
        s.speed += c->behaviour.distance / t;
        s.generation = std::max(s.generation, (float)c->generation);
        uint32_t plan = 2166136261u;  // topology fingerprint: which segment hangs off which
        for (auto& seg : c->body.segments) plan = (plan ^ (uint32_t)(seg.parent + 2 + 17 * seg.a)) * 16777619u;
        if (std::find(plans.begin(), plans.end(), plan) == plans.end()) plans.push_back(plan);
    }
    for (auto& c : creatures) {
        s.armor += c->body.armor;
        s.spike += c->body.spike;
        s.coat += c->body.coat;
        s.jaw += c->genome.traits.jaw;
        s.night += c->genome.traits.night;
        s.camouflage += camouflage(c->genome, c->center.x);
    }
    for (auto& p : plants) {
        s.plantToxin += p.genes.toxin;
        s.plantTough += p.genes.tough;
        s.plantHeight += p.genes.height;
    }
    s.plants = (float)plants.size();
    float np = std::max(1.0f, s.plants);
    s.plantToxin /= np;
    s.plantTough /= np;
    s.plantHeight /= np;
    for (int i = 0; i < kCauses; i++) s.died[i] = (float)died[i];
    float n = std::max(1.0f, s.population);
    s.armor /= n; s.spike /= n; s.coat /= n; s.jaw /= n; s.night /= n; s.camouflage /= n;
    s.segments /= n; s.mass /= n; s.membrane /= n; s.diet /= n;
    s.airborne /= n; s.aquatic /= n; s.speed /= n;
    s.bodyPlans = (float)plans.size();
    return s;
}

uint64_t World::hash() const {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](float v) {
        uint32_t u;
        std::memcpy(&u, &v, 4);
        h = (h ^ u) * 1099511628211ull;
    };
    mix((float)creatures.size());
    for (auto& c : creatures) {
        mix((float)c->id);
        mix(c->energy);
        for (auto& p : c->body.particles) { mix(p.p.x); mix(p.p.y); }
    }
    for (auto& f : items) { mix(f.x); mix((float)f.alive); }
    for (auto& p : plants) { mix(p.x); mix(p.energy); }
    return h;
}

}  // namespace ievo
