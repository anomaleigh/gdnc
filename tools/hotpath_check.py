#!/usr/bin/env python3
"""Names the runtime hot paths whose machine code has changed.

Generated code inlines the runtime's fast paths (gdnc_runtime.h) into every
loop: an untyped operator, an int division, an array element. A few
instructions more on one of them costs a few per cent on the benchmarks
that take it, which a timing A/B cannot see: code placement alone moves a
benchmark 3-5 % (docs/benchmarks.md). The machine code can be read exactly.
tests/hotpaths/hotpaths.cpp wraps each hot path in a function of its own;
this check compiles it as an export does (macOS arm64, template_release,
the bundled zig) and compares the disassembly, with addresses replaced by
labels and symbol names, with the reviewed copy in tests/hotpaths/hotpaths.s.
On a difference it names each function whose instruction count moved, and
the diff: justify every instruction added (CONTRIBUTING.md#rules), then
record the new code with --update. A zig upgrade changes it too.

Usage:
    python3 tools/hotpath_check.py              # check; exit 1 on any change
    python3 tools/hotpath_check.py --update     # record the current code
    python3 tools/hotpath_check.py --self-test
"""

import argparse
import difflib
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import zig_build  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
SOURCE = REPO / "tests" / "hotpaths" / "hotpaths.cpp"
REVIEWED = REPO / "tests" / "hotpaths" / "hotpaths.s"
TARGET = "macos-arm64"
CONFIG = "template_release"

FUNCTION = re.compile(r"^([0-9a-f]+) <(.*)>:$")
INSTRUCTION = re.compile(r"^\s+([0-9a-f]+):\s+(\S+)\s*(.*)$")
RELOCATION = re.compile(r"^\s+([0-9a-f]+):\s+ARM64_RELOC_(\w+)\s+(.*)$")
# objdump ends an operand that is an address with the symbol it falls in.
ADDRESS = re.compile(r"0x([0-9a-f]+) <.*>$")


def recorded(name):
    """The snippets and the runtime helpers they call out of line; not
    godot-cpp's class registration, which every object file has."""
    return name.startswith("hot_") or "gdnc::" in name


def normalise(listing):
    """``objdump -d -r`` output, demangled, as {function: [lines]}: each
    branch target inside the function a label (L1, L2... in address order),
    each relocated operand the symbol it names, no addresses or comments."""
    functions = {}
    current = None
    for line in listing.splitlines():
        if match := FUNCTION.match(line):
            current = {"start": int(match.group(1), 16), "instructions": [], "relocations": {}}
            functions[match.group(2).removeprefix("_")] = current
        elif current is None:
            continue
        elif match := RELOCATION.match(line):
            kind, symbol = match.group(2), match.group(3).strip()
            relocations = current["relocations"].setdefault(int(match.group(1), 16), [])
            relocations.append(f"+{symbol}" if kind == "ADDEND" else f"{symbol}@{kind}")
        elif match := INSTRUCTION.match(line):
            operands = re.sub(r"\s*;.*$", "", match.group(3)).strip()
            current["instructions"].append((int(match.group(1), 16), match.group(2), operands))
    starts = sorted(function["start"] for function in functions.values())
    result = {}
    for name, function in functions.items():
        if not recorded(name):
            continue
        end = next((start for start in starts if start > function["start"]), float("inf"))
        targets = {}
        for address, _, operands in function["instructions"]:
            match = ADDRESS.search(operands)
            if match and address not in function["relocations"] and function["start"] <= int(match.group(1), 16) < end:
                targets[int(match.group(1), 16)] = None
        labels = {target: f"L{index}" for index, target in enumerate(sorted(targets), 1)}
        lines = []
        for address, mnemonic, operands in function["instructions"]:
            if address in labels:
                lines.append(f"{labels[address]}:")
            relocations = function["relocations"].get(address)
            match = ADDRESS.search(operands)
            if relocations:
                symbol = " ".join(reversed(relocations))
                operands = ADDRESS.sub(symbol, operands) if match else f"{operands} ; {symbol}"
            elif match and int(match.group(1), 16) in labels:
                operands = ADDRESS.sub(labels[int(match.group(1), 16)], operands)
            lines.append(f"\t{mnemonic}\t{operands}".rstrip())
        result[name] = lines
    return result


def render(functions):
    out = []
    for name, lines in functions.items():
        count = sum(1 for line in lines if line.startswith("\t"))
        out.append(f"== {name} ({count} instructions)")
        out.extend(lines)
        out.append("")
    return "\n".join(out)


def counts(text):
    return dict(re.findall(r"^== (.*) \((\d+) instructions\)$", text, re.M))


