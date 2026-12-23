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
constexpr int kInputs = 26;
constexpr int kOutputs = 6;       // motor, message up, message down, turn, learning signal, wing stroke
constexpr int kOutputBase = 100;  // node ids: inputs 0..25, outputs 100..105, hidden >= 1000
constexpr int kMaxHidden = 24;
constexpr int kMaxConns = 120;

struct PartGene {
    uint32_t id = 0;
    float length = 0.3f, thickness = 0.06f, span = 0.0f, density = 0.9f;
    float grip = 0.7f, eye = 2.0f, strength = 1.0f, jointRange = 0.7f;
    float tagA = 0, tagB = 0, hue = 0.3f;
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
};

struct Genome {
    std::vector<PartGene> parts;  // parts[0] is the root
    std::vector<LinkGene> links;
    std::vector<NodeGene> nodes;  // output and hidden nodes
    std::vector<ConnGene> conns;
    Traits traits;
};

enum Mutation : uint32_t {
    MutShape = 1, MutNewPart = 2, MutNewLink = 4, MutLostLink = 8,
    MutBrainStructure = 16, MutWeights = 32, MutTraits = 64, MutSexual = 128,
};
constexpr int kMutationKinds = 8;

Genome randomGenome(Rng& rng);
uint32_t mutate(Genome& g, Rng& rng, float rate);
Genome crossover(const Genome& a, const Genome& b, Rng& rng);  // `a` is the primary parent
float geneticDistance(const Genome& a, const Genome& b);
void sanitize(Genome& g);
bool validGenome(const Genome& g);  // structural limits, for data read from files
std::vector<uint8_t> saveGenome(const Genome& g);
bool loadGenome(const std::vector<uint8_t>& data, Genome& g);

}  // namespace ievo
