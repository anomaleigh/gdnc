#!/usr/bin/env python3
"""Feature map: which conformance tests exercise each GDScript feature.

The features are read from the pinned Godot's own source, so a release that
adds one (a keyword, an annotation, a code generator op, ...) shows up here
without anyone listing it:

- token:<text>       every token of GDScript's tokenizer (keywords,
                     operators, punctuation, PI/TAU/INF/NAN)
- annotation:@<name> every annotation the parser registers
- op:<name>          every call of the code generator (GDScriptCodeGenerator),
                     which is what GDNC records and compiles
- operator:<name>    every Variant operator, as the code generator gets it
- type:<name>        every built-in type, as a typed value in compiled code
- utility:<name>     every GDScript utility function (gdnc_utility.cpp ports each)

A script covers a token or annotation that appears in its source (comments and
strings left out), and an op, operator, type or utility function that appears
in its recorded IR (`gdnc dump-all`). The tests are the conformance suite
(tools/conformance.py), helpers included.

The check fails when a feature has no test, unless NOT_TESTABLE says why it
cannot have one, and when a NOT_TESTABLE feature turns out to have a test.

Usage:
    python3 tools/feature_map.py            check (exit code 1 on a gap)
    python3 tools/feature_map.py --map      also print each feature's tests
    python3 tools/feature_map.py --self-test
"""

import argparse
import re
import shutil
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import conformance  # noqa: E402
from spike1_check import CLI, GDNC, CheckFailed  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
GODOT_SOURCE = REPO / "thirdparty" / "godot"
GDSCRIPT = GODOT_SOURCE / "modules" / "gdscript"
DUMP_DIR = REPO / "build" / "feature_map"

# Features no test can exercise, and why.
NOT_TESTABLE = {
    # Tokenizer bookkeeping, not something written in source.
    "token:Empty": "tokenizer state",
    "token:Annotation": "any annotation; each is its own feature",
    "token:Identifier": "any name",
    "token:Literal": "any literal",
    "token:Newline": "layout",
    "token:Indent": "layout",
    "token:Dedent": "layout",
    "token:Error": "tokenizer state",
    "token:End of file": "tokenizer state",
    # Recognised only to report a better parse error.
    "token:VCS conflict marker": "a parse error",
    "token:`": "a parse error",
    "token:?": "a parse error",
    # Reserved for the future: using one is a parse error.
    "token:namespace": "reserved keyword, a parse error",
    "token:trait": "reserved keyword, a parse error",
    "token:yield": "reserved keyword, a parse error",
    "operator:xor": "no GDScript syntax produces it",
    "type:Nil": "not a type a value can be declared with",
    # Called only by GDScriptByteCodeGenerator itself, never by the compiler,
    # so the generator GDNC records never sees them.
    "op:assign_false": "internal to the bytecode generator",
    "op:assign_null": "internal to the bytecode generator",
    "op:type_adjust": "internal to the bytecode generator",
    # An autoload seen by a @tool script while the editor runs; exports compile
    # autoloads as globals (op:store_global).
    "op:store_named_global": "editor only",
}


def tokens():
    """The tokenizer's token names (gdscript_tokenizer.cpp token_names), in order."""
    source = (GDSCRIPT / "gdscript_tokenizer.cpp").read_text()
    table = re.search(r"static const char \*token_names\[\] = \{(.*?)\n\};", source, re.DOTALL).group(1)
    names = [bytes(name, "utf-8").decode("unicode_escape") for name in re.findall(r'^\s*"((?:[^"\\]|\\.)*)",', table, re.MULTILINE)]
    # The tokenizer's NaN constant is written NAN in source.
    return ["NAN" if name == "NaN" else name for name in names]


def annotations():
    """Every annotation the parser registers (gdscript_parser.cpp)."""
    source = (GDSCRIPT / "gdscript_parser.cpp").read_text()
    return sorted(set(re.findall(r'register_annotation\(MethodInfo\("(@\w+)"', source)))


def codegen_ops():
    """Every write_* call of GDScriptCodeGenerator (gdscript_codegen.h), without the prefix."""
    source = (GDSCRIPT / "gdscript_codegen.h").read_text()
    return sorted(set(re.findall(r"virtual void write_(\w+)\(", source)))


def operators():
    """Variant's operator names (variant_op.cpp _op_names), as the IR writes them."""
    source = (GODOT_SOURCE / "core" / "variant" / "variant_op.cpp").read_text()
    table = re.search(r"_op_names\[Variant::OP_MAX\] = \{(.*?)\};", source, re.DOTALL).group(1)
    return re.findall(r'"([^"]+)"', table)


