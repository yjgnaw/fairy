# Self-Play Log Schema (for `bridge_selfplay.py`)

`bridge_selfplay.py` accepts **JSONL** records with at least:

- `game_id` (string, recommended)
- `ply` (int, recommended)
- `fen` (string)
- `score_cp` (int, white-relative centipawns; optional, defaults to `0`)
- `result` (`0.0`, `0.5`, `1.0`, white-relative)

and one policy format:

1. `policy` as a mapping of UCI to value
2. `policy` as a list of `[uci, value]` pairs
3. `policy_4672` as sparse `[index, value]` pairs already in `64x73` space

## Examples

### A) UCI map policy

```json
{"game_id":"g42","ply":10,"fen":"...","score_cp":12,"result":0.5,"policy":{"e2e4":120,"d2d4":95,"g1f3":80}}
```

### B) UCI pair-list policy

```json
{"game_id":"g42","ply":11,"fen":"...","score_cp":-35,"result":0.0,"policy":[["e7e5",210],["c7c5",140]]}
```

### C) Pre-indexed sparse policy

```json
{"game_id":"g42","ply":12,"fen":"...","score_cp":18,"result":1.0,"policy_4672":[[877,0.3],[731,0.7]]}
```

## Outcome backfill workflow

If your logger writes provisional `result=0.5`, replace it after each game with:

1. Create `game_results.jsonl` entries like:

```json
{"game_id":"g42","result":1.0}
```

1. Run backfill:

`python tools/train/bullet/backfill_results.py --input data/selfplay_engine.jsonl --results data/game_results.jsonl --output data/selfplay_engine_backfilled.jsonl`

1. Feed the backfilled file into `bridge_selfplay.py`.

Or run the whole chain with:

`python tools/train/bullet/run_selfplay_pipeline.py --input data/selfplay_engine.jsonl --results data/game_results.jsonl --bullet-output data/bullet_train.txt --policy-output data/policy_train.jsonl`

## Output files

The script writes:

1. Bullet value text:
   - `<FEN> | <score_cp> | <result>`
2. Policy target JSONL:
   - `fen`
   - `score_cp`
   - `result`
   - `policy_sparse` (`[[index, normalized_prob], ...]`)
   - `policy_size` (`4672`)

## Notes

- Invalid/unsupported moves are dropped.
- Sparse policy values are re-normalized to sum to 1.0.
- Records with no usable policy mass are skipped.
- Current in-engine logger writes provisional `result=0.5` for each position. Replace with final game outcomes using `backfill_results.py` for stronger supervised signals.
