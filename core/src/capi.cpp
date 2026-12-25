#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include "../include/ievo.h"
#include "world.hpp"

using namespace ievo;

struct IEvoWorld {
    World world;
    std::vector<uint8_t> pendingSave;
    explicit IEvoWorld(const Config& c) : world(c) {}
};

namespace {

const Genome* genomeOf(const World& w, uint32_t id) {
    auto it = w.records.find(id);
    return it == w.records.end() ? nullptr : &it->second.genome;
}

const Creature* living(const World& w, uint32_t id) { return const_cast<World&>(w).find(id); }

int emitSegments(const Body& b, uint32_t id, IEvoSegment* out, int n, int cap) {
    std::vector<uint8_t> parent(b.segments.size(), 0);
    for (auto& s : b.segments)
        if (s.parent >= 0) parent[(size_t)s.parent] = 1;
    for (size_t i = 0; i < b.segments.size() && n < cap; i++) {
        const Segment& s = b.segments[i];
        const Vec2 a = b.particles[(size_t)s.a].p, c = b.particles[(size_t)s.b].p;
        float r = s.thickness * 0.5f;
        float ra = std::max(r, b.particles[(size_t)s.a].radius * 0.9f);
        float rb = parent[i] ? r : r * 0.65f;  // limb tips taper
        uint32_t flags = (i == 0 ? 1u : 0u) | (parent[i] ? 0u : 2u);
        out[n++] = {a.x, a.y, c.x, c.y, ra, rb, s.span, s.flap, s.armor, s.spike, s.coat,
                    b.particles[(size_t)s.b].grip, id, flags};
    }
    return n;
}

IEvoLook lookOf(const Genome& g, const Body& b, uint32_t id) {
    const Traits& t = g.traits;
    IEvoLook l{};
    l.id = id;
    l.count = (uint32_t)b.segments.size();
    l.facing = 1;
    l.hue = t.hue;
    l.saturation = t.saturation;
    l.value = t.value;
    l.pattern = t.pattern;
    l.diet = t.diet;
    l.jaw = t.jaw;
    l.eye = b.eyeRange;
    l.night = t.night;
    l.display = t.display;
    l.fat = t.fat;
    l.health = l.energy = l.growth = 1;
    return l;
}

int64_t copyBytes(const std::vector<uint8_t>& data, uint8_t* out, int64_t capacity) {
    if (out && capacity >= (int64_t)data.size()) std::memcpy(out, data.data(), data.size());
    return (int64_t)data.size();
}

}  // namespace