def builtin_types():
    """Every built-in type name (Variant::get_type_name)."""
    source = (GODOT_SOURCE / "core" / "variant" / "variant.cpp").read_text()
    body = re.search(r"String Variant::get_type_name\(Variant::Type p_type\) \{(.*?)\n\}", source, re.DOTALL).group(1)
    return re.findall(r'return "(\w+)";', body)


def utility_functions():
    """The GDScript utility functions (gdscript_utility_functions.cpp)."""
    source = (GDSCRIPT / "gdscript_utility_functions.cpp").read_text()
    return sorted(set(re.findall(r"^\s+REGISTER_FUNC\(\s*_?(\w+)\s*,", source, re.MULTILINE)))


def features():
    """Every feature, as "<kind>:<name>"."""
    found = [f"token:{name}" for name in tokens()]
    found += [f"annotation:{name}" for name in annotations()]
    found += [f"op:{name}" for name in codegen_ops()]
    found += [f"operator:{name}" for name in operators()]
    found += [f"type:{name}" for name in builtin_types()]
    found += [f"utility:{name}" for name in utility_functions()]
    return list(dict.fromkeys(found))


# Longest first, so "**=" is not read as "**" and "=".
def _punctuation(names):
    return sorted((name for name in names if not re.fullmatch(r"\w+", name) and " " not in name), key=len, reverse=True)


STRING_START = re.compile(r'[r&^]?(?:"""|\'\'\'|"|\')')


def source_tokens(text, names):
    """The token names of ``names`` (tokens()) that occur in GDScript ``text``, plus "@annotation"s.

    A small lexer: it skips comments and string literals (any prefix, raw
    or not, triple-quoted or not), reads names, numbers and annotations, and
    matches punctuation longest first.
    """
    keywords = {name for name in names if re.fullmatch(r"\w+", name)}
    punctuation = _punctuation(names)
    found = set()
    i = 0
    after_period = False  # The last token read was ".".
    while i < len(text):
        c = text[i]
        member = after_period
        if c not in " \t\r\n\\#":
            after_period = text.startswith(".", i) and not text.startswith("..", i)
        if c in " \t\r\n\\":
            i += 1
        elif c == "#":
            end = text.find("\n", i)
            i = len(text) if end < 0 else end
        elif (string := STRING_START.match(text, i)) and (string.group(0)[0] in "\"'" or len(string.group(0)) > 1):
            quote = string.group(0).lstrip("r&^")
            raw = string.group(0).startswith("r")
            i = string.end()
            while i < len(text) and not text.startswith(quote, i):
                i += 2 if text[i] == "\\" and not raw else 1
            i += len(quote)
        elif c == "@":
            name = re.match(r"@\w+", text[i:])
            found.add(name.group(0) if name else "@")
            i += len(name.group(0)) if name else 1
        elif c.isdigit():
            # 1_000, 0xff, 0b1, 1.5e-3, and ".5" is handled as "." then a number.
            i = re.match(r"0[xX][0-9a-fA-F_]+|0[bB][01_]+|[0-9_]*\.?[0-9_]*(?:[eE][+-]?[0-9_]+)?", text[i:]).end() + i
        elif c.isalpha() or c == "_" or ord(c) > 127:
            name = re.match(r"[\w\u0080-\U0010ffff]+", text[i:]).group(0)
            # After ".", a keyword is a member's name (`x.class_name`).
            if name in keywords and not member:
                found.add(name)
            i += len(name)
        else:
            for name in punctuation:
                if text.startswith(name, i):
                    found.add(name)
                    i += len(name)
                    break
            else:
                i += 1
    return found


IR_OP = re.compile(r"^\s+L\d+ (\w+)", re.MULTILINE)
IR_OPERATOR = re.compile(r"\boperator=(\S+)")
IR_TYPE = re.compile(r"(?::|\btype=)(\w+)")
IR_UTILITY = re.compile(r"call_gdscript_utility .*?\bfunction=(\w+)")


def ir_features(text):
    """The op:, operator:, type: and utility: features recorded in IR ``text``."""
    found = {f"op:{op}" for op in IR_OP.findall(text)}
    # The recorder keeps write_start() as the function header and
    # write_newline() as each op's line, not as ops.
    if re.search(r"^func ", text, re.MULTILINE):
        found |= {"op:start", "op:newline"}
    found |= {f"operator:{op}" for op in IR_OPERATOR.findall(text)}
    found |= {f"type:{name}" for name in IR_TYPE.findall(text)}
    found |= {f"utility:{name}" for name in IR_UTILITY.findall(text)}
    return found


def dump_ir():
    """IR of every script of the conformance project (made already), by res:// path."""
    shutil.rmtree(DUMP_DIR, ignore_errors=True)
    subprocess.run([str(GDNC), "--headless", "--path", str(conformance.PROJECT), "--script", str(CLI), "--", "dump-all", str(DUMP_DIR)],
                   capture_output=True, text=True, timeout=1800)
    dumps = {}
    for ir in DUMP_DIR.rglob("*.ir"):
        dumps["res://" + ir.relative_to(DUMP_DIR).as_posix().removesuffix(".ir")] = ir.read_text()
    if not dumps:
        raise CheckFailed(f"gdnc dump-all wrote no IR to {DUMP_DIR}")
    return dumps


