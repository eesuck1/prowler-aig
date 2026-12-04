import sys
import time
from itertools import combinations_with_replacement

from pysat.card import CardEnc, EncType
from pysat.solvers import Solver

TASK = "mul2"
K_FROM = 1
K_TO = 13
SOLVER = "cadical153"


def truth_mul(bits):
    rows = []
    for row in range(1 << (2 * bits)):
        a = row & ((1 << bits) - 1)
        b = row >> bits
        rows.append(a * b)
    return 2 * bits, 2 * bits, rows


def truth_add(bits):
    rows = []
    for row in range(1 << (2 * bits + 1)):
        a = row & ((1 << bits) - 1)
        b = (row >> bits) & ((1 << bits) - 1)
        c = row >> (2 * bits)
        rows.append(a + b + c)
    return 2 * bits + 1, bits + 1, rows


def truth_div(bits):
    rows = []
    mask = (1 << bits) - 1
    for row in range(1 << (2 * bits)):
        a = row & mask
        b = row >> bits
        q = mask if b == 0 else a // b
        r = a if b == 0 else a % b
        rows.append(q | (r << bits))
    return 2 * bits, 2 * bits, rows


def truth_xor():
    return 2, 1, [(r & 1) ^ (r >> 1) for r in range(4)]


def truth_select(data_bits, select_bits, shift):
    rows = []
    for row in range(1 << (data_bits + select_bits)):
        d = row & ((1 << data_bits) - 1)
        s = row >> data_bits
        if shift == "left":
            rows.append((d << s) & ((1 << data_bits) - 1))
        elif shift == "right":
            rows.append(d >> s)
        elif shift == "rotate":
            rows.append(((d << s) | (d >> (data_bits - s))) & ((1 << data_bits) - 1))
        else:
            rows.append((d >> s) & 1)
    return data_bits + select_bits, data_bits if shift else 1, rows


TASKS = {
    "xor": truth_xor,
    "add1": lambda: truth_add(1),
    "mul2": lambda: truth_mul(2),
    "div2": lambda: truth_div(2),
    "mux2": lambda: truth_select(2, 1, None),
    "mux4": lambda: truth_select(4, 2, None),
    "shl4": lambda: truth_select(4, 2, "left"),
    "shr4": lambda: truth_select(4, 2, "right"),
    "rol4": lambda: truth_select(4, 2, "rotate"),
    "sqr4": lambda: (4, 6, [((r * r) >> 2) for r in range(16)]),
    "pop4": lambda: (4, 3, [bin(r).count("1") for r in range(16)]),
    "pop8": lambda: (8, 4, [bin(r).count("1") for r in range(256)]),
}


class Encoder:
    def __init__(self):
        self.count = 0
        self.clauses = []

    def var(self):
        self.count += 1
        return self.count

    def add(self, clause):
        self.clauses.append(clause)

    def exactly_one(self, literals):
        if not literals:
            self.add([])
            return
        encoded = CardEnc.equals(lits=list(literals), bound=1, top_id=self.count, encoding=EncType.seqcounter)
        self.count = max(self.count, encoded.nv)
        self.clauses.extend(encoded.clauses)


