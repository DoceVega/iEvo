#include "world.hpp"
#include <algorithm>
#include <cstring>

namespace ievo {
namespace {

constexpr float kBin = 6.0f;
constexpr int kBins = (int)(kWorldWidth / kBin);
constexpr float kCompatibility = 2.2f;  // genetic distance that separates species and mates

int binOf(float x) {
    int b = (int)std::floor(x / kBin) % kBins;
    return b < 0 ? b + kBins : b;
}

float regrowEnergy(uint8_t type) {
    switch (type) {
        case FoodPlant: return 24;
        case FoodFruit: return 45;
        case FoodAlgae: return 18;
        case FoodSpore: return 28;
        default: return 0;
    }
}

// Most ground plants are low; a few stand on taller stalks.
float plantHeight(Rng& r) {
    float u = r.uni();
    return 0.05f + 0.65f * u * u;
}

int seedKey(const Creature& c) {
    int n = (int)c.body.segments.size();
    int size = n <= 2 ? 0 : n <= 4 ? 1 : n <= 7 ? 2 : 3;
    int wing = c.body.membraneArea < 0.005f ? 0 : c.body.membraneArea < 0.08f ? 1 : 2;
    float t = c.behaviour.observed > 1 ? c.behaviour.observed : 1;
    int habitat = c.behaviour.water / t > 0.5f ? 1 : c.behaviour.air / t > 0.3f ? 2 : 0;
    return size + 4 * wing + 12 * habitat;
}

}  // namespace

float wrapX(float x) { return x - kWorldWidth * std::floor(x / kWorldWidth); }
float wrapDx(float d) { return d - kWorldWidth * std::floor(d / kWorldWidth + 0.5f); }

World::World(const Config& c) : config(c) {
    rng.s = c.seed * 0x9E3779B97F4A7C15ull + 12345;
    pool_.reset(new Pool(c.threads));
    buildTerrain();
    buildFood();
    for (int i = 0; i < config.founders; i++) {
        Genome g = randomGenome(rng);
        spawn(g, rng.range(0, kWorldWidth), 0, 0, 0, 0, -1, 1.0f);
        randomFounders++;
    }
}

// Five regions so that lineages can specialise and be geographically isolated:
// plains, hills, lake, stepped cliffs (with rising air), scrub.
void World::buildTerrain() {
    const int cells = (int)(kWorldWidth / 0.25f);
    terrain.assign((size_t)cells, 0.3f);
    float p1 = rng.range(0, kTau), p2 = rng.range(0, kTau), p3 = rng.range(0, kTau);
    for (int i = 0; i < cells; i++) {
        float x = (float)i * 0.25f;
        float h = 0.3f + 0.04f * dsin(x * 1.7f + p1);
        if (x > 48 && x < 96) {
            float e = clampf(std::min(x - 48, 96 - x) / 6, 0, 1);
            h += e * (1.0f + 0.7f * dsin(x * 0.55f + p2) + 0.25f * dsin(x * 1.9f + p3));
        } else if (x >= 96 && x < 144) {
            float e = clampf(std::min(x - 96, 144 - x) / 10, 0, 1);
            h = 0.3f - e * (3.0f + 0.4f * dsin(x * 0.4f + p2));
        } else if (x >= 144 && x < 192) {
            float u = (x - 144) / 48.0f;
            int step = (int)(u * 8);
            const float levels[8] = {0.3f, 0.9f, 1.6f, 2.6f, 3.4f, 1.2f, 0.7f, 0.3f};
            h = levels[step < 0 ? 0 : step > 7 ? 7 : step];
        } else if (x >= 192) {
            float bump = dsin(x * 2.4f + p1);
            if (bump > 0.8f) h += (bump - 0.8f) * 1.8f;  // rocks
        }
        terrain[(size_t)i] = h;
    }
}

Env World::env() const {
    Env e;
    e.heights = terrain.data();
    e.cells = (int)terrain.size();
    e.cellSize = 0.25f;
    e.width = kWorldWidth;
    e.waterLevel = 0;
    e.wind = {config.wind * 1.5f * dsin(time * kTau / 240.0f), 0};
    e.thermalFrom = 150;
    e.thermalTo = 186;
    e.thermal = config.wind * 1.2f;
    return e;
}

void World::buildFood() {
    Env e = env();
    auto add = [&](uint8_t type, float x, float above) {
        Food f;
        f.type = type;
        f.x = f.homeX = wrapX(x);
        f.y = f.homeY = e.height(x) + above;
        f.energy = regrowEnergy(type);
        food.push_back(f);
    };
    float d = config.foodDensity;
    for (int i = 0; i < (int)(520 * d); i++) {
        float x = rng.range(0, kWorldWidth);
        if (e.height(x) > 0.05f) add(FoodPlant, x, plantHeight(rng));
    }
    for (int i = 0; i < (int)(70 * d); i++) {
        float x = rng.chance(0.5f) ? rng.range(144, 192) : rng.range(192, 288);
        add(FoodFruit, x, rng.range(0.6f, 2.0f));
    }
    for (int i = 0; i < (int)(110 * d); i++) {
        float x = rng.range(102, 138);
        float h = e.height(x);
        Food f;
        f.type = FoodAlgae;
        f.x = f.homeX = x;
        f.y = f.homeY = rng.range(h + 0.1f, -0.1f);
        f.energy = regrowEnergy(FoodAlgae);
        food.push_back(f);
    }
    for (int i = 0; i < (int)(50 * d); i++) {
        float x = rng.range(0, kWorldWidth);
        add(FoodSpore, x, rng.range(0.8f, 4.0f));
    }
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
    c->lifespan = rng.range(260, 420);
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

void World::kill(Creature& c) {
    if (c.dead) return;
    c.dead = 1;
    deaths++;
    for (auto& s : species)
        if (s.id == c.species && s.living > 0 && --s.living == 0) s.extinct = time;
    // Carrion keeps energy in the ecosystem.
    if (std::isfinite(c.center.x) && std::isfinite(c.center.y)) {
        Food f;
        f.type = FoodMeat;
        f.x = f.homeX = wrapX(c.center.x);
        f.y = f.homeY = c.center.y;
        f.energy = 0.3f * std::max(c.energy, 0.0f) + 12.0f * c.body.mass;
        f.timer = 60;
        food.push_back(f);
    }
    // Which kinds of mutation went along with reproductive success?
    for (int k = 0; k < kMutationKinds; k++)
        if (c.mutations & (1u << k)) { mutationStats[k].deaths++; mutationStats[k].offspring += (float)c.offspring; }
    if (c.parentA && !(c.mutations & ~(uint32_t)MutSexual)) {
        mutationStats[kMutationKinds].deaths++;
        mutationStats[kMutationKinds].offspring += (float)c.offspring;
    }
    if (c.offspring > 0) {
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
        it->second.offspring = c.offspring;
        releaseRecord(c.id);
    }
}

void World::buildGrids() {
    foodGrid_.assign(kBins, {});
    creatureGrid_.assign(kBins, {});
    for (size_t i = 0; i < food.size(); i++)
        if (food[i].alive) foodGrid_[(size_t)binOf(food[i].x)].push_back((int)i);
    for (size_t i = 0; i < creatures.size(); i++) {
        creatures[i]->center = creatures[i]->body.center();
        creatureGrid_[(size_t)binOf(creatures[i]->center.x)].push_back((int)i);
    }
}

// Runs in parallel: may write only to `c`. Other creatures are read through cached
// values (center, genome, mass) that do not change during this phase.
void World::senseAndAct(Creature& c, bool thinkNow) {
    Body& body = c.body;
    Env e = env();
    if (thinkNow) {
        Vec2 head = body.particles[0].p;
        Vec2 center = body.center();
        Vec2 vel = body.velocity();
        float range = body.eyeRange;
        float diet = c.genome.traits.diet;
        float bestPlant = range * range, bestMeat = range * range, bestThreat = range * range;
        Vec2 plant, meat, threat;
        int reach = (int)(range / kBin) + 1;
        int home = binOf(head.x);
        for (int k = -reach; k <= reach; k++) {
            int b = (home + k + kBins) % kBins;
            for (int i : foodGrid_[(size_t)b]) {
                const Food& f = food[(size_t)i];
                Vec2 d{wrapDx(f.x - head.x), f.y - head.y};
                float d2 = dot(d, d);
                if (f.type == FoodMeat) { if (d2 < bestMeat) { bestMeat = d2; meat = d; } }
                else if (d2 < bestPlant) { bestPlant = d2; plant = d; }
            }
            for (int i : creatureGrid_[(size_t)b]) {
                const Creature& o = *creatures[(size_t)i];
                if (&o == &c) continue;
                Vec2 d{wrapDx(o.center.x - head.x), o.center.y - head.y};
                float d2 = dot(d, d);
                if (o.genome.traits.diet > 0.45f && o.body.adultMass > body.adultMass * 0.7f) {
                    if (d2 < bestThreat) { bestThreat = d2; threat = d; }
                } else if (diet > 0.45f && d2 < bestMeat) {
                    bestMeat = d2;
                    meat = d;
                }
            }
        }
        float f = (float)c.facing;
        float ground = e.height(center.x);
        float ahead = e.height(center.x + f * 0.8f) - ground;
        size_t n = body.segments.size();
        std::vector<float> up(n, 0), down(n, 0), childSum(n, 0), childCount(n, 0);
        std::vector<int> jointOf(n, -1);
        for (size_t j = 0; j < body.joints.size(); j++) jointOf[(size_t)body.joints[j].segment] = (int)j;
        for (size_t s = 1; s < n; s++) {
            int p = body.segments[s].parent;
            childSum[(size_t)p] += c.msgUp[s];
            childCount[(size_t)p] += 1;
        }
        for (size_t s = 0; s < n; s++) {
            const Segment& seg = body.segments[s];
            const Particle& a = body.particles[(size_t)seg.a];
            const Particle& b = body.particles[(size_t)seg.b];
            const PartGene& gene = c.genome.parts[(size_t)seg.gene];
            Vec2 t = b.p - a.p;
            float l = len(t);
            t = l > 1e-5f ? t * (1 / l) : Vec2{1, 0};
            Vec2 sv = (a.v + b.v) * 0.5f;
            Vec2 mid = (a.p + b.p) * 0.5f;
            float in[kInputs] = {};
            float phase = c.clock * kTau + seg.phase;
            in[0] = 1;
            in[1] = dsin(phase);
            in[2] = dcos(phase);
            int ji = jointOf[s];
            if (ji >= 0) {
                const Joint& j = body.joints[(size_t)ji];
                in[3] = f * wrapAngle(j.lastAngle - j.rest) / (j.range + 0.1f);
                in[4] = clampf(f * j.velocity * 0.1f, -2, 2);
            }
            in[5] = (a.contact || b.contact) ? 1.0f : 0.0f;
            in[6] = t.y;
            in[7] = f * t.x;
            in[8] = clampf(f * dot(sv, perp(t)) * 0.3f, -2, 2);
            in[9] = (mid.y < e.waterLevel && e.height(mid.x) < e.waterLevel) ? 1.0f : 0.0f;
            in[10] = dtanh(f * plant.x * 0.8f);
            in[11] = dtanh(plant.y * 1.5f);
            in[12] = dtanh(f * meat.x * 0.8f);
            in[13] = dtanh(meat.y * 1.5f);
            in[14] = dtanh(f * threat.x * 0.8f);
            in[15] = c.energy / c.maxEnergy() * 2 - 1;
            in[16] = clampf((center.y - ground) * 0.6f, 0, 2);
            in[17] = clampf(vel.y * 0.4f, -2, 2);
            in[18] = (float)seg.depth * 0.3f;
            in[19] = gene.tagA;
            in[20] = gene.tagB;
            in[21] = clampf(f * wrapDx(mid.x - center.x) * 3, -2, 2);
            in[22] = seg.parent >= 0 ? c.msgDown[(size_t)seg.parent] : 0;
            in[23] = childCount[s] > 0 ? childSum[s] / childCount[s] : 0;
            in[24] = clampf(ahead * 2, -2, 2);
            in[25] = seg.flap;
            const float* out = c.brain.think((int)s, in, config.lifetimeLearning != 0);
            if (ji >= 0) {
                Joint& j = body.joints[(size_t)ji];
                j.target = j.rest + f * j.range * out[0];
            }
            body.segments[s].flapTarget = out[5];
            up[s] = out[1];
            down[s] = out[2];
            if (s == 0) c.wantTurn = out[3] > 0.55f;
        }
        c.msgUp = up;
        c.msgDown = down;
    }
    // Turning round stands for rotating through the third dimension: the pose is mirrored.
    if (c.wantTurn && c.turnCooldown <= 0) {
        float cx = body.center().x;
        for (auto& p : body.particles) { p.p.x = 2 * cx - p.p.x; p.v.x = -p.v.x; p.prev = p.p; }
        for (auto& j : body.joints) { j.rest = -j.rest; j.target = -j.target; j.lastAngle = -j.lastAngle; }
        // Mirroring can put a limb inside a slope; lift the whole body out without
        // giving it any velocity.
        float lift = 0;
        for (auto& p : body.particles) lift = std::max(lift, e.height(p.p.x) - (p.p.y - p.radius));
        for (auto& p : body.particles) { p.p.y += lift; p.prev.y += lift; p.v.y = 0; }
        c.facing = (int8_t)-c.facing;
        c.turnCooldown = 2.0f;
        c.wantTurn = 0;
        c.energy -= 0.3f * body.mass;
    }
    c.clock += c.genome.traits.frequency * kDt;
    c.clock -= std::floor(c.clock);
    stepBody(body, e, kDt, kSubsteps);
}

// Serial: metabolism, feeding, biting, growth and measurement.
void World::interact(Creature& c) {
    Body& body = c.body;
    c.center = body.center();
    if (!std::isfinite(c.center.x) || !std::isfinite(c.center.y)) { c.energy = 0; kill(c); return; }
    if (c.center.x < 0 || c.center.x >= kWorldWidth) {
        float shift = wrapX(c.center.x) - c.center.x;
        for (auto& p : body.particles) { p.p.x += shift; p.prev.x += shift; }
        c.center.x += shift;
    }
    c.age += kDt;
    c.cooldown -= kDt;
    c.turnCooldown -= kDt;
    c.biteCooldown -= kDt;
    c.grace -= kDt;

    float root = std::sqrt(body.mass + 0.05f);
    float basal = 0.05f + 0.13f * root * std::sqrt(root)              // tissue, mass^0.75
                  + 0.008f * (float)body.segments.size()                // coordination
                  + 0.00012f * (float)(c.brain.links.size() * body.segments.size())  // nerves
                  + 0.20f * body.membraneArea                           // membrane upkeep
                  + 0.006f * body.eyeRange;                             // eyes
    if (c.grace > 0) basal *= 0.6f;
    float strengthCost = 0;
    for (auto& j : body.joints) strengthCost += j.maxTorque * 0.0008f;
    c.energy -= (basal + strengthCost) * kDt + body.work * 0.006f;
    body.work = 0;

    if (c.growth < 1.0f && c.energy > c.maxEnergy() * 0.25f) {
        float next = std::min(1.0f, c.growth + 0.025f * kDt);
        float before = body.mass;
        // Resize a few times per second; masses and lengths move together.
        if (tick % 15 == 0 || next >= 1.0f) {
            next = std::min(1.0f, c.growth + 0.025f * kDt * 15);
            setGrowth(body, next);
            c.growth = next;
            c.energy -= std::max(0.0f, body.mass - before) * 6.0f;
        }
    }

    // Behaviour measurements.
    Env e = env();
    Behaviour& b = c.behaviour;
    bool touching = false;
    float lowest = 1e9f;
    for (auto& p : body.particles) {
        touching |= p.contact != 0;
        // Over a lake the water surface counts as the floor, so floating is not flying.
        float floor = std::max(e.height(p.p.x), e.waterLevel);
        if (e.height(p.p.x) >= e.waterLevel) floor = e.height(p.p.x);
        lowest = std::min(lowest, p.p.y - p.radius - floor);
    }
    bool wet = c.center.y < e.waterLevel && e.height(c.center.x) < e.waterLevel;
    b.observed += kDt;
    b.distance += std::fabs(wrapDx(c.center.x - c.lastX));
    c.lastX = c.center.x;
    if (wet) b.water += kDt;
    if (!touching && !wet && lowest > 0.15f) {
        if (b.airBout == 0) b.boutStartY = c.center.y;
        b.airBout += kDt;
        b.air += kDt;
        b.longestAir = std::max(b.longestAir, b.airBout);
        b.airClimb = std::max(b.airClimb, c.center.y - b.boutStartY);
    } else {
        b.airBout = 0;
    }

    // Feeding with the mouth: the near end of the root segment.
    const Particle& mouth = body.particles[0];
    float reach = mouth.radius + 0.2f;
    float diet = c.genome.traits.diet;
    float plantYield = 1.0f - 0.85f * diet * diet;
    float meatYield = 1.0f - 0.85f * (1 - diet) * (1 - diet);
    int home = binOf(mouth.p.x);
    for (int k = -1; k <= 1; k++) {
        for (int i : foodGrid_[(size_t)((home + k + kBins) % kBins)]) {
            Food& f = food[(size_t)i];
            if (!f.alive) continue;
            float dx = wrapDx(f.x - mouth.p.x), dy = f.y - mouth.p.y;
            if (dx * dx + dy * dy > reach * reach || c.energy >= c.maxEnergy()) continue;
            c.energy = std::min(c.maxEnergy(), c.energy + f.energy * (f.type == FoodMeat ? meatYield : plantYield));
            f.alive = 0;
            float season = 1.0f + 0.5f * dsin(time * kTau / 600.0f);
            f.timer = rng.range(25, 70) * season;
        }
        if (diet <= 0.45f || c.biteCooldown > 0) continue;
        for (int i : creatureGrid_[(size_t)((home + k + kBins) % kBins)]) {
            Creature& o = *creatures[(size_t)i];
            if (&o == &c || o.dead || c.biteCooldown > 0) continue;
            for (auto& p : o.body.particles) {
                float dx = wrapDx(p.p.x - mouth.p.x), dy = p.p.y - mouth.p.y;
                float r = reach * 0.6f + p.radius;
                if (dx * dx + dy * dy > r * r) continue;
                float damage = std::min(o.energy, 14.0f * diet * (0.4f + body.mass));
                o.energy -= damage;
                c.energy = std::min(c.maxEnergy(), c.energy + damage * 0.75f * meatYield);
                c.biteCooldown = 0.8f;
                if (o.energy <= 0) kill(o);
                break;
            }
        }
    }
    if (c.energy <= 0 || c.age > c.lifespan) kill(c);
}

void World::reproduce(Creature& c) {
    const Traits& t = c.genome.traits;
    if (c.dead || c.growth < 0.95f || c.age < 8 || c.cooldown > 0) return;
    if (c.energy < t.threshold * c.maxEnergy()) return;
    if ((int)creatures.size() >= config.maxPopulation) return;
    Creature* mate = nullptr;
    if (config.sexual) {
        float best = 16;
        for (auto& o : creatures) {
            if (o.get() == &c || o->dead || o->age < 8 || o->energy < o->maxEnergy() * 0.35f) continue;
            float dx = wrapDx(o->center.x - c.center.x), dy = o->center.y - c.center.y;
            float d2 = dx * dx + dy * dy;
            if (d2 < best && geneticDistance(c.genome, o->genome) < kCompatibility) { best = d2; mate = o.get(); }
        }
    }
    Genome g = mate ? crossover(c.genome, mate->genome, rng) : c.genome;
    uint32_t mutations = mutate(g, rng, config.mutationRate);
    if (mate) { mutations |= MutSexual; crossovers++; }
    float share = c.energy * t.invest;
    c.energy -= share;
    c.cooldown = 8;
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

void World::respawnFood() {
    Env e = env();
    size_t w = 0;
    for (size_t i = 0; i < food.size(); i++) {
        Food& f = food[i];
        if (f.type == FoodMeat) {
            f.timer -= kDt;
            if (f.timer <= 0 || !f.alive) continue;
            float floor = e.height(f.x) + 0.06f;
            if (f.y > floor) f.y = std::max(floor, f.y - 1.0f * kDt);  // sinks or falls
        } else if (!f.alive) {
            f.timer -= kDt;
            if (f.timer <= 0) {
                f.alive = 1;
                f.energy = regrowEnergy(f.type);
                // Regrows nearby rather than in place, so grazing means moving.
                if (f.type == FoodPlant) {
                    float x = wrapX(f.homeX + rng.range(-3, 3));
                    if (e.height(x) > 0.05f) { f.x = x; f.y = e.height(x) + plantHeight(rng); }
                } else if (f.type == FoodSpore) {
                    f.x = wrapX(f.homeX + rng.range(-10, 10));
                    f.y = e.height(f.x) + rng.range(0.8f, 4.0f);
                }
            }
        } else if (f.type == FoodSpore) {
            f.x = wrapX(f.x + e.wind.x * 0.25f * kDt);
            float floor = e.height(f.x) + 0.6f;
            if (f.y < floor) f.y = floor;
        }
        food[w++] = f;
    }
    food.resize(w);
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
        buildGrids();
        bool think = (tick & 1) == 0;
        pool_->run((int)creatures.size(), [&](int i) { senseAndAct(*creatures[(size_t)i], think); });
        for (size_t i = 0; i < creatures.size(); i++)
            if (!creatures[i]->dead) interact(*creatures[i]);
        size_t existing = creatures.size();
        for (size_t i = 0; i < existing; i++) reproduce(*creatures[i]);
        creatures.erase(std::remove_if(creatures.begin(), creatures.end(),
                                       [](const std::unique_ptr<Creature>& c) { return c->dead != 0; }),
                        creatures.end());
        respawnFood();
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
    float n = std::max(1.0f, s.population);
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
    for (auto& f : food) { mix(f.x); mix((float)f.alive); }
    return h;
}

}  // namespace ievo
