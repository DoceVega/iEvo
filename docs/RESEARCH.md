# Research

What was looked at before and during design, what it implies, and what stays open.

**How to read the references.** Items marked † were checked through web search during this
project, mostly as abstracts or excerpts rather than full readings. The others are cited from
background knowledge and were not re-read.

## Evolving bodies and brains together

- **Sims, *Evolving Virtual Creatures* (1994)†** and *Evolving 3D Morphology and Behavior by
  Competition* (1994)†. A directed graph is the genotype; developing it yields a tree of parts
  with embedded neural circuitry, and reusing graph nodes gives repeated limbs cheaply. This is
  the closest ancestor of iEvo's body encoding. Its limits: a fixed task per run and an explicit
  fitness function, so it optimises rather than lives.
- **Cheney, Bongard, SunSpiral & Lipson, *Scalable co-optimization of morphology and control*
  (2018)†.** Body and controller co-adapt, so a mutated body breaks its controller and body search
  stalls. Their remedy, *morphological innovation protection*, temporarily lowers selection
  pressure on newly changed bodies. iEvo adapts this to an ecology: newborns with a changed
  topology pay 60 % running costs for 30 s.
- **Mertan & Cheney, *Investigating Premature Convergence*†.** Confirms the fragile co-adaptation
  problem and shows good bodies exist that co-optimisation fails to reach.
- **Lehman & Stanley, *Evolving a diversity of virtual creatures through novelty search and local
  competition* (2011)†.** Global competition converges; competing only with similar bodies keeps
  more functional variety. In an ecology, "local competition" arises from space and food type.

## Controllers that survive body changes

A fixed-size network cannot drive a body whose joint count changes. The literature on
*universal morphology control* shares one small network across every limb: NerveNet (Wang et al.
2018) and Shared Modular Policies (Huang et al. 2020) pass messages along the body graph; later
work uses attention or graph transformers (GCNT†, BodyGen†, both 2025). Those train with deep
reinforcement learning on large budgets, which is not practical for hundreds of independent
brains on a phone. The *structural* idea carries over to neuroevolution: evolve one small
recurrent network per individual and instantiate it once per segment.

## Neuroevolution

- **NEAT** (Stanley & Miikkulainen 2002): topology grows from minimal; historical markings align
  genes for crossover; speciation protects innovation. iEvo uses the markings, derived from a
  hash of the structure so that no global counter is needed.
- **CPPN / HyperNEAT / ES-HyperNEAT** (Stanley, D'Ambrosio, Gauci, Risi): excellent for large
  networks with geometric regularity. Not used here: the modular network is tiny, and the
  indirection costs more than it returns at this size. A CPPN remains a candidate for generating
  per-segment parameters.

## Diversity and open-endedness

- **Novelty search** (Lehman & Stanley 2011) and **MAP-Elites** (Mouret & Clune 2015†) are
  powerful *optimisers* with external archives. Running them as the main loop would replace
  natural selection with a curator. iEvo only borrows the niche idea for its extinction guard:
  one past breeder is banked per (size, membrane, habitat) cell.
- **Minimal criterion coevolution** (Brant & Stanley 2017) and **POET** (Wang et al. 2019;
  co-optimisation study†) suggest that "survive and reproduce" plus changing environments can
  sustain exploration better than a fixed objective.
- **MODES toolbox** (Dolson et al.)† offers measurable hallmarks of open-ended evolution: change,
  novelty, complexity and ecological potential. No system is generally accepted as fully
  open-ended, and iEvo does not claim to be. Implementing MODES is on the roadmap.

## Existing artificial life systems

| System | Takeaway |
|---|---|
| Framsticks† | Evolving 3D bodies and brains for decades; mostly user-defined fitness |
| The Bibites† | A living ecology with NEAT-like brains and lineage trees; essentially fixed body plan |
| Polyworld† (Yaeger) | Ecology with evolved neural wiring and learning; simple bodies |
| Evolution Gym† | Soft-body co-design benchmark, task-based |
| JaxLife† (2024) | Open-ended agents at GPU scale; no morphology focus |

The gap iEvo aims at: **open ecology and evolving articulated morphology together, on a phone.**

## Flight

Shim & Kim† evolved wing shapes and controllers for physically simulated 3D flyers, and later
flapping ornithopters with sensory reflexes. Those optimise flight directly. Gradual evolution of
flight under ecological selection is much harder, because every intermediate has to pay its way.

## Conclusions that shaped the design

1. Encode growth rules, not finished bodies.
2. Put one evolved neural module in every segment.
3. Let survival and reproduction be the only fitness.
4. Use space, several food types and terrain for diversity; measure species instead of imposing them.
5. Treat the physics as an adversary's target: evolution will find every bug. (It did; see
   PHYSICS_DESIGN.md.)

## Still hard

- Open-endedness that does not plateau.
- Evolving flight from walkers under ecological pressure.
- Body change without losing coordination.
- Showing that an adaptation is adaptive rather than drift (needs replicate runs and controls).

## Links

- https://faculty.cc.gatech.edu/~turk/bio_sim/articles/evolve_flying_creatures.pdf
- https://course.khoury.northeastern.edu/cs5100f12/resources/reading/sims_creatures.pdf
- https://arxiv.org/abs/1706.06133
- https://groups.csail.mit.edu/EVO-DesignOpt/gecco2011Proceedings/proceedings/p211.pdf
- https://arxiv.org/abs/1504.04909
- https://peerj.com/preprints/27249
- https://arxiv.org/pdf/2503.00533
- https://arxiv.org/pdf/2505.15211
- https://arxiv.org/pdf/2104.03062
- https://github.com/EvolutionGym/evogym
