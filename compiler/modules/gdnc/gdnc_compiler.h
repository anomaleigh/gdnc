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

	// From here on this process runs none of the project's code but what a
	// constant read from a preloaded resource needs (engine patch 0008), as
	// Godot's editor runs none exporting a game: not its scripts' static
	// initialisers, nor its autoloads. gdnc_cli.gd calls it as it is made,
	// before Godot instances the autoloads.
	static void only_compile();

	// Makes the project files `p_paths` (res:// paths) missing for the rest
	// of this run, as they are in an export that leaves them out
	// (`gdnc build --leave-out`): files no script can open, global classes
	// (class_name) that do not exist. A file imported from a source
	// (a texture, a model) goes with its .import file.
	void leave_out(const PackedStringArray &p_paths);

	// The built-in scripts (GDScript sub-resources) of the scene or resource
	// file `p_file`, as the paths compiling takes: "res://a.tscn::GDScript_x1".
	// Binary files (.scn, .res) cannot have theirs compiled; one with any gives
	// "<file>::", which compiling reports as an error.
	static PackedStringArray find_builtin_scripts(const String &p_file);

	// Whether the editor's file system skips the folder `p_path` (another
	// project, a .gdignore, the project's data folder), so that its files
	// are neither in the editor nor in any export.
	static bool skips_folder(const String &p_path);

	// Ends this process (and on Unix the process group it leads, with the
	// compiles it started) as soon as the process `p_pid`, its parent, is
	// gone: a compiler whose editor was killed never runs on, even stuck
	// (`gdnc build --parent-pid`).
	static void exit_with_parent(int64_t p_pid);

	// Turns the project's GDScript warnings off in this process, as release
	// export templates have none: a project treating one as an error then
	// fails no script that its release game would load (`gdnc build
	// --config template_release`).
	static void ignore_warnings();

	// Writes the universal (fat) Mach-O file `p_out` holding the thin
	// libraries `p_slices`, as Godot's macOS export writes one
	// (LipO::create_file()); returns an error, or an empty string.
	static String write_fat(const String &p_out, const PackedStringArray &p_slices);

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
	// XOR-ed with it ("Protect Strings"); "split_loops" (bool) runs long
	// loops in batches (gdnc::Project::split_loops).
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
