import csv
import sys
from collections import defaultdict

PARAMETERS = [("cone", "cone size (gates)"), ("fraction", "fraction of runs"), ("leaders", "leaders"), ("stall", "S_fan before the fan-out"), ("position", "fan-out position in the task"), ("task", "task")]


def number(text):
    return None if text is None or text == "" else float(text)


def size_bin(cost):
    low = 1

    while low * 2 < cost:
        low *= 2

    return f"{low + 1}-{low * 2}"


def load(path):
    rows = []

    with open(path, newline="", encoding="utf-8") as file:
        for row in csv.DictReader(file):
            before = number(row["best_before"])
            best   = number(row["best_min"])
            flag   = number(row["breakthrough"])

            control = row.get("control", "0") == "1"
            index   = int(row["index"]) if row.get("index") else None

            row["_control"] = control
            row["arm"]      = "control" if control else "scatter"
            row["position"] = "?" if index is None else "1" if index == 1 else "2+"
            row["cone"]     = "control" if control else "auto" if row["cone"] == "0" else row["cone"]
            row["size"]   = size_bin(before) if before is not None else "?"
            row["_gain"]  = before - best if before is not None and best is not None else None
            row["_flag"]  = flag
            row["_wall"]  = number(row["wall_seconds"]) or 0.0
            rows.append(row)

    return rows


def summary(rows):
    judged = [r for r in rows if r["_flag"] is not None]
    hits   = sum(r["_flag"] for r in judged)
    gains  = [r["_gain"] for r in rows if r["_gain"] is not None]
    minutes = sum(r["_wall"] for r in rows) / 60.0
    rate   = hits / len(judged) if judged else float("nan")
    gain   = sum(gains) / len(gains) if gains else float("nan")
    speed  = hits / minutes if minutes > 0 else float("nan")

    return len(rows), len(judged), int(hits), rate, gain, minutes, speed


def key_order(value):
    parts = value.split("/")

    try:
        return (0, float(parts[0]) / float(parts[1])) if len(parts) == 2 else (0, float(parts[0].split("-")[0]))
    except (ValueError, ZeroDivisionError):
        return (1, value)


def table(title, groups):
    print(f"\n{title}")
    print(f"  {'value':<16} {'n':>4} {'judged':>6} {'hits':>4} {'rate':>6} {'gain':>6} {'min':>7} {'hits/min':>8}")

    for value in sorted(groups, key=lambda v: tuple(key_order(x) for x in v) if isinstance(v, tuple) else key_order(v)):
        n, judged, hits, rate, gain, minutes, speed = summary(groups[value])
        label = " x ".join(value) if isinstance(value, tuple) else value

        print(f"  {label:<16} {n:>4} {judged:>6} {hits:>4} {rate:>6.2f} {gain:>6.2f} {minutes:>7.1f} {speed:>8.3f}")


def main():
    paths = sys.argv[1:] or ["assets/fanout_log3.csv"]
    rows  = [row for path in paths for row in load(path)]
    name  = ", ".join(paths)

    if not rows:
        print(f"{name}: no fan-outs logged")
        return

    n, judged, hits, rate, gain, minutes, speed = summary(rows)

    print(f"{name}: {n} fan-outs, {judged} judged, {hits} breakthroughs, rate {rate:.2f}, mean gain {gain:.2f}, {minutes:.1f} min, {speed:.3f} breakthroughs per minute")
    print("rate = breakthroughs / judged fan-outs; gain = best_before - best_min; min = sum of wall_seconds (fan-out to the 4-epoch horizon)")
    print("control = copies of the leaders without destruction; compare each scatter rate with the control rate at the same position")

    arms = defaultdict(list)

    for row in rows:
        arms[(row["arm"], row["position"])].append(row)

    table("by arm x position", arms)

    scatter = [row for row in rows if not row["_control"]]

    for column, title in PARAMETERS:
        groups = defaultdict(list)

        for row in scatter:
            groups[row[column]].append(row)

        table(f"scatter only, by {title}", groups)

        if column in ("position", "task"):
            continue

        split = defaultdict(list)

        for row in scatter:
            split[(row[column], row["position"])].append(row)

        table(f"scatter only, by {title} x position", split)

    pairs = defaultdict(list)

    for row in scatter:
        pairs[(row["cone"], row["size"])].append(row)

    table("scatter only, by cone size x circuit size (best_before)", pairs)


if __name__ == "__main__":
    main()
