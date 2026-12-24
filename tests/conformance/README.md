# Conformance against Godot's GDScript tests

`tools/conformance.py` runs Godot's own GDScript tests that run code
(`thirdparty/godot/modules/gdscript/tests/scripts/`: `runtime/`,
`parser/features/` and `analyzer/features/`) twice: with the
stock interpreter, which is the reference, and compiled by GDNC. Both run
in exported games made with Godot's official export template, not in the
editor: the project is exported twice, as is and marked as a GDNC export
(the `gdnc` feature tag), and each test runs in both (`<game> -- <test>`).
A few GDScript behaviours exist only in the editor, and compiled code
follows exported games (requirements.md, editor-only GDScript semantics). A test passes when the
compiled run prints the same lines, reports the same runtime errors with
the same messages at the same source lines and the same engine errors
(`ERROR:` lines, without their C++ locations), exits with the same code
and leaks the same objects at exit, without crashing (`compare()` in the
tool). `--strip-names` and `--release` run the same tests with release
name stripping and as release exports (which also run the tests that look
names up, set aside by the stripping, with every name kept); `--target` runs both sides
elsewhere (`tools/test_targets.py`).

- `runner.gd` and `main.tscn` run one test the way Godot's test runner does.
  The runner is compiled too, like every script in a GDNC build. In debug
  builds it prints, after the test, each engine error's code and message
  (`GDNC: engine error code [...] rationale [...]`), as a game's Logger
  gets them: a desktop log prints only one of the two (an iOS log prints
  both, so it does not there).
- `gdnc/` holds GDNC's own regression tests, in the same format; they run with Godot's.
- `threads_first_use.gd` can, rarely, crash Godot's interpreter ("exit code
  0, interpreted -6"): the first run of an untyped operator stores its
  operand types before its function, without a lock against other threads
  running the same line (`OPCODE_OPERATOR`, gdscript_vm.cpp). Run it again; a
  crash of the compiled side is GDNC's.
- `baseline.txt` is the committed result: `PASS`, `FAIL` or `UNSUPPORTED`
  (with the compile error) per test. A run fails if a test that passed there
  no longer passes, or if a test is missing from it. After adding a test or
  making more tests pass, record them with
  `python3 tools/conformance.py --update`.

Every test passes. `UNSUPPORTED` means GDNC cannot compile the test (it
names the reason) and `FAIL` that compiled code behaves differently from
the interpreter; either is a bug to fix.
