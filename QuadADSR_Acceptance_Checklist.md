# Quad ADSR Acceptance Checklist (owner ear tests, VoiceOver + Rack)

Restart Rack after install. All tests with a fresh module unless noted.

## Basic envelopes

- [ ] Each envelope independently: Gate rise → Attack → Decay → Sustain
      (held while gate high) → Release on gate fall; output sweeps a
      downstream VCA/oscillator 0–10 V as expected.
- [ ] Stage knobs speak real times (ms/s, log) and Sustain percent;
      defaults: A 10 ms, D 200 ms, S 70%, R 300 ms.
- [ ] Rapid re-gating retriggers from current level without clicks or
      silence chops; gate fall mid-attack releases from current level.

## Stage CV control

- [ ] Each stage CV audibly sweeps its stage: Attack CV changes rise
      time only, Decay CV its fall-to-sustain, Sustain CV its held
      level, Release CV its tail — per envelope, all four rows.
- [ ] Attenuators scale (0% = CV ignored) and invert (−100% = CV sweeps
      backwards); unpatched CV jacks leave knob behaviour untouched.
- [ ] Time CVs clamp at the 1 ms / 10 s extremes beyond ±5 V input.

## Loop

- [ ] Loop on + gate held: envelope cycles continuously; gate fall
      releases normally. Loop off: one-shot only.

## Independence and tab order

- [ ] All four envelopes run truly independently (four gates, four
      outputs, interleaved patterns do not interfere).
- [ ] Full tab walk in grid order (per row: Gate, Loop, A knob/CV/atten,
      D, S, R, Out), every name specific (“Envelope 2 Attack CV
      Amount” etc.), no dead controls, panel audit clean.
