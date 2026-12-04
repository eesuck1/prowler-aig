import struct
import sys
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path

import matplotlib.pyplot as plt
import networkx as nx
from matplotlib.patches import FancyArrowPatch, FancyBboxPatch
from matplotlib.path import Path as MplPath

PROJECT_DIR = Path(__file__).resolve().parent.parent
ASSETS_DIR = PROJECT_DIR / "assets"

DUMPS = sorted(ASSETS_DIR.glob("add*_round_*.bin")) + sorted(ASSETS_DIR.glob("module_*.bin"))

SHOW_WINDOW = True
SAVE_PNG = True
PRINT_TABLE = True
MAX_TABLE_ROWS = 32

MAGIC = b"EEGN"
VERSION = 5

COLUMN_STEP = 2.4
DUMMY_SLOT = 0.35
PIN_STEP = 0.16
REF_ZERO = 0xFFFF


@dataclass
class Module:
    name: str
    input_widths: list
    output_widths: list
    level: int
    cost: int
    words: int
    truth: list

    @property
    def input_bits(self):
        return sum(self.input_widths)

    @property
    def output_bits(self):
        return sum(self.output_widths)

    def output(self, bit, row):
        word = self.truth[bit * self.words + (row >> 6)]
        return (word >> (row & 63)) & 1


@dataclass
class Circuit:
    input_names: list
    input_widths: list
    output_names: list
    output_widths: list
    modules: list
    nodes: list
    outputs: list

    @property
    def input_count(self):
        return len(self.input_widths)

    def port_widths(self, ident):
        if ident < self.input_count:
            return [self.input_widths[ident]]
        return self.modules[self.nodes[ident - self.input_count][0]].output_widths

    def signal_name(self, ref, width=1):
        ident, port, offset, inverted = ref
        if ident == REF_ZERO:
            return "1" if inverted else "0"
        if inverted:
            return "!" + self.signal_name((ident, port, offset, 0), width)
        if ident < self.input_count:
            base = self.input_names[ident]
            full = self.input_widths[ident]
        else:
            widths = self.port_widths(ident)
            base = f"#{ident}" + (f".{port}" if len(widths) > 1 else "")
            full = widths[port]
        if full == 1:
            return base
        if width == 1:
            return f"{base}[{offset}]"
        return f"{base}[{offset + width - 1}:{offset}]"


class Reader:
    def __init__(self, data):
        self.data = data
        self.offset = 0
        self.version = VERSION

    def take(self, fmt):
        values = struct.unpack_from(fmt, self.data, self.offset)
        self.offset += struct.calcsize(fmt)
        return values

    def u8(self):
        return self.take("<B")[0]

    def u16(self):
        return self.take("<H")[0]

    def u32(self):
        return self.take("<I")[0]

    def u64(self):
        return self.take("<Q")[0]

    def string(self):
        length = self.u8()
        raw = self.data[self.offset:self.offset + length]
        self.offset += length
        return raw.decode("utf-8")

    def ref(self):
        ident, port, offset = self.u16(), self.u8(), self.u8()
        inverted = self.u8() if self.version >= 5 else 0
        return (ident, port, offset, inverted)


def load(path):
    reader = Reader(Path(path).read_bytes())

    if reader.data[:4] != MAGIC:
        sys.exit(f"{path}: not a circuit dump")
    reader.offset = 4

    version = reader.u32()
    if version not in (4, VERSION):
        sys.exit(f"{path}: unsupported version {version}")
    reader.version = version

    input_count, node_count, output_ports, output_bits, module_count = (reader.u32() for _ in range(5))

    input_names = [reader.string() or f"in{i}" for i in range(input_count)]
    input_widths = [reader.u8() for _ in range(input_count)]
    output_names = [reader.string() or f"out{i}" for i in range(output_ports)]
    output_widths = [reader.u8() for _ in range(output_ports)]

    modules = []
    for i in range(module_count):
        name = reader.string() or f"M{i}"
        in_widths = [reader.u8() for _ in range(reader.u8())]
        out_widths = [reader.u8() for _ in range(reader.u8())]
        level = reader.u8()
        cost = reader.u32()
        words = reader.u32()
        truth = [reader.u64() for _ in range(sum(out_widths) * words)]
        modules.append(Module(name, in_widths, out_widths, level, cost, words, truth))

    nodes = []
    for _ in range(node_count):
        function = reader.u8()
        arity = reader.u8()
        nodes.append((function, [reader.ref() for _ in range(arity)]))

    outputs = [reader.ref() for _ in range(output_bits)]

    return Circuit(input_names, input_widths, output_names, output_widths, modules, nodes, outputs)


