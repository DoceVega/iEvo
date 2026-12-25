// Senses to muscles: what an animal perceives and what its nerves make of it.
#include <algorithm>
#include "world.hpp"

namespace ievo {

// Runs in parallel: may write only to `c`. Other creatures are read through cached
// values (center, genome, mass) that do not change during this phase.
void World::senseAndAct(Creature& c, bool thinkNow) {
    Body& body = c.body;
    Env e = env();
    if (thinkNow) {
        Vec2 head = body.particles[0].p;
        Vec2 center = body.center();
        Vec2 vel = body.velocity();
        const Traits& traits = c.genome.traits;
        float light = daylight();
        float sight = body.eyeRange * (light + (1.0f - light) * traits.night);
        float nose = 4.0f * traits.smell;
        float range = std::max(sight, nose);
        float diet = traits.diet;
        float bestPlant = range * range, bestMeat = range * range, bestThreat = range * range, bestKin = range * range;
        Vec2 plant, meat, threat, kin;
        float plantToxin = 0, plantTough = 0;
        float water = waterLevel();
        int reach = (int)(range / kBin) + 1;
        int home = binOf(head.x);
        for (int k = -reach; k <= reach; k++) {
            int b = (home + k + kBins) % kBins;
            if (diet < 0.85f)
                for (int i : plantGrid_[(size_t)b]) {
                    const Plant& p = plants[(size_t)i];
                    if (p.energy - 0.18f * p.capacity() < 2.0f) continue;
                    Vec2 d{wrapDx(p.x - head.x), p.top(water) - head.y};
                    float d2 = dot(d, d);
                    if (d2 < bestPlant) { bestPlant = d2; plant = d; plantToxin = p.genes.toxin; plantTough = p.genes.tough; }
                }
            for (int i : itemGrid_[(size_t)b]) {
                const Item& f = items[(size_t)i];
                Vec2 d{wrapDx(f.x - head.x), f.y - head.y};
                float d2 = dot(d, d);
                if (f.type == ItemMeat) { if (d2 < bestMeat) { bestMeat = d2; meat = d; } }
                else if (d2 < bestPlant) { bestPlant = d2; plant = d; plantToxin = 0; plantTough = 0; }
            }
            for (int i : creatureGrid_[(size_t)b]) {
                const Creature& o = *creatures[(size_t)i];
                if (&o == &c) continue;
                Vec2 d{wrapDx(o.center.x - head.x), o.center.y - head.y};
                float d2 = dot(d, d);
                // Camouflage shortens the distance at which an animal is noticed.
                float seen = sight * (1.0f - 0.7f * o.hidden);
                float limit = std::max(seen, nose);
                if (d2 > limit * limit) continue;
                if (o.species == c.species) {
                    if (d2 < bestKin) { bestKin = d2; kin = d; }
                } else if (o.genome.traits.diet > 0.35f && o.body.adultMass > body.adultMass * 0.6f) {
                    if (d2 < bestThreat) { bestThreat = d2; threat = d; }
                } else if (diet > 0.35f && d2 < bestMeat) {
                    bestMeat = d2;
                    meat = d;
                }
            }
        }
        float coldBelow, hotAbove;
        comfort(c, coldBelow, hotAbove);
        float temp = temperature(center.x);
        float feel = temp < coldBelow ? (temp - coldBelow) * 0.1f : temp > hotAbove ? (temp - hotAbove) * 0.1f : 0.0f;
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
            in[26] = light * 2 - 1;
            in[27] = clampf(feel, -2, 2);
            in[28] = c.health * 2 - 1;
            in[29] = dtanh(f * kin.x * 0.8f);
            in[30] = dtanh(threat.y * 1.5f);
            in[31] = plantToxin;
            in[32] = plantTough;
            in[33] = c.sick > 0 ? 1.0f : 0.0f;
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

}  // namespace ievo
