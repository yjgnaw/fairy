from __future__ import annotations

from dataclasses import dataclass
from typing import Optional

POLICY_SIZE = 64 * 73


@dataclass(frozen=True)
class Square:
    file: int
    rank: int

    @property
    def index(self) -> int:
        return self.rank * 8 + self.file


def _parse_square(file_c: str, rank_c: str) -> Optional[Square]:
    if file_c < "a" or file_c > "h" or rank_c < "1" or rank_c > "8":
        return None
    return Square(file=ord(file_c) - ord("a"), rank=ord(rank_c) - ord("1"))


def _direction_index(df: int, dr: int) -> Optional[int]:
    if df == 0 and dr > 0:
        return 0  # N
    if df == 0 and dr < 0:
        return 1  # S
    if df > 0 and dr == 0:
        return 2  # E
    if df < 0 and dr == 0:
        return 3  # W
    if df > 0 and dr > 0:
        return 4  # NE
    if df < 0 and dr > 0:
        return 5  # NW
    if df > 0 and dr < 0:
        return 6  # SE
    if df < 0 and dr < 0:
        return 7  # SW
    return None


def _knight_plane(df: int, dr: int) -> Optional[int]:
    deltas = [
        (-1, 2),
        (1, 2),
        (-2, 1),
        (2, 1),
        (-2, -1),
        (2, -1),
        (-1, -2),
        (1, -2),
    ]
    for i, d in enumerate(deltas):
        if d == (df, dr):
            return 56 + i
    return None


def _underpromotion_plane(df: int, dr: int, promo: str) -> Optional[int]:
    promo = promo.lower()
    if promo not in ("n", "b", "r"):
        return None

    promo_piece = {"n": 0, "b": 1, "r": 2}[promo]
    forward = 1 if dr > 0 else -1
    if dr != forward:
        return None

    if df == -forward:
        d = 0
    elif df == 0:
        d = 1
    elif df == forward:
        d = 2
    else:
        return None

    return 64 + promo_piece * 3 + d


def move_to_index(uci_move: str) -> Optional[int]:
    if len(uci_move) not in (4, 5):
        return None

    src = _parse_square(uci_move[0], uci_move[1])
    dst = _parse_square(uci_move[2], uci_move[3])
    if src is None or dst is None:
        return None

    df = dst.file - src.file
    dr = dst.rank - src.rank

    plane: Optional[int] = None

    if len(uci_move) == 5:
        promo = uci_move[4]
        if promo.lower() != "q":
            plane = _underpromotion_plane(df, dr, promo)
            if plane is None:
                return None

    if plane is None:
        k = _knight_plane(df, dr)
        if k is not None:
            plane = k
        else:
            abs_df = abs(df)
            abs_dr = abs(dr)
            is_line = ((df == 0) != (dr == 0)) or (abs_df == abs_dr)
            if not is_line:
                return None
            steps = max(abs_df, abs_dr)
            if steps < 1 or steps > 7:
                return None
            direction = _direction_index(df, dr)
            if direction is None:
                return None
            plane = direction * 7 + (steps - 1)

    if plane < 0 or plane >= 73:
        return None

    return src.index * 73 + plane


if __name__ == "__main__":
    # Tiny sanity checks aligned with C++ tests.
    assert POLICY_SIZE == 4672
    assert move_to_index("e2e4") == 12 * 73 + 1
    assert move_to_index("g1f3") == 6 * 73 + 56
    assert move_to_index("a7a8q") == 48 * 73 + 0
    assert move_to_index("a7a8n") == 48 * 73 + 65
    print("move_index sanity checks passed")