def simulate(circuit, row):
    bits = {}
    position = 0
    for i, width in enumerate(circuit.input_widths):
        bits[(i, 0)] = [(row >> (position + b)) & 1 for b in range(width)]
        position += width

    def read(ref, width):
        ident, port, offset, inverted = ref
        if ident == REF_ZERO:
            return [inverted] * width
        return [v ^ inverted for v in bits[(ident, port)][offset:offset + width]]

    for i, (function, inputs) in enumerate(circuit.nodes):
        module = circuit.modules[function]
        values = []
        for k, ref in enumerate(inputs):
            values += read(ref, module.input_widths[k])
        index = sum(v << q for q, v in enumerate(values))
        outputs = [module.output(j, index) for j in range(module.output_bits)]
        cursor = 0
        for port, width in enumerate(module.output_widths):
            bits[(circuit.input_count + i, port)] = outputs[cursor:cursor + width]
            cursor += width

    return [read(ref, 1)[0] for ref in circuit.outputs]


def print_truth_table(circuit):
    input_bits = sum(circuit.input_widths)
    rows = 1 << input_bits
    if rows > MAX_TABLE_ROWS:
        print(f"truth table: {rows} rows, not printed\n")
        return

    def bus(names, widths):
        labels = []
        for name, width in zip(names, widths):
            labels += [name] if width == 1 else [f"{name}{b}" for b in range(width)]
        return labels

    left_names = bus(circuit.input_names, circuit.input_widths)
    right_names = bus(circuit.output_names, circuit.output_widths)
    header = " ".join(left_names) + " | " + " ".join(right_names)
    print(header)
    print("-" * len(header))
    for row in range(rows):
        outputs = simulate(circuit, row)
        left = " ".join(str((row >> i) & 1).rjust(len(name)) for i, name in enumerate(left_names))
        right = " ".join(str(v).rjust(len(name)) for v, name in zip(outputs, right_names))
        print(f"{left} | {right}")
    print()


def check_adder(circuit):
    if len(circuit.input_widths) != 3 or len(circuit.output_widths) != 2:
        return None
    k = circuit.input_widths[0]
    if circuit.input_widths != [k, k, 1] or circuit.output_widths != [k, 1]:
        return None
    for row in range(1 << (2 * k + 1)):
        a = row & ((1 << k) - 1)
        b = (row >> k) & ((1 << k) - 1)
        c = (row >> (2 * k)) & 1
        expected = a + b + c
        outputs = simulate(circuit, row)
        if any(outputs[j] != (expected >> j) & 1 for j in range(k + 1)):
            return False
    return True


def bus_label(name, width):
    return name if width == 1 else f"{name}[{width - 1}:0]"


def build_graph(circuit):
    graph = nx.MultiDiGraph()

    for i, (name, width) in enumerate(zip(circuit.input_names, circuit.input_widths)):
        graph.add_node(i, kind="input", label=bus_label(name, width), ports=1)

    for i, (function, inputs) in enumerate(circuit.nodes):
        address = circuit.input_count + i
        module = circuit.modules[function]
        graph.add_node(address, kind="node", label=module.name, arity=len(inputs), ports=len(module.output_widths))
        for k, ref in enumerate(inputs):
            if ref[0] == REF_ZERO:
                continue
            width = module.input_widths[k]
            full = circuit.port_widths(ref[0])[ref[1]]
            label = "" if full == width else (f"[{ref[2]}]" if width == 1 else f"[{ref[2] + width - 1}:{ref[2]}]")
            label = ("!" + label) if ref[3] else label
            graph.add_edge(ref[0], address, pin=k, port=ref[1], label=label)

    cursor = 0
    for j, (name, width) in enumerate(zip(circuit.output_names, circuit.output_widths)):
        key = f"out{j}"
        graph.add_node(key, kind="output", label=bus_label(name, width), arity=width)
        for b in range(width):
            ref = circuit.outputs[cursor + b]
            cursor_label = f"[{b}]" if width > 1 else ""
            if ref[0] != REF_ZERO:
                full = circuit.port_widths(ref[0])[ref[1]]
                source = "" if full == 1 else f"[{ref[2]}]"
                label = cursor_label if not source else f"{source}{chr(8594)}{cursor_label}" if cursor_label else source
                graph.add_edge(ref[0], key, pin=b, port=ref[1], label=label)
        cursor += width

    return graph


