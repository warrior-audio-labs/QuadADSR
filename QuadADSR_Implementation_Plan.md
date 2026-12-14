# Quad ADSR — Implementation Plan

Build plan for `QuadADSR_Design_Spec.md` + `QuadADSR_Control_Spec.md`
(frozen 2026-12-14). Single-file C++ module, suite scaffold pattern.
Build only on owner go-ahead; compile per phase; sweeps, packaging,
hash-verified install, GitHub publish, and owner ear tests at the end.

## Phase 1 — Scaffold and frozen enums

- Folder `Quad ADSR/` with `src/`, `res/`, suite Makefile,
  `plugin.json` (Warrior Audio Labs, slug `QuadADSR`, version 2.0.0 per
  ABI-major gate, Utility/Envelope generator tags), `plugin.hpp/cpp`
  registering `modelQuadADSR`.
- Param/Input/Output enums frozen per Control Spec (36 params in four
  identical 9-param blocks; 20 inputs; 4 outputs; no lights).
- Every configured control read in `process()` (dead-control gate).

## Phase 2 — Envelope engine

- Per-envelope state machine (Attack/Decay/Sustain/Release) with the
  frozen coefficient `1 − exp(−4/(T·sr))`, retrigger-from-current,
  gate-fall-to-Release from any stage, Loop cycling at Sustain while
  gate held.
- Stage CV maths per Control Spec (log-domain times, linear Sustain,
  attenuator-scaled, clamped); sanitised inputs/outputs throughout.

## Phase 3 — Panel, artwork, audit

- Panel 630 × 380 px per Control Spec coordinates; SVG generated from
  final coordinates (mm units, Distortion pattern) with a label above
  every widget plus A/D/S/R column headers and envelope row numbers.
- Scripted audit gate: bounds/duplicates/overlaps (knobs r14,
  switches/jacks r11), monotonic creation order, label correspondence,
  dead-control scan (every ID referenced outside enum/config/widget).
  Any hit blocks packaging.

## Phase 4 — Verification and packaging

- Clean build; Rack Scanner source mode (expect no findings on new
  controls; dead-space suggestions only if any).
- Standalone logic spot-checks (python replicas): segment timing
  (0.865 at T/2, 0.982 at T), CV contribution edges (clamp at ±5 V,
  attenuator −100% inversion, unpatched = knob only), loop cycling
  state trace, retrigger-from-current trace.
- Completion sweeps per suite AGENTS.md (incl. manifest ABI-major gate);
  plain-named test package `QuadADSR-mac-arm64.vcvplugin` to test
  builds, clean-install SHA-256 verified; GitHub release + Battlestation
  refresh when the owner supplies the description text.
