# Quad ADSR — Design Spec

Version 1 design, co-designed with the owner on 2026-12-14 (prose
recommendations first). Build contract.

## Identity

- Module name (spoken): **Quad ADSR** (owner choice, 2026-12-14)
- Plugin slug: `QuadADSR` (no spaces)
- Brand: **Warrior Audio Labs**
- Tags: Utility, Envelope generator
- Four independent ADSR envelopes in one module, every stage of every
  envelope CV-controllable, built RackAccess-first: standard widgets
  only, specific spoken names, real-unit values, contiguous grid panel
  with tab order by creation.

## Core behaviour (owner decisions)

- **Four independent ADSRs**, each with its own Gate input and CV output
  (0–10 V). No shared gate, no mixing between envelopes.
- **Every stage CV-controllable:** each of Attack, Decay, Sustain, and
  Release on every envelope has its own CV input jack and its own
  attenuverter knob (−100…+100%, default +100%). CV sums into the stage
  in its normalised domain (log fraction for times, linear fraction for
  Sustain), clamped to the stage range. No CV patched = knob value only.
- **Exponential one-pole curves** (suite standard): each segment reaches
  ~98% of its target in its spoken time (`coeff = 1 − exp(−4/(T·sr))`).
- **Retrigger from current level:** a gate rise starts Attack from the
  envelope’s current value (click-free); gate fall in any stage moves to
  Release from the current level.
- **Loop switch per envelope:** while on and the gate is held, the
  envelope cycles Attack → Decay → Sustain → Attack… (self-running
  modulation without a gate sequencer). Off is normal one-shot ADSR.
- Times are log-mapped knobs (1 ms–10 s class, spoken in ms/s); Sustain
  is a 0–100% level (spoken percent). Outputs are fixed 0–10 V with no
  gain knob — Sustain is the level control.

## Panel (owner decisions)

- **Grid layout:** envelopes as rows, stages as columns. Each row, left
  to right: Gate jack, Loop switch, then per stage (Attack, Decay,
  Sustain, Release) a cluster of stage knob → CV jack → attenuverter
  knob, then the row’s CV Output jack at the right end.
- Wide panel (14 HP class, 630 × 380 px), standard height. Creation
  order equals panel reading order; every configured control read in
  `process()` (dead-control audit gate); SVG generated from final
  coordinates with a label above every control.
- Column headers A / D / S / R label the stage columns.

## Persistence and presets (owner decisions)

- **No factory presets.** Defaults are the module’s natural state.
- All state is panel parameters (saved by Rack in patches/presets,
  portable between machines unchanged). No module JSON beyond defaults
  is needed in v1; no absolute paths or machine-specific state exist.

## Out of scope for v1

Shared/master gate modes, envelope linking/sync between rows, inverted
envelopes, curve selection, MIDI (Rack MIDI-Map applies to knobs
natively; gate/CV are the playing interfaces), audio inputs.

## Acceptance (by ear, RackAccess)

1. Each envelope independently: Gate triggers Attack → Decay → Sustain
   (held) → Release on gate fall; output 0–10 V spoken by its effect on
   a downstream VCA/oscillator.
2. Every stage CV audibly sweeps its stage (times in log domain,
   Sustain level), attenuverter scales and inverts (negative flips
   direction), unpatched CV = knob value only.
3. Loop on: envelope cycles while gate held, stops cycling when gate
   falls (release tails out); Loop off: one-shot only.
4. Retrigger from current level: rapid gates do not chop to silence or
   click.
5. Full tab walk in grid order (per row: Gate, Loop, A knob/CV/atten,
   D…, S…, R…, Out), every name specific (envelope number + stage),
   no dead controls; panel audit clean before packaging.
