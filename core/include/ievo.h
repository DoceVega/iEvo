/* C interface to the iEvo simulation core. The app talks to the core only through this. */
#ifndef IEVO_H
#define IEVO_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct IEvoWorld IEvoWorld;

typedef struct {
    uint64_t seed;
    int32_t founders, maxPopulation, minPopulation, threads;
    float mutationRate, foodDensity, wind, disasters, predation, climate;
    int32_t lifetimeLearning, sexual, seedBank, juvenileGrace, disease;
} IEvoConfig;

/* One limb segment. ra is the radius at the near (joint) end, rb at the far end. */
typedef struct {
    float ax, ay, bx, by, ra, rb, span, flap, armor, spike, coat, grip;
    uint32_t creature, flags; /* flags: 1 = head segment (a is the mouth), 2 = leaf (limb tip) */
} IEvoSegment;

/* Appearance of one creature; its segments are segments[first .. first+count). */
typedef struct {
    uint32_t id, species, first, count, sick, facing;
    float x, y, hue, saturation, value, pattern, diet, jaw, eye, night, display, fat, health, energy, growth, age;
} IEvoLook;

typedef struct { float x, ground, top, energy, tough, toxin, hue; uint32_t submerged; } IEvoPlant;
typedef struct { float x, y; uint32_t type; } IEvoFood; /* 0 meat, 1 airborne spore */

typedef struct {
    float daylight, dayPhase, season, water, eventStrength, eventX, eventRadius;
    uint32_t event; /* 0 none, 1 cold snap, 2 heatwave, 3 drought, 4 flood, 5 wildfire */
} IEvoClimate;

typedef struct { float from, to, temperature; uint32_t biome; } IEvoRegion;
typedef struct { uint32_t id; float x, y, size; uint32_t species; } IEvoBrief;

typedef struct {
    float time;
    uint32_t population, species, births, deaths, reseeds, randomFounders, crossovers, maxGeneration;
    float windX;
    uint32_t plants;
    uint32_t died[8]; /* starved, eaten, cold, heat, disease, poison, old age, disaster */
} IEvoStatus;

typedef struct {
    uint32_t id, parentA, parentB, species, generation, offspring, mutations, segments, alive;
    float age, birth, death, energy, maxEnergy, mass, membrane, eyeRange, diet, frequency, mutability;
    float speed, airFraction, waterFraction, longestAir, airClimb, learnedChange;
    float jaw, gut, resist, immunity, fat, night, smell, display, choosy;
    float armor, spike, coat, health, coldBelow, hotAbove, temperature, camouflage;
    uint32_t sick, cause; /* cause of death as in IEvoStatus.died, 255 while alive or unknown */
    char behaviour[48];
} IEvoCreatureInfo;

typedef struct { uint32_t id, kind; float bias, activation; } IEvoNode; /* kind: 0 input 1 output 2 hidden */
typedef struct { uint32_t from, to; float inherited, learned; } IEvoLink;
typedef struct { uint32_t id, parent, living, total; float birth, extinct, hue; } IEvoSpecies;
typedef struct {
    float time, population, species, segments, mass, membrane, diet, airborne, aquatic, speed;
    float generation, births, deaths, bodyPlans;
    float armor, spike, coat, jaw, night, camouflage, plantToxin, plantTough, plantHeight, plants;
    float died[8];
} IEvoSample;

IEvoConfig ievo_default_config(void);
IEvoWorld* ievo_create(const IEvoConfig* config);
void ievo_destroy(IEvoWorld* w);
void ievo_step(IEvoWorld* w, int32_t ticks); /* one tick is 1/60 s */

float ievo_world_width(void);
void ievo_status(const IEvoWorld* w, IEvoStatus* out);
int32_t ievo_terrain(const IEvoWorld* w, float* out, int32_t capacity);
int32_t ievo_segments(const IEvoWorld* w, IEvoSegment* out, int32_t capacity);
int32_t ievo_food(const IEvoWorld* w, IEvoFood* out, int32_t capacity);
int32_t ievo_looks(const IEvoWorld* w, IEvoLook* out, int32_t capacity);
int32_t ievo_plants(const IEvoWorld* w, IEvoPlant* out, int32_t capacity);
void ievo_climate(const IEvoWorld* w, IEvoClimate* out);
int32_t ievo_regions(IEvoRegion* out, int32_t capacity);
float ievo_temperature(const IEvoWorld* w, float x);
/* The player shapes the environment, never the species. */
void ievo_start_event(IEvoWorld* w, uint32_t type, float x);
int32_t ievo_creatures(const IEvoWorld* w, IEvoBrief* out, int32_t capacity);

/* Works for living creatures and for recorded ancestors. Returns 0 if unknown. */
int32_t ievo_creature_info(const IEvoWorld* w, uint32_t id, IEvoCreatureInfo* out);
int32_t ievo_ancestors(const IEvoWorld* w, uint32_t id, uint32_t* out, int32_t capacity);
int32_t ievo_body_preview(const IEvoWorld* w, uint32_t id, IEvoSegment* out, int32_t capacity, IEvoLook* look);
int32_t ievo_genome_text(const IEvoWorld* w, uint32_t id, char* out, int32_t capacity);
int32_t ievo_brain(const IEvoWorld* w, uint32_t id, int32_t segment, IEvoNode* nodes, int32_t nodeCapacity,
                   IEvoLink* links, int32_t linkCapacity, int32_t* linkCount);

int32_t ievo_species(const IEvoWorld* w, IEvoSpecies* out, int32_t capacity);
int32_t ievo_history(const IEvoWorld* w, IEvoSample* out, int32_t capacity);
/* out[2*i] = deaths, out[2*i+1] = mean offspring, for 9 mutation kinds then unmutated clones. */
void ievo_mutation_stats(const IEvoWorld* w, float out[20]);

/* Pass out = NULL to get the required size. */
int64_t ievo_save(IEvoWorld* w, uint8_t* out, int64_t capacity);
int32_t ievo_load(IEvoWorld* w, const uint8_t* data, int64_t size);
int64_t ievo_export_genome(const IEvoWorld* w, uint32_t id, uint8_t* out, int64_t capacity);
uint32_t ievo_import_genome(IEvoWorld* w, const uint8_t* data, int64_t size, float x);
uint64_t ievo_hash(const IEvoWorld* w);

#ifdef __cplusplus
}
#endif
#endif
