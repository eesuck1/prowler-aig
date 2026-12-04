import argparse
import time
from itertools import permutations
from math import ceil, log2
from multiprocessing import Pool

from pysat.solvers import Solver

from ee_exact import TASKS, Encoder
from ee_exact_aig import check

SOLVER = "cadical153"


def columns(n, table):
    rows = len(table)
    full = (1 << rows) - 1
    inputs = []
    for j in range(n):
        col = sum(((t >> j) & 1) << t for t in range(rows))
        inputs += [col, full ^ col]
    return inputs, full


def output_columns(n, m, table):
    return [sum(((table[t] >> h) & 1) << t for t in range(len(table))) for h in range(m)]


def nontrivial_outputs(n, m, table):
    inputs, full = columns(n, table)
    trivial = set(inputs) | {0, full}
    seen = set()
    for col in output_columns(n, m, table):
        if col in trivial:
            continue
        seen.add(min(col, full ^ col))
    return len(seen)


def support(n, rows, col):
    size = 0
    for j in range(n):
        if any(((col >> t) & 1) != ((col >> (t ^ (1 << j))) & 1) for t in range(rows)):
            size += 1
    return size


def symmetry_group(n, m, table):
    rows = len(table)
    full = (1 << rows) - 1
    signature = sorted(min(col, full ^ col) for col in output_columns(n, m, table))
    group = []
    for perm in permutations(range(n)):
        for signs in range(1 << n):
            moved = []
            for t in range(rows):
                u = sum((((t >> perm[j]) & 1) ^ ((signs >> j) & 1)) << j for j in range(n))
                moved.append(table[u])
            if sorted(min(col, full ^ col) for col in output_columns(n, m, moved)) == signature:
                group.append((perm, signs))
    return group


def first_options(n, group):
    def image(option, perm, signs):
        j, l, p, q = option
        a = (perm[j], p ^ ((signs >> j) & 1))
        b = (perm[l], q ^ ((signs >> l) & 1))
        (j2, p2), (l2, q2) = sorted((a, b))
        return (l2, j2, p2, q2)

    allowed = set()
    for l in range(n):
        for j in range(l):
            for p in (0, 1):
                for q in (0, 1):
                    option = (j, l, p, q)
                    if min(image(option, perm, signs) for perm, signs in group) == (l, j, p, q):
                        allowed.add(option)
    return allowed


def fences(k, top, depth_min):
    result = []

    def extend(levels, left):
        if left == 0:
            if len(levels) >= depth_min and valid(levels):
                result.append(tuple(levels))
            return
        for size in range(1, left + 1):
            extend(levels + [size], left - size)

    def valid(levels):
        d = len(levels)
        if levels[-1] > top:
            return False
        spare = top - levels[-1]
        for i in range(d - 1):
            higher = sum(levels[i + 2:])
            if levels[i] > 2 * levels[i + 1] + higher + spare:
                return False
        return True

    extend([], k)
    return result


