import struct
from pathlib import Path

from ee_exact import synthesize
from ee_exact_aig import synthesize_aig
from ee_view import load

PROJECT_DIR = Path(__file__).resolve().parent.parent
ASSETS_DIR = PROJECT_DIR / "assets"
COST_AIG = True
OUT_PATH = ASSETS_DIR / "library" / "base.lib"
CORE_PATH = ASSETS_DIR / "library" / "core.lib"
CORE = ("XOR", "HA", "FA") if COST_AIG else ("NOT", "AND", "OR", "XOR", "HA", "FA")

MAGIC = 0x424C4545
VERSION = 3
NAND = 0
SAT_LIMIT = 10
AIG_LIMIT = 16


def ref(ident, port=0, offset=0, inverted=0):
    return (ident, port, offset, inverted)


def bits_of(value, count):
    return [(value >> i) & 1 for i in range(count)]


def gate_truth(name):
    return {
        "NOT": lambda v: (~v) & 1,
        "AND": lambda v: (v & 1) & (v >> 1),
        "OR": lambda v: (v & 1) | (v >> 1),
        "NOR": lambda v: 1 - ((v & 1) | (v >> 1)),
        "XOR": lambda v: (v & 1) ^ (v >> 1),
        "XNOR": lambda v: 1 - ((v & 1) ^ (v >> 1)),
    }[name]


def truth_ha(v):
    a, b = v & 1, v >> 1
    return (a ^ b) | ((a & b) << 1)


def truth_add(bits):
    def f(v):
        mask = (1 << bits) - 1
        return (v & mask) + ((v >> bits) & mask) + (v >> (2 * bits))
    return f


def truth_mul2(v):
    return (v & 3) * (v >> 2)


