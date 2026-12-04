import sys
from collections import Counter
from pathlib import Path

from ee_view import ASSETS_DIR, load

DUMP = "mul4_round_5"


def flat_gates(circuit):
    n = circuit.input_count
    gates = []
    for function, refs in circuit.nodes:
        assert circuit.modules[function].name in ("NAND", "AND"), "expected a flat circuit of primitive gates"
        gates.append(tuple(refs))
    return n, gates


def signal_key(ref):
    return (ref[0], ref[2]) if ref[0] < 1000 else None


def depth_and_cones(circuit):
    n, gates = flat_gates(circuit)
    depth = {}
    cone = {}
    for i, (a, b) in enumerate(gates):
        node = n + i
        d = 0
        members = {node}
        for ref in (a, b):
            if ref[0] >= n:
                d = max(d, depth[ref[0]])
                members |= cone[ref[0]]
        depth[node] = d + 1
        cone[node] = members
    return n, gates, depth, cone


def analyze_flat(circuit, title):
    n, gates, depth, cone = depth_and_cones(circuit)
    outputs = circuit.outputs
    print(f"=== {title}: {len(gates)} NAND")

    inverters = sum(1 for a, b in gates if a == b)
    inverted_edges = sum(r[3] for g in gates for r in g) + sum(r[3] for r in circuit.outputs)
    products = sum(1 for a, b in gates if a[0] < n and b[0] < n and a[0] != b[0])
    print(f"  NAND on (a_i, b_j) directly: {products}   inverters NAND(x, x): {inverters}   inverted edges: {inverted_edges}")

    owners = Counter()
    for j, ref in enumerate(outputs):
        if ref[0] >= n:
            for member in cone[ref[0]]:
                owners[member] += 1

    for j, ref in enumerate(outputs):
        size = len(cone[ref[0]]) if ref[0] >= n else 0
        d = depth[ref[0]] if ref[0] >= n else 0
        own = sum(1 for m in cone[ref[0]] if owners[m] == 1) if ref[0] >= n else 0
        print(f"  p{j}: cone {size:3d} NAND, own {own:3d}, depth {d:2d}")

    shared = sum(1 for m in owners if owners[m] >= 2)
    print(f"  gates used by 2+ outputs: {shared} of {len(gates)}")
    print(f"  critical path: {max(depth.values())} NAND")
    return dict(gates=len(gates), products=products, inverters=inverters, shared=shared, depth=max(depth.values()))


def analyze_blocks(circuit, title):
    counts = Counter(circuit.modules[f].name for f, _ in circuit.nodes)
    cost = sum(circuit.modules[f].cost for f, _ in circuit.nodes)
    print(f"=== {title}: {len(circuit.nodes)} blocks, {cost} NAND")
    for name, count in counts.most_common():
        module = next(m for m in circuit.modules if m.name == name)
        print(f"  {name:14} x{count:2d}  L{module.level}  {module.cost} NAND  {module.input_widths}->{module.output_widths}")


def textbook(bits=4):
    and_body = [((0, 0, 0), (1, 0, 0)), ((2, 0, 0), (2, 0, 0))]
    ha_body = None
    del and_body, ha_body
    from ee_base import Library, from_sat, gate_truth, truth_ha, truth_add, ref
    lib = Library()
    and_index = from_sat(lib, "AND", [1, 1], [1], gate_truth("AND"))
    ha_index = from_sat(lib, "HA", [1, 1], [1, 1], truth_ha)
    fa_index = from_sat(lib, "FA", [1, 1, 1], [1, 1], truth_add(1))

    gates = []
    n = 2 * bits

    def bit_signal(port, offset):
        return ("in", port * bits + offset)

    def emit(index, inputs):
        module = lib.modules[index]
        base = len(module["inputs"])
        local = {}
        for k, signal in enumerate(inputs):
            local[(k, 0)] = signal
        for i, (function, refs) in enumerate(module["nodes"]):
            a = local[(refs[0][0], refs[0][2])] if refs[0][0] < base else local[(refs[0][0], 0)]
            b = local[(refs[1][0], refs[1][2])] if refs[1][0] < base else local[(refs[1][0], 0)]
            gates.append((a, b))
            local[(base + i, 0)] = ("g", len(gates) - 1)
        return [local[(r[0], 0)] for r in module["out_refs"]]

    zero = None
    acc = [emit(and_index, [bit_signal(0, j), bit_signal(1, 0)])[0] for j in range(bits)]
    outs = [acc[0]]
    acc = acc[1:] + [zero]
    for i in range(1, bits):
        carry = zero
        sums = []
        for k in range(bits):
            product = emit(and_index, [bit_signal(0, k), bit_signal(1, i)])[0]
            if carry is None or acc[k] is None:
                other = acc[k] if acc[k] is not None else carry
                s, c = emit(ha_index, [other, product])
            else:
                s, c = emit(fa_index, [acc[k], product, carry])
            sums.append(s)
            carry = c
        outs.append(sums[0])
        acc = sums[1:] + [carry]
    outs += acc

    depth = {}
    for i, (a, b) in enumerate(gates):
        depth[i] = 1 + max(depth[s[1]] if s[0] == "g" else 0 for s in (a, b))
    out_depths = [depth[s[1]] for s in outs]
    inverters = sum(1 for a, b in gates if a == b)
    inverted_edges = sum(r[3] for g in gates for r in g) + sum(r[3] for r in circuit.outputs)
    print(f"=== textbook {bits}x{bits}: {len(gates)} NAND, inverters {inverters}, critical path {max(out_depths)}")
    print("  output depths:", out_depths)
    return dict(gates=len(gates), inverters=inverters, depth=max(out_depths), out_depths=out_depths)


def main():
    name = sys.argv[1] if len(sys.argv) > 1 else DUMP
    analyze_blocks(load(ASSETS_DIR / f"{name}.bin"), f"{name} (blocks)")
    analyze_flat(load(ASSETS_DIR / f"{name}_flat.bin"), f"{name}_flat")
    textbook(4)


if __name__ == "__main__":
    main()
