# Physics design

## Choice: 2.5D, side view

Bodies move in a vertical plane (along the world and up). Membranes have a span *out of* that
plane, and wings can beat out of it. This keeps hundreds of articulated creatures affordable and
makes contact and balance tractable. What it costs: no left/right balance, no steering in depth,
and "turning round" is an abstraction (the pose is mirrored, at an energy cost).

## Bodies

Each segment is a rigid rod between two point masses. Mass = tissue volume × density, plus
0.35 kg/m² of membrane. Point masses at the ends overstate rotational inertia compared with a
uniform rod.

## Solver

Extended position-based dynamics with 4 substeps per 1/60 s tick (small steps converge better than
many iterations). Bones are stiff distance constraints. A joint is an angular constraint toward
the brain's target, with damping, and its impulse is **clamped to the muscle's maximum torque**
(∝ thickness³ × strength). Its gradients sum to zero and are inverse-mass weighted, so muscles
cannot move the centre of mass. Each body is solved in local coordinates.

## Ground

Periodic heightfield, 240 m: plains, hills, a lake, stepped cliffs with rising air, rocky scrub.
Contact projects out along the slope normal; Coulomb friction scales with the part's grip.

## Fluids

Per segment, quasi-steady, in air (1.2 kg/m³) or water (1000 kg/m³):

- bluff drag of the limb;
- membrane: lift slope `2π·AR/(AR+2)` blending into a flat plate past stall, profile and induced
  drag, centre of pressure at the quarter chord;
- buoyancy from displaced tissue volume (density below 1 floats);
- wind that changes slowly, plus an updraft over the cliffs.

The same membrane is a wing in air and a fin in water.

## Flight

A membrane wider than twice the segment's thickness can beat: a muscle drives a stroke angle
(±1.2 rad), and a blade element at two thirds of the half-span adds the stroke's airflow. Force is
limited by muscle torque, and output by **60 W per kg of body**, shared between wings. Stroke work
is paid from energy at half the efficiency of other muscles.

Verified by tests with hand-built rigs that never enter the ecosystem:

| Rig | Result |
|---|---|
| Plate with mass forward | about 21 m forward for 5 m of height lost |
| Tuned flapper, 1.27 m span, ~5 Hz | **climbs 0.77 m/s** over 20 s |
| Same rig, wings still | −3.6 m/s |
| 150 random frantic flappers | none climbs faster than 0.5 m/s |

So powered flight is *possible*. It has **not evolved** in any run so far. It needs large span,
low mass, a tail or second segment, and a stroke correctly phased with pitch.

Not modelled: unsteady effects (leading-edge vortices, clap and fling), wing inertia reactions,
aeroelasticity, wake interaction.

## Bugs evolution (or tests) found

1. **Slope catapult.** Turning on a hillside put limbs inside the ground; the solver ejected them
   at speed. Creatures gained up to 5.8 m and it looked like flight. Fix: contact can stop inward
   motion but never create outward velocity.
2. **Precision thrust.** Float rounding far from the origin moved free-floating bodies by up to
   2.9 m in 10 s. Fix: local coordinates.
3. **Free wing power.** Stalled wing muscles still delivered full force: a rig "climbed" at
   10.6 m/s. Fix: torque and power limits scale force and stroke together.
4. **False flight in a probe.** A dive and pull-up read as climbing over a short window.

Regression tests cover 1–3. Expect more: treat any sudden new ability with suspicion.

## Missing

Creatures pass through each other (only mouths interact). No grasping or true climbing, no soft
tissue, no muscle fatigue, no temperature.
