// What happens to a body: metabolism and weather, feeding, fighting, sickness, contact.
#include <algorithm>
#include "world.hpp"

namespace ievo {

// Serial: metabolism, hazards, feeding, biting, growth and measurement.
void World::interact(Creature& c) {
    Body& body = c.body;
    c.center = body.center();
    if (!std::isfinite(c.center.x) || !std::isfinite(c.center.y)) { kill(c, Starved); return; }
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
    c.immuneFor -= kDt;

    const Traits& t = c.genome.traits;
    float root = std::sqrt(body.mass + 0.05f);
    float basal = 0.05f + 0.11f * root * std::sqrt(root)                  // tissue, mass^0.75
                  + 0.007f * (float)body.segments.size()                  // coordination
                  + 0.0001f * (float)(c.brain.links.size() * body.segments.size())  // nerves
                  + 0.20f * body.membraneArea                             // membrane upkeep
                  + 0.004f * body.eyeRange;                               // eyes
    // Every ability has a running cost.
    basal += 0.035f * t.jaw * t.jaw + 0.035f * t.gut + 0.025f * t.resist + 0.035f * t.immunity +
             0.03f * t.night + 0.02f * t.smell + 0.03f * t.display + body.surface * 0.05f * body.spike;
    if (c.grace > 0) basal *= 0.6f;
    float strengthCost = 0;
    for (auto& j : body.joints) strengthCost += j.maxTorque * 0.0007f;

    float temp = temperature(c.center.x);
    bool wet = c.center.y < waterLevel() && env().height(c.center.x) < waterLevel();
    if (wet) temp = temp * 0.5f + 7.0f;  // water is steadier than air
    float coldBelow, hotAbove;
    comfort(c, coldBelow, hotAbove);
    float cold = 0, heat = 0;
    if (config.climate > 0) {
        float soak = wet ? 1.0f + 1.2f * body.coat : 1.0f;  // a wet pelt insulates badly
        cold = 0.07f * std::max(0.0f, coldBelow - temp) * (body.surface + 0.08f) * soak;
        heat = 0.028f * std::max(0.0f, temp - hotAbove) * (0.3f + body.mass) * (wet ? 0.3f : 1.0f);
    }
    float load = 1.0f + 0.3f * t.fat * clampf(c.energy / c.maxEnergy(), 0, 1) + (heat > 0 ? 0.3f : 0.0f);
    c.energy -= (basal + strengthCost + cold + heat) * kDt + body.work * 0.006f * load;
    body.work = 0;

    const float fade = 1.0f - kDt / 15.0f;
    c.lostCold = c.lostCold * fade + cold * kDt;
    c.lostHeat = c.lostHeat * fade + heat * kDt;
    c.lostSick *= fade;
    c.lostPoison *= fade;
    c.lostFire *= fade;
    c.hurtByBite *= fade;

    if (event.type == EventWildfire && !wet && std::fabs(wrapDx(c.center.x - event.x)) < event.radius * eventStrength() &&
        c.center.y - env().height(c.center.x) < 2.0f) {
        float burn = 0.035f * eventStrength() * (1.0f - 0.5f * body.armor) * kDt;
        c.health -= burn;
        c.lostFire += burn;
    }
    if (c.sick > 0) {
        c.sick -= kDt * (1.0f + t.immunity);
        float drain = 0.35f * c.virulence * (1.0f - 0.75f * t.immunity) * kDt;
        c.energy -= drain;
        c.health -= drain * 0.012f;
        c.lostSick += drain;
        if (c.sick <= 0) c.immuneFor = 240;
    }
    // Healing costs energy.
    if (c.health < 1.0f && c.energy > c.maxEnergy() * 0.3f) {
        float heal = 0.012f * kDt;
        c.health = std::min(1.0f, c.health + heal);
        c.energy -= heal * 14.0f * (0.3f + body.mass);
    }

    if (c.growth < 1.0f && c.energy > c.maxEnergy() * 0.25f) {
        // Resize a few times per second; masses and lengths move together.
        if (tick % 15 == 0) {
            float next = std::min(1.0f, c.growth + 0.025f * kDt * 15);
            float before = body.mass;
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
        float ground = e.height(p.p.x);
        lowest = std::min(lowest, p.p.y - p.radius - (ground < e.waterLevel ? e.waterLevel : ground));
    }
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

    feed(c);
    if (!c.dead) bite(c);
    if (c.dead) return;

    if (c.energy <= 0 || c.health <= 0) {
        // Attribute the death to whatever cost this animal most recently.
        const float weight[5] = {c.lostCold, c.lostHeat, c.lostSick, c.lostPoison, c.lostFire * 40.0f};
        const Cause cause[5] = {Froze, Overheated, Sickness, Poisoned, Disaster};
        Cause why = Starved;
        float worst = 2.0f;
        for (int i = 0; i < 5; i++)
            if (weight[i] > worst) { worst = weight[i]; why = cause[i]; }
        if (c.health <= 0 && c.hurtByBite > 0.2f) why = Eaten;
        kill(c, why);
    } else if (c.age > c.lifespan) {
        kill(c, OldAge);
    }
}

// The mouth is the near end of the root segment.
void World::feed(Creature& c) {
    Body& body = c.body;
    const Particle& mouth = body.particles[0];
    const Traits& t = c.genome.traits;
    float reach = mouth.radius + 0.2f;
    float plantYield = 1.0f - 0.85f * t.diet * t.diet;
    float meatYield = 1.0f - 0.85f * (1 - t.diet) * (1 - t.diet);
    float water = waterLevel();
    int home = binOf(mouth.p.x);
    for (int k = -1; k <= 1; k++) {
        int bin = (home + k + kBins) % kBins;
        for (int i : itemGrid_[(size_t)bin]) {
            Item& f = items[(size_t)i];
            if (!f.alive || c.energy >= c.maxEnergy()) continue;
            float dx = wrapDx(f.x - mouth.p.x), dy = f.y - mouth.p.y;
            if (dx * dx + dy * dy > reach * reach) continue;
            float eaten = f.energy * (f.type == ItemMeat ? meatYield : plantYield);
            c.energy = std::min(c.maxEnergy(), c.energy + eaten);
            f.alive = 0;
            f.timer = rng.range(25, 70);
        }
        for (int i : plantGrid_[(size_t)bin]) {
            if (c.biteCooldown > 0 || c.energy >= c.maxEnergy() * 0.98f) break;
            Plant& p = plants[(size_t)i];
            // Roots and lower stems survive grazing.
            float spare = p.energy - 0.18f * p.capacity();
            if (p.dead || spare < 1.0f) continue;
            // The edible canopy is the upper part of the plant.
            float top = p.top(water);
            float low = top - std::min(0.4f, 0.06f + 0.35f * p.genes.height);
            float dx = wrapDx(p.x - mouth.p.x);
            float dy = mouth.p.y < low ? low - mouth.p.y : mouth.p.y > top ? mouth.p.y - top : 0.0f;
            if (dx * dx + dy * dy > reach * reach) continue;
            float mouthful = std::min(spare, (5.0f + 12.0f * t.jaw) * (0.5f + body.mass));
            p.energy -= mouthful;
            // Fibre defeats weak jaws and simple guts.
            float digest = 1.0f - 0.9f * clampf(p.genes.tough - 0.55f * t.jaw - 0.65f * t.gut, 0.0f, 1.0f);
            float poison = mouthful * p.genes.toxin * (1.0f - t.resist) * 1.1f;
            c.energy = std::min(c.maxEnergy(), c.energy + mouthful * plantYield * digest - poison);
            c.health -= poison / (60.0f + 80.0f * body.mass);
            c.lostPoison += poison;
            c.biteCooldown = 0.5f;
        }
    }
}

void World::bite(Creature& c) {
    Body& body = c.body;
    const Traits& t = c.genome.traits;
    if (config.predation <= 0 || t.diet <= 0.35f || c.biteCooldown > 0 || c.energy >= c.maxEnergy() * 0.95f) return;
    const Particle& mouth = body.particles[0];
    float reach = (mouth.radius + 0.2f) * 0.6f;
    float meatYield = 1.0f - 0.85f * (1 - t.diet) * (1 - t.diet);
    int home = binOf(mouth.p.x);
    for (int k = -1; k <= 1; k++) {
        for (int i : creatureGrid_[(size_t)((home + k + kBins) % kBins)]) {
            Creature& o = *creatures[(size_t)i];
            // Animals do not eat their own kind.
            if (&o == &c || o.dead || o.species == c.species) continue;
            for (size_t s = 0; s < o.body.segments.size(); s++) {
                const Segment& seg = o.body.segments[s];
                const Particle& p = o.body.particles[(size_t)seg.b];
                float dx = wrapDx(p.p.x - mouth.p.x), dy = p.p.y - mouth.p.y;
                float r = reach + p.radius;
                if (dx * dx + dy * dy > r * r) continue;
                float power = 18.0f * (0.35f + t.jaw) * t.diet * (0.4f + body.mass) * config.predation;
                // Plates stop bites unless the jaw is stronger still; spines punish the biter.
                float dealt = power * (1.0f - clampf(1.5f * seg.armor * (1.0f - 0.5f * t.jaw), 0.0f, 0.9f));
                float taken = std::min(std::max(o.energy, 0.0f), dealt * 0.6f);
                o.energy -= taken;
                float wound = dealt / (14.0f + 30.0f * o.body.mass);
                o.health -= wound;
                o.hurtByBite += wound;
                c.energy = std::min(c.maxEnergy(), c.energy + taken * 0.8f * meatYield);
                float prick = seg.spike * 0.3f * (1.0f - 0.6f * body.armor);
                c.health -= prick;
                c.hurtByBite += prick;
                c.biteCooldown = 0.8f;
                if (o.health <= 0 || o.energy <= 0) kill(o, Eaten);
                return;
            }
        }
    }
}

// Crowds breed outbreaks; close contact spreads them.
void World::updateDisease() {
    if (!config.disease) return;
    for (size_t i = 0; i < creatures.size(); i++) {
        Creature& c = *creatures[i];
        if (c.dead || c.sick <= 0) continue;
        int home = binOf(c.center.x);
        for (int k = -1; k <= 1; k++)
            for (int j : creatureGrid_[(size_t)((home + k + kBins) % kBins)]) {
                Creature& o = *creatures[(size_t)j];
                if (o.dead || o.sick > 0 || o.immuneFor > 0) continue;
                if (std::fabs(wrapDx(o.center.x - c.center.x)) > 2.0f || std::fabs(o.center.y - c.center.y) > 2.0f)
                    continue;
                if (rng.chance(0.07f * (1.0f - o.genome.traits.immunity))) {
                    o.sick = 45;
                    float drift = rng.gauss() * 0.05f;
                    o.virulence = clampf(c.virulence + drift, 0.2f, 1.5f);
                }
            }
    }
    if (tick % 600 != 0) return;
    for (int b = 0; b < kBins; b++) {
        size_t crowd = creatureGrid_[(size_t)b].size() + creatureGrid_[(size_t)((b + 1) % kBins)].size();
        if (crowd < 18 || !rng.chance(0.03f)) continue;
        int pick = creatureGrid_[(size_t)b].empty() ? -1 : creatureGrid_[(size_t)b][0];
        if (pick < 0 || creatures[(size_t)pick]->immuneFor > 0) continue;
        creatures[(size_t)pick]->sick = 45;
        creatures[(size_t)pick]->virulence = rng.range(0.5f, 1.2f);
    }
}

// Bodies are solid to one another. Overlap is pushed out without creating velocity, and
// closing speed is exchanged as equal and opposite impulses, so heavy animals shove
// light ones and no momentum appears from nowhere.
void World::collide() {
    struct P { float x; Particle* q; uint32_t owner; };
    std::vector<P> list;
    for (auto& c : creatures) {
        if (c->dead) continue;
        for (auto& q : c->body.particles) list.push_back({wrapX(q.p.x), &q, c->id});
    }
    std::sort(list.begin(), list.end(), [](const P& a, const P& b) {
        return a.x < b.x || (a.x == b.x && a.owner < b.owner);
    });
    const float widest = 0.2f;
    for (size_t i = 0; i < list.size(); i++) {
        Particle& a = *list[i].q;
        for (size_t j = i + 1; j < list.size() && list[j].x - list[i].x < widest; j++) {
            if (list[j].owner == list[i].owner) continue;
            Particle& b = *list[j].q;
            Vec2 d{wrapDx(b.p.x - a.p.x), b.p.y - a.p.y};
            float r = a.radius + b.radius;
            float d2 = dot(d, d);
            if (d2 >= r * r || d2 < 1e-10f) continue;
            float l = std::sqrt(d2);
            Vec2 n = d * (1.0f / l);
            float w = a.invMass + b.invMass;
            Vec2 push = n * (0.5f * (r - l) / w);
            a.p -= push * a.invMass;
            b.p += push * b.invMass;
            float closing = dot(b.v - a.v, n);
            if (closing < 0) {
                Vec2 impulse = n * (closing / w);
                a.v += impulse * a.invMass;
                b.v -= impulse * b.invMass;
            }
        }
    }
}

}  // namespace ievo
