// Full world state save/load. One function per type describes both directions.
#include <cstring>
#include <algorithm>
#include <type_traits>
#include "world.hpp"

namespace ievo {
namespace {

constexpr uint32_t kMagic = 0x4F564569;  // "iEVO"
constexpr uint32_t kVersion = 1;

struct Archive {
    std::vector<uint8_t>* out = nullptr;
    const std::vector<uint8_t>* in = nullptr;
    size_t pos = 0;
    bool ok = true;

    void raw(void* p, size_t n) {
        if (out) {
            const uint8_t* b = (const uint8_t*)p;
            out->insert(out->end(), b, b + n);
        } else if (ok && n <= in->size() - pos) {
            std::memcpy(p, in->data() + pos, n);
            pos += n;
        } else {
            ok = false;
        }
    }
    template <class T>
    typename std::enable_if<std::is_arithmetic<T>::value>::type io(T& v) { raw(&v, sizeof v); }
    template <class T>
    void io(std::vector<T>& v) {
        uint32_t n = (uint32_t)v.size();
        io(n);
        if (in) {
            if (!ok || n > in->size() - pos) { ok = false; return; }
            v.resize(n);
        }
        for (auto& x : v) io(x);
    }
    void io(Vec2& v) { io(v.x); io(v.y); }
    void io(Config& c) {
        io(c.seed); io(c.founders); io(c.maxPopulation); io(c.minPopulation);
        io(c.mutationRate); io(c.foodDensity); io(c.wind);
        io(c.lifetimeLearning); io(c.sexual); io(c.seedBank); io(c.juvenileGrace);
    }
    void io(PartGene& p) {
        io(p.id); io(p.length); io(p.thickness); io(p.span); io(p.density); io(p.grip); io(p.eye);
        io(p.strength); io(p.jointRange); io(p.tagA); io(p.tagB); io(p.hue); io(p.maxRepeat);
    }
    void io(LinkGene& l) {
        io(l.id); io(l.from); io(l.to); io(l.atProximal); io(l.angle); io(l.scale); io(l.phase); io(l.enabled);
    }
    void io(NodeGene& n) { io(n.id); io(n.bias); }
    void io(ConnGene& c) { io(c.innov); io(c.from); io(c.to); io(c.weight); io(c.plasticity); io(c.enabled); }
    void io(Genome& g) {
        io(g.parts); io(g.links); io(g.nodes); io(g.conns);
        Traits& t = g.traits;
        io(t.diet); io(t.invest); io(t.threshold); io(t.frequency); io(t.mutability);
    }
    void io(Particle& p) {
        io(p.p); io(p.prev); io(p.v); io(p.mass); io(p.invMass); io(p.radius); io(p.grip); io(p.contact);
    }
    void io(Segment& s) {
        io(s.a); io(s.b); io(s.parent); io(s.gene); io(s.length); io(s.adultLength); io(s.thickness);
        io(s.span); io(s.mass); io(s.density); io(s.phase); io(s.flap); io(s.flapRate); io(s.flapTarget);
        io(s.flapTorque); io(s.depth);
    }
    void io(Joint& j) {
        io(j.o); io(j.j); io(j.c); io(j.segment); io(j.rest); io(j.range); io(j.maxTorque);
        io(j.strength); io(j.target); io(j.lambda); io(j.lastAngle); io(j.velocity);
    }
    void io(Body& b) {
        io(b.particles); io(b.segments); io(b.joints);
        io(b.adultMass); io(b.mass); io(b.membraneArea); io(b.eyeRange); io(b.work);
    }
    void io(Brain::Link& l) { io(l.from); io(l.to); io(l.weight); io(l.plasticity); }
    void io(Brain& b) { io(b.nodeCount); io(b.bias); io(b.links); io(b.state); io(b.weights); }
    void io(Behaviour& b) {
        io(b.observed); io(b.distance); io(b.air); io(b.water); io(b.longestAir); io(b.airBout);
        io(b.boutStartY); io(b.airClimb);
    }
    void io(std::unique_ptr<Creature>& p) {
        if (!p) p.reset(new Creature());
        Creature& c = *p;
        io(c.id); io(c.parentA); io(c.parentB); io(c.species); io(c.generation); io(c.mutations);
        io(c.offspring); io(c.genome); io(c.body); io(c.brain); io(c.msgUp); io(c.msgDown);
        io(c.energy); io(c.age); io(c.lifespan); io(c.growth); io(c.cooldown); io(c.turnCooldown);
        io(c.biteCooldown); io(c.grace); io(c.clock); io(c.lastX); io(c.facing); io(c.dead);
        io(c.wantTurn); io(c.behaviour); io(c.center);
    }
    void io(Food& f) {
        io(f.x); io(f.y); io(f.homeX); io(f.homeY); io(f.energy); io(f.timer); io(f.type); io(f.alive);
    }
    void io(Record& r) {
        io(r.id); io(r.parentA); io(r.parentB); io(r.species); io(r.generation); io(r.mutations);
        io(r.offspring); io(r.childRecords); io(r.birth); io(r.death); io(r.genome);
    }
    void io(Species& s) {
        io(s.id); io(s.parent); io(s.living); io(s.total); io(s.birth); io(s.extinct); io(s.hue);
        io(s.representative);
    }
    void io(Sample& s) {
        io(s.time); io(s.population); io(s.species); io(s.segments); io(s.mass); io(s.membrane);
        io(s.diet); io(s.airborne); io(s.aquatic); io(s.speed); io(s.generation); io(s.births);
        io(s.deaths); io(s.bodyPlans);
    }
    void io(SeedEntry& e) { io(e.key); io(e.score); io(e.genome); }