def encode(n, m, table, k):
    rows = len(table)
    enc = Encoder()

    def input_value(j, t):
        return (t >> j) & 1

    x = [[enc.var() for _ in range(rows)] for _ in range(k)]
    pairs = []
    choose = []

    for i in range(k):
        signals = n + i
        gate_pairs = list(combinations_with_replacement(range(signals), 2))
        gate_vars = [enc.var() for _ in gate_pairs]
        pairs.append(gate_pairs)
        choose.append(gate_vars)
        enc.exactly_one(gate_vars)

        for (j, l), c in zip(gate_pairs, gate_vars):
            for t in range(rows):
                literals_j = None if j < n else x[j - n][t]
                literals_l = None if l < n else x[l - n][t]
                out = x[i][t]

                if j < n and l < n:
                    value = 1 - (input_value(j, t) & input_value(l, t))
                    enc.add([-c, out if value else -out])
                    continue

                if j < n:
                    j, l = l, j
                    literals_j, literals_l = literals_l, literals_j

                if l < n:
                    if input_value(l, t) == 0:
                        enc.add([-c, out])
                    else:
                        enc.add([-c, literals_j, out])
                        enc.add([-c, -literals_j, -out])
                    continue

                enc.add([-c, literals_j, out])
                enc.add([-c, literals_l, out])
                enc.add([-c, -literals_j, -literals_l, -out])

    outputs = []
    for h in range(m):
        out_vars = [enc.var() for _ in range(k)]
        outputs.append(out_vars)
        enc.exactly_one(out_vars)
        for i, o in enumerate(out_vars):
            for t in range(rows):
                bit = (table[t] >> h) & 1
                enc.add([-o, x[i][t] if bit else -x[i][t]])

    for i in range(k):
        users = [outputs[h][i] for h in range(m)]
        for later in range(i + 1, k):
            for (j, l), c in zip(pairs[later], choose[later]):
                if j == n + i or l == n + i:
                    users.append(c)
        enc.add(users)

    pair_index = {}
    for i in range(k):
        for p in pairs[i]:
            pair_index.setdefault(p, len(pair_index))

    for i in range(k):
        for i2 in range(i + 1, k):
            for p, c in zip(pairs[i], choose[i]):
                for p2, c2 in zip(pairs[i2], choose[i2]):
                    if p == p2:
                        enc.add([-c, -c2])

    for i in range(k - 1):
        for p, c in zip(pairs[i], choose[i]):
            for q, c2 in zip(pairs[i + 1], choose[i + 1]):
                if n + i in q:
                    continue
                if pair_index[q] <= pair_index[p]:
                    enc.add([-c, -c2])

    return enc, x, pairs, choose, outputs


def name(n, signal):
    return f"x{signal}" if signal < n else f"g{signal - n}"


def solve(task, k):
    n, m, table = TASKS[task]()
    enc, x, pairs, choose, outputs = encode(n, m, table, k)
    start = time.time()

    with Solver(name=SOLVER, bootstrap_with=enc.clauses) as solver:
        sat = solver.solve()
        elapsed = time.time() - start
        print(f"{task}: k={k:2d}  vars={enc.count:6d}  clauses={len(enc.clauses):8d}  "
              f"{'SAT' if sat else 'UNSAT'}  {elapsed:8.1f} s", flush=True)

        if not sat:
            return False

        model = set(lit for lit in solver.get_model() if lit > 0)
        for i in range(k):
            for (j, l), c in zip(pairs[i], choose[i]):
                if c in model:
                    print(f"  g{i} = NAND({name(n, j)}, {name(n, l)})")
        for h in range(m):
            for i, o in enumerate(outputs[h]):
                if o in model:
                    print(f"  y{h} = g{i}")
        return True


def synthesize(n, m, table, k_max, verbose=True):
    for k in range(1, k_max + 1):
        enc, x, pairs, choose, outputs = encode(n, m, table, k)
        start = time.time()
        with Solver(name=SOLVER, bootstrap_with=enc.clauses) as solver:
            sat = solver.solve()
            if verbose:
                print(f"  k={k:2d}  {'SAT' if sat else 'UNSAT'}  {time.time() - start:6.1f} s", flush=True)
            if not sat:
                continue
            model = set(lit for lit in solver.get_model() if lit > 0)
            gates = [next(p for p, c in zip(pairs[i], choose[i]) if c in model) for i in range(k)]
            outs = [next(i for i, o in enumerate(outputs[h]) if o in model) for h in range(m)]
            return gates, outs
    return None


def main():
    task = sys.argv[1] if len(sys.argv) > 1 else TASK
    k_from = int(sys.argv[2]) if len(sys.argv) > 2 else K_FROM
    k_to = int(sys.argv[3]) if len(sys.argv) > 3 else K_TO

    for k in range(k_from, k_to + 1):
        if solve(task, k):
            break


if __name__ == "__main__":
    main()