def encode(n, m, table, levels, distinct=False, first=None):
    rows = len(table)
    k = sum(levels)
    enc = Encoder()
    x = [[enc.var() for _ in range(rows)] for _ in range(k)]

    start = [0, n]
    for size in levels:
        start.append(start[-1] + size)
    level_of = []
    for t, size in enumerate(levels, 1):
        level_of += [t] * size

    def literal(signal, polarity, t):
        if signal < n:
            return None, ((t >> signal) & 1) ^ polarity
        var = x[signal - n][t]
        return (-var if polarity else var), None

    choices = []
    choose = []
    for i in range(k):
        t = level_of[i]
        options = [(j, l, p, q) for l in range(start[t - 1], start[t]) for j in range(l) for p in (0, 1) for q in (0, 1)]
        if i == 0 and first is not None:
            options = [o for o in options if o in first]
        variables = [enc.var() for _ in options]
        choices.append(options)
        choose.append(variables)
        enc.exactly_one(variables)

        for (j, l, p, q), c in zip(options, variables):
            for r in range(rows):
                g = x[i][r]
                la, va = literal(j, p, r)
                lb, vb = literal(l, q, r)
                if va == 0 or vb == 0:
                    enc.add([-c, -g])
                    continue
                if la is not None:
                    enc.add([-c, -g, la])
                if lb is not None:
                    enc.add([-c, -g, lb])
                clause = [-c, g]
                if la is not None:
                    clause.append(-la)
                if lb is not None:
                    clause.append(-lb)
                enc.add(clause)

    for i in range(k - 1):
        if level_of[i] != level_of[i + 1]:
            continue
        full = choices[i + 1]
        rank = {opt: r for r, opt in enumerate(full)}
        b = choose[i + 1]
        size = len(full)
        ge = [None] + [enc.var() for _ in range(1, size)]
        for r in range(1, size):
            enc.add([-ge[r], b[r]] + ([ge[r + 1]] if r + 1 < size else []))
        for opt, c in zip(choices[i], choose[i]):
            r = rank[opt]
            if r + 1 < size:
                enc.add([-c, ge[r + 1]])
            else:
                enc.add([-c])

    outputs = []
    for h, col in enumerate(output_columns(n, m, table)):
        need = support(n, rows, col)
        lowest = ceil(log2(need)) if need > 1 else 0
        options = [(s, pol) for s in range(n + k) for pol in (0, 1) if s < n or level_of[s - n] >= lowest]
        variables = [enc.var() for _ in options]
        outputs.append((options, variables))
        enc.exactly_one(variables)
        for (s, pol), o in zip(options, variables):
            for r in range(rows):
                bit = (table[r] >> h) & 1
                lit, value = literal(s, pol, r)
                if lit is None:
                    if value != bit:
                        enc.add([-o])
                        break
                    continue
                enc.add([-o, lit if bit else -lit])

    for i in range(k):
        users = []
        for options, variables in outputs:
            users += [o for (s, pol), o in zip(options, variables) if s == n + i]
        for later in range(i + 1, k):
            users += [c for (j, l, p, q), c in zip(choices[later], choose[later]) if j == n + i or l == n + i]
        enc.add(users)

    if distinct:
        inputs, full = columns(n, table)
        constant_output = any(col in (0, full) for col in output_columns(n, m, table))
        for i in range(k):
            if not constant_output:
                enc.add([x[i][r] for r in range(rows)])
                enc.add([-x[i][r] for r in range(rows)])
            for col in inputs:
                enc.add([-x[i][r] if (col >> r) & 1 else x[i][r] for r in range(rows)])
        for a in range(k):
            for b in range(a + 1, k):
                differ = []
                same = []
                for r in range(rows):
                    u, v = x[a][r], x[b][r]
                    d, e = enc.var(), enc.var()
                    enc.add([-d, u, v])
                    enc.add([-d, -u, -v])
                    enc.add([-e, u, -v])
                    enc.add([-e, -u, v])
                    differ.append(d)
                    same.append(e)
                enc.add(differ)
                enc.add(same)

    return enc, choices, choose, outputs


def solve_fence(job):
    task, levels, distinct, first = job
    n, m, table = TASKS[task]()
    begin = time.time()
    enc, choices, choose, outputs = encode(n, m, table, levels, distinct, first)
    with Solver(name=SOLVER, bootstrap_with=enc.clauses) as solver:
        sat = solver.solve()
        if not sat:
            return levels, False, time.time() - begin, len(enc.clauses), None
        model = set(lit for lit in solver.get_model() if lit > 0)
    k = sum(levels)
    gates = [next(opt for opt, c in zip(choices[i], choose[i]) if c in model) for i in range(k)]
    outs = [next(opt for opt, o in zip(options, variables) if o in model) for options, variables in outputs]
    return levels, True, time.time() - begin, len(enc.clauses), (gates, outs)


