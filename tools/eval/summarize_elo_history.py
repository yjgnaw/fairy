#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import pathlib
from typing import Any


def load_jsonl(path: pathlib.Path) -> list[dict[str, Any]]:
    if not path.exists():
        return []

    rows: list[dict[str, Any]] = []
    with path.open("r", encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            rows.append(json.loads(line))
    return rows


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Summarize Elo history JSONL produced by run_cutechess_match.py"
    )
    parser.add_argument("--history", default="data/eval/elo_history.jsonl")
    parser.add_argument(
        "--last", type=int, default=10, help="How many recent rows to print"
    )
    args = parser.parse_args()

    rows = load_jsonl(pathlib.Path(args.history))
    if not rows:
        print(f"No history rows found at {args.history}")
        return 0

    print(f"Total runs: {len(rows)}")

    latest = rows[-1]
    elo = latest.get("elo", 0.0)
    ci = latest.get("elo_ci95", [0.0, 0.0])
    print("Latest:")
    print(f"  timestamp: {latest.get('timestamp_utc')}")
    print(f"  matchup:   {latest.get('name_a')} vs {latest.get('name_b')}")
    print(
        f"  W-L-D:     {latest.get('wins')}-{latest.get('losses')}-{latest.get('draws')}"
    )
    print(f"  Elo:       {elo:+.1f} (95% CI [{ci[0]:+.1f}, {ci[1]:+.1f}])")

    if len(rows) >= 2:
        delta = float(rows[-1].get("elo", 0.0)) - float(rows[-2].get("elo", 0.0))
        print(f"  Δ Elo vs previous run: {delta:+.1f}")

    print("\nRecent runs:")
    for row in rows[-args.last :]:
        ci = row.get("elo_ci95", [0.0, 0.0])
        print(
            f"- {row.get('timestamp_utc')}  "
            f"{row.get('name_a')} vs {row.get('name_b')}  "
            f"W-L-D {row.get('wins')}-{row.get('losses')}-{row.get('draws')}  "
            f"Elo {float(row.get('elo', 0.0)):+.1f} [{float(ci[0]):+.1f}, {float(ci[1]):+.1f}]"
        )

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
