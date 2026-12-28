// Constants Godot folds on the machine that compiles a script, which GDNC
// computes on the player's device instead.
//
// Godot's analyser folds constant expressions while it compiles a script:
// the interpreter does that on the player's device, as the game loads; GDNC
// does it on the build machine. Most folded values are the same on every
// machine. Some are not: math functions (sin(), pow(), `**`, lerp() of a
// rotation, constructors taking an angle) get their last bit from the
// platform's math library, an invalid operation (`INF - INF`) its NaN's sign
// from the CPU, a float too large for an int its conversion from the
// CPU, and type_exists() the engine's list of classes (an export template
// has no editor classes; a GDExtension adds its own where it loads). And a
// property of a preloaded resource with a script (`DATA.speed`) is whatever
// that script's code gives on the machine it runs on. And a resource's RID
// (`const ID: RID = preload(...)`) is another at each run. For each such value the
// compiler records a Fold: the engine's own
// steps that produced it, over values that are the same everywhere.
// Generated code runs those steps through the engine on the device, once,
// so the value is the one the interpreter folds there
// (gdnc_emitter_values.cpp, folded_value()).
//
// Every Fold is replayed here before it is used and must give Godot's value
// bit for bit: one that does not is a GDNC bug, reported as an error rather
// than compiled. Only one that runs a script's code (Fold::runs_code), which
// may give another value each time, is not compared.

#pragma once

#include "core/object/ref_counted.h"
#include "core/variant/variant.h"

#include "modules/gdscript/gdscript_parser.h"

namespace gdnc {

// One step of a folded value's computation.
class Fold : public RefCounted {
public:
	enum Kind {
		VALUE, // `value`, the same on every machine.
		UTILITY, // The engine utility function `name` of `args`.
		// GDScript's own utility function `name` of `args`
		// (GDScriptUtilityFunctions: type_exists(), convert()...).
		GDSCRIPT_UTILITY,
		CONSTRUCT, // Variant::construct() of `type` from `args` (a conversion too).
		OPERATOR, // Variant::evaluate() of `op` on `args` (one for a unary operator).
		GET_NAMED, // args[0].get_named(`name`).
		GET_INDEXED, // args[0].get(args[1]).
		TERNARY, // args[1] if args[0] is true, else args[2].
		ARRAY, // `value` (an empty, typed Array) filled with `args`.
		DICTIONARY, // `value` (an empty, typed Dictionary) filled with `args`: key, value, key, value...
		// The first of args[1...] equal to args[0] as the bytecode generator
		// compares constants (Variant::hash_compare()), else args[0]: a
		// constant use whose slot the generator shares with earlier
		// constants, as it shares it on the device (GDNCRecordingGenerator).
		MERGED,
	};

	Kind kind = VALUE;
	Variant value;
	StringName name;
	Variant::Operator op = Variant::OP_MAX;
	Variant::Type type = Variant::NIL;
	// An Array or Dictionary result is made read-only, as the analyser makes
	// the containers of a constant (make_expression_reduced_value()).
	bool read_only = false;
	Vector<Ref<Fold>> args;
	// A step one of the engine's debug-only checks refuses (a rotation about
	// an axis that is not normalized, a quaternion that is not, ...): debug
	// builds give `debug_value`, the value Godot folded here, and release
	// builds, which have no such check, compute the step.
	bool debug_check = false;
	Variant debug_value;
	// Reads an object with a script (a preloaded resource), whose _init(),
	// setters or getter may give another value on each machine, and at each
	// read: the value folded here is not compared with the replay's.
	bool runs_code = false;
};

// Whether computing `p_fold` may run a script's code (Fold::runs_code of any step).
bool fold_runs_code(const Ref<Fold> &p_fold);

// The Fold of `p_expression`'s folded value if that value depends on the
// machine that folds it, else null. Sets `r_error` if GDNC cannot compute it
// on the device as Godot computed it here.
Ref<Fold> fold_expression(const GDScriptParser::ExpressionNode *p_expression, String &r_error);

// The same for the value a script's constant map holds for `p_name`, folded
// from `p_source` (GDScriptCompiler::named_constant_observer): a constant's
// initializer, or the EnumNode the value or dictionary of values is of.
Ref<Fold> fold_named_constant(const StringName &p_name, const GDScriptParser::Node *p_source, const Variant &p_value, String &r_error);

// How the device computes a use of the constant `p_values[p_index]`, whose
// Fold is `p_folds[p_index]` (null if its value is the same everywhere),
// which the bytecode generator gave the slot of the constants added before
// it, `p_values[0...p_index - 1]`, as they compare equal here: a MERGED Fold,
// or null if none of them depends on the machine.
Ref<Fold> fold_slot_use(const Vector<Ref<Fold>> &p_folds, const Vector<Variant> &p_values, int p_index);

// Whether the constants `p_values[p_a]` and `p_values[p_b]`, as for
// fold_slot_use(), are the same on every machine.
bool same_constant(const Vector<Ref<Fold>> &p_folds, const Vector<Variant> &p_values, int p_a, int p_b);

// Whether reads of the adds `p_a` and `p_b` to one slot give the same value
// on every machine (fold_slot_use()), so which of them a read is of cannot
// matter.
bool same_slot_use(const Vector<Ref<Fold>> &p_folds, const Vector<Variant> &p_values, int p_a, int p_b);

// Computes `p_fold` here, as generated code computes it on the device.
Variant replay_fold(const Ref<Fold> &p_fold, bool &r_valid);

// Whether the engine error at `p_file`:`p_line` exists only in debug builds
// (gdnc_debug_checks.gen.h).
bool is_debug_check(const char *p_file, int p_line);

// floori(), ceili() and roundi(): the runtime's own take an int or a Variant
// as it is (gdnc::utility in bridge/src/gdnc_runtime_builtins.h), since converting an
// int to their float parameter first loses what one platform's engine keeps.
bool rounds_to_int(const StringName &p_function);

// One line describing `p_fold`, for `gdnc dump` and comments in generated code.
String fold_to_text(const Ref<Fold> &p_fold);

} // namespace gdnc
