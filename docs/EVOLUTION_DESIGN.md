# Evolution design

## Version 2

This section replaces anything below that contradicts it.

- World: 480 m, seven regions with their own temperature and plants; day (240 s), year (1440 s),
  water level, and disasters (cold snap, heatwave, drought, flood, wildfire).
- Genome: armor, spike and coat organs per part gene (with mass), and 18 traits, each with a
  running cost. Plants have genes too and compete and seed.
- Selection pressures: hunger, predators, temperature, disease, poison, age, disasters.
  Camouflage depends on the region; mate choice can favour display.
- Guards: 220 founders, cap 400, floor 30.
- Saves from version 1 cannot be loaded.

### Measured (5 seeds, 60 simulated minutes, predation on and off)

| Seed | Spikes on | Spikes off | Armor on | Armor off |
|---|---|---|---|---|
| 1 | 0.104 | 0.097 | 0.097 | 0.081 |
| 2 | 0.195 | 0.047 | 0.149 | 0.084 |
| 3 | 0.118 | 0.057 | 0.046 | 0.113 |
| 4 | 0.033 | 0.057 | 0.139 | 0.068 |
| 5 | 0.115 | 0.054 | 0.041 | 0.086 |

With predation on, predators caused 18-28 % of deaths. Mean spike level was higher with predation
(0.11 against 0.06) but not in every seed. Armor shows no clear effect. In the one end-of-run
region summary checked, the snowfields were empty. Flight has not evolved.

## Genome

**Body graph** (a developmental encoding). Up to 10 *part genes* (length, thickness, membrane
span, tissue density, grip, eye range, muscle strength, joint range, two identity tags, hue, max
repeats) and up to 18 *growth rules* (from part, to part, near or far end, angle, scale, rhythm
phase). Development walks the graph breadth-first from the root, up to 14 segments. The head is
the near end of the root segment. One rule reused along a chain makes a segmented body; one part
reached twice makes matching limbs.

**Neural module.** 26 inputs, 6 outputs, up to 24 hidden neurons, up to 120 connections, each with
a weight and a plasticity coefficient.

**Traits.** Diet (plant to meat), investment per child, breeding threshold, rhythm frequency,
mutability.

## One brain per segment

Every segment runs its own copy of the module with its own activations. Copies differ through
what they sense (joint angle, contact, depth, fore/aft position, identity tags, phase) and talk
through one scalar to the parent and one to the limbs. A newly evolved limb is wired on arrival,
and selection can then specialise the shared network through those identity inputs.

Inputs: bias, rhythm (sin, cos), joint angle and speed, contact, tilt, airflow, submerged, nearest
plant food, nearest meat or prey, nearest threat, energy, height, vertical speed, depth, tags,
fore/aft, two messages, slope, wing angle. Outputs: muscle target, two messages, turn, learning
signal, wing stroke.

## Variation

| Operator | Effect |
|---|---|
| Parameter perturbation | Proportions, membrane, density, strength, senses |
| Part duplication and divergence | A new kind of appendage |
| New growth rule | An extra or repeated limb, segmentation |
| Rule removal | Limb loss |
| Add connection / split connection | NEAT-style complexification |
| Weight, bias, plasticity changes | Behaviour tuning |
| Trait changes | Life history, diet, mutability itself |

**Crossover** starts from the first parent's genome and swaps in matching genes (by id) from the
mate at random. Only genetically compatible neighbours mate, which gives reproductive isolation.

## Lifetime learning (inherited vs acquired)

Connections with non-zero plasticity change by `Δw ∝ plasticity × signal × pre × post`, where
`signal` is produced by the network itself. Learned weights live in the individual, per segment,
and decay toward the inherited value. **Children inherit only the genome**, so any evolutionary
effect of learning is Baldwinian. The inspector shows how far weights have drifted.

*Evidence so far:* none that it helps. Three seeds with and three matched seeds without, one
simulated hour each, gave no consistent difference; outcomes were dominated by which niche the
population took. Testing it properly needs many more replicates.

## Selection

There is no fitness function. Energy comes from food or prey and goes into tissue (mass^0.75),
nerves, eyes, membrane, muscle and growth. Above its breeding threshold a creature reproduces.
It dies of starvation, predation or age (260–420 s).

Niches: low plants, taller stalks, elevated fruit, algae under water, drifting spores, carrion and
other creatures. Diet trades plant efficiency against meat efficiency.

## Speciation

Genetic distance combines unmatched parts and rules, shape differences, unmatched connections,
weight differences and diet. A child beyond the threshold from its parent's species and every
living species founds a new one. Species are a **measurement** and a mating barrier; they give no
fitness bonus (unlike NEAT's fitness sharing).

## Guards that are not natural selection

Stated plainly so results can be judged:

- **Founders** are random genomes. Rhythm inputs are given a connection so that they twitch.
- **Extinction guard:** below 40 creatures, new ones are added, usually mutants from a bank of past
  breeders (one per niche), sometimes random. The counts are saved in the world (`reseeds`,
  `randomFounders`). A world that relies on this is not self-sustaining.
- **Population cap** (160 by default): at the cap, births are refused. This affects selection.
- **Juvenile grace** for changed bodies (can be switched off).

## Deliberately not used

Explicit fitness, novelty search as the selector, a full MAP-Elites loop, HyperNEAT, and gradient
RL per creature. Reasons are in RESEARCH.md.

## First results

Four seeds, 90 simulated minutes, default settings (current physics):

| Seed | Alive | Segments | Diet (meat) | In water | Mean speed m/s | Most common behaviour |
|---|---|---|---|---|---|---|
| 1 | 160 | 5.1 | 0.02 | 0 % | 0.55 | hopping (105 of 160) |
| 2 | 51 | 2.8 | 0.68 | 60 % | 0.33 | swimming (27 of 51) |
| 3 | 93 | 3.1 | 0.03 | 19 % | 0.25 | stationary (35 of 93) |
| 4 | 160 | 2.9 | 0.10 | 0 % | 0.50 | hopping (59), walking (52) |

Different seeds reach different ways of life. No run produced gliding lineages or powered flight,
and membranes stay small. Behaviour labels are thresholds on measurements, not creature types.

Reproduce with `ievo_run --seed N --minutes 90 --every 2700`.
