from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Run self-play training data pipeline: optional backfill, then bridge conversion."
        )
    )
    parser.add_argument("--input", required=True, help="Input self-play JSONL")
    parser.add_argument(
        "--bullet-output",
        required=True,
        help="Output Bullet value text file",
    )
    parser.add_argument(
        "--policy-output",
        required=True,
        help="Output policy sparse JSONL",
    )
    parser.add_argument(
        "--results",
        help="Optional game results JSONL for backfill_results.py",
    )
    parser.add_argument(
        "--work-dir",
        default="data",
        help="Directory for intermediate files (default: data)",
    )
    parser.add_argument(
        "--min-policy-sum",
        type=float,
        default=1e-9,
        help="Forwarded to bridge_selfplay.py",
    )
    parser.add_argument(
        "--strict-backfill",
        action="store_true",
        help="Forward --strict to backfill_results.py",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Forward dry-run to sub-steps and avoid writing final outputs",
    )
    parser.add_argument(
        "--stats-json",
        help="Optional path to write aggregate pipeline stats JSON",
    )
    return parser.parse_args()


def run_cmd(cmd: list[str]) -> None:
    completed = subprocess.run(cmd, check=False)
    if completed.returncode != 0:
        raise RuntimeError(f"Command failed ({completed.returncode}): {' '.join(cmd)}")


def main() -> None:
    args = parse_args()

    this_dir = Path(__file__).resolve().parent
    python = sys.executable

    input_path = Path(args.input).resolve()
    bullet_out = Path(args.bullet_output).resolve()
    policy_out = Path(args.policy_output).resolve()

    work_dir = Path(args.work_dir).resolve()
    work_dir.mkdir(parents=True, exist_ok=True)

    bridge_input = input_path
    backfill_stats_path: Path | None = None
    bridge_stats_path: Path | None = None

    if args.results:
        results_path = Path(args.results).resolve()
        backfilled = work_dir / f"{input_path.stem}.backfilled.jsonl"

        backfill_cmd = [
            python,
            str(this_dir / "backfill_results.py"),
            "--input",
            str(input_path),
            "--results",
            str(results_path),
            "--output",
            str(backfilled),
        ]
        if args.strict_backfill:
            backfill_cmd.append("--strict")
        if args.dry_run:
            backfill_cmd.append("--dry-run")
        if args.stats_json:
            backfill_stats_path = work_dir / f"{input_path.stem}.backfill.stats.json"
            backfill_cmd.extend(["--stats-json", str(backfill_stats_path)])

        print("[pipeline] backfill_results.py")
        run_cmd(backfill_cmd)
        bridge_input = backfilled
    else:
        print("[pipeline] skipping backfill (no --results provided)")

    bridge_cmd = [
        python,
        str(this_dir / "bridge_selfplay.py"),
        "--input",
        str(bridge_input),
        "--bullet-output",
        str(bullet_out),
        "--policy-output",
        str(policy_out),
        "--min-policy-sum",
        str(args.min_policy_sum),
    ]
    if args.dry_run:
        bridge_cmd.append("--dry-run")
    if args.stats_json:
        bridge_stats_path = work_dir / f"{input_path.stem}.bridge.stats.json"
        bridge_cmd.extend(["--stats-json", str(bridge_stats_path)])

    print("[pipeline] bridge_selfplay.py")
    run_cmd(bridge_cmd)

    print("[pipeline] done")
    if args.dry_run:
        print("[pipeline] dry-run enabled: no final outputs were written")
    else:
        print(f"  bullet: {bullet_out}")
        print(f"  policy: {policy_out}")

    if args.stats_json:
        aggregate = {
            "schema_version": 1,
            "input": str(input_path),
            "results": str(Path(args.results).resolve()) if args.results else None,
            "dry_run": args.dry_run,
            "bullet_output": None if args.dry_run else str(bullet_out),
            "policy_output": None if args.dry_run else str(policy_out),
            "backfill_stats": None,
            "bridge_stats": None,
        }

        if backfill_stats_path and backfill_stats_path.exists():
            aggregate["backfill_stats"] = json.loads(
                backfill_stats_path.read_text(encoding="utf-8")
            )

        if bridge_stats_path and bridge_stats_path.exists():
            aggregate["bridge_stats"] = json.loads(
                bridge_stats_path.read_text(encoding="utf-8")
            )

        stats_path = Path(args.stats_json).resolve()
        stats_path.parent.mkdir(parents=True, exist_ok=True)
        stats_path.write_text(
            json.dumps(aggregate, separators=(",", ":"), indent=2), encoding="utf-8"
        )
        print(f"[pipeline] stats_json={stats_path}")


if __name__ == "__main__":
    main()
