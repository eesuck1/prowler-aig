import sys
import time
from itertools import combinations

from pysat.solvers import Solver

from ee_exact import TASKS, Encoder

TASK = "mul2"
K_FROM = 1
K_TO = 16
SOLVER = "cadical153"


def encode(n, m, table, k):
    rows = len(table)
    enc = Encoder()
    x = [[enc.var() for _ in range(rows)] for _ in range(k)]
    choices = []
    choose = []

    def literal(signal, polarity, t):
        if signal < n:
            value = ((t >> signal) & 1) ^ polarity
            return None, value
        var = x[signal - n][t]
        return (-var if polarity else var), None

    for i in range(k):
        options = [(j, l, p, q) for j, l in combinations(range(n + i), 2) for p in (0, 1) for q in (0, 1)]
        variables = [enc.var() for _ in options]
        choices.append(options)
        choose.append(variables)
        enc.exactly_one(variables)

        for (j, l, p, q), c in zip(options, variables):
            for t in range(rows):
                g = x[i][t]
                la, va = literal(j, p, t)
                lb, vb = literal(l, q, t)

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

    outputs = []
    for h in range(m):
        options = [(s, pol) for s in range(n + k) for pol in (0, 1)]
        variables = [enc.var() for _ in options]
        outputs.append((options, variables))
        enc.exactly_one(variables)
        for (s, pol), o in zip(options, variables):
            for t in range(rows):
                bit = (table[t] >> h) & 1
                lit, value = literal(s, pol, t)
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

    for i in range(k):
        for i2 in range(i + 1, k):
            index = {opt: c for opt, c in zip(choices[i2], choose[i2])}
            for opt, c in zip(choices[i], choose[i]):
                if opt in index:
                    enc.add([-c, -index[opt]])

    order = {}
    for i in range(k):
        for opt in choices[i]:
            order.setdefault(opt, len(order))
    for i in range(k - 1):
        for opt, c in zip(choices[i], choose[i]):
            for opt2, c2 in zip(choices[i + 1], choose[i + 1]):
                if n + i in (opt2[0], opt2[1]):
                    continue
                if order[opt2] <= order[opt]:
                    enc.add([-c, -c2])

    return enc, choices, choose, outputs


def synthesize_aig(n, m, table, k_max, k_from=1, verbose=True):
    for k in range(k_from, k_max + 1):
        enc, choices, choose, outputs = encode(n, m, table, k)
        start = time.time()
        with Solver(name=SOLVER, bootstrap_with=enc.clauses) as solver:
            sat = solver.solve()
            if verbose:
                print(f"  k={k:2d}  vars={enc.count:7d}  clauses={len(enc.clauses):9d}  {'SAT' if sat else 'UNSAT'}  {time.time() - start:7.1f} s", flush=True)
            if not sat:
                continue
            model = set(lit for lit in solver.get_model() if lit > 0)
            gates = [next(opt for opt, c in zip(choices[i], choose[i]) if c in model) for i in range(k)]
            outs = [next(opt for opt, o in zip(options, variables) if o in model) for options, variables in outputs]
            return gates, outs
    return None


def check(n, m, table, gates, outs):
    for t in range(len(table)):
        values = [(t >> j) & 1 for j in range(n)]
        for j, l, p, q in gates:
            values.append((values[j] ^ p) & (values[l] ^ q))
        for h, (s, pol) in enumerate(outs):
            if (values[s] ^ pol) != ((table[t] >> h) & 1):
                return False
    return True


def main():
    task = sys.argv[1] if len(sys.argv) > 1 else TASK
    k_from = int(sys.argv[2]) if len(sys.argv) > 2 else K_FROM
    k_to = int(sys.argv[3]) if len(sys.argv) > 3 else K_TO
    n, m, table = TASKS[task]()
    print(f"{task}: AIG exact synthesis")
    result = synthesize_aig(n, m, table, k_to, k_from)
    if result is None:
        print("  no circuit up to k =", k_to)
        return
    gates, outs = result
    names = [f"x{j}" for j in range(n)]
    for i, (j, l, p, q) in enumerate(gates):
        a = ("!" if p else "") + (names[j] if j < n else f"g{j - n}")
        b = ("!" if q else "") + (names[l] if l < n else f"g{l - n}")
        print(f"  g{i} = AND({a}, {b})")
    for h, (s, pol) in enumerate(outs):
        print(f"  y{h} = {'!' if pol else ''}{names[s] if s < n else f'g{s - n}'}")
    print("  check:", "OK" if check(n, m, table, gates, outs) else "WRONG")


if __name__ == "__main__":
    main()
