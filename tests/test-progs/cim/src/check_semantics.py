#!/usr/bin/env python3
"""
Check that the functional RowOp results (AbstractMemory::perform_rowop, as
printed by cim_test_semantics running in gem5) match what the Ambit
microprograms compute on the same inputs.

usage: check_semantics.py <gem5 output log> [microprogram dir]

Microprograms are executed with the simulator from
src/mem/ambit_microprograms/verify.py. Input layout (see the README there):
operand after operand, LSB first; for ifelse: mask, a, b. The bitwise
programs (and/or/xor/not) work on one row (a on I0, b on I4) and are run once
per bit. The result width is the number of O rows the program writes.
Exit code: 0 if all cases match, 1 otherwise.
"""

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_MP_DIR = os.path.join(HERE, "../../../../src/mem/ambit_microprograms")

BITWISE = {"and", "or", "xor", "not"}
UNARY = {"not", "abs", "bitcount"}


def elems(data, n, count):
    x = int.from_bytes(data, "little")
    return [(x >> (i * n)) & ((1 << n) - 1) for i in range(count)]


def to_rows(values, n):
    """Bit i of every element -> row i (one column per element)."""
    return [sum(((v >> i) & 1) << c for c, v in enumerate(values)) for i in range(n)]


def from_rows(rows, count):
    return [sum(((r >> c) & 1) << i for i, r in enumerate(rows)) for c in range(count)]


def run_microprogram(verify, program, op, n, a, b, m):
    count = len(a)
    if op in BITWISE:
        ra, rb = to_rows(a, n), to_rows(b, n)
        out = []
        for k in range(n):
            sim = verify.run(program, {"I0": ra[k], "I4": rb[k]})
            out.append(sim.read("O0"))
        return from_rows(out, count), n

    operands = [a] if op in UNARY else [m, a, b] if op == "ifelse" else [a, b]
    inputs = {}
    for j, vals in enumerate(operands):
        for i, row in enumerate(to_rows(vals, n)):
            inputs[f"I{j * n + i}"] = row
    sim = verify.run(program, inputs)
    width = 1 + max(int(t[1:]) for t in re.findall(r"\bO\d+\b", " ".join(program)))
    return from_rows([sim.read(f"O{i}") for i in range(width)], count), width


def main():
    log = sys.argv[1]
    mp_dir = sys.argv[2] if len(sys.argv) > 2 else DEFAULT_MP_DIR
    sys.path.insert(0, mp_dir)
    import verify  # noqa: E402

    cases, cur = [], None
    for line in open(log, errors="replace"):
        parts = line.split()
        if not parts:
            continue
        if parts[0] == "CASE":
            cur = {"op": parts[1], "n": int(parts[2])}
            cases.append(cur)
        elif cur is not None and parts[0] in {"A", "B", "M", "D"} and len(parts) == 2:
            cur[parts[0]] = bytes.fromhex(parts[1])
    if not cases or "D" not in cases[-1]:
        print("ERROR: no complete cases in log (did the simulation finish?)")
        return 1

    failed = 0
    print(f"{'op':<15} {'n':>3}  {'width':>5}  result")
    for c in cases:
        op, n = c["op"], c["n"]
        mp_op = "ifelse" if op.startswith("ifelse") else op
        count = len(c["A"]) * 8 // n
        a, b, m, d = (elems(c[k], n, count) for k in "ABMD")
        program = [l.strip() for l in open(os.path.join(mp_dir, f"{mp_op}{n}.txt")) if l.strip()]
        got, width = run_microprogram(verify, program, mp_op, n, a, b, m)
        bad = [i for i in range(count) if got[i] != d[i]]
        if bad:
            failed += 1
            i = bad[0]
            args = f"a={a[i]:#x}" + ("" if mp_op in UNARY else f" b={b[i]:#x}") \
                + (f" mask={m[i]:#x}" if mp_op == "ifelse" else "")
            res = (f"MISMATCH {len(bad)}/{count}, e.g. {args}: "
                   f"C++={d[i]:#x} microprogram={got[i]:#x}")
        else:
            res = "ok"
        print(f"{op:<15} {n:>3}  {width:>5}  {res}")

    print(f"\n{len(cases) - failed}/{len(cases)} cases match")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
