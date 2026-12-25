#include "genome.hpp"
#include <algorithm>

namespace ievo {
namespace {

float jitter(float v, float sigma, float lo, float hi, Rng& r) {
    return clampf(v + r.gauss() * sigma, lo, hi);
}

float rareOrgan(Rng& r) {
    bool has = r.chance(0.12f);
    float v = r.range(0.1f, 0.5f);
    return has ? v : 0.0f;
}

PartGene randomPart(Rng& r) {
    PartGene p;
    p.id = (uint32_t)r.next() | 1u;
    p.length = r.range(0.12f, 0.45f);
    p.thickness = r.range(0.035f, 0.09f);
    p.span = r.chance(0.15f) ? r.range(0.05f, 0.35f) : 0.0f;
    p.density = r.range(0.75f, 1.05f);
    p.grip = r.range(0.3f, 1.0f);
    p.eye = r.range(1.0f, 5.0f);
    p.strength = r.range(0.6f, 1.4f);
    p.jointRange = r.range(0.3f, 1.2f);
    p.tagA = r.range(-1, 1);
    p.tagB = r.range(-1, 1);
    p.hue = r.uni();
    p.maxRepeat = (uint8_t)(1 + r.below(2));
    p.armor = rareOrgan(r);
    p.spike = rareOrgan(r);
    p.coat = r.range(0.0f, 0.35f);
    return p;
}

LinkGene randomLink(uint32_t from, uint32_t to, Rng& r) {
    LinkGene l;
    l.id = (uint32_t)r.next() | 1u;
    l.from = from;
    l.to = to;
    l.atProximal = r.chance(0.3f) ? 1 : 0;
    // Bias new growth downwards/sideways without fixing a layout.
    l.angle = r.range(-kPi, kPi);
    l.scale = r.range(0.7f, 1.1f);
    l.phase = r.range(-kPi, kPi);
    return l;
}

uint32_t randomSource(const Genome& g, Rng& r) {
    int hidden = 0;
    for (auto& n : g.nodes) if (n.id >= 1000) hidden++;
    int pick = r.below(kInputs + hidden + kOutputs);
    if (pick < kInputs) return (uint32_t)pick;
    return g.nodes[(size_t)r.below((int)g.nodes.size())].id;
}

bool addConn(Genome& g, uint32_t from, uint32_t to, float w, Rng& r) {
    if ((int)g.conns.size() >= kMaxConns) return false;
    for (auto& c : g.conns) if (c.from == from && c.to == to) return false;
    ConnGene c;
    c.from = from;
    c.to = to;
    c.innov = mixHash(from, to, 7);  // same structure -> same id, no global counter needed
    c.weight = w;
    c.plasticity = r.chance(0.15f) ? r.gauss() * 0.3f : 0.0f;
    auto pos = std::lower_bound(g.conns.begin(), g.conns.end(), c,
                                [](const ConnGene& a, const ConnGene& b) { return a.innov < b.innov; });
    g.conns.insert(pos, c);
    return true;
}

// Drop part genes and links that cannot be reached from the root.
void prune(Genome& g) {
    std::vector<uint32_t> seen{g.parts[0].id};
    for (size_t i = 0; i < seen.size(); i++)
        for (auto& l : g.links)
            if (l.enabled && l.from == seen[i] &&
                std::find(seen.begin(), seen.end(), l.to) == seen.end())
                seen.push_back(l.to);
    auto reachable = [&](uint32_t id) { return std::find(seen.begin(), seen.end(), id) != seen.end(); };
    g.parts.erase(std::remove_if(g.parts.begin() + 1, g.parts.end(),
                                 [&](const PartGene& p) { return !reachable(p.id); }),
                  g.parts.end());
    g.links.erase(std::remove_if(g.links.begin(), g.links.end(),
                                 [&](const LinkGene& l) { return !reachable(l.from) || !reachable(l.to); }),
                  g.links.end());
}

}  // namespace

const TraitRange kTraitRanges[kTraitCount] = {
    {&Traits::diet, 0, 1, 0.12f},        {&Traits::invest, 0.15f, 0.7f, 0.06f},
    {&Traits::threshold, 0.35f, 0.92f, 0.06f}, {&Traits::frequency, 0.2f, 6.0f, 0.3f},
    {&Traits::mutability, 0.3f, 2.5f, 0.1f},  {&Traits::jaw, 0, 1, 0.12f},
    {&Traits::gut, 0, 1, 0.12f},         {&Traits::resist, 0, 1, 0.12f},
    {&Traits::immunity, 0, 1, 0.12f},    {&Traits::fat, 0, 1, 0.12f},
    {&Traits::night, 0, 1, 0.12f},       {&Traits::smell, 0, 1, 0.12f},
    {&Traits::display, 0, 1, 0.12f},     {&Traits::choosy, 0, 1, 0.12f},
    {&Traits::hue, 0, 1, 0.05f},         {&Traits::saturation, 0, 1, 0.1f},
    {&Traits::value, 0.08f, 1, 0.1f},    {&Traits::pattern, 0, 1, 0.12f},
};

void sanitize(Genome& g) {
    for (auto& p : g.parts) {
        p.length = clampf(p.length, 0.06f, 0.8f);
        p.thickness = clampf(p.thickness, 0.02f, 0.16f);
        p.span = clampf(p.span, 0.0f, 1.4f);
        p.density = clampf(p.density, 0.35f, 1.15f);
        p.armor = clampf(p.armor, 0.0f, 1.0f);
        p.spike = clampf(p.spike, 0.0f, 1.0f);
        p.coat = clampf(p.coat, 0.0f, 1.0f);
    }
    prune(g);
}

bool validGenome(const Genome& g) {
    if (g.parts.empty() || (int)g.parts.size() > kMaxPartGenes || (int)g.links.size() > kMaxLinkGenes) return false;
    if ((int)g.conns.size() > kMaxConns + 4 || (int)g.nodes.size() > kOutputs + kMaxHidden + 1) return false;
    for (auto& p : g.parts)
        if (!(p.length > 0 && p.length <= 1 && p.thickness > 0 && p.thickness <= 0.2f && p.span >= 0 &&
              p.span <= 1.5f && p.density > 0.3f && p.density < 1.2f && p.armor >= 0 && p.armor <= 1 &&
              p.spike >= 0 && p.spike <= 1 && p.coat >= 0 && p.coat <= 1))
            return false;
    for (auto& t : kTraitRanges)
        if (!(g.traits.*t.field >= t.lo && g.traits.*t.field <= t.hi)) return false;
    return true;
}

Genome randomGenome(Rng& r) {
    Genome g;
    g.parts.push_back(randomPart(r));
    g.parts[0].maxRepeat = 1;
    int extra = 1 + r.below(2);
    for (int i = 0; i < extra; i++) {
        PartGene p = randomPart(r);
        uint32_t from = g.parts[(size_t)r.below((int)g.parts.size())].id;
        g.parts.push_back(p);
        g.links.push_back(randomLink(from, p.id, r));
        if (r.chance(0.5f)) g.links.push_back(randomLink(from, p.id, r));
    }
    for (int i = 0; i < kOutputs; i++) g.nodes.push_back({(uint32_t)(kOutputBase + i), r.gauss() * 0.3f});
    // Random sparse wiring. Rhythm inputs are slightly favoured so that founders move at all.
    // Random draws are sequenced explicitly: C++ does not fix argument evaluation order.
    for (uint32_t from = 1; from <= 2; from++) {
        float w = r.gauss() * 2.0f;
        addConn(g, from, kOutputBase, w, r);
    }
    for (int i = 0; i < 8; i++) {
        uint32_t from = (uint32_t)r.below(kInputs);
        uint32_t to = (uint32_t)(kOutputBase + r.below(kOutputs));
        float w = r.gauss() * 1.2f;
        addConn(g, from, to, w, r);
    }
    g.traits.diet = r.uni() * r.uni();
    g.traits.invest = r.range(0.3f, 0.5f);
    g.traits.threshold = r.range(0.55f, 0.8f);
    g.traits.frequency = r.range(0.6f, 3.0f);
    g.traits.mutability = r.range(0.7f, 1.3f);
    for (int i = 5; i < 14; i++) g.traits.*kTraitRanges[i].field = r.range(0.0f, 0.4f);
    g.traits.hue = r.uni();
    g.traits.saturation = r.range(0.2f, 0.9f);
    g.traits.value = r.range(0.25f, 0.95f);
    g.traits.pattern = r.uni();
    sanitize(g);
    return g;
}

uint32_t mutate(Genome& g, Rng& r, float rate) {
    float m = rate * g.traits.mutability;
    uint32_t did = 0;
    for (auto& p : g.parts) {
        if (!r.chance(0.22f * m)) continue;
        did |= MutShape;
        switch (r.below(10)) {
            case 0: p.length *= 1.0f + r.gauss() * 0.18f; break;
            case 1: p.thickness *= 1.0f + r.gauss() * 0.18f; break;
            case 2:  // membrane: can appear, grow, shrink or vanish
                if (p.span <= 0.001f) p.span = r.range(0.04f, 0.2f);
                else {
                    p.span *= 1.0f + r.gauss() * 0.3f;
                    p.span += r.gauss() * 0.02f;
                }
                if (p.span < 0.03f) p.span = 0;
                break;
            case 3: p.density += r.gauss() * 0.08f; break;
            case 4: p.grip = jitter(p.grip, 0.15f, 0.05f, 1.5f, r); break;
            case 5: p.eye = jitter(p.eye, 1.0f, 0.0f, 12.0f, r); break;
            case 6: p.strength = jitter(p.strength, 0.2f, 0.2f, 2.5f, r); break;
            case 7: p.jointRange = jitter(p.jointRange, 0.25f, 0.05f, 1.8f, r); break;
            case 8: p.tagA = jitter(p.tagA, 0.3f, -1, 1, r); p.tagB = jitter(p.tagB, 0.3f, -1, 1, r);
                    p.hue += r.gauss() * 0.04f; p.hue -= std::floor(p.hue); break;
            default: p.maxRepeat = (uint8_t)clampf((float)p.maxRepeat + (r.chance(0.5f) ? 1.f : -1.f), 1, 5); break;
        }
    }
    for (auto& p : g.parts) {
        if (!r.chance(0.1f * m)) continue;
        did |= MutOrgans;
        int which = r.below(3);
        float& v = which == 0 ? p.armor : which == 1 ? p.spike : p.coat;
        if (v <= 0.001f) v = r.range(0.08f, 0.3f);
        else v = clampf(v + r.gauss() * 0.15f, 0.0f, 1.0f);
        if (v < 0.04f) v = 0;
    }
    for (auto& l : g.links) {
        if (!r.chance(0.15f * m)) continue;
        did |= MutShape;
        switch (r.below(4)) {
            case 0: l.angle = wrapAngle(l.angle + r.gauss() * 0.35f); break;
            case 1: l.scale = jitter(l.scale, 0.1f, 0.4f, 1.3f, r); break;
            case 2: l.phase = wrapAngle(l.phase + r.gauss() * 0.6f); break;
            default: l.atProximal ^= 1; break;
        }
    }
    // Gene duplication and divergence: a new kind of part appears as a modified copy.
    if (r.chance(0.05f * m) && (int)g.parts.size() < kMaxPartGenes && (int)g.links.size() < kMaxLinkGenes) {
        PartGene p = g.parts[(size_t)r.below((int)g.parts.size())];
        p.id = (uint32_t)r.next() | 1u;
        p.length *= r.range(0.6f, 1.3f);
        p.thickness *= r.range(0.6f, 1.1f);
        p.tagA = r.range(-1, 1);
        uint32_t from = g.parts[(size_t)r.below((int)g.parts.size())].id;
        g.parts.push_back(p);
        g.links.push_back(randomLink(from, p.id, r));
        did |= MutNewPart;
    }
    // Re-use an existing part gene somewhere else (serial homology, segmentation).
    if (r.chance(0.05f * m) && (int)g.links.size() < kMaxLinkGenes) {
        uint32_t from = g.parts[(size_t)r.below((int)g.parts.size())].id;
        uint32_t to = g.parts[(size_t)r.below((int)g.parts.size())].id;
        g.links.push_back(randomLink(from, to, r));
        did |= MutNewLink;
    }
    if (r.chance(0.05f * m) && !g.links.empty()) {
        g.links.erase(g.links.begin() + r.below((int)g.links.size()));
        did |= MutLostLink;
    }
    for (auto& c : g.conns) {
        if (r.chance(0.2f * m)) {
            c.weight = r.chance(0.08f) ? r.gauss() * 2.0f : jitter(c.weight, 0.35f, -6, 6, r);
            did |= MutWeights;
        }
        if (r.chance(0.02f * m)) { c.plasticity = jitter(c.plasticity, 0.2f, -1, 1, r); did |= MutWeights; }
    }
    for (auto& n : g.nodes)
        if (r.chance(0.08f * m)) { n.bias = jitter(n.bias, 0.3f, -4, 4, r); did |= MutWeights; }
    if (r.chance(0.3f * m)) {
        uint32_t from = randomSource(g, r);
        uint32_t to = g.nodes[(size_t)r.below((int)g.nodes.size())].id;
        float w = r.gauss();
        if (addConn(g, from, to, w, r)) did |= MutBrainStructure;
    }
    if (r.chance(0.06f * m) && !g.conns.empty() && (int)g.nodes.size() < kOutputs + kMaxHidden) {
        ConnGene old = g.conns[(size_t)r.below((int)g.conns.size())];
        uint32_t id = 1000u + mixHash(old.from, old.to, 13) % 0x7ffffff0u;
        bool exists = false;
        for (auto& n : g.nodes) if (n.id == id) exists = true;
        if (!exists && old.enabled) {
            for (auto& c : g.conns) if (c.innov == old.innov) c.enabled = 0;
            g.nodes.push_back({id, 0.0f});
            addConn(g, old.from, id, 1.0f, r);
            addConn(g, id, old.to, old.weight, r);
            did |= MutBrainStructure;
        }
    }
    if (r.chance(0.03f * m) && !g.conns.empty()) {
        g.conns[(size_t)r.below((int)g.conns.size())].enabled ^= 1;
        did |= MutBrainStructure;
    }
    for (int k = 0; k < 3; k++) {
        if (!r.chance(0.25f * m)) continue;
        did |= MutTraits;
        int i = r.below(kTraitCount);
        const TraitRange& range = kTraitRanges[i];
        float& v = g.traits.*range.field;
        float moved = v + r.gauss() * range.step;
        if (i == 14) moved -= std::floor(moved);  // hue is circular
        v = clampf(moved, range.lo, range.hi);
    }
    sanitize(g);
    return did;
}

Genome crossover(const Genome& a, const Genome& b, Rng& r) {
    Genome c = a;
    for (auto& p : c.parts)
        for (auto& q : b.parts)
            if (p.id == q.id && r.chance(0.5f)) p = q;
    for (auto& l : c.links)
        for (auto& q : b.links)
            if (l.id == q.id && r.chance(0.5f)) l = q;
    for (auto& x : c.conns)
        for (auto& y : b.conns)
            if (x.innov == y.innov && r.chance(0.5f)) x = y;
    for (auto& n : c.nodes)
        for (auto& o : b.nodes)
            if (n.id == o.id && r.chance(0.5f)) n = o;
    if (r.chance(0.5f)) c.traits = b.traits;
    sanitize(c);
    return c;
}

float geneticDistance(const Genome& a, const Genome& b) {
    int matchedParts = 0;
    float shape = 0;
    for (auto& p : a.parts)
        for (auto& q : b.parts)
            if (p.id == q.id) {
                matchedParts++;
                shape += std::fabs(p.length - q.length) * 2 + std::fabs(p.thickness - q.thickness) * 6 +
                         std::fabs(p.span - q.span) * 2 + std::fabs(p.density - q.density) +
                         std::fabs(p.armor - q.armor) + std::fabs(p.spike - q.spike) + std::fabs(p.coat - q.coat);
                break;
            }
    int nParts = (int)std::max(a.parts.size(), b.parts.size());
    int matchedLinks = 0;
    for (auto& l : a.links)
        for (auto& q : b.links)
            if (l.id == q.id) { matchedLinks++; break; }
    int nLinks = (int)std::max(a.links.size(), b.links.size());
    size_t i = 0, j = 0;
    int matched = 0;
    float w = 0;
    while (i < a.conns.size() && j < b.conns.size()) {
        if (a.conns[i].innov == b.conns[j].innov) {
            w += std::fabs(a.conns[i].weight - b.conns[j].weight);
            matched++; i++; j++;
        } else if (a.conns[i].innov < b.conns[j].innov) i++;
        else j++;
    }
    int nConns = (int)std::max(a.conns.size(), b.conns.size());
    float d = 0;
    d += 2.0f * (float)(nParts - matchedParts) / (float)(nParts > 0 ? nParts : 1);
    d += shape / (float)(matchedParts > 0 ? matchedParts : 1);
    d += 1.5f * (float)(nLinks - matchedLinks) / (float)(nLinks > 0 ? nLinks : 1);
    d += 1.5f * (float)(nConns - matched) / (float)(nConns > 0 ? nConns : 1);
    d += 0.25f * w / (float)(matched > 0 ? matched : 1);
    d += std::fabs(a.traits.diet - b.traits.diet) * 1.5f;
    for (int k = 5; k < 14; k++) d += std::fabs(a.traits.*kTraitRanges[k].field - b.traits.*kTraitRanges[k].field) * 0.12f;
    return d;
}

}  // namespace ievo
