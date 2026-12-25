// The ecosystem: climate, regions, living plants, metabolism, combat, disease,
// disasters, reproduction, lineage and species.
#pragma once
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "body.hpp"
#include "pool.hpp"

namespace ievo {

constexpr float kWorldWidth = 480.0f;
constexpr float kDt = 1.0f / 60.0f;
constexpr int kSubsteps = 4;
constexpr float kDayLength = 240.0f;    // seconds of simulation
constexpr float kYearLength = 1440.0f;
constexpr float kBin = 6.0f;
constexpr int kBins = (int)(kWorldWidth / kBin);

inline float wrapX(float x) { return x - kWorldWidth * std::floor(x / kWorldWidth); }
inline float wrapDx(float d) { return d - kWorldWidth * std::floor(d / kWorldWidth + 0.5f); }
inline int binOf(float x) {
    int b = (int)std::floor(x / kBin) % kBins;
    return b < 0 ? b + kBins : b;
}

struct Config {
    uint64_t seed = 1;
    int founders = 220, maxPopulation = 400, minPopulation = 30, threads = 1;
    float mutationRate = 1.0f, foodDensity = 0.9f, wind = 1.0f;
    float disasters = 1.0f, predation = 1.0f, climate = 1.0f;  // strengths; 0 switches off
    uint8_t lifetimeLearning = 1, sexual = 1, seedBank = 1, juvenileGrace = 1, disease = 1;
};

// ---- Regions -----------------------------------------------------------------

enum Biome : uint8_t { Meadow, Lake, Cliffs, Snow, Sea, Desert, Forest };
constexpr int kBiomes = 7;
struct Region {
    float from, to;
    Biome biome;
    float temperature, daySwing;  // degrees C
    int plantsPerBin;
    float r, g, b;                // background the eye sees creatures against
};
extern const Region kRegions[kBiomes];
const Region& regionAt(float x);

enum EventType : uint8_t { EventNone, EventColdSnap, EventHeatwave, EventDrought, EventFlood, EventWildfire };
struct Event {
    uint8_t type = EventNone;
    float start = 0, duration = 0, x = 0, radius = 0;
};

// ---- Life --------------------------------------------------------------------

struct PlantGenes {
    float height = 0.3f, tough = 0.1f, toxin = 0.05f, preferred = 16.0f, hue = 0.3f;
};

struct Plant {
    float x = 0, y = 0, energy = 0, age = 0, lifespan = 900;  // y = ground under it
    PlantGenes genes;
    uint32_t generation = 0;
    uint8_t dead = 0;
    float capacity() const { return 18.0f + 22.0f * (genes.height < 1.5f ? genes.height : 1.5f); }
    float top(float water) const {
        float t = y + genes.height;
        return y < water && t > water - 0.08f ? water - 0.08f : t;
    }
};

enum ItemType : uint8_t { ItemMeat, ItemSpore };

struct Item {
    float x = 0, y = 0, homeX = 0, energy = 0, timer = 0;
    uint8_t type = 0, alive = 1;
};

struct Behaviour {
    float observed = 0, distance = 0, air = 0, water = 0, longestAir = 0, airBout = 0;
    float boutStartY = 0, airClimb = 0;  // best height gained while touching nothing
};

enum Cause : uint8_t { Starved, Eaten, Froze, Overheated, Sickness, Poisoned, OldAge, Disaster };
constexpr int kCauses = 8;

struct Creature {
    uint32_t id = 0, parentA = 0, parentB = 0, species = 0, generation = 0, mutations = 0, offspring = 0;
    Genome genome;
    Body body;
    Brain brain;
    std::vector<float> msgUp, msgDown;
    float energy = 0, age = 0, lifespan = 400, growth = 1, cooldown = 0, turnCooldown = 0;
    float biteCooldown = 0, grace = 0, clock = 0, lastX = 0;
    float health = 1, sick = 0, virulence = 0, immuneFor = 0;
    // Recent energy lost to each hazard, so that a death can be attributed.
    float lostCold = 0, lostHeat = 0, lostSick = 0, lostPoison = 0, lostFire = 0, hurtByBite = 0;
    int8_t facing = 1;
    uint8_t dead = 0, wantTurn = 0;
    Behaviour behaviour;
    Vec2 center;  // cached after each step
    float hidden = 0;  // camouflage where it stands, cached for other animals' eyes
    float maxEnergy() const { return (35.0f + 45.0f * body.adultMass) * (0.85f + 0.6f * genome.traits.fat); }
};

struct Record {  // lineage entry; kept while it has living descendants
    uint32_t id = 0, parentA = 0, parentB = 0, species = 0, generation = 0, mutations = 0, offspring = 0;
    uint32_t childRecords = 0;
    float birth = 0, death = -1;
    uint8_t cause = 255;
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
    float armor, spike, coat, jaw, night, camouflage, plantToxin, plantTough, plantHeight, plants;
    float died[kCauses];  // cumulative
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
    uint32_t died[kCauses] = {};
    std::vector<float> terrain;
    std::vector<Plant> plants;
    std::vector<Item> items;
    std::vector<std::unique_ptr<Creature>> creatures;
    std::unordered_map<uint32_t, Record> records;
    std::vector<Species> species;
    std::vector<Sample> history;
    MutationStat mutationStats[kMutationKinds + 1];  // last slot: unmutated control
    std::vector<SeedEntry> bank;
    Event event;
    float nextEvent = 600;

    explicit World(const Config& c);
    void step(int n = 1);
    Env env() const;
    Creature* find(uint32_t id);
    Creature* spawn(const Genome& g, float x, uint32_t parentA, uint32_t parentB, uint32_t generation,
                    uint32_t mutations, float energy, float growth);
    uint64_t hash() const;
    Sample measure() const;
    static const char* behaviourName(const Creature& c);

    // Climate
    float daylight() const;                 // 0.12 (night) .. 1 (noon)
    float season() const;                   // -1 (midwinter) .. 1 (midsummer)
    float eventStrength() const;            // 0..1, ramps in and out
    float temperature(float x) const;
    float waterLevel() const;
    float camouflage(const Genome& g, float x) const;  // 0 (stands out) .. 1 (invisible)
    void comfort(const Creature& c, float& coldBelow, float& hotAbove) const;
    void startEvent(EventType type, float x);
    // The steps of one tick, public so that tests can drive them one at a time.
    void buildGrids();
    void bite(Creature& c);
    void feed(Creature& c);
    void collide();
    void updateDisease();
    void updatePlants();

    std::vector<uint8_t> save();
    bool load(const std::vector<uint8_t>& data);

private:
    std::vector<std::vector<int>> plantGrid_, itemGrid_, creatureGrid_;
    std::vector<float> binHeight_;
    std::unique_ptr<Pool> pool_;
    void buildTerrain();
    void buildPlants();
    void updateClimate();
    void updateItems();
    void senseAndAct(Creature& c, bool thinkNow);
    void interact(Creature& c);
    void reproduce(Creature& c);
    void kill(Creature& c, Cause cause);
    void refill();
    void assignSpecies(Creature& c, uint32_t parentSpecies);
    void releaseRecord(uint32_t id);
};

void pigment(const Traits& t, float& r, float& g, float& b);

}  // namespace ievo
