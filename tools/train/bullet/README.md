# Bullet Training Integration (Fairy)

This folder contains a practical scaffold to train evaluation networks with [Bullet](https://github.com/jw1912/bullet) while keeping policy indexing aligned with Fairy's `64x73=4672` move vocabulary.

## What this gives you

- A **Rust trainer template** (`trainer/`) built on `bullet_lib`
- A **Python move-index codec** (`move_index.py`) matching `src/nn/policy_codec.cpp`
- A **text-data conversion helper** (`prepare_bullet_text.py`) to emit Bullet text format lines:
  - `<FEN> | <score_cp> | <result>`
- A **self-play bridge** (`bridge_selfplay.py`) that emits:
  - Bullet value text
  - policy sparse targets indexed in `4672` space
- A **result backfiller** (`backfill_results.py`) to replace provisional per-position outcomes with final game results

## Important note

Bullet is strongest/easiest for NNUE/value training workflows. Your engine currently consumes ONNX policy+value. So the practical near-term path is:

1. Use Bullet to train strong **value** targets / labels and data hygiene flow
2. Train/export policy+value ONNX in your policy pipeline using the same move index codec
3. Optionally later add direct Bullet-format inference in-engine

## Quick start (Windows)

### 1) Install Rust

Use rustup (official):

- [Rustup installer](https://www.rust-lang.org/tools/install)

### 2) Build helper utilities (optional but recommended)

In a checkout of Bullet:

- `cargo build -r --package bullet-utils`

### 3) Prepare training text

From this repo:

- `python tools/train/bullet/prepare_bullet_text.py --input data/raw_samples.jsonl --output data/bullet_train.txt`

### 3a) Backfill final game outcomes (recommended)

- `python tools/train/bullet/backfill_results.py --input data/selfplay_engine.jsonl --results data/game_results.jsonl --output data/selfplay_engine_backfilled.jsonl`

### 3b) Bridge engine self-play logs

- Schema: `tools/train/bullet/selfplay-schema.md`
- Stats schema: `tools/train/bullet/stats-schema.md`
- JSON Schema file: `tools/train/bullet/stats-schema.json`
- Convert in one pass:
  - `python tools/train/bullet/bridge_selfplay.py --input data/selfplay.jsonl --bullet-output data/bullet_train.txt --policy-output data/policy_train.jsonl`

### 3c) One-command pipeline (recommended)

- `python tools/train/bullet/run_selfplay_pipeline.py --input data/selfplay_engine.jsonl --results data/game_results.jsonl --bullet-output data/bullet_train.txt --policy-output data/policy_train.jsonl`
- Dry-run validation (no files written):
  - `python tools/train/bullet/run_selfplay_pipeline.py --input data/selfplay_engine.jsonl --results data/game_results.jsonl --bullet-output data/bullet_train.txt --policy-output data/policy_train.jsonl --dry-run`
- Emit machine-readable stats JSON (for CI/dashboards):
  - `python tools/train/bullet/run_selfplay_pipeline.py --input data/selfplay_engine.jsonl --results data/game_results.jsonl --bullet-output data/bullet_train.txt --policy-output data/policy_train.jsonl --stats-json data/pipeline_stats.json`

Validate emitted stats in CI (no external deps):

- `python tools/train/bullet/validate_stats_json.py --input data/pipeline_stats.json`

All steps print per-reason counters (e.g. invalid JSON, missing outcomes, low policy mass) to help diagnose data quality quickly.

### 4) Run the trainer template

From `tools/train/bullet/trainer`:

- CPU backend:
  - `cargo run -r --features cpu --no-default-features`
- CUDA backend (if set up):
  - `cargo run -r`

## Data expectations

The conversion helper expects JSONL with fields:

- `fen` (string)
- `score_cp` (int centipawns, white-relative)
- `result` (float in `{1.0, 0.5, 0.0}` white-relative)

Example line:

`{"fen":"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1","score_cp":23,"result":0.5}`

For self-play with policy targets, see `selfplay-schema.md`.

## Policy vocabulary alignment

Use `move_index.py` for training-side move indexing:

- Vocabulary size: `4672`
- Index formula: `from_square * 73 + plane`
- Same semantics as C++ codec (including underpromotions)

This keeps policy targets aligned with C++ inference mapping in `Evaluator::map_policy_to_legal_moves`.
