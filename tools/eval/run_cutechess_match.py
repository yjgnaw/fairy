#!/usr/bin/env python3
from __future__ import annotations

import argparse
import datetime as dt
import json
import math
import pathlib
import re
import shutil
import subprocess
import sys
from dataclasses import dataclass
from typing import Optional


SCORE_RE = re.compile(r"Score of .*?:\s*(\d+)\s*-\s*(\d+)\s*-\s*(\d+)")


@dataclass
class MatchScore:
    wins: int
    losses: int
    draws: int

    @property
    def games(self) -> int:
        return self.wins + self.losses + self.draws

    @property
    def score_rate(self) -> float:
        if self.games == 0:
            return 0.5
        return (self.wins + 0.5 * self.draws) / float(self.games)


def clamp(x: float, lo: float, hi: float) -> float:
    return max(lo, min(hi, x))


def score_to_elo(p: float) -> float:
    p = clamp(p, 1e-6, 1.0 - 1e-6)
    return -400.0 * math.log10((1.0 / p) - 1.0)


def elo_with_ci95(score: MatchScore) -> tuple[float, float, float]:
    n = score.games
    if n <= 0:
        return 0.0, 0.0, 0.0

    p = score.score_rate
    # Bernoulli approximation on 1/0.5/0 outcomes (practical for quick tracking)
    se = math.sqrt(max(1e-12, p * (1.0 - p) / n))
    z = 1.96

    p_lo = clamp(p - z * se, 1e-6, 1.0 - 1e-6)
    p_hi = clamp(p + z * se, 1e-6, 1.0 - 1e-6)

    elo = score_to_elo(p)
    elo_lo = score_to_elo(p_lo)
    elo_hi = score_to_elo(p_hi)
    return elo, elo_lo, elo_hi


def parse_score(stdout: str) -> Optional[MatchScore]:
    matches = list(SCORE_RE.finditer(stdout))
    if not matches:
        return None
    m = matches[-1]
    return MatchScore(int(m.group(1)), int(m.group(2)), int(m.group(3)))


def build_cutechess_command(
    args: argparse.Namespace, pgn_path: pathlib.Path
) -> list[str]:
    cutechess_exe = args.cutechess_cli or "cutechess-cli"
    cmd = [
        cutechess_exe,
        "-engine",
        f"name={args.name_a}",
        f"cmd={args.engine_a}",
        "-engine",
        f"name={args.name_b}",
        f"cmd={args.engine_b}",
        "-each",
        "proto=uci",
        f"tc={args.tc}",
        "-games",
        str(args.games),
        "-repeat",
        "-recover",
        "-pgnout",
        str(pgn_path),
    ]

    if args.concurrency > 1:
        cmd.extend(["-concurrency", str(args.concurrency)])

    if args.openings_file:
        cmd.extend(
            [
                "-openings",
                f"file={args.openings_file}",
                f"format={args.openings_format}",
                "order=random",
            ]
        )

    return cmd


def append_jsonl(path: pathlib.Path, payload: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("a", encoding="utf-8") as f:
        f.write(json.dumps(payload, ensure_ascii=False) + "\n")


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Run a cutechess match and record Elo history."
    )
    parser.add_argument("--engine-a", required=True, help="Engine A command path")
    parser.add_argument("--engine-b", required=True, help="Engine B command path")
    parser.add_argument("--name-a", default="candidate")
    parser.add_argument("--name-b", default="baseline")
    parser.add_argument("--games", type=int, default=100)
    parser.add_argument("--tc", default="40/8+0.08", help="cutechess tc value")
    parser.add_argument("--concurrency", type=int, default=1)
    parser.add_argument("--openings-file", default="")
    parser.add_argument("--openings-format", default="pgn", choices=["pgn", "epd"])
    parser.add_argument(
        "--cutechess-cli",
        default="",
        help="Path to cutechess-cli executable (defaults to PATH lookup)",
    )
    parser.add_argument("--out-dir", default="data/eval")
    parser.add_argument("--history", default="data/eval/elo_history.jsonl")
    args = parser.parse_args()

    resolved_cutechess = args.cutechess_cli or shutil.which("cutechess-cli")
    if not resolved_cutechess:
        print("ERROR: cutechess-cli not found.", file=sys.stderr)
        print(
            "Install cutechess-cli and ensure it is in PATH, or pass --cutechess-cli <path>.",
            file=sys.stderr,
        )
        return 2
    args.cutechess_cli = resolved_cutechess

    out_dir = pathlib.Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    stamp = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    pgn_path = out_dir / f"match_{stamp}.pgn"
    log_path = out_dir / f"match_{stamp}.log"

    command = build_cutechess_command(args, pgn_path)
    print("Running:")
    print(" ".join(command))

    proc = subprocess.run(command, capture_output=True, text=True)
    stdout = (proc.stdout or "") + ("\n" + proc.stderr if proc.stderr else "")
    log_path.write_text(stdout, encoding="utf-8")

    score = parse_score(stdout)
    if proc.returncode != 0:
        print(stdout)
        print(f"ERROR: cutechess exited with code {proc.returncode}", file=sys.stderr)
        return proc.returncode
    if score is None:
        print(stdout)
        print(
            "ERROR: could not parse score line from cutechess output", file=sys.stderr
        )
        return 3

    elo, elo_lo, elo_hi = elo_with_ci95(score)

    summary = {
        "timestamp_utc": stamp,
        "engine_a": args.engine_a,
        "engine_b": args.engine_b,
        "name_a": args.name_a,
        "name_b": args.name_b,
        "games": score.games,
        "wins": score.wins,
        "losses": score.losses,
        "draws": score.draws,
        "score_rate": score.score_rate,
        "elo": elo,
        "elo_ci95": [elo_lo, elo_hi],
        "tc": args.tc,
        "concurrency": args.concurrency,
        "openings_file": args.openings_file,
        "openings_format": args.openings_format,
        "pgn_path": str(pgn_path),
        "log_path": str(log_path),
    }

    append_jsonl(pathlib.Path(args.history), summary)

    print("\nMatch summary")
    print(f"  W-L-D: {score.wins}-{score.losses}-{score.draws}")
    print(f"  Score: {score.score_rate:.3f}")
    print(f"  Elo:   {elo:+.1f}  (95% CI [{elo_lo:+.1f}, {elo_hi:+.1f}])")
    print(f"  PGN:   {pgn_path}")
    print(f"  Log:   {log_path}")
    print(f"  Hist:  {args.history}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
