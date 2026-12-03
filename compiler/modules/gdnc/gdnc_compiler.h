// GDNCCompiler: the compiler's scripting entry point.
//
// An engine singleton that compiler tooling (compiler/tools/gdnc_cli.gd)
// calls to compile GDScript files and inspect the result.

#pragma once

#include "core/object/object.h"
#include "core/variant/dictionary.h"

class GDNCCompiler : public Object {
	GDCLASS(GDNCCompiler, Object);

	String last_error;

protected:
	static void _bind_methods();

public:
	String version() const;

	// The built-in scripts (GDScript sub-resources) of the scene or resource
	// file `p_file`, as the paths compiling takes: "res://a.tscn::GDScript_x1".
	// Binary files (.scn, .res) cannot have theirs compiled; one with any gives
	// "<file>::", which compiling reports as an error.
	static PackedStringArray find_builtin_scripts(const String &p_file);

	// Compiles the script at `p_path` with Godot's own GDScript compiler while
	// recording its code generation, and returns the IR as text (gdnc_ir.h).
	// On a parse, analysis or compile error, prints "path:line: message" and
	// returns an empty string.
	String dump_ir(const String &p_path);

	// The "path:line: message" reported by the most recent failed dump_ir()
	// call, or an empty string if it succeeded.
	String get_last_error() const { return last_error; }

	// Compiles every script in `p_paths` and writes it to `p_out_dir` as C++
	// (script_<n>.cpp, n being the index in the sorted paths), plus a
	// register.cpp. Returns an empty string on success. On any compile error
	// or unsupported construct, returns "path:line: message" and writes nothing.
	// `p_line_map` adds #line directives naming the scripts' absolute paths
	// (gdnc::Project::line_map).
	// `p_strict` makes every finding of the fallback report (gdnc_report.h)
	// a compile error.
	// `p_strip_names` holds options: "strip" (bool) strips names
	// (gdnc_names.h), with "keep_public" and "aggressive" (bools), and
	// prints how many names were kept and stripped; "protect_key" (64 hex
	// digits, the build key) stores String and StringName constants
	// XOR-ed with it ("Protect Strings").
	String emit_cpp(const PackedStringArray &p_paths, const String &p_out_dir, bool p_line_map = false, bool p_strict = false, const Dictionary &p_strip_names = Dictionary());

	// `gdnc report --names`: the names a stripped build of `p_paths` keeps,
	// each with its reason, and those it leaves out (gdnc_names.h). Options
	// as emit_cpp()'s `p_strip_names`. Compile errors are returned instead.
	String names_report(const PackedStringArray &p_paths, const Dictionary &p_options = Dictionary());

	// The fallback report (requirements.md §6.6) for `p_paths`: each place
	// compiled code works on untyped values, with a suggestion, then a
	// summary line per script. Compile errors are reported in place of a
	// script's findings.
	String report(const PackedStringArray &p_paths);
};