def layout(graph):
    layer = {}
    for generation, members in enumerate(nx.topological_generations(graph)):
        for member in members:
            layer[member] = generation

    for member, data in graph.nodes(data=True):
        if data["kind"] == "input":
            layer[member] = 0

    last = max((layer[m] for m, d in graph.nodes(data=True) if d["kind"] != "output"), default=0) + 1
    for member, data in graph.nodes(data=True):
        if data["kind"] == "output":
            layer[member] = last

    def initial_key(member):
        if isinstance(member, int):
            return (0, member)
        return (1, int(member[3:]))

    columns = {c: [] for c in range(last + 1)}
    for member in sorted(graph.nodes, key=initial_key):
        columns[layer[member]].append(member)

    preds = defaultdict(list)
    succs = defaultdict(list)
    edges = []
    for edge_id, (source, target, data) in enumerate(graph.edges(data=True)):
        chain = [source]
        for column in range(layer[source] + 1, layer[target]):
            dummy = ("dummy", edge_id, column)
            columns[column].append(dummy)
            chain.append(dummy)
        chain.append(target)
        for a, b in zip(chain, chain[1:]):
            succs[a].append(b)
            preds[b].append(a)
        edges.append((source, target, data, chain[1:-1]))

    def reorder(column, neighbours, reference):
        ref_index = {m: i - (len(reference) - 1) / 2 for i, m in enumerate(reference)}
        own_index = {m: i - (len(column) - 1) / 2 for i, m in enumerate(column)}

        def key(member):
            values = [ref_index[n] for n in neighbours[member] if n in ref_index]
            return sum(values) / len(values) if values else own_index[member]

        column.sort(key=key)

    for _ in range(6):
        for c in range(1, last):
            reorder(columns[c], preds, columns[c - 1])
        for c in range(last - 1, 0, -1):
            reorder(columns[c], succs, columns[c + 1])

    def slot(member):
        return DUMMY_SLOT if isinstance(member, tuple) else 1.0

    position = {}
    for c, members in columns.items():
        total = sum(slot(m) for m in members)
        y = total / 2
        for member in members:
            y -= slot(member) / 2
            position[member] = (c * COLUMN_STEP, y)
            y -= slot(member) / 2

    return position, edges


def edge_path(points):
    vertices = [points[0]]
    codes = [MplPath.MOVETO]
    for (x1, y1), (x2, y2) in zip(points, points[1:]):
        if y1 == y2:
            vertices.append((x2, y2))
            codes.append(MplPath.LINETO)
            continue
        dx = (x2 - x1) / 2
        vertices += [(x1 + dx, y1), (x2 - dx, y2), (x2, y2)]
        codes += [MplPath.CURVE4] * 3
    return MplPath(vertices, codes)


