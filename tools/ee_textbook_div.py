import sys

from ee_exact import synthesize

BITS = 3


def cell_from_sat(n, m, truth):
    table = [truth(row) for row in range(1 << n)]
    gates, outs = synthesize(n, m, table, 12, verbose=False)
    return gates, outs


class Circuit:
    def __init__(self, inputs, simplify):
        self.inputs = inputs
        self.simplify = simplify
        self.gates = []
        self.cache = {}

    def nand(self, a, b):
        if self.simplify:
            if a == 0 or b == 0:
                return 1
            if a == 1:
                return self.nand(b, b)
            if b == 1:
                return self.nand(a, a)
            if isinstance(a, tuple) and isinstance(b, tuple):
                key = (min(a, b), max(a, b))
                if key in self.cache:
                    return self.cache[key]
                if a == b and a[0] == "g" and self.gates[a[1]][0] == self.gates[a[1]][1] and False:
                    pass
        self.gates.append((a, b))
        signal = ("g", len(self.gates) - 1)
        if self.simplify and isinstance(a, tuple) and isinstance(b, tuple):
            self.cache[(min(a, b), max(a, b))] = signal
        if self.simplify and a == b and a[0] == "g":
            inner = self.gates[a[1]]
            if inner[0] == inner[1] and False:
                pass
        return signal

    def cell(self, body, inputs):
        gates, outs = body
        n = len(inputs)
        local = list(inputs)
        for j, l in gates:
            local.append(self.nand(local[j], local[l]))
        return [local[n + i] for i in outs]

    def evaluate(self, outputs, row):
        values = {}

        def value(signal):
            if signal in (0, 1):
                return signal
            if signal[0] == "in":
                return (row >> signal[1]) & 1
            return values[signal[1]]

        for i, (a, b) in enumerate(self.gates):
            values[i] = 1 - (value(a) & value(b))
        return [value(s) for s in outputs]

    def live_count(self, outputs):
        live = set()
        stack = [s for s in outputs if isinstance(s, tuple) and s[0] == "g"]
        while stack:
            s = stack.pop()
            if s[1] in live:
                continue
            live.add(s[1])
            for t in self.gates[s[1]]:
                if isinstance(t, tuple) and t[0] == "g":
                    stack.append(t)
        return len(live)


def full_subtractor(v):
    a, b, c = v & 1, (v >> 1) & 1, (v >> 2) & 1
    d = a - b - c
    return (d & 1) | ((1 if d < 0 else 0) << 1)


def mux(v):
    s, x, y = v & 1, (v >> 1) & 1, (v >> 2) & 1
    return x if s else y


def build(bits, simplify, fs, mx):
    c = Circuit(2 * bits, simplify)
    a = [("in", i) for i in range(bits)]
    b = [("in", bits + i) for i in range(bits)] + [0]
    remainder = [0] * bits
    quotient = [None] * bits

    for i in range(bits - 1, -1, -1):
        shifted = [a[i]] + remainder
        borrow = 0
        difference = []
        for k in range(bits + 1):
            d, borrow = c.cell(fs, [shifted[k], b[k], borrow])
            difference.append(d)
        keep = borrow
        quotient[i] = c.nand(keep, keep) if not (simplify and keep in (0, 1)) else 1 - keep
        remainder = [c.cell(mx, [keep, shifted[k], difference[k]])[0] for k in range(bits)]

    outputs = quotient + remainder
    return c, outputs


def check(c, outputs, bits):
    mask = (1 << bits) - 1
    for row in range(1 << (2 * bits)):
        a, b = row & mask, row >> bits
        q, r = (mask, a) if b == 0 else (a // b, a % b)
        expected = [(q >> i) & 1 for i in range(bits)] + [(r >> i) & 1 for i in range(bits)]
        if c.evaluate(outputs, row) != expected:
            return False
    return True


def main():
    bits = int(sys.argv[1]) if len(sys.argv) > 1 else BITS
    fs = cell_from_sat(3, 2, full_subtractor)
    mx = cell_from_sat(3, 1, mux)
    print(f"full subtractor: {len(fs[0])} NAND, mux 2:1: {len(mx[0])} NAND")
    cells = bits * (bits + 1)
    print(f"cells: {bits} stages x {bits + 1} subtractors + {bits * bits} muxes")
    print(f"raw cell count: {cells} x {len(fs[0])} + {bits * bits} x {len(mx[0])} + {bits} NOT = "
          f"{cells * len(fs[0]) + bits * bits * len(mx[0]) + bits} NAND")

    for simplify in (False, True):
        c, outputs = build(bits, simplify, fs, mx)
        ok = check(c, outputs, bits)
        label = "constants folded, duplicates merged" if simplify else "as built"
        print(f"{label}: {c.live_count(outputs)} NAND, correct: {ok}")


if __name__ == "__main__":
    main()
