from bisect import bisect_right
from collections import defaultdict

import matplotlib.pyplot as plt
import numpy as np
from PIL import Image

from ee_view import ASSETS_DIR, build_graph, draw_circuit, layout, load

TRACE_DIR = ASSETS_DIR / "trace"
INDEX = TRACE_DIR / "index.txt"


GROUP = None
MAX_FRAMES = 200
FRAME_MS = 150
LAST_FRAME_MS = 3000
GIF_SIZE = (14, 9)
DPI = 80

STAGES = {"m": "module stage", "n": "gate stage"}
UNIT = "AND"
ACCENT = "#1f4e8c"
OTHER = "#b8c2cc"
INK = "#222222"
MUTED = "#777777"


class Point:
    __slots__ = ("generation", "correct", "total", "cost", "active", "name")

    def __init__(self, generation, correct, total, cost, active, name=None):
        self.generation = generation
        self.correct = correct
        self.total = total
        self.cost = cost
        self.active = active
        self.name = name

    @property
    def percent(self):
        return 100.0 * self.correct / self.total

    @property
    def solved(self):
        return self.correct == self.total


class Trace:
    def __init__(self):
        self.offset = 0
        self.rest = b""
        self.groups = []
        self.runs = defaultdict(lambda: defaultdict(list))
        self.libraries = {}

    def poll(self):
        try:
            with open(INDEX, "rb") as file:
                file.seek(0, 2)
                if file.tell() < self.offset:
                    self.__init__()
                file.seek(self.offset)
                data = file.read()
        except (FileNotFoundError, PermissionError):
            return False
        if not data:
            return False
        self.offset += len(data)
        lines = (self.rest + data).split(b"\n")
        self.rest = lines.pop()
        for line in lines:
            self.add(line.decode().split())
        return True

    def add(self, parts):
        if len(parts) == 8 and parts[0] == "L":
            tag, name = parts[1], parts[2]
            level, cost, input_bits, output_bits, uses = (int(v) for v in parts[3:])
            self.libraries.setdefault(tag, []).append(dict(name=name, level=level, cost=cost, input_bits=input_bits,
                                                           output_bits=output_bits, uses=uses))
            return
        if len(parts) == 7 and parts[0] == "F":
            name = parts[1]
            fields = name[:-4].split("_")
            group, run = "_".join(fields[:3]), int(fields[3][3:])
            values = [int(v) for v in parts[2:]]
        elif len(parts) == 8 and parts[0] == "P":
            name = None
            group, run = parts[1], int(parts[2])
            values = [int(v) for v in parts[3:]]
        else:
            return
        if group not in self.groups:
            self.groups.append(group)
        points = self.runs[group][run]
        point = Point(*values, name)
        if points and points[-1].generation == point.generation:
            if name is not None:
                points[-1] = point
            return
        points.append(point)


def group_title(group):
    task, round_tag, stage = group.split("_")
    return f"{task}   round {round_tag[1:]}   {STAGES.get(stage, stage)}"


def best_run(runs):
    return min(runs, key=lambda run: (-runs[run][-1].correct, runs[run][-1].cost, run))


def style_axes(ax):
    ax.grid(True, color="#eeeeee")
    ax.tick_params(labelsize=8, colors=MUTED)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)


def checkpoints(points):
    generations = [p.generation for p in points]
    if len(generations) <= MAX_FRAMES:
        return generations
    half = MAX_FRAMES // 2
    by_event = {generations[i] for i in np.linspace(0, len(generations) - 1, half).round().astype(int)}
    by_time = {int(g) for g in np.linspace(0, generations[-1], half).round()}
    return sorted(by_event | by_time)


def to_image(fig):
    fig.canvas.draw()
    rgba = np.asarray(fig.canvas.buffer_rgba())
    return Image.fromarray(rgba[:, :, :3].copy())


def make_gif(trace, group):
    runs = {run: points for run, points in trace.runs[group].items() if points}
    if not runs:
        print(f"no frames for {group}")
        return

    best = best_run(runs)
    points = runs[best]
    frames = [p for p in points if p.name is not None]
    frame_generations = [p.generation for p in frames]
    generations = [p.generation for p in points]
    percents = [p.percent for p in points]

    fig = plt.figure(figsize=GIF_SIZE, dpi=DPI)
    grid = fig.add_gridspec(2, 1, height_ratios=[3, 1], hspace=0.25, left=0.05, right=0.98, top=0.92, bottom=0.07)
    ax_circuit = fig.add_subplot(grid[0])
    ax_line = fig.add_subplot(grid[1])
    drawn = None
    images = []
    steps = checkpoints(points)

    for i, upto in enumerate(steps):
        frame = frames[bisect_right(frame_generations, upto) - 1]
        if frame.name != drawn:
            ax_circuit.clear()
            circuit = load(TRACE_DIR / frame.name)
            graph = build_graph(circuit)
            position, edges = layout(graph)
            draw_circuit(ax_circuit, graph, position, edges)
            drawn = frame.name

        n = bisect_right(generations, upto)
        current = points[n - 1]
        ax_line.clear()
        ax_line.step(generations, percents, where="post", color=OTHER, linewidth=1.2)
        ax_line.step(generations[:n] + [upto], percents[:n] + [percents[n - 1]], where="post", color=ACCENT, linewidth=2.2)
        ax_line.plot([upto], [current.percent], "o", color=ACCENT, markersize=6)
        ax_line.set_title("correct bits, %", fontsize=10, loc="left", color=INK)
        ax_line.set_xlabel("generation", fontsize=9, color=INK)
        style_axes(ax_line)

        solved = "   SOLVED" if current.solved else ""
        fig.suptitle(f"{group_title(group)}   run {best}   generation {upto}   correct {current.percent:.1f}%   "
                     f"cost {current.cost} {UNIT}{solved}", fontsize=12, family="monospace", color=INK)

        images.append(to_image(fig))
        print(f"\r{group}: frame {i + 1}/{len(steps)}", end="")
    plt.close(fig)

    durations = [FRAME_MS] * (len(images) - 1) + [LAST_FRAME_MS]
    out_path = TRACE_DIR / f"{group}.gif"
    images[0].save(out_path, save_all=True, append_images=images[1:], duration=durations, loop=0)
    print(f"\n{out_path} written (run {best}, {len(images)} frames)")


def main():
    trace = Trace()
    trace.poll()
    if not trace.groups:
        print(f"{INDEX}: no trace, run the C program first")
        return

    for group in [GROUP] if GROUP else trace.groups:
        make_gif(trace, group)


if __name__ == "__main__":
    main()