def draw_circuit(ax, graph, position, edges):
    xs = [position[m][0] for m in graph.nodes]
    ys = [p[1] for p in position.values()]

    ax.set_aspect("equal")
    ax.axis("off")

    box_w, box_h = 1.2, 0.6

    style = {
        "input":  dict(face="#d8f0d8", edge="#2e7d32"),
        "node":   dict(face="#dbe8f8", edge="#1f4e8c"),
        "output": dict(face="#fbe3cc", edge="#b35900"),
    }

    for source, target, data, dummies in edges:
        x1, y1 = position[source]
        x2, y2 = position[target]

        pins = graph.nodes[target].get("arity", 1)
        pin_y = y2 + ((pins - 1) / 2 - data["pin"]) * PIN_STEP

        ports = graph.nodes[source].get("ports", 1)
        port_y = y1 + ((ports - 1) / 2 - data["port"]) * PIN_STEP
        points = [(x1 + box_w / 2, port_y)]
        for dummy in dummies:
            xd, yd = position[dummy]
            points += [(xd - box_w / 2, yd), (xd + box_w / 2, yd)]
        points.append((x2 - box_w / 2, pin_y))

        ax.add_patch(FancyArrowPatch(path=edge_path(points), arrowstyle="-|>", mutation_scale=12,
                                     color="#333333", linewidth=1.3, zorder=1))
        if data.get("label"):
            ax.text(x2 - box_w / 2 - 0.05, pin_y + 0.07, data["label"], ha="right", va="bottom",
                    fontsize=7, family="monospace", color="#1f4e8c", zorder=3)

    for member, data in graph.nodes(data=True):
        x, y = position[member]
        colors = style[data["kind"]]
        ax.add_patch(FancyBboxPatch((x - box_w / 2, y - box_h / 2), box_w, box_h,
                                    boxstyle="round,pad=0.02,rounding_size=0.12",
                                    facecolor=colors["face"], edgecolor=colors["edge"], linewidth=1.6, zorder=2))
        ax.text(x, y + 0.06, data["label"], ha="center", va="center",
                fontsize=9, fontweight="bold", family="monospace", color="#222222", zorder=3)
        if data["kind"] == "node":
            ax.text(x, y - 0.19, f"#{member}", ha="center", va="center",
                    fontsize=7, family="monospace", color="#222222", zorder=3)

    ax.set_xlim(min(xs) - box_w, max(xs) + box_w)
    ax.set_ylim(min(ys) - box_h * 1.5, max(ys) + box_h * 1.5)


def draw(circuit, graph, position, edges, title, out_path):
    xs = [position[m][0] for m in graph.nodes]
    ys = [p[1] for p in position.values()]
    width = max(xs) - min(xs) + 2.5
    height = max(ys) - min(ys) + 2.0

    fig, ax = plt.subplots(figsize=(max(6, width * 1.1), max(3.5, height * 0.9)))
    draw_circuit(ax, graph, position, edges)

    cost = sum(circuit.modules[f].cost for f, _ in circuit.nodes)
    ax.set_title(f"{title}   blocks: {len(circuit.nodes)}   cost (NAND): {cost}", fontsize=11, family="monospace")

    fig.tight_layout()

    if out_path is not None:
        fig.savefig(out_path, dpi=150)
        print(f"{out_path} written\n")

    if not SHOW_WINDOW:
        plt.close(fig)


def view(dump):
    dump = Path(dump)
    if not dump.exists():
        print(f"{dump}: not found, run the C program first\n")
        return

    circuit = load(dump)

    print(f"=== {dump.name}")
    for i, (function, inputs) in enumerate(circuit.nodes):
        module = circuit.modules[function]
        sources = ", ".join(circuit.signal_name(ref, module.input_widths[k]) for k, ref in enumerate(inputs))
        print(f"  #{circuit.input_count + i:<4} {module.name:<14} L{module.level} ({sources})")
    cursor = 0
    for name, width in zip(circuit.output_names, circuit.output_widths):
        bits = [circuit.signal_name(ref) for ref in circuit.outputs[cursor:cursor + width]]
        print(f"  -> {bus_label(name, width)} = {{{', '.join(reversed(bits))}}}")
        cursor += width
    print()

    adder = check_adder(circuit)
    if adder is not None:
        print(f"adder check over all inputs: {'correct' if adder else 'WRONG'}")

    if PRINT_TABLE:
        print_truth_table(circuit)

    graph = build_graph(circuit)
    position, edges = layout(graph)
    out_path = dump.with_suffix(".png") if SAVE_PNG else None
    draw(circuit, graph, position, edges, dump.name, out_path)


def main():
    dumps = [Path(arg) for arg in sys.argv[1:]] or DUMPS

    for dump in dumps:
        view(dump)

    if SHOW_WINDOW:
        plt.show()


if __name__ == "__main__":
    main()
