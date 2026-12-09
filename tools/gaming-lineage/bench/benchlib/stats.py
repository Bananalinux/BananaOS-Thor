"""Small statistics for K repeated runs: median and spread, and an exact two-sided Mann-Whitney U test so a
difference between stock and ours can be told from run-to-run noise. Python stdlib only."""

import math


def percentile(values, p):
    """Linear interpolation between closest ranks (the same as numpy's default)."""
    xs = sorted(v for v in values if v is not None)
    if not xs:
        return None
    if len(xs) == 1:
        return float(xs[0])
    k = (len(xs) - 1) * (p / 100.0)
    lo = int(math.floor(k))
    hi = min(lo + 1, len(xs) - 1)
    return xs[lo] + (xs[hi] - xs[lo]) * (k - lo)


def median(values):
    return percentile(values, 50)


def describe(values):
    xs = [v for v in values if v is not None]
    if not xs:
        return {"n": 0}
    n = len(xs)
    mean = sum(xs) / n
    sd = math.sqrt(sum((x - mean) ** 2 for x in xs) / (n - 1)) if n > 1 else 0.0
    med = median(xs)
    q1, q3 = percentile(xs, 25), percentile(xs, 75)
    return {
        "n": n, "median": med, "mean": mean, "stdev": sd, "min": min(xs), "max": max(xs),
        "q1": q1, "q3": q3, "iqr": q3 - q1,
        # relative spread: what the report calls "spread", (max - min) / median
        "spread_pct": (100.0 * (max(xs) - min(xs)) / abs(med)) if med else None,
    }


def _exact_p(xs, ys, u):
    """Two-sided exact p of U = u: the share of the C(n1 + n2, n1) ways to split the pooled values into groups
    of n1 and n2 whose U is at least as far from n1 * n2 / 2 as u. Ties keep their mid-ranks, so this is the
    exact permutation test with ties, not the tie-free table (which gives too small a p when values tie).
    Counted by dynamic programming over (values taken, sum of doubled mid-ranks)."""
    pool = sorted(xs + ys)
    n1, n = len(xs), len(xs) + len(ys)
    ranks2 = []  # doubled mid-ranks, integers
    i = 0
    while i < n:
        j = i
        while j < n and pool[j] == pool[i]:
            j += 1
        ranks2 += [i + j + 1] * (j - i)  # mid-rank of positions i+1..j, doubled
        i = j
    # ways[k] maps a doubled rank sum to how many k-subsets have it
    ways = [dict() for _ in range(n1 + 1)]
    ways[0][0] = 1
    for r in ranks2:
        for k in range(min(n1, n) - 1, -1, -1):
            for s2, c in ways[k].items():
                ways[k + 1][s2 + r] = ways[k + 1].get(s2 + r, 0) + c
    # U = R1 - n1 (n1 + 1) / 2 and s2 = 2 R1, so 2U = s2 - n1 (n1 + 1): compare doubled distances from the centre
    centre2 = n1 * (n - n1)
    far = abs(2 * u - centre2)
    hit = total = 0
    for s2, c in ways[n1].items():
        total += c
        if abs(s2 - n1 * (n1 + 1) - centre2) >= far:
            hit += c
    return hit / float(total)


def mann_whitney(xs, ys):
    """Two-sided Mann-Whitney U. Exact (the permutation distribution, ties at their mid-ranks) for n1 * n2 <= 400,
    normal approximation with continuity correction above that (no tie correction, which only makes p larger).
    Returns (U, p); U counts the pairs where xs is larger, ties half."""
    xs = [x for x in xs if x is not None]
    ys = [y for y in ys if y is not None]
    n1, n2 = len(xs), len(ys)
    if n1 == 0 or n2 == 0:
        return None, None
    u = 0.0
    for x in xs:
        for y in ys:
            if x > y:
                u += 1
            elif x == y:
                u += 0.5
    if n1 * n2 <= 400:
        return u, min(1.0, _exact_p(xs, ys, u))
    mu = n1 * n2 / 2.0
    sigma = math.sqrt(n1 * n2 * (n1 + n2 + 1) / 12.0)
    z = (abs(u - mu) - 0.5) / sigma
    p = math.erfc(z / math.sqrt(2))
    return u, min(1.0, p)


def mw_min_p(n1, n2):
    """The smallest two-sided p an exact Mann-Whitney test of n1 against n2 values can give (every value of one
    side below every value of the other): 2 / C(n1 + n2, n1). 3 vs 3: 0.1, so never below 0.05; 5 vs 5: 0.008."""
    if n1 < 1 or n2 < 1:
        return None
    return min(1.0, 2.0 / math.comb(n1 + n2, n1))


# Student t quantiles (0.975 and 0.80) by degrees of freedom, for min_detectable
_T975 = {1: 12.706, 2: 4.303, 3: 3.182, 4: 2.776, 5: 2.571, 6: 2.447, 7: 2.365, 8: 2.306, 9: 2.262, 10: 2.228,
         12: 2.179, 14: 2.145, 16: 2.120, 18: 2.101, 20: 2.086, 25: 2.060, 30: 2.042, 60: 2.000, 10 ** 9: 1.960}
_T80 = {1: 1.376, 2: 1.061, 3: 0.978, 4: 0.941, 5: 0.920, 6: 0.906, 7: 0.896, 8: 0.889, 9: 0.883, 10: 0.879,
        12: 0.873, 14: 0.868, 16: 0.865, 18: 0.862, 20: 0.860, 25: 0.856, 30: 0.854, 60: 0.848, 10 ** 9: 0.842}


def _tq(table, df):
    return table[max(k for k in table if k <= max(df, 1))]


def min_detectable(xs, ys, alpha=0.05):
    """The smallest difference between the two sides' typical values these runs could show, as an estimate:
    (t(0.975, df) + t(0.80, df)) * sqrt(s1^2/n1 + s2^2/n2) with df = n1 + n2 - 2 (a two-sided test at 0.05 with
    80 % power, from the runs' own standard deviations; the rank test needs a little more). None when the
    exact rank test cannot reach alpha at all with these counts (then no difference is detectable), or when a
    side has fewer than 2 values."""
    xs = [x for x in xs if x is not None]
    ys = [y for y in ys if y is not None]
    n1, n2 = len(xs), len(ys)
    if n1 < 2 or n2 < 2:
        return None
    if mw_min_p(n1, n2) >= alpha:
        return None
    s1, s2 = describe(xs)["stdev"] or 0.0, describe(ys)["stdev"] or 0.0
    df = n1 + n2 - 2
    return (_tq(_T975, df) + _tq(_T80, df)) * math.sqrt(s1 * s1 / n1 + s2 * s2 / n2)
