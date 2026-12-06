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


def _u_distribution(n1, n2):
    """Counts of every value of U for samples of n1 and n2 without ties (dynamic programming over
    f(n1, n2, u) = f(n1 - 1, n2, u - n2) + f(n1, n2 - 1, u))."""
    from functools import lru_cache

    @lru_cache(maxsize=None)
    def f(a, b, u):
        if u < 0:
            return 0
        if a == 0 or b == 0:
            return 1 if u == 0 else 0
        return f(a - 1, b, u - b) + f(a, b - 1, u)

    return [f(n1, n2, u) for u in range(n1 * n2 + 1)]


def mann_whitney(xs, ys):
    """Two-sided Mann-Whitney U. Exact for n1 * n2 <= 400 (ties counted half, which keeps it conservative enough
    for a release gate), normal approximation above that. Returns (U, p)."""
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
    u_min = min(u, n1 * n2 - u)
    if n1 * n2 <= 400:
        dist = _u_distribution(n1, n2)
        total = float(sum(dist))
        p = 2.0 * sum(c for k, c in enumerate(dist) if k <= math.floor(u_min)) / total
        return u, min(1.0, p)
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
    n1, n2 = len(xs), len(ys)
    if n1 < 2 or n2 < 2:
        return None
    if mw_min_p(n1, n2) >= alpha:
        return None
    s1, s2 = describe(xs)["stdev"] or 0.0, describe(ys)["stdev"] or 0.0
    df = n1 + n2 - 2
    return (_tq(_T975, df) + _tq(_T80, df)) * math.sqrt(s1 * s1 / n1 + s2 * s2 / n2)
