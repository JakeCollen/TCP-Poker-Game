#!/usr/bin/env python3
"""
reference_eval.py

An independent, deliberately simple hand evaluator used to check the C one.

The C evaluator (src/game/hand_eval.c) counts ranks and suits to find the
best hand quickly. This one does it the slow, obvious way: try all 21
possible 5-card hands out of the 7 cards, score each, keep the best.
Because the two methods are completely different, agreeing on every hand
is strong evidence that the C code is correct.

Reads the output of dump_hands (one hand per line) on stdin.
Exits with status 1 if any hand is scored differently.

Usage: ./dump_hands 200000 7 | python3 reference_eval.py
"""

import collections
import itertools
import sys

# Same numbering as the HandRank enum in include/poker.h
HIGH_CARD, ONE_PAIR, TWO_PAIR, THREE_OF_A_KIND, STRAIGHT, FLUSH, \
    FULL_HOUSE, FOUR_OF_A_KIND, STRAIGHT_FLUSH, ROYAL_FLUSH = range(10)


def score_five(cards):
    """Score exactly 5 cards. Returns (category, [tiebreakers])."""
    ranks = sorted((r for r, _ in cards), reverse=True)
    is_flush = len({s for _, s in cards}) == 1

    distinct = sorted(set(ranks), reverse=True)
    straight_high = 0
    if len(distinct) == 5:
        if distinct[0] - distinct[4] == 4:
            straight_high = distinct[0]
        elif distinct == [14, 5, 4, 3, 2]:      # A-2-3-4-5, the "wheel"
            straight_high = 5

    # Group ranks by how many times they appear: biggest group first,
    # then higher rank first. e.g. K K 7 7 7 -> [(7, 3), (13, 2)]
    groups = sorted(collections.Counter(ranks).items(),
                    key=lambda g: (-g[1], -g[0]))
    sizes = [n for _, n in groups]
    by_group = [r for r, _ in groups]

    if straight_high and is_flush:
        return (ROYAL_FLUSH if straight_high == 14 else STRAIGHT_FLUSH,
                [straight_high])
    if sizes[0] == 4:
        return FOUR_OF_A_KIND, by_group
    if sizes[:2] == [3, 2]:
        return FULL_HOUSE, by_group
    if is_flush:
        return FLUSH, ranks
    if straight_high:
        return STRAIGHT, [straight_high]
    if sizes[0] == 3:
        return THREE_OF_A_KIND, by_group
    if sizes[:2] == [2, 2]:
        return TWO_PAIR, by_group
    if sizes[0] == 2:
        return ONE_PAIR, by_group
    return HIGH_CARD, ranks


def best_of_seven(cards):
    """Best 5-card score from 7 cards, tiebreakers padded to 5 like the C struct."""
    category, tiebreakers = max(
        (score_five(five) for five in itertools.combinations(cards, 5)),
        key=lambda s: (s[0], s[1]))
    return [category] + (tiebreakers + [0] * 5)[:5]


def main():
    checked = 0
    mismatches = 0

    for line in sys.stdin:
        cards_text, result_text = line.split("|")
        cards = [tuple(map(int, c.split(","))) for c in cards_text.split()]
        c_result = list(map(int, result_text.split()))
        expected = best_of_seven(cards)
        checked += 1

        if c_result != expected:
            mismatches += 1
            if mismatches <= 5:
                print(f"  MISMATCH cards={cards} C={c_result} reference={expected}")

    if mismatches == 0:
        print(f"  PASS  {checked} random hands match the brute-force evaluator")
        return 0

    print(f"  FAIL  {mismatches} of {checked} hands differ")
    return 1


if __name__ == "__main__":
    sys.exit(main())
