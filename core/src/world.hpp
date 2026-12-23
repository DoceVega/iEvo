// The ecosystem: terrain, food, metabolism, reproduction, predation, lineage, species.
#pragma once
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "body.hpp"
#include "pool.hpp"

namespace ievo {

constexpr float kWorldWidth = 240.0f;
constexpr float kDt = 1.0f / 60.0f;
constexpr int kSubsteps = 4;

struct Config {
    uint64_t seed = 1;
    int founders = 90, maxPopulation = 160, minPopulation = 40, threads = 1;
    float mutationRate = 1.0f, foodDensity = 1.7f, wind = 1.0f;
    uint8_t lifetimeLearning = 1, sexual = 1, seedBank = 1, juvenileGrace = 1;
};

enum FoodType : uint8_t { FoodPlant, FoodFruit, FoodAlgae, FoodSpore, FoodMeat };

struct Food {
    float x = 0, y = 0, homeX = 0, homeY = 0, energy = 0, timer = 0;
    uint8_t type = 0, alive = 1;
};

struct Behaviour {
    float observed = 0, distance = 0, air = 0, water = 0, longestAir = 0, airBout = 0;
    float boutStartY = 0, airClimb = 0;  // best height gained while touching nothing
};

struct Creature {
    uint32_t id = 0, parentA = 0, parentB = 0, species = 0, generation = 0, mutations = 0, offspring = 0;
    Genome genome;
    Body body;
    Brain brain;
    std::vector<float> msgUp, msgDown;
    float energy = 0, age = 0, lifespan = 400, growth = 1, cooldown = 0, turnCooldown = 0;
    float biteCooldown = 0, grace = 0, clock = 0, lastX = 0;
    int8_t facing = 1;
    uint8_t dead = 0, wantTurn = 0;
    Behaviour behaviour;
    Vec2 center;  // cached after each step
    float maxEnergy() const { return 35.0f + 45.0f * body.adultMass; }
};

struct Record {  // lineage entry; kept while it has living descendants
    uint32_t id = 0, parentA = 0, parentB = 0, species = 0, generation = 0, mutations = 0, offspring = 0;
    uint32_t childRecords = 0;
    float birth = 0, death = -1;
    Genome genome;
};

struct Species {
    uint32_t id = 0, parent = 0, living = 0, total = 0;
    float birth = 0, extinct = -1, hue = 0;
    Genome representative;
};

struct Sample {
    float time, population, species, segments, mass, membrane, diet, airborne, aquatic, speed;
    float generation, births, deaths, bodyPlans;
};

struct MutationStat {
    float deaths = 0, offspring = 0;
};

struct SeedEntry {
    int32_t key = 0;
    float score = 0;
    Genome genome;
};

struct World {
    Config config;
    Rng rng;
    float time = 0;
    uint64_t tick = 0;
    uint32_t nextId = 1, nextSpecies = 1;
    uint32_t births = 0, deaths = 0, reseeds = 0, randomFounders = 0, crossovers = 0;
    std::vector<float> terrain;
    std::vector<Food> food;
    std::vector<std::unique_ptr<Creature>> creatures;
    std::unordered_map<uint32_t, Record> records;
    std::vector<Species> species;
    std::vector<Sample> history;
    MutationStat mutationStats[kMutationKinds + 1];  // last slot: unmutated control
    std::vector<SeedEntry> bank;

    explicit World(const Config& c);
    void step(int n = 1);
    Env env() const;
    Creature* find(uint32_t id);
    Creature* spawn(const Genome& g, float x, uint32_t parentA, uint32_t parentB, uint32_t generation,
                    uint32_t mutations, float energy, float growth);
    uint64_t hash() const;
    Sample measure() const;
    static const char* behaviourName(const Creature& c);

    std::vector<uint8_t> save();
    bool load(const std::vector<uint8_t>& data);

private:
    std::vector<std::vector<int>> foodGrid_, creatureGrid_;
    std::unique_ptr<Pool> pool_;
    void buildTerrain();
    void buildFood();
    void buildGrids();
    void senseAndAct(Creature& c, bool thinkNow);
    void interact(Creature& c);
    void reproduce(Creature& c);
    void kill(Creature& c);
    void respawnFood();
    void refill();
    void assignSpecies(Creature& c, uint32_t parentSpecies);
    void releaseRecord(uint32_t id);
};

float wrapX(float x);
float wrapDx(float d);

}  // namespace ievo
