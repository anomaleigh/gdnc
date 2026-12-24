// GDNC C++ emitter: turns the recorded IR of a project's scripts into C++.
//
// The output is one translation unit per script, written against godot-cpp
// and the runtime bridge (bridge/src/class_info.h and gdnc_runtime.h), in
// `namespace gdnc_script_<n>`, plus a header declaring what other scripts
// may use of it: its functions and its static variables. The .cpp defines
// the script's ClassInfo descriptor, which the bridge registers at startup;
// emit_register() writes the function that registers every script of a
// build.
//
// The emitter follows the IR op by op, so the generated code does what
// Godot's own compiler decided, with the interpreter's semantics (requirements.md
// §4.1 D1-A, §5.1). Values typed int, float or bool live in native C++
// variables; everything else is a Variant (§6.1). A reference to another
// script of the project (a constant holding its GDScript) is resolved at
// compile time to that script's generated code: static calls are direct
// C++ calls, static variables are read in place (requirements.md's
// design for scripts as classes). A construct the emitter does not
// support yet is a compile error, never silently skipped (§2.2).

#pragma once

#include "gdnc_ir.h"

#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"

namespace gdnc {

// The object a constant Array or Dictionary is (what is_same() compares);
// null for any other value.
const void *container_identity(const Variant &p_value);

// A constant Array or Dictionary several constants or classes hold: Godot
// holds one object, so compiled code must too (find_shared_constants()).
struct SharedConstant {
	Variant value; // Keeps the object, and so its identity.
	int owner = -1; // The class whose code builds it: the first that uses it.
	Vector<int> users; // The other classes that take it from the owner.
	int accessor = -1; // gdnc_script_<owner>::shared_constant_<accessor>(), if `users` has any.
	int uses_inside = 0; // How many places in other constants hold it.
	bool used_alone = false; // A constant or an op names it.
	// Whether a constant holding it must take it from its accessor, rather
	// than be decoded whole with a copy of it inside.
	bool is_element() const { return uses_inside > (used_alone ? 0 : 1); }
};

// Every script of a build, as compiled by pass 1 of `gdnc emit`. Script n
// is emitted as script_<n>.cpp, in namespace gdnc_script_<n>.
struct Project {
	Vector<IRClass> classes;
	HashMap<String, int> index_of_path; // res:// path -> n.
	// Each class's id (assign_class_ids()), which names its generated files
	// (script_<id>.cpp/.h), namespace and instances' class (gdnc_class).
	// Taken from its path, not its index, so that adding or removing a
	// script changes no other script's code, and the build recompiles
	// only what refers to it.
	Vector<int64_t> ids;
	// Emit #line directives: each function's code is attributed to its .gd
	// source line, so native debuggers break on and step through .gd lines
	// (requirements.md §8.7). `source_files[n]` is script n's absolute path,
	// which is what the directives name.
	bool line_map = false;
	Vector<String> source_files;
	// Name stripping (gdnc_names.h): with `strip_names`, a method, member,
	// static variable or constant whose name is in `stripped_names` gets no
	// descriptor, and parameter names are left out of the reflection data.
	// Code reaches them directly, so it runs the same.
	bool strip_names = false;
	HashSet<String> stripped_names;
	// "Protect Strings" (requirements.md §7): the build key (32
	// bytes), with which String and StringName constants are stored
	// XOR-ed; empty when off.
	Vector<uint8_t> protect_key;
	// Release builds keep the call stack, for get_stack(), print_stack()
	// and backtraces, as the interpreter does when the project turns on
	// debug/settings/gdscript/always_track_call_stacks (for any feature
	// tag: the game reads the setting itself at start-up). A function's
	// frame then costs a link and an unlink per call.
	bool track_call_stacks = false;
	// Web release builds: a long loop runs in batches of passes, each a call
	// (gdnc::run_loop()), as a browser only moves to a function's optimised
	// code at a call.
	bool split_loops = false;
	// The constant containers of every class, by container_identity().
	HashMap<const void *, SharedConstant> shared_constants;
	// The scripts each script's first compile named, in order: what
	// GDScriptCache::finish_compiling() loads with it (load_as_started() in
	// gdnc_compiler.cpp). A script not here (a built-in one) loads all its
	// code refers to.
	HashMap<String, Vector<String>> first_loads;
	// What each script loads as it loads: its dependencies and the
	// resources it preloads (loads_script()).
	HashMap<String, Vector<String>> script_loads;
};

// Whether loading the resource `p_path` may load the script `p_script`:
// through the resources it uses, and what each script among them loads as it
// loads (Project::script_loads).
bool loads_script(const Project &p_project, const String &p_path, const String &p_script);

// Fills `r_project.shared_constants`, once every class is in the project.
void find_shared_constants(Project &r_project);

// Fills `r_project.ids`: for each class a positive 31-bit number from its
// path, different from every other class's.
void assign_class_ids(Project &r_project);

class Emitter {
public:
	// Emits script `p_index` of `p_project` as C++: its translation unit and
	// its header. `p_source` is the script's source text, quoted in comments.
	// On an unsupported construct, sets `r_error` to
	// "path:line: gdnc: unsupported ..." and returns ERR_UNAVAILABLE.
	// With `r_used_names`, also adds every name and string the generated code
	// uses at run time (looks up by name, or holds as a constant) to it, each
	// with where: "used by name at res://a.gd:12", "constant at ...".
	static Error emit_script(const Project &p_project, int p_index, const String &p_source, String &r_cpp, String &r_header, String &r_error, HashMap<String, String> *r_used_names = nullptr);

	// The register.cpp of a build of `p_project`'s scripts: gdnc_register_compiled().
	static String emit_register(const Project &p_project);
};

} // namespace gdnc
