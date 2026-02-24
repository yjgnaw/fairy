# Model Contract (Engine ↔ Training)

This document defines the current interface between Fairy C++ inference and training pipelines.

## Input features

Current evaluator input is a single tensor of shape `[1, 832]`:

- 12 piece planes × 64 squares
- 1 side-to-move plane × 64 squares

Plane order in C++:

1. `P`
2. `N`
3. `B`
4. `R`
5. `Q`
6. `K`
7. `p`
8. `n`
9. `b`
10. `r`
11. `q`
12. `k`
13. side-to-move (`1.0` for white, `0.0` for black)

Squares are indexed `a1=0 ... h8=63`.

## Output tensors

Expected model outputs:

- Output 0: policy logits/probabilities (1D)
- Output 1: value scalar in `[-1, 1]` (optional but recommended)

## Policy vocabulary

Primary policy vocabulary is fixed-size `4672 = 64 * 73`.

- Index = `from_square * 73 + plane`
- `from_square` uses `a1=0 ... h8=63`

### Plane layout (73)

- Planes `0..55`: sliding/ray moves
  - 8 directions (`N,S,E,W,NE,NW,SE,SW`) × steps `1..7`
- Planes `56..63`: knight moves (8 offsets)
- Planes `64..72`: underpromotions
  - promotion piece in `{N,B,R}` × direction `{left, straight, right}`
- Queen promotions are represented by regular move planes.

Authoritative implementation:

- C++: `src/nn/policy_codec.cpp`
- Python mirror: `tools/train/bullet/move_index.py`

## Runtime mapping behavior

In `Evaluator::map_policy_to_legal_moves`:

1. If `policy_size == legal_moves.size()`: direct positional mapping.
2. Else if `policy_size == 4672`: explicit move-to-index mapping via policy codec.
3. Else: deterministic hash-bucket fallback.

The fallback exists for compatibility only; production training should target `4672`.

## Bullet integration scope (current)

Bullet is currently integrated as a training scaffold mainly for value-network workflows (`tools/train/bullet`).

For full policy+value ONNX training, keep this contract synchronized across:

- data generation
- policy target encoding
- export names/shapes
- evaluator input/output ordering

Recommended bridge from engine self-play logs:

- `tools/train/bullet/bridge_selfplay.py`
- schema: `tools/train/bullet/selfplay-schema.md`
