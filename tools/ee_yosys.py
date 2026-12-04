import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

SUITE = Path(__file__).resolve().parent.parent / "external" / "oss" / "oss-cad-suite"
YOSYS = str(SUITE / "bin" / "yosys.exe")
ENV = dict(os.environ, PATH=os.pathsep.join([str(SUITE / "bin"), str(SUITE / "lib"), os.environ.get("PATH", "")]))

OURS = {"fa": 9, "add4": 36, "mul2": 13, "div2": 15, "mul3": 42, "div3": 48, "mul4": 109}

RESYN2 = "strash;balance;rewrite;refactor;balance;rewrite;rewrite,-z;balance;refactor,-z;rewrite,-z;balance"

SCRIPTS = {
    "default": None,
    "resyn2x3": "+" + ";".join([RESYN2] * 3) + ";dch,-f;map",
    "deepsyn": "+strash;&get,-n;&deepsyn,-T,30;&put;dch,-f;map",
}


def adder(bits):
    if bits == 1:
        return "module top(input a, input b, input cin, output s, output cout); assign {cout, s} = a + b + cin; endmodule"
    return (f"module top(input [{bits - 1}:0] a, input [{bits - 1}:0] b, input cin, output [{bits - 1}:0] s, output cout); "
            "assign {cout, s} = a + b + cin; endmodule")


def multiplier(bits):
    return (f"module top(input [{bits - 1}:0] a, input [{bits - 1}:0] b, output [{2 * bits - 1}:0] p); "
            "assign p = a * b; endmodule")


def divider(bits):
    return (f"module top(input [{bits - 1}:0] a, input [{bits - 1}:0] b, output [{bits - 1}:0] q, output [{bits - 1}:0] r); "
            f"assign q = (b == 0) ? {{{bits}{{1'b1}}}} : a / b; assign r = (b == 0) ? a : a % b; endmodule")


def table(name, n_in, n_out, truth):
    lines = [f"module top(input [{n_in - 1}:0] x, output reg [{n_out - 1}:0] y);", "always @* case (x)"]
    for row in range(1 << n_in):
        lines.append(f"  {n_in}'d{row}: y = {n_out}'d{truth(row)};")
    lines.append("endcase")
    lines.append("endmodule")
    return "\n".join(lines)


def truth_of(name):
    if name == "fa":
        return 3, 2, lambda r: (r & 1) + ((r >> 1) & 1) + (r >> 2)
    if name.startswith("add"):
        k = int(name[3:])
        return 2 * k + 1, k + 1, lambda r: (r & ((1 << k) - 1)) + ((r >> k) & ((1 << k) - 1)) + (r >> (2 * k))
    k = int(name[3:])
    mask = (1 << k) - 1
    if name.startswith("mul"):
        return 2 * k, 2 * k, lambda r: (r & mask) * (r >> k)

    def div(r):
        a, b = r & mask, r >> k
        q, rem = (mask, a) if b == 0 else (a // b, a % b)
        return q | (rem << k)

    return 2 * k, 2 * k, div


def behavioral(name):
    if name == "fa":
        return adder(1)
    k = int(name[3:])
    return {"add": adder, "mul": multiplier, "div": divider}[name[:3]](k)


def run(verilog, gates, script):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "top.v"
        path.write_text(verilog)
        abc = f"abc -g {gates}" + (f" -script {script}" if script else "")
        commands = f"read_verilog top.v; synth -flatten -top top; {abc}; opt_clean; tee -o stat.txt stat"
        result = subprocess.run([YOSYS, "-q", "-p", commands], cwd=tmp, capture_output=True, text=True, env=ENV)
        stat = Path(tmp) / "stat.txt"
        text = stat.read_text() if stat.exists() else ""
        counts = {cell: int(count) for count, cell in re.findall(r"(\d+)\s+\$_(\w+)_", text)}
        if not counts:
            counts = {cell: int(count) for cell, count in re.findall(r"\$_(\w+)_\s+(\d+)", text)}
        if result.returncode != 0 or not counts:
            return None
        return counts


def main():
    names = sys.argv[1:] or list(OURS)
    print(f"{'task':6} {'ours':>5} | {'ABC NAND (best)':>16} {'how':>22} | {'ABC AIG AND':>12}")
    for name in names:
        n_in, n_out, truth = truth_of(name)
        sources = {"behav": behavioral(name), "table": table(name, n_in, n_out, truth)}
        best_nand, best_how, best_aig = None, "", None
        for source_name, verilog in sources.items():
            for script_name, script in SCRIPTS.items():
                counts = run(verilog, "NAND", script)
                if counts:
                    total = counts.get("NAND", 0) + counts.get("NOT", 0)
                    if best_nand is None or total < best_nand:
                        best_nand, best_how = total, f"{source_name}/{script_name}"
                counts = run(verilog, "AND", script)
                if counts:
                    ands = counts.get("AND", 0)
                    if best_aig is None or ands < best_aig:
                        best_aig = ands
        print(f"{name:6} {OURS.get(name, '-'):>5} | {str(best_nand):>16} {best_how:>22} | {str(best_aig):>12}", flush=True)


if __name__ == "__main__":
    main()
