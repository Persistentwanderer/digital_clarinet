"""Check closed, consistently wound triangular surfaces in OpenSCAD ASCII STLs."""
from collections import Counter
import math
from pathlib import Path
import sys


def check(path):
    directed = Counter()
    triangle = []
    with path.open() as stream:
        for line in stream:
            fields = line.split()
            if not fields or fields[0] != "vertex":
                continue
            point = tuple(map(float, fields[1:]))
            if len(point) != 3 or not all(map(math.isfinite, point)):
                raise ValueError(f"{path}: invalid vertex")
            triangle.append(point)
            if len(triangle) == 3:
                a, b, c = triangle
                directed.update([(a, b), (b, c), (c, a)])
                triangle.clear()
    if triangle or not directed:
        raise ValueError(f"{path}: incomplete or empty STL")
    bad = sum(n != 1 or a == b or directed[b, a] != 1 for (a, b), n in directed.items())
    if bad:
        raise ValueError(f"{path}: {bad} unmatched or non-manifold directed edges")
    print(f"{path}: {len(directed) // 3} closed, consistently wound triangles")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit("Pass at least one STL file")
    for arg in sys.argv[1:]:
        check(Path(arg))
