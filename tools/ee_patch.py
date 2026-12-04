import struct
import sys
import time
from itertools import combinations
from pathlib import Path

from pysat.solvers import Solver

from ee_exact import Encoder
from ee_view import MAGIC, REF_ZERO, VERSION, load
from ee_yosys import truth_of

SOLVER = "cadical153"
PATCH_K = 5
WINDOW_LEAVES = 6
WINDOW_NODES = 8
BUDGET = 200000


class Aig:
    def __init__(self, n, names, widths, out_names, out_widths, nodes, outputs):
        self.n = n
        self.names = names
        self.widths = widths
        self.out_names = out_names
        self.out_widths = out_widths
        self.nodes = nodes
        self.outputs = outputs

    def signal_count(self):
        return self.n + len(self.nodes)

    def columns(self, rows):
        cols = [0] * self.signal_count()
        for j in range(self.n):
            cols[j] = sum(((t >> j) & 1) << t for t in range(rows))
        full = (1 << rows) - 1
        for i, (x, y) in enumerate(self.nodes):
            cols[self.n + i] = lit(cols, x, full) & lit(cols, y, full)
        return cols

    def output_columns(self, rows):
        cols = self.columns(rows)
        full = (1 << rows) - 1
        return [lit(cols, o, full) for o in self.outputs]

    def active(self):
        used = [False] * len(self.nodes)
        stack = [s for s, _ in self.outputs if s >= self.n]
        while stack:
            s = stack.pop()
            if s < 0 or used[s - self.n]:
                continue
            used[s - self.n] = True
            for t, _ in self.nodes[s - self.n]:
                if t >= self.n:
                    stack.append(t)
        return used

    def cost(self):
        return sum(self.active())

    def compact(self):
        order = topological(self)
        used = self.active()
        remap = {j: j for j in range(self.n)}
        remap[-1] = -1
        nodes = []
        for s in order:
            if not used[s - self.n]:
                continue
            (x, p), (y, q) = self.nodes[s - self.n]
            remap[s] = self.n + len(nodes)
            nodes.append(((remap[x], p), (remap[y], q)))
        self.nodes = nodes
        self.outputs = [(remap[s], p) for s, p in self.outputs]


def lit(cols, ref, full):
    s, p = ref
    v = 0 if s < 0 else cols[s]
    return full ^ v if p else v


def topological(aig):
    state = {}
    order = []

    def visit(s):
        if s < aig.n or state.get(s) == 2:
            return
        assert state.get(s) != 1, "cycle"
        state[s] = 1
        for t, _ in aig.nodes[s - aig.n]:
            visit(t)
        state[s] = 2
        order.append(s)

    for i in range(len(aig.nodes)):
        visit(aig.n + i)
    return order


def from_dump(path):
    c = load(path)
    assert all(c.modules[f].name in ("AND",) for f, _ in c.nodes), "flat AND circuits only"
    starts = []
    position = 0
    for w in c.input_widths:
        starts.append(position)
        position += w
    n = position

    def convert(ref):
        ident, port, offset, inv = ref
        if ident == REF_ZERO:
            return (-1, inv)
        if ident < c.input_count:
            return (starts[ident] + offset, inv)
        return (n + ident - c.input_count, inv)

    nodes = [tuple(convert(r) for r in ins) for _, ins in c.nodes]
    outputs = [convert(r) for r in c.outputs]
    return Aig(n, c.input_names, c.input_widths, c.output_names, c.output_widths, nodes, outputs)


def to_dump(aig, path):
    starts = []
    position = 0
    for w in aig.widths:
        starts.append(position)
        position += w

    def convert(ref):
        s, p = ref
        if s < 0:
            return (REF_ZERO, 0, 0, p)
        if s < aig.n:
            port = max(i for i, st in enumerate(starts) if st <= s)
            return (port, 0, s - starts[port], p)
        return (len(aig.widths) + s - aig.n, 0, 0, p)

    out = bytearray()
    u8 = lambda v: out.extend(struct.pack("<B", v))
    u16 = lambda v: out.extend(struct.pack("<H", v))
    u32 = lambda v: out.extend(struct.pack("<I", v))

    def string(text):
        data = text.encode()
        u8(len(data))
        out.extend(data)

    def ref(r):
        ident, port, offset, inv = r
        u16(ident)
        u8(port)
        u8(offset)
        u8(inv)

    out.extend(MAGIC)
    u32(VERSION)
    for v in (len(aig.widths), len(aig.nodes), len(aig.out_widths), len(aig.outputs), 1):
        u32(v)
    for name in aig.names:
        string(name)
    for w in aig.widths:
        u8(w)
    for name in aig.out_names:
        string(name)
    for w in aig.out_widths:
        u8(w)
    string("AND")
    u8(2), u8(1), u8(1), u8(1), u8(1), u8(0)
    u32(1)
    u32(1)
    out.extend(struct.pack("<Q", 0x8))
    for x, y in aig.nodes:
        u8(0)
        u8(2)
        ref(convert(x))
        ref(convert(y))
    for o in aig.outputs:
        ref(convert(o))
    Path(path).write_bytes(bytes(out))