extern "C" {

IEvoConfig ievo_default_config(void) {
    Config c;
    return {c.seed, c.founders, c.maxPopulation, c.minPopulation, c.threads, c.mutationRate, c.foodDensity,
            c.wind, c.disasters, c.predation, c.climate, c.lifetimeLearning, c.sexual, c.seedBank, c.juvenileGrace,
            c.disease};
}

IEvoWorld* ievo_create(const IEvoConfig* in) {
    Config c;
    c.seed = in->seed;
    c.founders = std::max<int32_t>(0, in->founders);
    c.maxPopulation = std::max<int32_t>(1, in->maxPopulation);
    c.minPopulation = std::max<int32_t>(0, in->minPopulation);
    c.threads = std::min<int32_t>(8, std::max<int32_t>(1, in->threads));
    c.mutationRate = in->mutationRate;
    c.foodDensity = in->foodDensity;
    c.wind = in->wind;
    c.lifetimeLearning = in->lifetimeLearning != 0;
    c.sexual = in->sexual != 0;
    c.seedBank = in->seedBank != 0;
    c.juvenileGrace = in->juvenileGrace != 0;
    c.disasters = in->disasters;
    c.predation = in->predation;
    c.climate = in->climate;
    c.disease = in->disease != 0;
    return new IEvoWorld(c);
}

void ievo_destroy(IEvoWorld* w) { delete w; }
void ievo_step(IEvoWorld* w, int32_t ticks) { w->world.step(ticks); }
float ievo_world_width(void) { return kWorldWidth; }

void ievo_status(const IEvoWorld* h, IEvoStatus* out) {
    const World& w = h->world;
    *out = {w.time, (uint32_t)w.creatures.size(), 0, w.births, w.deaths, w.reseeds, w.randomFounders,
            w.crossovers, 0, w.env().wind.x, 0, {}};
    for (auto& s : w.species)
        if (s.living) out->species++;
    for (auto& c : w.creatures) out->maxGeneration = std::max(out->maxGeneration, c->generation);
    out->plants = (uint32_t)w.plants.size();
    for (int i = 0; i < kCauses; i++) out->died[i] = w.died[i];
}

int32_t ievo_terrain(const IEvoWorld* h, float* out, int32_t cap) {
    int n = std::min<int>(cap, (int)h->world.terrain.size());
    if (out) std::memcpy(out, h->world.terrain.data(), (size_t)n * sizeof(float));
    return (int32_t)h->world.terrain.size();
}

int32_t ievo_segments(const IEvoWorld* h, IEvoSegment* out, int32_t cap) {
    int n = 0;
    for (auto& c : h->world.creatures) n = emitSegments(c->body, c->id, out, n, cap);
    return n;
}

/* Same order as ievo_segments, so `first` indexes into that array. */
int32_t ievo_looks(const IEvoWorld* h, IEvoLook* out, int32_t cap) {
    int n = 0;
    uint32_t first = 0;
    for (auto& c : h->world.creatures) {
        if (n >= cap) break;
        IEvoLook l = lookOf(c->genome, c->body, c->id);
        l.first = first;
        first += l.count;
        l.species = c->species;
        l.sick = c->sick > 0;
        l.facing = c->facing > 0 ? 1u : 0u;
        l.x = c->center.x;
        l.y = c->center.y;
        l.health = clampf(c->health, 0, 1);
        l.energy = clampf(c->energy / c->maxEnergy(), 0, 1);
        l.growth = c->growth;
        l.age = c->age;
        out[n++] = l;
    }
    return n;
}

int32_t ievo_food(const IEvoWorld* h, IEvoFood* out, int32_t cap) {
    int n = 0;
    for (auto& f : h->world.items)
        if (f.alive && n < cap) out[n++] = {f.x, f.y, f.type};
    return n;
}

int32_t ievo_plants(const IEvoWorld* h, IEvoPlant* out, int32_t cap) {
    int n = 0;
    float water = h->world.waterLevel();
    for (auto& p : h->world.plants) {
        if (n >= cap) break;
        out[n++] = {p.x, p.y, p.top(water), p.energy / p.capacity(), p.genes.tough, p.genes.toxin, p.genes.hue,
                    p.y < water ? 1u : 0u};
    }
    return n;
}

void ievo_climate(const IEvoWorld* h, IEvoClimate* out) {
    const World& w = h->world;
    float phase = w.time / kDayLength;
    *out = {w.daylight(), phase - std::floor(phase), w.season(), w.waterLevel(), w.eventStrength(),
            w.event.x, w.event.radius, w.event.type};
}

int32_t ievo_regions(IEvoRegion* out, int32_t cap) {
    int n = 0;
    for (auto& r : kRegions)
        if (n < cap) out[n++] = {r.from, r.to, r.temperature, r.biome};
    return n;
}

float ievo_temperature(const IEvoWorld* h, float x) { return h->world.temperature(x); }

void ievo_start_event(IEvoWorld* h, uint32_t type, float x) {
    if (type >= 1 && type <= 5) h->world.startEvent((EventType)type, x);
}

int32_t ievo_creatures(const IEvoWorld* h, IEvoBrief* out, int32_t cap) {
    int n = 0;
    for (auto& c : h->world.creatures) {
        if (n >= cap) break;
        float size = 0;
        for (auto& s : c->body.segments) size += s.length;
        out[n++] = {c->id, c->center.x, c->center.y, size, c->species};
    }
    return n;
}

int32_t ievo_creature_info(const IEvoWorld* h, uint32_t id, IEvoCreatureInfo* o) {
    const World& w = h->world;
    auto it = w.records.find(id);
    if (it == w.records.end()) return 0;
    const Record& r = it->second;
    std::memset(o, 0, sizeof *o);
    o->id = r.id;
    o->parentA = r.parentA;
    o->parentB = r.parentB;
    o->species = r.species;
    o->generation = r.generation;
    o->offspring = r.offspring;
    o->mutations = r.mutations;
    o->birth = r.birth;
    o->death = r.death;
    o->diet = r.genome.traits.diet;
    o->frequency = r.genome.traits.frequency;
    o->mutability = r.genome.traits.mutability;
    const Traits& tr = r.genome.traits;
    o->jaw = tr.jaw;
    o->gut = tr.gut;
    o->resist = tr.resist;
    o->immunity = tr.immunity;
    o->fat = tr.fat;
    o->night = tr.night;
    o->smell = tr.smell;
    o->display = tr.display;
    o->choosy = tr.choosy;
    o->cause = r.cause;
    const Creature* c = living(w, id);
    if (!c) {
        Body b = develop(r.genome, {0, 0}, 1);
        o->segments = (uint32_t)b.segments.size();
        o->mass = b.mass;
        o->membrane = b.membraneArea;
        o->eyeRange = b.eyeRange;
        o->armor = b.armor;
        o->spike = b.spike;
        o->coat = b.coat;
        std::snprintf(o->behaviour, sizeof o->behaviour, "ancestor");
        return 1;
    }
    o->alive = 1;
    o->segments = (uint32_t)c->body.segments.size();
    o->age = c->age;
    o->energy = c->energy;
    o->maxEnergy = c->maxEnergy();
    o->mass = c->body.mass;
    o->membrane = c->body.membraneArea;
    o->eyeRange = c->body.eyeRange;
    o->armor = c->body.armor;
    o->spike = c->body.spike;
    o->coat = c->body.coat;
    o->health = c->health;
    o->sick = c->sick > 0;
    w.comfort(*c, o->coldBelow, o->hotAbove);
    o->temperature = w.temperature(c->center.x);
    o->camouflage = w.camouflage(c->genome, c->center.x);
    float t = std::max(c->behaviour.observed, 1.0f);
    o->speed = c->behaviour.distance / t;
    o->airFraction = c->behaviour.air / t;
    o->waterFraction = c->behaviour.water / t;
    o->longestAir = c->behaviour.longestAir;
    o->airClimb = c->behaviour.airClimb;
    float change = 0;
    const Brain& br = c->brain;
    for (size_t i = 0; i < br.weights.size(); i++)
        change += std::fabs(br.weights[i] - br.links[i % br.links.size()].weight);
    o->learnedChange = br.weights.empty() ? 0 : change / (float)br.weights.size();
    std::snprintf(o->behaviour, sizeof o->behaviour, "%s", World::behaviourName(*c));
    return 1;
}

int32_t ievo_ancestors(const IEvoWorld* h, uint32_t id, uint32_t* out, int32_t cap) {
    int n = 0;
    while (id && n < cap) {
        auto it = h->world.records.find(id);
        if (it == h->world.records.end()) break;
        out[n++] = id;
        id = it->second.parentA;
    }
    return n;
}

int32_t ievo_body_preview(const IEvoWorld* h, uint32_t id, IEvoSegment* out, int32_t cap, IEvoLook* look) {
    const Genome* g = genomeOf(h->world, id);
    if (!g) return 0;
    Body b = develop(*g, {0, 0}, 1);
    if (look) *look = lookOf(*g, b, id);
    return emitSegments(b, id, out, 0, cap);
}

int32_t ievo_genome_text(const IEvoWorld* h, uint32_t id, char* out, int32_t cap) {
    const Genome* g = genomeOf(h->world, id);
    if (!g || cap <= 0) return 0;
    std::string s;
    char line[260];
    auto add = [&] { s += line; s += '\n'; };
    auto name = [&](uint32_t pid) {
        for (size_t i = 0; i < g->parts.size(); i++)
            if (g->parts[i].id == pid) return (int)i;
        return -1;
    };
    std::snprintf(line, sizeof line, "BODY PARTS (%zu)", g->parts.size());
    add();
    for (size_t i = 0; i < g->parts.size(); i++) {
        const PartGene& p = g->parts[i];
        std::snprintf(line, sizeof line,
                      "P%zu  len %.2f m  thick %.3f  membrane %.2f  strength %.2f  range %.2f  eye %.1f  armor %.2f  spine %.2f  pelt %.2f  x%d",
                      i, p.length, p.thickness, p.span, p.strength, p.jointRange, p.eye, p.armor, p.spike, p.coat,
                      p.maxRepeat);
        add();
    }
    std::snprintf(line, sizeof line, "GROWTH RULES (%zu)", g->links.size());
    add();
    for (auto& l : g->links) {
        std::snprintf(line, sizeof line, "P%d -> P%d  %s end  angle %.0f deg  scale %.2f  phase %.0f deg",
                      name(l.from), name(l.to), l.atProximal ? "near" : "far", l.angle * 57.2958f, l.scale,
                      l.phase * 57.2958f);
        add();
    }
    int enabled = 0, plastic = 0;
    for (auto& c : g->conns) {
        enabled += c.enabled;
        plastic += c.enabled && c.plasticity != 0;
    }
    const Traits& t = g->traits;
    std::snprintf(line, sizeof line, "NERVES  %d hidden, %d connections (%d plastic)",
                  (int)g->nodes.size() - kOutputs, enabled, plastic);
    add();
    std::snprintf(line, sizeof line, "TRAITS  diet %.2f  rhythm %.2f Hz  invest %.2f  breed at %.2f  mutability %.2f",
                  t.diet, t.frequency, t.invest, t.threshold, t.mutability);
    add();
    std::snprintf(line, sizeof line, "ORGANS  jaw %.2f  gut %.2f  toxin resistance %.2f  immunity %.2f  fat %.2f",
                  t.jaw, t.gut, t.resist, t.immunity, t.fat);
    add();
    std::snprintf(line, sizeof line, "SENSES  night vision %.2f  smell %.2f   DISPLAY %.2f  choosiness %.2f",
                  t.night, t.smell, t.display, t.choosy);
    add();
    int n = std::min<int>(cap - 1, (int)s.size());
    std::memcpy(out, s.data(), (size_t)n);
    out[n] = 0;
    return n;
}

int32_t ievo_brain(const IEvoWorld* h, uint32_t id, int32_t segment, IEvoNode* nodes, int32_t nodeCap,
                   IEvoLink* links, int32_t linkCap, int32_t* linkCount) {
    const Creature* c = living(h->world, id);
    *linkCount = 0;
    if (!c) return 0;
    const Brain& b = c->brain;
    int segs = (int)c->body.segments.size();
    int s = std::min(std::max(segment, 0), segs - 1);
    int n = std::min(nodeCap, b.nodeCount);
    for (int i = 0; i < n; i++)
        nodes[i] = {(uint32_t)i, i < kInputs ? 0u : i < kInputs + kOutputs ? 1u : 2u, b.bias[(size_t)i],
                    b.state[(size_t)(s * b.nodeCount + i)]};
    int m = std::min<int>(linkCap, (int)b.links.size());
    for (int k = 0; k < m; k++)
        links[k] = {(uint32_t)b.links[(size_t)k].from, (uint32_t)b.links[(size_t)k].to, b.links[(size_t)k].weight,
                    b.weights[(size_t)s * b.links.size() + (size_t)k]};
    *linkCount = m;
    return n;
}

int32_t ievo_species(const IEvoWorld* h, IEvoSpecies* out, int32_t cap) {
    int n = 0;
    for (auto& s : h->world.species)
        if (n < cap) out[n++] = {s.id, s.parent, s.living, s.total, s.birth, s.extinct, s.hue};
    return n;
}

int32_t ievo_history(const IEvoWorld* h, IEvoSample* out, int32_t cap) {
    static_assert(sizeof(IEvoSample) == sizeof(Sample), "layouts must match");
    int n = std::min<int>(cap, (int)h->world.history.size());
    if (n > 0) std::memcpy(out, h->world.history.data() + (h->world.history.size() - (size_t)n), (size_t)n * sizeof(Sample));
    return n;
}

void ievo_mutation_stats(const IEvoWorld* h, float out[20]) {
    for (int i = 0; i <= kMutationKinds; i++) {
        const MutationStat& m = h->world.mutationStats[i];
        out[2 * i] = m.deaths;
        out[2 * i + 1] = m.deaths > 0 ? m.offspring / m.deaths : 0;
    }
}

int64_t ievo_save(IEvoWorld* h, uint8_t* out, int64_t cap) {
    if (!out) h->pendingSave = h->world.save();
    else if (h->pendingSave.empty()) h->pendingSave = h->world.save();
    int64_t n = copyBytes(h->pendingSave, out, cap);
    if (out && cap >= n) std::vector<uint8_t>().swap(h->pendingSave);
    return n;
}

int32_t ievo_load(IEvoWorld* h, const uint8_t* data, int64_t size) {
    return h->world.load(std::vector<uint8_t>(data, data + size)) ? 1 : 0;
}

int64_t ievo_export_genome(const IEvoWorld* h, uint32_t id, uint8_t* out, int64_t cap) {
    const Genome* g = genomeOf(h->world, id);
    return g ? copyBytes(saveGenome(*g), out, cap) : 0;
}

uint32_t ievo_import_genome(IEvoWorld* h, const uint8_t* data, int64_t size, float x) {
    Genome g;
    if (!loadGenome(std::vector<uint8_t>(data, data + size), g)) return 0;
    return h->world.spawn(g, wrapX(x), 0, 0, 0, 0, -1, 1.0f)->id;
}

uint64_t ievo_hash(const IEvoWorld* h) { return h->world.hash(); }

}  // extern "C"