    void world(World& w) {
        io(w.config); io(w.rng.s); io(w.time); io(w.tick); io(w.nextId); io(w.nextSpecies);
        io(w.births); io(w.deaths); io(w.reseeds); io(w.randomFounders); io(w.crossovers);
        io(w.terrain); io(w.food); io(w.creatures); io(w.species); io(w.history);
        for (auto& m : w.mutationStats) { io(m.deaths); io(m.offspring); }
        io(w.bank);
        std::vector<Record> list;
        if (out) {
            for (auto& kv : w.records) list.push_back(kv.second);
            std::sort(list.begin(), list.end(), [](const Record& a, const Record& b) { return a.id < b.id; });
        }
        io(list);
        if (in) {
            w.records.clear();
            for (auto& r : list) w.records[r.id] = r;
        }
    }
};

}  // namespace

std::vector<uint8_t> saveGenome(const Genome& g) {
    std::vector<uint8_t> data;
    Archive a;
    a.out = &data;
    uint32_t magic = kMagic + 1, version = kVersion;
    a.io(magic);
    a.io(version);
    Genome copy = g;
    a.io(copy);
    return data;
}

bool loadGenome(const std::vector<uint8_t>& data, Genome& g) {
    Archive a;
    a.in = &data;
    uint32_t magic = 0, version = 0;
    a.io(magic);
    a.io(version);
    if (!a.ok || magic != kMagic + 1 || version != kVersion) return false;
    Genome copy;
    a.io(copy);
    if (!a.ok || !validGenome(copy)) return false;
    g = copy;
    return true;
}

std::vector<uint8_t> World::save() {
    std::vector<uint8_t> data;
    Archive a;
    a.out = &data;
    uint32_t magic = kMagic, version = kVersion;
    a.io(magic);
    a.io(version);
    a.world(*this);
    return data;
}

bool World::load(const std::vector<uint8_t>& data) {
    Archive a;
    a.in = &data;
    uint32_t magic = 0, version = 0;
    a.io(magic);
    a.io(version);
    if (!a.ok || magic != kMagic || version != kVersion) return false;
    int threads = config.threads;
    World copy(Config{0, 0, 0, 0, 1});
    a.world(copy);
    if (!a.ok || copy.terrain.empty()) return false;
    config = copy.config;
    config.threads = threads;
    rng = copy.rng;
    time = copy.time;
    tick = copy.tick;
    nextId = copy.nextId;
    nextSpecies = copy.nextSpecies;
    births = copy.births;
    deaths = copy.deaths;
    reseeds = copy.reseeds;
    randomFounders = copy.randomFounders;
    crossovers = copy.crossovers;
    terrain = std::move(copy.terrain);
    food = std::move(copy.food);
    creatures = std::move(copy.creatures);
    records = std::move(copy.records);
    species = std::move(copy.species);
    history = std::move(copy.history);
    for (int i = 0; i <= kMutationKinds; i++) mutationStats[i] = copy.mutationStats[i];
    bank = std::move(copy.bank);
    return true;
}

}  // namespace ievo
