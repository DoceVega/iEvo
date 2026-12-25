#include "body.hpp"
#include <algorithm>

namespace ievo {

Vec2 Body::center() const {
    Vec2 s;
    float m = 0;
    for (auto& q : particles) { s += q.p * q.mass; m += q.mass; }
    return m > 0 ? s * (1.0f / m) : s;
}
Vec2 Body::velocity() const {
    Vec2 s;
    float m = 0;
    for (auto& q : particles) { s += q.v * q.mass; m += q.mass; }
    return m > 0 ? s * (1.0f / m) : s;
}

namespace {

float torqueFor(const Segment& s, float strength) {
    float t = s.thickness;
    return strength * (40000.0f * t * t * t + 0.15f);
}

void computeMasses(Body& b) {
    for (auto& p : b.particles) p.mass = 0;
    b.mass = 0;
    b.membraneArea = 0;
    b.surface = b.coat = b.armor = b.spike = 0;
    for (auto& s : b.segments) {
        float volume = 0.785398f * s.thickness * s.thickness * s.length;
        float skin = kPi * s.thickness * s.length;
        // Membrane 0.35 kg/m^2; plates, spines and pelt are weight that has to be carried.
        s.mass = volume * s.density * 1000.0f + s.span * s.length * 0.35f +
                 skin * (5.0f * s.armor + 2.0f * s.spike + 0.8f * s.coat);
        b.surface += skin;
        b.coat += skin * s.coat;
        b.armor += skin * s.armor;
        b.spike += skin * s.spike;
        b.mass += s.mass;
        b.membraneArea += s.span * s.length;
        b.particles[(size_t)s.a].mass += s.mass * 0.5f;
        b.particles[(size_t)s.b].mass += s.mass * 0.5f;
    }
    if (b.surface > 0) {
        b.coat /= b.surface;
        b.armor /= b.surface;
        b.spike /= b.surface;
    }
    for (auto& p : b.particles) {
        if (p.mass < 0.01f) p.mass = 0.01f;
        p.invMass = 1.0f / p.mass;
    }
}

float jointAngle(const Body& b, const Joint& j) {
    Vec2 a = b.particles[(size_t)j.j].p - b.particles[(size_t)j.o].p;
    Vec2 c = b.particles[(size_t)j.c].p - b.particles[(size_t)j.j].p;
    return datan2(cross(a, c), dot(a, c));
}

}  // namespace

Body develop(const Genome& g, Vec2 origin, float scale) {
    Body b;
    struct Item { int gene, parent, end; float dir, scale, phase; uint8_t depth; uint8_t used[kMaxPartGenes]; };
    std::vector<Item> queue;
    Item root{};
    root.gene = 0;
    root.parent = -1;
    root.dir = kPi;  // head (particle 0) points towards +x
    root.scale = 1;
    root.used[0] = 1;
    queue.push_back(root);
    Particle head;
    head.p = origin;
    b.particles.push_back(head);
    float eye = 0;
    for (size_t qi = 0; qi < queue.size() && (int)b.segments.size() < kMaxSegments; qi++) {
        Item it = queue[qi];
        const PartGene& pg = g.parts[(size_t)it.gene];
        Segment s;
        s.parent = it.parent;
        s.gene = it.gene;
        s.adultLength = clampf(pg.length * it.scale, 0.05f, 0.9f);
        s.length = s.adultLength * scale;
        s.thickness = clampf(pg.thickness * it.scale, 0.02f, 0.18f) * scale;
        s.span = pg.span * it.scale * scale;
        s.density = pg.density;
        s.armor = pg.armor;
        s.spike = pg.spike;
        s.coat = pg.coat;
        s.phase = it.phase;
        s.flapTorque = 2.0f * torqueFor(s, pg.strength);
        s.depth = it.depth;
        s.a = it.parent < 0 ? 0 : it.end;
        s.b = (int)b.particles.size();
        Particle tip;
        tip.p = b.particles[(size_t)s.a].p + Vec2{dcos(it.dir), dsin(it.dir)} * s.length;
        tip.radius = s.thickness * 0.5f;
        tip.grip = pg.grip;
        b.particles.push_back(tip);
        Particle& near = b.particles[(size_t)s.a];
        if (near.radius < s.thickness * 0.5f || it.parent < 0) near.radius = s.thickness * 0.5f;
        if (it.parent < 0) near.grip = pg.grip;
        int si = (int)b.segments.size();
        b.segments.push_back(s);
        if (pg.eye > eye) eye = pg.eye;
        if (it.parent >= 0) {
            const Segment& ps = b.segments[(size_t)it.parent];
            Joint j;
            j.j = s.a;
            j.o = ps.a == s.a ? ps.b : ps.a;
            j.c = s.b;
            j.segment = si;
            j.range = pg.jointRange;
            j.strength = pg.strength;
            j.maxTorque = torqueFor(s, pg.strength);
            b.joints.push_back(j);
        }
        for (const LinkGene& l : g.links) {
            if (!l.enabled || l.from != pg.id) continue;
            int child = -1;
            for (size_t k = 0; k < g.parts.size(); k++)
                if (g.parts[k].id == l.to) child = (int)k;
            if (child < 0 || it.used[child] >= g.parts[(size_t)child].maxRepeat) continue;
            if ((int)queue.size() >= kMaxSegments) break;
            Item n = it;
            n.gene = child;
            n.parent = si;
            n.end = l.atProximal ? s.a : s.b;
            n.dir = it.dir + l.angle;
            n.scale = it.scale * l.scale;
            n.phase = it.phase + l.phase;
            n.depth = (uint8_t)(it.depth + 1);
            n.used[child]++;
            queue.push_back(n);
        }
    }
    b.eyeRange = 0.6f + eye;
    computeMasses(b);
    float adult = 0;
    for (auto& s : b.segments) {
        float l = s.adultLength, t = s.thickness / scale;
        adult += 0.785398f * t * t * l * s.density * 1000.0f + s.span / scale * l * 0.35f +
                 kPi * t * l * (5.0f * s.armor + 2.0f * s.spike + 0.8f * s.coat);
    }
    b.adultMass = adult;
    for (auto& j : b.joints) {
        j.rest = jointAngle(b, j);
        j.target = j.rest;
        j.lastAngle = j.rest;
    }
    for (auto& p : b.particles) p.prev = p.p;
    return b;
}

void setGrowth(Body& b, float scale) {
    for (auto& s : b.segments) {
        float old = s.length / s.adultLength;
        float k = scale / old;
        s.length = s.adultLength * scale;
        s.thickness *= k;
        s.span *= k;
        b.particles[(size_t)s.b].radius = s.thickness * 0.5f;
    }
    for (auto& j : b.joints) j.maxTorque = torqueFor(b.segments[(size_t)j.segment], j.strength);
    computeMasses(b);
}

float Env::height(float x) const {
    float u = (x + originX) / cellSize;
    float f = std::floor(u);
    int i = (int)f % cells;
    if (i < 0) i += cells;
    int k = (i + 1) % cells;
    float t = u - f;
    return heights[i] * (1 - t) + heights[k] * t;
}
Vec2 Env::windAt(float x) const {
    Vec2 w = wind;
    x += originX;
    x -= width * std::floor(x / width);
    if (x > thermalFrom && x < thermalTo) w.y += thermal;
    return w;
}
Vec2 Env::normal(float x) const {
    float slope = (height(x + 0.1f) - height(x - 0.1f)) / 0.2f;
    float l = std::sqrt(1 + slope * slope);
    return {-slope / l, 1 / l};
}

namespace {

// Quasi-steady flat-plate aerodynamics / hydrodynamics on one segment. The in-plane
// segment is the chord; the membrane span extends out of the screen.
void fluidForces(Body& b, Segment& s, const Env& env, float dt, float powerLimit) {
    Particle& a = b.particles[(size_t)s.a];
    Particle& c = b.particles[(size_t)s.b];
    Vec2 mid = (a.p + c.p) * 0.5f;
    bool wet = mid.y < env.waterLevel && env.height(mid.x) < env.waterLevel;
    float rho = wet ? 1000.0f : env.airDensity;
    Vec2 v = (a.v + c.v) * 0.5f - (wet ? Vec2{} : env.windAt(mid.x));
    Vec2 axis = c.p - a.p;
    float axisLength = len(axis);
    if (axisLength < 1e-5f) return;
    Vec2 t = axis * (1.0f / axisLength);
    Vec2 n = perp(t);
    // Blade element at two thirds of the half-span: the stroke adds its own airflow.
    bool wing = s.span > 2.0f * s.thickness && s.span > 0.08f;
    float arm = s.span / 3.0f, stroke = 1;
    Vec2 flapVelocity;
    if (wing) {
        float inertia = 0.35f * s.span * s.length * s.span * s.span / 12.0f + 0.0005f;
        float wanted = clampf((s.flapTarget - s.flap) * 25.0f, -30.0f, 30.0f);
        float change = s.flapTorque / inertia * dt;
        s.flapRate += clampf(wanted - s.flapRate, -change, change);
        s.flap = clampf(s.flap + s.flapRate * dt, -1.2f, 1.2f);
        stroke = dcos(s.flap);
        flapVelocity = n * (n.y * arm * s.flapRate * stroke);
        v += flapVelocity;
    }
    if (wet) {
        // Archimedes: displaced volume = mass_of_tissue / tissue_density.
        float volume = 0.785398f * s.thickness * s.thickness * s.length;
        float lift = 1000.0f * volume * env.gravity * 0.5f * dt;
        a.v.y += lift * a.invMass;
        c.v.y += lift * c.invMass;
    }
    float speed = len(v);
    if (speed < 0.05f) return;
    Vec2 vhat = v * (1.0f / speed);
    float sa = dot(vhat, n);
    float ca = dot(vhat, t);
    float q = 0.5f * rho * speed * speed;
    // Bluff-body drag of the limb itself.
    Vec2 f = n * (-q * s.length * s.thickness * 1.0f * sa * std::fabs(sa));
    f -= vhat * (q * s.length * s.thickness * 0.05f);
    float area = s.span * s.length;
    if (area > 1e-4f) {
        float ar = clampf(s.span / s.length, 0.2f, 12.0f);
        float attached = kTau * ar / (ar + 2.0f);
        float blend = clampf((std::fabs(sa) - 0.22f) / 0.2f, 0.0f, 1.0f);  // stall
        float k = attached * (1 - blend) + 1.9f * blend;
        float cl = k * std::fabs(sa * ca);
        float cd = 0.02f + 1.8f * sa * sa * blend + cl * cl / (kPi * ar * 0.85f);
        Vec2 liftDir = n - vhat * sa;
        f -= liftDir * (q * area * k * sa * stroke);
        f -= vhat * (q * area * cd * stroke);
    }
    // Stability: an explicit fluid impulse may never exceed the momentum of the relative flow.
    float maxImpulse = 0.5f * (s.mass + 0.02f) * speed;
    float imp = len(f) * dt;
    if (imp > maxImpulse) f = f * (maxImpulse / imp);
    if (wing) {
        // The wing can only transmit what its muscles can hold, and they have a finite
        // power output: 60 W per kg of body, shared between all wings. Both limits scale
        // the force and the stroke, so neither torque nor power can be had for free.
        float load = std::fabs(dot(f, n)) * arm;
        if (load > s.flapTorque) {
            float k = s.flapTorque / load;
            f = f * k;
            s.flapRate *= k;
            flapVelocity = flapVelocity * k;
        }
        float power = -dot(f, flapVelocity);
        if (power > powerLimit) {
            float k = powerLimit / power;
            f = f * k;
            s.flapRate *= k;
            power = powerLimit;
        }
        b.work += std::max(0.0f, power) * 2.0f * dt;  // flight muscle is about half as efficient
    }
    // Centre of pressure at the quarter chord from the leading end.
    float wb = ca > 0 ? 0.75f : 0.25f;
    a.v += f * ((1 - wb) * dt * a.invMass);
    c.v += f * (wb * dt * c.invMass);
}

void solveBone(Body& b, const Segment& s) {
    Particle& a = b.particles[(size_t)s.a];
    Particle& c = b.particles[(size_t)s.b];
    Vec2 d = c.p - a.p;
    float l = len(d);
    if (l < 1e-6f) return;
    float w = a.invMass + c.invMass;
    Vec2 corr = d * ((l - s.length) / (l * w));
    a.p += corr * a.invMass;
    c.p -= corr * c.invMass;
}

// Torque-limited angular XPBD constraint. Its gradients sum to zero and are weighted by
// inverse mass, so muscles cannot create net momentum.
void solveJoint(Body& b, Joint& j, float dt) {
    Particle& o = b.particles[(size_t)j.o];
    Particle& m = b.particles[(size_t)j.j];
    Particle& c = b.particles[(size_t)j.c];
    Vec2 a = m.p - o.p, d = c.p - m.p;
    float a2 = dot(a, a), d2 = dot(d, d);
    if (a2 < 1e-8f || d2 < 1e-8f) return;
    float error = wrapAngle(datan2(cross(a, d), dot(a, d)) - j.target);
    Vec2 gc = perp(d) * (1.0f / d2);
    Vec2 go = perp(a) * (1.0f / a2);
    Vec2 gm = (gc + go) * -1.0f;
    float w = o.invMass * dot(go, go) + m.invMass * dot(gm, gm) + c.invMass * dot(gc, gc);
    if (w < 1e-9f) return;
    float stiffness = j.maxTorque * 5.0f;  // full torque at 0.2 rad of error
    float alpha = 1.0f / (stiffness * dt * dt);
    float gamma = 0.02f / dt;  // damping ratio term
    float rate = dot(go, o.p - o.prev) + dot(gm, m.p - m.prev) + dot(gc, c.p - c.prev);
    float dl = (-error - gamma * rate) / ((1 + gamma) * w + alpha);
    float limit = j.maxTorque * dt * dt;
    dl = clampf(dl, -limit, limit);
    j.lambda = dl;
    o.p += go * (dl * o.invMass);
    m.p += gm * (dl * m.invMass);
    c.p += gc * (dl * c.invMass);
}

void solveGround(Particle& q, const Env& env) {
    float h = env.height(q.p.x);
    if (q.p.y - q.radius >= h + 0.05f) return;
    Vec2 n = env.normal(q.p.x);
    float depth = (h - (q.p.y - q.radius)) * n.y;
    if (depth <= 0) return;
    // Contact may stop motion into the ground but must never create motion out of it:
    // any correction beyond this substep's approach moves `prev` too.
    float approach = std::max(0.0f, -dot(q.p - q.prev, n));
    q.p += n * depth;
    if (depth > approach) q.prev += n * (depth - approach);
    q.contact = 1;
    Vec2 moved = q.p - q.prev;
    Vec2 tang = moved - n * dot(moved, n);
    float tl = len(tang);
    float maxFriction = q.grip * depth;
    if (tl <= maxFriction || tl < 1e-7f) q.p -= tang;
    else q.p -= tang * (maxFriction / tl);
}

}  // namespace

void stepBody(Body& b, const Env& world, float dt, int substeps) {
    Env env = world;
    env.originX = std::floor(b.particles[0].p.x);
    for (auto& q : b.particles) { q.p.x -= env.originX; q.prev.x -= env.originX; }
    float h = dt / (float)substeps;
    for (auto& q : b.particles) q.contact = 0;
    int wings = 0;
    for (auto& s : b.segments) wings += s.span > 2.0f * s.thickness && s.span > 0.08f;
    float powerLimit = 60.0f * b.mass / (float)(wings > 0 ? wings : 1);
    for (auto& s : b.segments) fluidForces(b, s, env, dt, powerLimit);
    for (int k = 0; k < substeps; k++) {
        for (auto& q : b.particles) {
            q.v.y -= env.gravity * h;
            float sp = dot(q.v, q.v);
            if (sp > 900.0f) q.v = q.v * (30.0f / std::sqrt(sp));
            q.prev = q.p;
            q.p += q.v * h;
        }
        for (auto& s : b.segments) solveBone(b, s);
        for (auto& j : b.joints) solveJoint(b, j, h);
        for (size_t i = b.segments.size(); i-- > 0;) solveBone(b, b.segments[i]);
        for (auto& q : b.particles) solveGround(q, env);
        for (auto& q : b.particles) q.v = (q.p - q.prev) * (1.0f / h);
        // Metabolic cost of muscles: positive work plus a small holding cost.
        for (auto& j : b.joints) {
            float torque = std::fabs(j.lambda) / (h * h);
            float angle = 0;
            Vec2 a = b.particles[(size_t)j.j].p - b.particles[(size_t)j.o].p;
            Vec2 d = b.particles[(size_t)j.c].p - b.particles[(size_t)j.j].p;
            angle = datan2(cross(a, d), dot(a, d));
            float dA = wrapAngle(angle - j.lastAngle);
            j.lastAngle = angle;
            j.velocity = dA / h;
            b.work += torque * std::fabs(dA) + torque * h * 0.05f;
        }
    }
    for (auto& q : b.particles) { q.p.x += env.originX; q.prev.x += env.originX; }
}

void Brain::build(const Genome& g, int segments) {
    std::vector<uint32_t> ids;
    for (int i = 0; i < kInputs; i++) ids.push_back((uint32_t)i);
    for (int i = 0; i < kOutputs; i++) ids.push_back((uint32_t)(kOutputBase + i));
    for (auto& n : g.nodes)
        if (n.id >= 1000) ids.push_back(n.id);
    nodeCount = (int)ids.size();
    bias.assign((size_t)nodeCount, 0.0f);
    auto indexOf = [&](uint32_t id) {
        for (size_t i = 0; i < ids.size(); i++)
            if (ids[i] == id) return (int)i;
        return -1;
    };
    for (auto& n : g.nodes) {
        int i = indexOf(n.id);
        if (i >= 0) bias[(size_t)i] = n.bias;
    }
    links.clear();
    for (auto& c : g.conns) {
        if (!c.enabled) continue;
        int f = indexOf(c.from), t = indexOf(c.to);
        if (f < 0 || t < kInputs) continue;
        links.push_back({f, t, c.weight, c.plasticity});
    }
    state.assign((size_t)(segments * nodeCount), 0.0f);
    weights.clear();
    for (int s = 0; s < segments; s++)
        for (auto& l : links) weights.push_back(l.weight);
}

const float* Brain::think(int segment, const float* inputs, bool learn) {
    float* s = state.data() + (size_t)(segment * nodeCount);
    float* w = weights.data() + (size_t)segment * links.size();
    float next[kInputs + kOutputs + kMaxHidden];
    for (int i = 0; i < kInputs; i++) s[i] = inputs[i];
    for (int i = kInputs; i < nodeCount; i++) next[i] = bias[(size_t)i];
    for (size_t k = 0; k < links.size(); k++) next[links[k].to] += w[k] * s[links[k].from];
    for (int i = kInputs; i < nodeCount; i++) s[i] = dtanh(next[i]);
    if (learn) {
        // Reward-modulated Hebbian rule; the network chooses its own learning signal.
        float m = s[kInputs + 4];
        for (size_t k = 0; k < links.size(); k++) {
            if (links[k].plasticity == 0.0f) continue;
            float d = 0.02f * links[k].plasticity * m * s[links[k].from] * s[links[k].to];
            w[k] = clampf(w[k] + d - 0.001f * (w[k] - links[k].weight), -8.0f, 8.0f);
        }
    }
    return s + kInputs;
}

}  // namespace ievo
