from __future__ import annotations

import argparse
import json
from pathlib import Path


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Convert JSONL samples to Bullet text format."
    )
    parser.add_argument("--input", required=True, help="Input JSONL path")
    parser.add_argument("--output", required=True, help="Output text path")
    return parser.parse_args()


def main() -> None:
    args = parse_args()
    in_path = Path(args.input)
    out_path = Path(args.output)

    out_path.parent.mkdir(parents=True, exist_ok=True)

    kept = 0
    with in_path.open("r", encoding="utf-8") as fin, out_path.open(
        "w", encoding="utf-8"
    ) as fout:
        for line in fin:
            line = line.strip()
            if not line:
                continue

            obj = json.loads(line)
            fen = obj.get("fen")
            score = obj.get("score_cp")
            result = obj.get("result")

            if not isinstance(fen, str):
                continue
            if not isinstance(score, int):
                continue
            if result not in (0.0, 0.5, 1.0):
                continue

            fout.write(f"{fen} | {score} | {result}\n")
            kept += 1

    print(f"Wrote {kept} records to {out_path}")


if __name__ == "__main__":
    main()
