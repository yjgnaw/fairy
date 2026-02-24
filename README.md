# Fairy Engine

A minimal, unique C++20 chess engine skeleton targeting MCTS + NN evaluation.

## Current state

- UCI shell implemented (`uci`, `isready`, `ucinewgame`, `position`, `go`, `stop`, `quit`)
- Board, PUCT-style MCTS baseline, and evaluator modules wired together
- Real legal move generation via external `chess-library` (fetched by CMake)
- ONNX Runtime evaluator path (optional build flag) with deterministic fallback
- Explicit move-index policy codec (`64 x 73 = 4672`) for legal-move remapping
- Basic `go` handling (`movetime`, `wtime`/`btime`, `winc`/`binc`, `nodes`, `depth`)
- Basic profile-based time control (`movetime`, `wtime`/`btime`, `winc`/`binc`, `movestogo`, `TimeProfile`)
- CMake build with smoke + perft + evaluator + policy-codec tests

## Build (Windows, MSVC)

1. Configure:
   - `cmake -S . -B build`
2. Build:
   - `cmake --build build --config Release`

### Build with ONNX Runtime (optional)

- Install ONNX Runtime C++ package in your toolchain (for example via vcpkg).
- Configure with ONNX enabled:
  - `cmake -S . -B build-onnx -DFAIRY_ENABLE_ONNXRUNTIME=ON`
- Build:
  - `cmake --build build-onnx --config Release`

## Run

- Engine executable:
  - `build/fairy_engine.exe` (single-config generators)
- Tests:
  - `ctest --test-dir build --output-on-failure`

## Training resources

- Model/inference contract: `docs/model-contract.md`
- Bullet scaffold: `tools/train/bullet/README.md`
- Self-play schema: `tools/train/bullet/selfplay-schema.md`

## Benchmarking / Elo tracking

Use the evaluation harness scripts in `tools/eval`:

- `tools/eval/run_cutechess_match.py`
  - Runs a cutechess UCI match and writes:
    - PGN (`data/eval/match_*.pgn`)
    - raw log (`data/eval/match_*.log`)
    - Elo history row (`data/eval/elo_history.jsonl`)
  - If `cutechess-cli` is not on PATH, pass `--cutechess-cli <path-to-exe>`.
- `tools/eval/summarize_elo_history.py`
  - Prints latest Elo + confidence interval + recent run table.

Example flow:

- Run a match:
  - `python tools/eval/run_cutechess_match.py --engine-a build/fairy_engine.exe --engine-b build/fairy_engine.exe --name-a candidate --name-b baseline --games 100 --tc 40/8+0.08`
- Summarize history:
  - `python tools/eval/summarize_elo_history.py --history data/eval/elo_history.jsonl`

### UCI model loading

Use UCI option to load a model file at runtime:

- `setoption name ModelPath value path/to/model.onnx`

### UCI self-play logging

- Enable/disable logging:
  - `setoption name SelfplayLogEnabled value true`
- Set output JSONL path:
  - `setoption name SelfplayLogPath value data/selfplay.jsonl`

Logged records are bridge-ready for `tools/train/bullet/bridge_selfplay.py`, and policy targets are populated from root visit distribution when available.

Self-play exploration options:

- `setoption name SelfplayMode value true` (enables logging + exploration defaults)
- `setoption name SelfplayRootNoise value true`
- `setoption name SelfplayDirichletAlpha value 0.3`
- `setoption name SelfplayDirichletEpsilon value 0.25`
- `setoption name SelfplayTemperature value 1.0`
- `setoption name SelfplayTemperaturePlies value 20`
- `setoption name SelfplaySeed value 123`

Transposition-table capacity options:

- `setoption name TTMaxEvalEntries value 500000`
- `setoption name TTMaxNodeEntries value 500000`
- `setoption name ClearTT` (manual TT clear)

TT is also cleared automatically on `ucinewgame`.

### UCI time-control profile

Set time-management profile:

- `setoption name TimeProfile value auto`
- `setoption name TimeProfile value bullet`
- `setoption name TimeProfile value blitz`
- `setoption name TimeProfile value rapid`
- `setoption name TimeProfile value classical`

Clock-based `go` commands now include profile metadata in limits info lines:

- `time_profile=<configured>`
- `applied_time_profile=<resolved profile>`
- `movestogo=<parsed value or -1>`

### Model I/O contract (current)

- Input tensor (single input): shape `[1, 832]`
  - 12 piece planes × 64 + 1 side-to-move plane × 64
- Output tensor 0: policy logits/probabilities (1D)
- Output tensor 1 (optional): scalar value in `[-1, 1]`

Policy mapping to legal moves:

- If `policy_size == legal_moves.size()`: direct index mapping.
- If `policy_size == 4672`: explicit move-to-index mapping (`from_square * 73 + move_plane`).
- Otherwise: deterministic FNV-1a hash bucket fallback mapping.

## Next implementation steps

1. Add transposition table + virtual loss for stronger/parallel search
2. Add deeper UCI integration tests (`position fen ... moves ...`, `go movetime`)
3. Add training/export pipeline for policy+value model
4. Add shared train-time encoder matching the `64x73` move policy codec