def coverage():
    """{feature: sorted res:// scripts of the conformance suite that exercise it}."""
    conformance.make_project()
    names = tokens()
    covered = defaultdict(set)
    for path in sorted(conformance.PROJECT.rglob("*.gd")):
        if ".godot" in path.parts:
            continue
        res = "res://" + path.relative_to(conformance.PROJECT).as_posix()
        for token in source_tokens(path.read_text(), names):
            covered[f"annotation:{token}" if token.startswith("@") else f"token:{token}"].add(res)
    for res, text in dump_ir().items():
        for feature in ir_features(text):
            covered[feature].add(res)
    return {feature: sorted(scripts) for feature, scripts in covered.items()}


def check(show_map):
    """Report each feature's tests (with ``show_map``) and fail on gaps. Return the exit code."""
    covered = coverage()
    untested, stale = [], []
    for feature in features():
        scripts = covered.get(feature, [])
        if show_map:
            print(f"{feature}: " + (", ".join(scripts) if scripts else f"(not testable: {NOT_TESTABLE[feature]})" if feature in NOT_TESTABLE else "NO TEST"))
        if not scripts and feature not in NOT_TESTABLE:
            untested.append(feature)
        elif scripts and feature in NOT_TESTABLE:
            stale.append(feature)
    unknown = sorted(set(NOT_TESTABLE) - set(features()))
    for feature in untested:
        print(f"FAIL no test exercises {feature}")
    for feature in stale:
        print(f"FAIL {feature} is listed as not testable, but {covered[feature][0]} exercises it")
    for feature in unknown:
        print(f"FAIL {feature} is listed as not testable, but the pinned Godot has no such feature")
    total = len(features())
    print(f"features: {total}, tested: {total - len(untested) - len([f for f in features() if f in NOT_TESTABLE and f not in stale])}, not testable: {len(NOT_TESTABLE)}, untested: {len(untested)}")
    return 1 if untested or stale or unknown else 0


def self_test():
    """Check the parts that need no Godot."""
    names = tokens()
    assert len(names) > 80 and names[0] == "Empty" and "NAN" in names and "**=" in names, names[:5]
    assert "@export" in annotations() and "@rpc" in annotations()
    assert "binary_operator" in codegen_ops() and "call_utility" in codegen_ops()
    assert operators()[:2] == ["==", "!="] and "in" in operators()
    assert builtin_types()[:3] == ["Nil", "bool", "int"] and "PackedVector4Array" in builtin_types()
    assert "len" in utility_functions() and "range" in utility_functions()
    assert set(NOT_TESTABLE) <= set(features()), sorted(set(NOT_TESTABLE) - set(features()))

    text = '''@tool
extends Node # a comment with if and **=
var s := "not ** a token" + r"raw \\" + &"name" + ^"path" + """triple " quote"""
func f(x: int) -> void:
\tx **= 2
\tvar n = 1_000 + 0x1f + 1.5e-3 + .5
\tmatch x:
\t\t_ when x > 0: pass
\t\t[1, ..]: pass
\tprint($Node, %Unique, PI, x.class_name)
\t# A comment ending in a period.
\tbreakpoint
'''
    found = source_tokens(text, names)
    expected = {"@tool", "extends", "var", "+", "func", "(", ")", ":", "->", "void", "**=", "=", "match", "_",
                "when", ">", "pass", "[", "]", ",", "..", "$", "%", "PI", ".", "breakpoint"}
    assert found == expected, (sorted(found - expected), sorted(expected - found))
    assert "if" not in found and "**" not in found

    ir = "func f() -> void\n  L3 binary_operator target=temp[0]:int operator=** left=param[0]:int right=const[0]=2:int\n" \
         "  L4 call_gdscript_utility target=temp[1]:Variant function=len args=[param[0]:Array]\n  L5 construct target=temp[2]:Vector2 type=Vector2 args=[]\n"
    assert ir_features(ir) == {"op:start", "op:newline", "op:binary_operator", "op:call_gdscript_utility", "op:construct", "operator:**",
                               "type:int", "type:Variant", "type:Array", "type:Vector2", "utility:len"}, ir_features(ir)
    print("PASS self-test")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--map", action="store_true", help="print every feature with the scripts that exercise it")
    parser.add_argument("--self-test", action="store_true", help="check the parts that need no Godot")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return 0
    try:
        return check(args.map)
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1


if __name__ == "__main__":
    sys.exit(main())
