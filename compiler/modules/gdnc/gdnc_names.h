// GDNC name stripping (requirements.md §7, §7.1): which GDScript names a
// release build keeps.
//
// Compiled code calls compiled code directly and keeps members as struct
// fields, so a script's descriptors (class_info.h) are only needed where
// something looks a name up at run time. A name is kept when:
//   - generated code uses it at run time: a by-name call or property access,
//     or a word of a String, StringName or NodePath constant (conservative:
//     "hit" anywhere keeps `hit`, "stats:hp" keeps `stats` and `hp`); the
//     emitter reports these;
//   - the engine calls it: a virtual method of the script's engine class
//     (`_process`), one the bridge looks up (`_get`, `_to_string`...), or one
//     it calls on an object of any class (`get_rid`);
//   - it is a stored variable (@export, @export_storage), a signal, a
//     class_name or an inner class;
//   - it appears in a scene or resource (text or binary) or project.godot (connections,
//     property overrides, animation tracks, autoloads), scanned word by word;
//   - with "Keep Public Names", it has no leading underscore.
// Everything else compiles without a name.
//
// Names built at run time (`call("on_" + x)`, `self[key]`) and reflection over scripts
// (`get_method_list()`, or its name anywhere in a script) cannot be followed,
// so a project that uses them keeps
// every name, and the report says where, unless "Strip Names Aggressively"
// is on.

#pragma once

#include "gdnc_emitter.h"

namespace gdnc {

struct NameOptions {
	bool keep_public = false; // "Keep Public Names".
	bool aggressive = false; // "Strip Names Aggressively": ignore `dynamic`.
};

struct NameAnalysis {
	HashMap<String, String> kept; // Kept name -> why, e.g. "export in res://a.gd".
	// Why every name must be kept, e.g. "res://b.gd:30: call() with a name
	// computed at run time"; empty if names can be stripped.
	Vector<String> dynamic;
	Vector<String> stripped; // The project's names that are left out, sorted.
};

// Decides which names of `p_project` stay. `p_used` holds the names the
// generated code uses (Emitter::emit_script()'s r_used_names).
NameAnalysis analyse_names(const Project &p_project, const HashMap<String, String> &p_used, const NameOptions &p_options);

// `gdnc report --names`: each kept name with its reason, the reasons every
// name is kept (if any), then the counts.
String format_names(const NameAnalysis &p_analysis);

} // namespace gdnc
