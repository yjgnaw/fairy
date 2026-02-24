from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any, Dict, Iterable, List, Optional, Tuple

from move_index import POLICY_SIZE, move_to_index


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Convert self-play JSONL to Bullet value text and policy-index targets."
        )
    )
    parser.add_argument("--input", required=True, help="Input self-play JSONL path")
    parser.add_argument(
        "--bullet-output",
        required=True,
        help="Output Bullet text file (<FEN> | <score_cp> | <result>)",
    )
    parser.add_argument(
        "--policy-output",
        required=True,
        help="Output policy targets JSONL (sparse indices aligned to 4672 codec)",
    )
    parser.add_argument(
        "--min-policy-sum",
        type=float,
        default=1e-9,
        help="Minimum policy mass required after filtering invalid moves",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Compute and print stats without writing outputs",
    )
    parser.add_argument(
        "--stats-json",
        help="Optional path to write machine-readable stats JSON",
    )
    return parser.parse_args()


def _safe_float(x: Any) -> Optional[float]:
    try:
        return float(x)
    except (TypeError, ValueError):
        return None


def _safe_int(x: Any) -> Optional[int]:
    try:
        return int(x)
    except (TypeError, ValueError):
        return None


def _normalize_sparse(pairs: Iterable[Tuple[int, float]]) -> List[Tuple[int, float]]:
    acc: Dict[int, float] = {}
    for idx, val in pairs:
        if idx < 0 or idx >= POLICY_SIZE:
            continue
        if val <= 0.0:
            continue
        acc[idx] = acc.get(idx, 0.0) + val

    total = sum(acc.values())
    if total <= 0.0:
        return []

    out = [(k, v / total) for k, v in sorted(acc.items())]
    return out


def _extract_policy_pairs(obj: Dict[str, Any]) -> List[Tuple[int, float]]:
    """
    Accepted policy formats in each JSONL record:

    1) "policy": {"e2e4": 0.3, "d2d4": 0.2, ...}
    2) "policy": [["e2e4", 123], ["d2d4", 98], ...]   # visits or probs
    3) "policy_4672": [[index, value], ...]              # already indexed sparse
    """

    if "policy_4672" in obj:
        indexed = obj["policy_4672"]
        if isinstance(indexed, list):
            out: List[Tuple[int, float]] = []
            for item in indexed:
                if (
                    isinstance(item, list)
                    and len(item) == 2
                    and _safe_int(item[0]) is not None
                    and _safe_float(item[1]) is not None
                ):
                    out.append((int(item[0]), float(item[1])))
            return out
        return []

    policy = obj.get("policy")
    out2: List[Tuple[int, float]] = []

    if isinstance(policy, dict):
        for uci, value in policy.items():
            if not isinstance(uci, str):
                continue
            v = _safe_float(value)
            if v is None:
                continue
            idx = move_to_index(uci)
            if idx is None:
                continue
            out2.append((idx, v))
        return out2

    if isinstance(policy, list):
        for item in policy:
            if not (isinstance(item, list) and len(item) == 2):
                continue
            uci = item[0]
            v = _safe_float(item[1])
            if not isinstance(uci, str) or v is None:
                continue
            idx = move_to_index(uci)
            if idx is None:
                continue
            out2.append((idx, v))
        return out2

    return []


def main() -> None:
    args = parse_args()

    in_path = Path(args.input)
    bullet_out = Path(args.bullet_output)
    policy_out = Path(args.policy_output)

    if not args.dry_run:
        bullet_out.parent.mkdir(parents=True, exist_ok=True)
        policy_out.parent.mkdir(parents=True, exist_ok=True)

    read_records = 0
    kept = 0
    invalid_json = 0
    invalid_fields = 0
    low_policy_mass = 0

    with in_path.open("r", encoding="utf-8") as fin:
        fbullet = None
        fpolicy = None
        if not args.dry_run:
            fbullet = bullet_out.open("w", encoding="utf-8")
            fpolicy = policy_out.open("w", encoding="utf-8")

        for line in fin:
            line = line.strip()
            if not line:
                continue

            read_records += 1

            try:
                obj = json.loads(line)
            except json.JSONDecodeError:
                invalid_json += 1
                continue

            fen = obj.get("fen")
            score_cp = _safe_int(obj.get("score_cp", 0))
            result = _safe_float(obj.get("result"))
            if (
                not isinstance(fen, str)
                or score_cp is None
                or result not in (0.0, 0.5, 1.0)
            ):
                invalid_fields += 1
                continue

            sparse = _normalize_sparse(_extract_policy_pairs(obj))
            if sum(v for _, v in sparse) < args.min_policy_sum:
                low_policy_mass += 1
                continue

            # Value target format for Bullet text path.
            if fbullet is not None:
                fbullet.write(f"{fen} | {score_cp} | {result}\n")

            # Policy/value record for policy+value training path.
            out_obj = {
                "fen": fen,
                "score_cp": score_cp,
                "result": result,
                "policy_sparse": [[idx, val] for idx, val in sparse],
                "policy_size": POLICY_SIZE,
            }
            game_id = obj.get("game_id")
            if isinstance(game_id, str):
                out_obj["game_id"] = game_id

            ply = _safe_int(obj.get("ply"))
            if ply is not None:
                out_obj["ply"] = ply

            if fpolicy is not None:
                fpolicy.write(json.dumps(out_obj, separators=(",", ":")) + "\n")
            kept += 1

        if fbullet is not None:
            fbullet.close()
        if fpolicy is not None:
            fpolicy.close()

    skipped = invalid_json + invalid_fields + low_policy_mass

    if args.dry_run:
        print("[bridge] dry-run enabled: no output files written")

    print(
        f"[bridge] read={read_records} kept={kept} skipped={skipped} "
        f"invalid_json={invalid_json} invalid_fields={invalid_fields} low_policy_mass={low_policy_mass}"
    )

    if not args.dry_run:
        print(f"[bridge] bullet={bullet_out}")
        print(f"[bridge] policy={policy_out}")

    stats = {
        "read": read_records,
        "kept": kept,
        "skipped": skipped,
        "invalid_json": invalid_json,
        "invalid_fields": invalid_fields,
        "low_policy_mass": low_policy_mass,
        "dry_run": args.dry_run,
        "bullet_output": None if args.dry_run else str(bullet_out),
        "policy_output": None if args.dry_run else str(policy_out),
    }
    if args.stats_json:
        stats_path = Path(args.stats_json)
        stats_path.parent.mkdir(parents=True, exist_ok=True)
        stats_path.write_text(
            json.dumps(stats, separators=(",", ":"), indent=2), encoding="utf-8"
        )
        print(f"[bridge] stats_json={stats_path}")


if __name__ == "__main__":
    main()