def synthesize(base, rows, targets, k, budget=BUDGET):
    m = len(base)
    enc = Encoder()
    x = [[enc.var() for _ in range(rows)] for _ in range(k)]
    choices, choose = [], []

    def value(signal, polarity, t):
        if signal < m:
            return None, ((base[signal] >> t) & 1) ^ polarity
        v = x[signal - m][t]
        return (-v if polarity else v), None

    for i in range(k):
        options = [(j, l, p, q) for j, l in combinations(range(m + i), 2) for p in (0, 1) for q in (0, 1)]
        variables = [enc.var() for _ in options]
        choices.append(options)
        choose.append(variables)
        enc.exactly_one(variables)
        for (j, l, p, q), c in zip(options, variables):
            for t in range(rows):
                g = x[i][t]
                la, va = value(j, p, t)
                lb, vb = value(l, q, t)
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
    for target, care in targets:
        options = [(s, pol) for s in range(m + k) for pol in (0, 1)]
        variables = [enc.var() for _ in options]
        outputs.append((options, variables))
        enc.exactly_one(variables)
        for (s, pol), o in zip(options, variables):
            for t in range(rows):
                if not (care >> t) & 1:
                    continue
                bit = (target >> t) & 1
                literal, known = value(s, pol, t)
                if literal is None:
                    if known != bit:
                        enc.add([-o])
                        break
                    continue
                enc.add([-o, literal if bit else -literal])

    for i in range(k):
        users = []
        for options, variables in outputs:
            users += [o for (s, pol), o in zip(options, variables) if s == m + i]
        for later in range(i + 1, k):
            users += [c for (j, l, p, q), c in zip(choices[later], choose[later]) if m + i in (j, l)]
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
                if m + i in (opt2[0], opt2[1]):
                    continue
                if order[opt2] <= order[opt]:
                    enc.add([-c, -c2])

    with Solver(name=SOLVER, bootstrap_with=enc.clauses) as solver:
        solver.conf_budget(budget)
        result = solver.solve_limited()
        if result is not True:
            return result
        model = set(v for v in solver.get_model() if v > 0)
        gates = [next(opt for opt, c in zip(choices[i], choose[i]) if c in model) for i in range(k)]
        outs = [next(opt for opt, o in zip(options, variables) if o in model) for options, variables in outputs]
        return gates, outs


def patch(aig, truth_cols, rows, log):
    full = (1 << rows) - 1
    for h in range(len(aig.outputs)):
        cols = aig.columns(rows)
        if lit(cols, aig.outputs[h], full) == truth_cols[h]:
            continue
        signals = [j for j in range(aig.n)] + [aig.n + i for i, a in enumerate(aig.active()) if a]
        base = [cols[s] for s in signals]
        for k in range(1, PATCH_K + 1):
            start = time.time()
            result = synthesize(base, rows, [(truth_cols[h], full)], k)
            log(f"  patch output {h}: k={k} {'SAT' if result not in (False, None) else ('UNSAT' if result is False else 'unknown')} {time.time() - start:.1f} s")
            if result in (False, None):
                continue
            gates, outs = result
            first_new = aig.n + len(aig.nodes)
            ref = lambda s: signals[s] if s < len(signals) else first_new + (s - len(signals))
            for j, l, p, q in gates:
                aig.nodes.append(((ref(j), p), (ref(l), q)))
            s, pol = outs[0]
            aig.outputs[h] = (ref(s), pol)
            break
    aig.compact()


def consumers(aig):
    users = {s: [] for s in range(aig.signal_count())}
    for i, (x, y) in enumerate(aig.nodes):
        for t, _ in (x, y):
            if t >= 0:
                users[t].append(aig.n + i)
    return users


def depends(aig, start, window):
    seen = set()
    stack = [start]
    while stack:
        s = stack.pop()
        if s < aig.n or s in seen:
            continue
        seen.add(s)
        for t, _ in aig.nodes[s - aig.n]:
            if t in window:
                return True
            stack.append(t)
    return False


