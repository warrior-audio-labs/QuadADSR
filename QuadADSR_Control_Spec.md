# Quad ADSR Control Spec (frozen build contract)

Frozen 2026-12-14. Implements `QuadADSR_Design_Spec.md`. Manifest
version must meet the VCV Rack ABI major requirement (currently major 2;
use 2.0.0) — suite AGENTS.md packaging gate.

## Frozen parameter IDs (creation = panel order, per envelope row)

Per envelope e ∈ {1..4}, in this order (9 params × 4 = 36):

| # in block | ID pattern | Widget | Name (spoken) | Range / encoding | Default |
|---|---|---|---|---|---|
| 0 | ENV{e}_LOOP_PARAM | CKSS | "Envelope {e} Loop" {Off, On} | 0–1 | 0 (Off) |
| 1 | ENV{e}_A_PARAM | RoundBlackKnob (log quantity) | "Envelope {e} Attack" | log 1 ms–10 s (0–1 fraction) | 10 ms |
| 2 | ENV{e}_A_ATTEN_PARAM | RoundBlackKnob | "Envelope {e} Attack CV Amount" | −100…+100% (−1…1) | +100% |
| 3 | ENV{e}_D_PARAM | RoundBlackKnob (log) | "Envelope {e} Decay" | log 1 ms–10 s | 200 ms |
| 4 | ENV{e}_D_ATTEN_PARAM | RoundBlackKnob | "Envelope {e} Decay CV Amount" | −100…+100% | +100% |
| 5 | ENV{e}_S_PARAM | RoundBlackKnob | "Envelope {e} Sustain" | 0–100% | 70% |
| 6 | ENV{e}_S_ATTEN_PARAM | RoundBlackKnob | "Envelope {e} Sustain CV Amount" | −100…+100% | +100% |
| 7 | ENV{e}_R_PARAM | RoundBlackKnob (log) | "Envelope {e} Release" | log 1 ms–10 s | 300 ms |
| 8 | ENV{e}_R_ATTEN_PARAM | RoundBlackKnob | "Envelope {e} Release CV Amount" | −100…+100% | +100% |

PARAMS_LEN = 36. (Enum identifiers spelled ENV1_LOOP_PARAM …
ENV4_R_ATTEN_PARAM in code.)

## Frozen input/output IDs (creation = panel order)

Per envelope e, in this order (5 inputs × 4 = 20):

| ID | Name | Behaviour |
|---|---|---|
| ENV{e}_GATE_INPUT | "Envelope {e} Gate Input" | rising edge triggers; held = sustain phase |
| ENV{e}_A_CV_INPUT | "Envelope {e} Attack CV Input" | time CV in log domain |
| ENV{e}_D_CV_INPUT | "Envelope {e} Decay CV Input" | time CV in log domain |
| ENV{e}_S_CV_INPUT | "Envelope {e} Sustain CV Input" | level CV, linear fraction |
| ENV{e}_R_CV_INPUT | "Envelope {e} Release CV Input" | time CV in log domain |

Outputs per envelope: ENV{e}_OUTPUT "Envelope {e} Output" (0–10 V).
INPUTS_LEN = 20, OUTPUTS_LEN = 4, LIGHTS_LEN = 0.

## Stage CV mathematics (exact)

- Let `attn` ∈ [−1, 1] be the attenuator param, `cv` the sanitised jack
  voltage clamped to [−5, 5]. Contribution = `attn * cv / 5`.
- Times (A/D/R): effective log fraction = clamp01(knobFraction +
  contribution); seconds = 0.001 × (10000)^fraction (1 ms–10 s).
- Sustain: effective level = clamp01(knobFraction + contribution).
- Unpatched CV contributes 0 regardless of attenuator position.

## Envelope engine rules (exact)

- Segment coefficient per sample: `c = 1 − exp(−4 / (T·sr))` for stage
  time T (seconds, effective value above).
- Stages: Attack toward 1.0 → Decay toward Sustain → Sustain hold →
  (gate fall) Release toward 0.
- Gate rise in any stage: enter Attack from current level.
- Loop on + gate held: on reaching Sustain stage completion, re-enter
  Attack (from current level). Gate fall always enters Release.
- Level clamped [0, 1], sanitised each sample; output = level × 10 V.

## Panel coordinates (px, panel 630 × 380; SVG 213.4 mm × 128.5 mm)

Rows (envelopes 1–4) at y = 70, 152, 234, 316. Per row, left to right:

| Element | x |
|---|---|
| Gate jack | 30 |
| Loop switch | 65 |
| Attack cluster centre | 140 |
| Decay cluster centre | 260 |
| Sustain cluster centre | 380 |
| Release cluster centre | 500 |
| Output jack | 600 |

Within each stage cluster: knob at (cx−30, y), CV jack at (cx, y),
attenuverter at (cx+30, y). Column headers "A", "D", "S", "R" above the
four cluster centres at y ≈ 30. Creation order per row: Gate jack,
Loop, [Attack knob, Attack CV jack, Attack attenuator], [Decay …],
[Sustain …], [Release …], Output. Screws at box corners.

## Manifest

slug `QuadADSR`, name `Quad ADSR`, version `2.0.0`, brand/author
Warrior Audio Labs, licence GPL-3.0-or-later, one module slug
`QuadADSR`, tags ["Utility", "Envelope generator"].
