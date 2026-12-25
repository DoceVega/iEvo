// Genome: a developmental body graph (growth rules), a modular neural network that is
// instantiated once per body segment, and life-history traits.
#pragma once
#include <cstdint>
#include <vector>
#include "math.hpp"

namespace ievo {

constexpr int kMaxSegments = 14;
constexpr int kMaxPartGenes = 10;
constexpr int kMaxLinkGenes = 18;
constexpr int kInputs = 34;
constexpr int kOutputs = 6;       // motor, message up, message down, turn, learning signal, wing stroke
constexpr int kOutputBase = 100;  // node ids: inputs 0..33, outputs 100..105, hidden >= 1000
constexpr int kMaxHidden = 24;
constexpr int kMaxConns = 120;

struct PartGene {
    uint32_t id = 0;
    float length = 0.3f, thickness = 0.06f, span = 0.0f, density = 0.9f;
    float grip = 0.7f, eye = 2.0f, strength = 1.0f, jointRange = 0.7f;
    float tagA = 0, tagB = 0, hue = 0.3f;
    float armor = 0, spike = 0, coat = 0;  // hard plates, spines, insulating pelt (0..1)
    uint8_t maxRepeat = 1;
};

struct LinkGene {
    uint32_t id = 0, from = 0, to = 0;
    uint8_t atProximal = 0;  // grow from the parent's near end instead of its far end
    float angle = 0, scale = 1.0f, phase = 0;
    uint8_t enabled = 1;
};

struct NodeGene {
    uint32_t id = 0;
    float bias = 0;
};

struct ConnGene {
    uint32_t innov = 0, from = 0, to = 0;
    float weight = 0, plasticity = 0;
    uint8_t enabled = 1;
};

struct Traits {
    float diet = 0.1f;          // 0 = plant digestion, 1 = meat digestion
    float invest = 0.4f;        // fraction of energy given to each offspring
    float threshold = 0.65f;    // energy fraction needed to reproduce
    float frequency = 1.5f;     // intrinsic rhythm, Hz
    float mutability = 1.0f;    // evolvable mutation rate multiplier
    float jaw = 0.3f;           // bite strength: tough plants, armour
    float gut = 0.2f;           // fermentation of fibrous food
    float resist = 0.1f;        // tolerance of plant toxins
    float immunity = 0.2f;      // resistance to disease
    float fat = 0.2f;           // energy storage and some insulation
    float night = 0.2f;         // low-light vision
    float smell = 0.2f;         // short range sense that works in the dark
    float display = 0.1f;       // ornamental crest: attracts choosy mates, and predators
    float choosy = 0.2f;        // preference for ornamented mates
    float hue = 0.3f, saturation = 0.5f, value = 0.6f;  // pigment, also camouflage
    float pattern = 0.3f;       // stripes and spots
};

struct TraitRange {
    float Traits::*field;
    float lo, hi, step;
};
constexpr int kTraitCount = 18;
extern const TraitRange kTraitRanges[kTraitCount];

struct Genome {
    std::vector<PartGene> parts;  // parts[0] is the root
    std::vector<LinkGene> links;
    std::vector<NodeGene> nodes;  // output and hidden nodes
    std::vector<ConnGene> conns;
    Traits traits;
};

enum Mutation : uint32_t {
    MutShape = 1, MutNewPart = 2, MutNewLink = 4, MutLostLink = 8,
    MutBrainStructure = 16, MutWeights = 32, MutTraits = 64, MutSexual = 128, MutOrgans = 256,
};
constexpr int kMutationKinds = 9;

Genome randomGenome(Rng& rng);
uint32_t mutate(Genome& g, Rng& rng, float rate);
Genome crossover(const Genome& a, const Genome& b, Rng& rng);  // `a` is the primary parent
float geneticDistance(const Genome& a, const Genome& b);
void sanitize(Genome& g);
bool validGenome(const Genome& g);  // structural limits, for data read from files
std::vector<uint8_t> saveGenome(const Genome& g);
bool loadGenome(const std::vector<uint8_t>& data, Genome& g);

}  // namespace ievo