def window_from(aig, seed, users, size):
    window = [seed]
    members = {seed}
    frontier = 0
    while len(window) < size and frontier < len(window):
        s = window[frontier]
        frontier += 1
        neighbours = [t for t, _ in aig.nodes[s - aig.n] if t >= aig.n] + users[s]
        for t in neighbours:
            if t not in members and len(window) < size:
                members.add(t)
                window.append(t)
    return members


def try_window(aig, members, rows, log):
    users = consumers(aig)
    full = (1 << rows) - 1
    leaves = sorted({t for s in members for t, _ in aig.nodes[s - aig.n] if t not in members and t >= 0})
    if len(leaves) > WINDOW_LEAVES or len(members) < 3:
        return False
    if any(depends(aig, leaf, members) for leaf in leaves):
        return False
    roots = sorted(s for s in members if any(u not in members for u in users[s]) or any(o == s for o, _ in aig.outputs))
    cols = aig.columns(rows)
    patterns = {}
    for t in range(rows):
        key = tuple((cols[l] >> t) & 1 for l in leaves)
        patterns.setdefault(key, t)
    keys = list(patterns)
    count = len(keys)
    base = [sum(key[i] << r for r, key in enumerate(keys)) for i in range(len(leaves))]
    targets = []
    for root in roots:
        column = sum(((cols[root] >> patterns[key]) & 1) << r for r, key in enumerate(keys))
        targets.append((column, (1 << count) - 1))
    size = len(members)
    best = None
    for k in range(1, size):
        result = synthesize(base, count, targets, k)
        if result not in (False, None):
            best = (k, result)
            break
    if best is None:
        return False
    k, (gates, outs) = best
    before = aig.output_columns(rows)
    saved_nodes, saved_outputs = list(aig.nodes), list(aig.outputs)
    first_new = aig.n + len(aig.nodes)
    for j, l, p, q in gates:
        ref = lambda s: leaves[s] if s < len(leaves) else first_new + (s - len(leaves))
        aig.nodes.append(((ref(j), p), (ref(l), q)))
    replace = {}
    for root, (s, pol) in zip(roots, outs):
        replace[root] = (leaves[s] if s < len(leaves) else first_new + (s - len(leaves)), pol)
    aig.nodes = [tuple((replace[t][0], replace[t][1] ^ p) if t in replace else (t, p) for t, p in node) for node in aig.nodes]
    aig.outputs = [(replace[s][0], replace[s][1] ^ p) if s in replace else (s, p) for s, p in aig.outputs]
    aig.compact()
    if aig.output_columns(rows) != before:
        aig.nodes, aig.outputs = saved_nodes, saved_outputs
        log("  window replacement changed outputs, reverted")
        return False
    log(f"  window {size} nodes, {len(leaves)} leaves, {len(roots)} roots, {count} patterns -> {k} gates")
    return True


def optimize(aig, rows, log):
    improved = True
    while improved:
        improved = False
        for size in range(WINDOW_NODES, 2, -1):
            users = consumers(aig)
            active = [aig.n + i for i, a in enumerate(aig.active()) if a]
            for seed in active:
                if seed - aig.n >= len(aig.nodes):
                    continue
                members = window_from(aig, seed, users, size)
                if len(members) < size:
                    continue
                cost = aig.cost()
                if try_window(aig, members, rows, log) and aig.cost() < cost:
                    log(f"  cost {cost} -> {aig.cost()}")
                    improved = True
                    break
            if improved:
                break


def main():
    global WINDOW_LEAVES, WINDOW_NODES
    task, source, target = sys.argv[1], sys.argv[2], sys.argv[3]
    if len(sys.argv) > 5:
        WINDOW_LEAVES, WINDOW_NODES = int(sys.argv[4]), int(sys.argv[5])
    n_in, n_out, truth = truth_of(task)
    rows = 1 << n_in
    aig = from_dump(source)
    aig.compact()
    truth_cols = [sum(((truth(t) >> h) & 1) << t for t in range(rows)) for h in range(n_out)]
    wrong = sum(bin(c ^ w).count("1") for c, w in zip(aig.output_columns(rows), truth_cols))
    print(f"{task}: {source}: {aig.cost()} AND, {wrong} wrong bits", flush=True)
    log = lambda text: print(text, flush=True)
    start = time.time()
    if wrong:
        patch(aig, truth_cols, rows, log)
    optimize(aig, rows, log)
    wrong = sum(bin(c ^ w).count("1") for c, w in zip(aig.output_columns(rows), truth_cols))
    print(f"result: {aig.cost()} AND, {wrong} wrong bits, {time.time() - start:.0f} s", flush=True)
    to_dump(aig, target)
    check = from_dump(target)
    assert check.output_columns(rows) == aig.output_columns(rows)


if __name__ == "__main__":
    main()