def truth_div2(v):
    a, b = v & 3, v >> 2
    q, r = (3, a) if b == 0 else (a // b, a % b)
    return q | (r << 2)


class Library:
    def __init__(self):
        self.modules = [dict(name="AND" if COST_AIG else "NAND", inputs=[1, 1], outputs=[1], nodes=None, out_refs=None)]

    def index(self, name):
        return next(i for i, m in enumerate(self.modules) if m["name"] == name)

    def add(self, name, inputs, outputs, nodes, out_refs):
        self.modules.append(dict(name=name, inputs=inputs, outputs=outputs, nodes=nodes, out_refs=out_refs))
        return len(self.modules) - 1

    def evaluate(self, index, in_bits):
        module = self.modules[index]
        if index == NAND:
            gate = in_bits[0] & in_bits[1]
            return [gate if COST_AIG else 1 - gate]

        signals = {}
        cursor = 0
        for port, width in enumerate(module["inputs"]):
            signals[(port, 0)] = in_bits[cursor:cursor + width]
            cursor += width

        base = len(module["inputs"])

        def read(r, width):
            return [v ^ r[3] for v in signals[(r[0], r[1])][r[2]:r[2] + width]]

        for i, (function, refs) in enumerate(module["nodes"]):
            child = self.modules[function]
            values = []
            for k, r in enumerate(refs):
                values += read(r, child["inputs"][k])
            out = self.evaluate(function, values)
            cursor = 0
            for port, width in enumerate(child["outputs"]):
                signals[(base + i, port)] = out[cursor:cursor + width]
                cursor += width

        return [read(r, 1)[0] for r in module["out_refs"]]

    def cost(self, index):
        if index == NAND:
            return 1
        total = 0
        for function, refs in self.modules[index]["nodes"]:
            if COST_AIG and function == NAND and refs[0] == refs[1]:
                continue
            total += self.cost(function)
        return total

    def verify(self, index, truth):
        module = self.modules[index]
        n = sum(module["inputs"])
        m = sum(module["outputs"])
        for row in range(1 << n):
            if self.evaluate(index, bits_of(row, n)) != bits_of(truth(row), m):
                return False
        return True


def bit_ref(widths, bit):
    for port, width in enumerate(widths):
        if bit < width:
            return ref(port, 0, bit)
        bit -= width
    raise ValueError(bit)


def aig_to_nand(inputs, n, gates, outs):
    base = len(inputs)
    nodes = []

    def literal(s, invert):
        if s < n:
            return bit_ref(inputs, s)[:3] + (invert,)
        return ref(base + s - n, 0, 0, invert)

    for j, l, p, q in gates:
        nodes.append((NAND, [literal(j, p), literal(l, q)]))

    return nodes, [literal(s, pol) for s, pol in outs]


def from_sat(lib, name, inputs, outputs, truth):
    n, m = sum(inputs), sum(outputs)
    table = [truth(row) for row in range(1 << n)]
    print(f"{name}: exact synthesis{' (AIG)' if COST_AIG else ''}")
    if COST_AIG:
        gates, outs = synthesize_aig(n, m, table, AIG_LIMIT)
        nodes, out_refs = aig_to_nand(inputs, n, gates, outs)
        return lib.add(name, inputs, outputs, nodes, out_refs)
    gates, outs = synthesize(n, m, table, SAT_LIMIT)
    base = len(inputs)

    def signal(s):
        return bit_ref(inputs, s) if s < n else ref(base + s - n)

    nodes = [(NAND, [signal(j), signal(l)]) for j, l in gates]
    out_refs = [ref(base + i) for i in outs]
    return lib.add(name, inputs, outputs, nodes, out_refs)


def from_dump(lib, name, path):
    circuit = load(path)
    gate = "AND" if COST_AIG else "NAND"
    assert all(circuit.modules[f].name == gate for f, _ in circuit.nodes), f"{path} is not a flat {gate} circuit"
    nodes = [(NAND, list(refs)) for _, refs in circuit.nodes]
    return lib.add(name, list(circuit.input_widths), list(circuit.output_widths), nodes, list(circuit.outputs))


def write(lib, path):
    def string(text):
        raw = text.encode()
        return struct.pack("<B", len(raw)) + raw

    def pack_ref(r):
        return struct.pack("<HBBB", *r)

    data = struct.pack("<IIII", MAGIC, VERSION, 0x8 if COST_AIG else 0x7, len(lib.modules) - 1)
    for module in lib.modules[1:]:
        data += string(module["name"])
        data += struct.pack("<I", len(module["inputs"])) + bytes(module["inputs"])
        data += struct.pack("<I", len(module["outputs"])) + bytes(module["outputs"])
        data += struct.pack("<I", len(module["nodes"]))
        for function, refs in module["nodes"]:
            data += struct.pack("<BB", function, len(refs)) + b"".join(pack_ref(r) for r in refs)
        data += b"".join(pack_ref(r) for r in module["out_refs"])

    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def main():
    lib = Library()
    truths = {}

    for name in ("XOR",) if COST_AIG else ("NOT", "AND", "OR", "NOR", "XOR", "XNOR"):
        width = 1 if name == "NOT" else 2
        truths[name] = gate_truth(name)
        from_sat(lib, name, [1] * width, [1], truths[name])

    truths["HA"] = truth_ha
    from_sat(lib, "HA", [1, 1], [1, 1], truth_ha)

    truths["FA"] = truth_add(1)
    fa = from_sat(lib, "FA", [1, 1, 1], [1, 1], truths["FA"])

    truths["ADD2"] = truth_add(2)
    lib.add("ADD2", [2, 2, 1], [2, 1],
            [(fa, [ref(0, 0, 0), ref(1, 0, 0), ref(2, 0, 0)]),
             (fa, [ref(0, 0, 1), ref(1, 0, 1), ref(3, 1, 0)])],
            [ref(3, 0, 0), ref(4, 0, 0), ref(4, 1, 0)])
    add2 = lib.index("ADD2")

    truths["ADD4"] = truth_add(4)
    lib.add("ADD4", [4, 4, 1], [4, 1],
            [(add2, [ref(0, 0, 0), ref(1, 0, 0), ref(2, 0, 0)]),
             (add2, [ref(0, 0, 2), ref(1, 0, 2), ref(3, 1, 0)])],
            [ref(3, 0, 0), ref(3, 0, 1), ref(4, 0, 0), ref(4, 0, 1), ref(4, 1, 0)])

    truths["MUL2"] = truth_mul2
    truths["DIV2"] = truth_div2
    if COST_AIG:
        from_sat(lib, "MUL2", [2, 2], [4], truth_mul2)
        from_dump(lib, "DIV2", ASSETS_DIR / "library" / "sources" / "div2_aig.bin")
    else:
        from_dump(lib, "MUL2", ASSETS_DIR / "mul2_round_3_flat.bin")
        from_dump(lib, "DIV2", ASSETS_DIR / "div2_round_3_flat.bin")

    print()
    print(f"{'module':6} {'in':>8} {'out':>6} {'AND' if COST_AIG else 'NAND':>5}  check")
    for i, module in enumerate(lib.modules[1:], start=1):
        ok = lib.verify(i, truths[module["name"]])
        print(f"{module['name']:6} {str(module['inputs']):>8} {str(module['outputs']):>6} {lib.cost(i):5d}  {'OK' if ok else 'WRONG'}")
        assert ok

    write(lib, OUT_PATH)
    print(f"\n{OUT_PATH} written ({len(lib.modules) - 1} modules)")

    core = Library()
    for name in CORE:
        module = lib.modules[lib.index(name)]
        assert all(function == NAND for function, _ in module["nodes"]), f"{name} must be built from the primitive gate"
        core.add(name, module["inputs"], module["outputs"], module["nodes"], module["out_refs"])
    for i, module in enumerate(core.modules[1:], start=1):
        assert core.verify(i, truths[module["name"]])
    write(core, CORE_PATH)
    print(f"{CORE_PATH} written ({', '.join(CORE)})")


if __name__ == "__main__":
    main()
