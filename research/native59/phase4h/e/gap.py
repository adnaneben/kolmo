"""Exposed post-screen diagnostic on fixed-price words. No codec reruns."""
import csv
from functools import lru_cache
from pathlib import Path
import sys


def solve(word):
    # A 2-byte edge may truncate a 3-byte candidate. Delete it only
    # when the distance is outside the recent pair AND lacks a third byte.
    @lru_cache(None)
    def best(i, a, b):
        if i == len(word):
            return 0
        answers = []
        for j in range(i+1, len(word)+1):
            x = j-i-1
            w = (x.bit_length()-1 if x>=8 else 0)
            answers.append(6+w+(j-i)*8+best(j,a,b))
            if i+1 == j:
                continue
            for d in range(1, i+1):
                if (j-i == 2 and d not in (a,b) and
                        (j == len(word) or word[j] != word[j-d])):
                    continue
                if word[i:j] != word[i-d:j-d]:
                    continue
                off = d.bit_length()-1 if d not in (a,b) else 0
                w = (x-1).bit_length()-1 if x>=9 else 0
                answers.append(11+w+off+best(j,d,b if d==a else a))
        return min(answers)
    return best(0,1,4)


if __name__ == "__main__":
    assert __debug__
    rows = Path(__file__).with_name("oracle.csv").read_text().splitlines()
    out = csv.writer(sys.stdout, lineterminator="\n")
    out.writerow(["word","mandatory_gap","remaining_gap"])
    for row in csv.DictReader(rows):
        a = int(row["fixed_exact"])
        b = solve(row["word"])
        c = int(row["fixed_E"])
        assert a <= b <= c
        out.writerow([row["word"], b-a, c-b])