def print_circuit(n, gates, outs):
    def name(s):
        return f"x{s}" if s < n else f"g{s - n}"

    for i, (j, l, p, q) in enumerate(gates):
        print(f"  g{i} = AND({'!' if p else ''}{name(j)}, {'!' if q else ''}{name(l)})")
    for h, (s, pol) in enumerate(outs):
        print(f"  y{h} = {'!' if pol else ''}{name(s)}")


def read_journal(path, task, k):
    done = set()
    if path is None:
        return done
    try:
        with open(path) as f:
            for line in f:
                parts = line.split()
                if len(parts) >= 3 and parts[0] == task and int(parts[1]) == k:
                    done.add(tuple(int(v) for v in parts[2].split(",")))
    except FileNotFoundError:
        pass
    return done


def run_k(pool, task, k, distinct, first, verbose, journal=None):
    n, m, table = TASKS[task]()
    top = nontrivial_outputs(n, m, table)
    widest = max(support(n, len(table), col) for col in output_columns(n, m, table))
    depth_min = ceil(log2(widest)) if widest > 1 else 1
    family = fences(k, top, depth_min)
    family.sort(key=lambda f: (len(f), f))
    proven = read_journal(journal, task, k)
    jobs = [(task, f, distinct, first) for f in family if f not in proven]
    if proven:
        print(f"  k={k:2d}  {len(family) - len(jobs)} of {len(family)} fences already UNSAT in {journal}", flush=True)
    begin = time.time()
    cpu = 0.0
    slowest = (0.0, None)
    done = 0
    for levels, sat, elapsed, clauses, circuit in pool.imap_unordered(solve_fence, jobs):
        done += 1
        cpu += elapsed
        slowest = max(slowest, (elapsed, levels))
        if journal is not None and not sat:
            with open(journal, "a") as f:
                f.write(f"{task} {k} {','.join(map(str, levels))} {elapsed:.1f}\n")
        if verbose:
            print(f"    {levels}  {'SAT' if sat else 'UNSAT'}  {elapsed:7.1f} s  clauses={clauses}", flush=True)
        if sat:
            wall = time.time() - begin
            print(f"  k={k:2d}  fences={len(family):5d}  SAT on {levels} after {done} fences  "
                  f"wall {wall:7.1f} s  cpu {cpu:8.1f} s", flush=True)
            return circuit
    wall = time.time() - begin
    print(f"  k={k:2d}  fences={len(family):5d}  UNSAT  wall {wall:7.1f} s  cpu {cpu:8.1f} s  "
          f"slowest {slowest[0]:6.1f} s {slowest[1]}", flush=True)
    return None


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("task")
    parser.add_argument("k_from", type=int)
    parser.add_argument("k_to", type=int)
    parser.add_argument("-w", "--workers", type=int, default=8)
    parser.add_argument("--distinct", action="store_true")
    parser.add_argument("--no-symmetry", action="store_true")
    parser.add_argument("-v", "--verbose", action="store_true")
    parser.add_argument("-j", "--journal")
    args = parser.parse_args()

    n, m, table = TASKS[args.task]()
    first = None
    if not args.no_symmetry:
        group = symmetry_group(n, m, table)
        first = first_options(n, group)
        print(f"  input symmetry group of order {len(group)}, {len(first)} of {4 * n * (n - 1) // 2} first gate options", flush=True)
        if len(group) == 1:
            first = None
    print(f"{args.task}: AIG exact synthesis over fences, {args.workers} workers", flush=True)
    with Pool(args.workers) as pool:
        for k in range(args.k_from, args.k_to + 1):
            circuit = run_k(pool, args.task, k, args.distinct, first, args.verbose, args.journal)
            if circuit is None:
                continue
            gates, outs = circuit
            print_circuit(n, gates, outs)
            print("  check:", "OK" if check(n, m, table, gates, outs) else "WRONG", flush=True)
            pool.terminate()
            return
    print("  no circuit up to k =", args.k_to)


if __name__ == "__main__":
    main()
