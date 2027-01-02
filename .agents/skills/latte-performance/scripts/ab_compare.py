#!/usr/bin/env python3
"""Compare A and B measurement runs from measure-process-family.py logs or numeric JSON."""

import argparse
import json
import math
from pathlib import Path
import statistics
import sys
from typing import Any, Dict, List, Optional, Tuple

METRIC_DEFAULTS = {
    "cpu": "cpu_percent_one_core",
    "ctx": "context_switches_per_second",
    "pss": "memory:Pss",
    "rss": "memory:Rss",
}


def extract_metric(record: Dict[str, Any], metric: str) -> Optional[float]:
    if metric.startswith("memory:"):
        key = metric.split(":", 1)[1]
        values = record.get("memory_mean_kib") or {}
        val = values.get(key)
    else:
        val = record.get(metric)
    if isinstance(val, (int, float)) and not isinstance(val, bool) and math.isfinite(float(val)):
        return float(val)
    return None


def load_run_values(path: Path, metric: str, aggregate: str = "median", keep_invalid: bool = False) -> Tuple[List[float], int]:
    """Return (values, dropped_invalid_count). Window logs reduce to one value per run file."""
    text = path.read_text(encoding="utf-8").strip()
    if not text:
        raise ValueError("Empty measurement file: %s" % path)

    def to_float_list(raw: Any) -> List[float]:
        out = []
        for item in raw:
            if isinstance(item, (int, float)) and not isinstance(item, bool):
                out.append(float(item))
        return out

    try:
        whole = json.loads(text)
    except json.JSONDecodeError:
        whole = None

    if isinstance(whole, list) and whole and all(isinstance(v, (int, float)) for v in whole):
        vals = to_float_list(whole)
        return vals, 0
    if isinstance(whole, dict) and "values" in whole:
        vals = to_float_list(whole["values"])
        return vals, 0
    if isinstance(whole, dict) and whole.get("event") != "window":
        val = extract_metric(whole, metric)
        return ([val] if val is not None else []), 0

    samples = []  # type: List[float]
    dropped = 0
    for line in text.splitlines():
        line = line.strip()
        if not line:
            continue
        try:
            obj = json.loads(line)
        except json.JSONDecodeError:
            continue
        if not isinstance(obj, dict) or obj.get("event") != "window":
            continue
        if not keep_invalid and not obj.get("valid", False):
            dropped += 1
            continue
        val = extract_metric(obj, metric)
        if val is not None:
            samples.append(val)
    if not samples:
        return [], dropped
    if aggregate == "mean":
        return [statistics.mean(samples)], dropped
    return [statistics.median(samples)], dropped


def summarize(values: List[float]) -> Dict[str, float]:
    n = len(values)
    if n == 0:
        return {"n": 0, "median": 0.0, "mean": 0.0, "min": 0.0, "max": 0.0, "pstdev": 0.0}
    return {
        "n": n,
        "median": statistics.median(values),
        "mean": statistics.mean(values),
        "min": min(values),
        "max": max(values),
        "pstdev": statistics.pstdev(values) if n > 1 else 0.0,
    }


def compare(
    a_values: List[float],
    b_values: List[float],
    direction: str = "lower",
    max_regression_pct: Optional[float] = None,
    min_runs: int = 5,
    enforce_min_runs: bool = True,
) -> Dict[str, Any]:
    sa = summarize(a_values)
    sb = summarize(b_values)
    enough_runs = (len(a_values) >= min_runs and len(b_values) >= min_runs) if enforce_min_runs else True
    delta = sb["median"] - sa["median"] if sa["n"] and sb["n"] else None
    delta_pct = (delta / abs(sa["median"]) * 100.0) if (delta is not None and sa["median"] != 0.0) else None
    regression_pct = (delta_pct if direction == "lower" else (-delta_pct if delta_pct is not None else None))

    paired_deltas = []  # type: List[float]
    if len(a_values) == len(b_values) and a_values:
        paired_deltas = [b - a for a, b in zip(a_values, b_values)]

    regression_exceeded = bool(
        regression_pct is not None and max_regression_pct is not None and regression_pct > max_regression_pct
    )
    return {
        "a": sa,
        "b": sb,
        "delta_median": delta,
        "delta_pct_of_a_median": delta_pct,
        "direction": direction,
        "regression_pct": regression_pct,
        "paired_deltas": paired_deltas,
        "paired_median_delta": statistics.median(paired_deltas) if paired_deltas else None,
        "enough_runs": enough_runs,
        "regression_exceeded": regression_exceeded,
        "ok": enough_runs and not regression_exceeded,
    }


def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--a", nargs="+", required=True, type=Path, help="Baseline run files (JSON or measure-process-family JSONL)")
    parser.add_argument("--b", nargs="+", required=True, type=Path, help="Candidate run files paired by order with --a when equal length")
    parser.add_argument("--metric", required=True, help="Metric name, 'memory:Pss'/'memory:Rss', or alias cpu/ctx/pss/rss")
    parser.add_argument("--aggregate", choices=["median", "mean"], default="median", help="Window aggregation within one log file")
    parser.add_argument("--direction", choices=["lower", "higher"], default="lower", help="Direction where higher is better (default lower)")
    parser.add_argument("--max-regression-pct", type=float, default=None, help="Fail if median regression exceeds this percent")
    parser.add_argument("--min-runs", type=int, default=5, help="Minimum runs per side (default 5 per skill policy)")
    parser.add_argument("--allow-fewer-runs", action="store_true", help="Report stats without failing on run count below min-runs")
    parser.add_argument("--keep-invalid", action="store_true", help="Keep windows flagged invalid by the collector")
    args = parser.parse_args(argv)

    metric = METRIC_DEFAULTS.get(args.metric, args.metric)
    try:
        a_vals, a_drop = zip(*(load_run_values(p, metric, args.aggregate, args.keep_invalid) for p in args.a))
        b_vals, b_drop = zip(*(load_run_values(p, metric, args.aggregate, args.keep_invalid) for p in args.b))
    except (OSError, ValueError) as exc:
        print("ab_compare: %s" % exc, file=sys.stderr)
        return 2

    a_list = [v[0] for v in a_vals if v]
    b_list = [v[0] for v in b_vals if v]
    report = compare(a_list, b_list, args.direction, args.max_regression_pct, args.min_runs, not args.allow_fewer_runs)
    report["metric"] = metric
    report["dropped_invalid_windows"] = sum(a_drop) + sum(b_drop)
    report["empty_run_files"] = len(a_vals) - len(a_list) + len(b_vals) - len(b_list)
    print(json.dumps(report, indent=2, sort_keys=True))
    return 0 if report["ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