def disassemble():
    """Compile hotpaths.cpp and return its rendered machine code."""
    objdump = shutil.which("llvm-objdump") or shutil.which("objdump")
    filt = shutil.which("llvm-cxxfilt") or shutil.which("c++filt")
    if not objdump or not filt or "LLVM" not in subprocess.run([objdump, "--version"], capture_output=True, text=True).stdout:
        sys.exit("hotpath_check: needs LLVM's objdump and c++filt (Xcode's command line tools, or llvm-objdump and llvm-cxxfilt on the PATH)")
    zig_build.generate_bindings(zig_build.bits(TARGET))
    with tempfile.TemporaryDirectory() as temp:
        obj = Path(temp) / "hotpaths.o"
        command = [*zig_build.compiler(TARGET), *zig_build.compile_flags(TARGET, CONFIG), "-c", str(SOURCE), "-o", str(obj)]
        subprocess.run(command, check=True, env=zig_build.environment(TARGET))
        listing = subprocess.run([objdump, "-d", "-r", "--no-show-raw-insn", str(obj)], check=True, capture_output=True, text=True).stdout
    zig_build.prune_zig_cache()
    listing = subprocess.run([filt], input=listing, check=True, capture_output=True, text=True).stdout
    return render(normalise(listing))


def compare(reviewed, current):
    """The report on a change (empty when there is none)."""
    if reviewed == current:
        return ""
    before, after = counts(reviewed), counts(current)
    report = []
    for name in dict.fromkeys([*before, *after]):
        if before.get(name) != after.get(name):
            report.append(f"  {name}: {before.get(name, 'none')} -> {after.get(name, 'none')} instructions")
    diff = difflib.unified_diff(reviewed.splitlines(), current.splitlines(), "reviewed", "current", lineterm="", n=2)
    return "\n".join(report + [""] + list(diff))


SAMPLE = """
0000000000000000 <_hot_add>:
       0:      	adrp	x8, 0x0 <ltmp0>
		0000000000000000:  ARM64_RELOC_PAGE21	hot_add::place
       4:      	ldr	w10, [x8]
		0000000000000004:  ARM64_RELOC_PAGEOFF12	hot_add::place
       8:      	cbz	w10, 0x14 <_hot_add+0x14>
       c:      	mov	w9, #0x1                ; =1
      10:      	b	0x18 <gdnc::evaluate(int)>
		0000000000000010:  ARM64_RELOC_BRANCH26	gdnc::evaluate(int)
      14:      	adr	x10, 0x8 <_hot_add+0x8>
0000000000000018 <gdnc::evaluate(int)>:
      18:      	adrp	x9, 0x0 <_hot_add>
		0000000000000018:  ARM64_RELOC_ADDEND	0x10
		0000000000000018:  ARM64_RELOC_PAGE21	ltmp2
      1c:      	ret
0000000000000020 <godot::Object::get_class_static()>:
      20:      	ret
"""


def self_test():
    functions = normalise(SAMPLE)
    assert list(functions) == ["hot_add", "gdnc::evaluate(int)"], functions
    assert functions["hot_add"] == [
        "\tadrp\tx8, hot_add::place@PAGE21",
        "\tldr\tw10, [x8] ; hot_add::place@PAGEOFF12",
        "L1:",
        "\tcbz\tw10, L2",
        "\tmov\tw9, #0x1",
        "\tb\tgdnc::evaluate(int)@BRANCH26",
        "L2:",
        "\tadr\tx10, L1",
    ], functions["hot_add"]
    assert functions["gdnc::evaluate(int)"] == ["\tadrp\tx9, ltmp2@PAGE21 +0x10", "\tret"], functions
    text = render(functions)
    assert counts(text) == {"hot_add": "6", "gdnc::evaluate(int)": "2"}, counts(text)
    assert compare(text, text) == ""
    longer = text.replace("\tcbz\tw10, L2", "\tcmp\tw10, #0x2\n\tb.ne\tL2").replace("hot_add (6", "hot_add (7")
    report = compare(text, longer)
    assert "hot_add: 6 -> 7 instructions" in report and "+\tb.ne\tL2" in report, report
    print("self-test OK")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--update", action="store_true", help="record the current machine code as reviewed")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return 0
    current = disassemble()
    if args.update:
        REVIEWED.write_text(current)
        print(f"recorded {len(counts(current))} functions in {REVIEWED.relative_to(REPO)}")
        return 0
    reviewed = REVIEWED.read_text() if REVIEWED.exists() else ""
    report = compare(reviewed, current)
    if not report:
        print(f"hot paths unchanged ({len(counts(current))} functions)")
        return 0
    print("The machine code of the runtime's hot paths has changed:")
    print(report)
    print("\nJustify every added instruction (CONTRIBUTING.md#rules), then record it: python3 tools/hotpath_check.py --update")
    return 1


if __name__ == "__main__":
    sys.exit(main())
