// GDNC intermediate representation (IR) for recorded GDScript code generation.
//
// The recorder (gdnc_recorder.h) captures every call Godot's GDScript
// compiler makes to its code generator. This file holds the result: one
// IRFunction per compiled function, made of IROps, plus an IRClass header
// for the script as a whole.
//
// Operands are kept structured (address mode, slot, static type, constant
// value), because the C++ emitter (gdnc_emitter.h) needs the values, not
// their text. to_text() renders the stable text form used by `gdnc dump` and
// the golden files.

#pragma once

#include "core/object/object.h"
#include "core/string/string_name.h"
#include "core/string/ustring.h"
#include "core/templates/hash_map.h"
#include "core/templates/vector.h"

#include "gdnc_fold.h"

#include "modules/gdscript/gdscript_codegen.h"

namespace gdnc {

// One operand address: where a value lives, and its static type.
struct IRAddress {
	GDScriptCodeGenerator::Address::AddressMode mode = GDScriptCodeGenerator::Address::NIL;
	uint32_t slot = 0; // Member index, local/parameter/temporary slot, or constant index.
	GDScriptDataType type;
	Variant constant; // The value, for CONSTANT addresses only.
	Ref<Fold> fold; // How the device computes `constant`, if it depends on the machine (gdnc_fold.h).
};

// One named operand of an op, e.g. `target=temp[0]:int` or `name=text`.
struct IRField {
	enum Kind {
		ADDRESS,
		ADDRESS_LIST,
		NAME, // An identifier: a property, method or function name.
		TEXT, // Anything else: an operator, type or flag, or "Class.method".
	};

	const char *key = "";
	Kind kind = TEXT;
	IRAddress address; // ADDRESS
	Vector<IRAddress> list; // ADDRESS_LIST
	String text; // NAME and TEXT
	GDScriptDataType type; // For TEXT fields that name a type; `text` is type_to_text(type).

	// Every address the field holds: its list, then its address.
	template <typename F>
	void for_each_address(F &&p_visit) const {
		for (const IRAddress &listed : list) {
			p_visit(listed);
		}
		if (kind == ADDRESS) {
			p_visit(address);
		}
	}
};

// One recorded code-generator call.
struct IROp {
	StringName op; // Generator method name without the "write_" prefix, e.g. "binary_operator".
	int line = 0; // Source line, from the most recent write_newline().
	Vector<IRField> fields; // In a fixed order per op.
	uint32_t method_hash = 0; // MethodBind::get_hash(), for the call_method_bind ops only.
};

// A parameter or local variable.
struct IRVariable {
	StringName name;
	GDScriptDataType type;
	uint32_t slot = 0; // The slot its addresses refer to.
};

// A parameter or local entering its scope, or leaving it: GDScript's
// GDScriptFunction::StackDebug, which tells its debugger what to list.
struct IRScopeChange {
	int line = 0; // Of the statement before it.
	bool added = true;
	bool is_param = false;
	int variable = 0; // Its index in IRFunction::params or locals.
};

struct IRFunction {
	int id = -1; // Unique within one compilation session: what a `lambda` op refers to.
	// The slot of the local holding a rest parameter (`...args`), or -1.
	int rest_slot = -1;
	String script_path;
	String class_name; // Fully qualified, e.g. "res://a.gd" or "res://a.gd::Inner".
	StringName name;
	bool is_static = false;
	Vector<IRVariable> params; // In declaration order.
	Vector<IRVariable> locals; // In the order the compiler added them.
	Vector<IRScopeChange> scope_changes; // In the order the compiler made them.
	GDScriptDataType return_type;
	Vector<IROp> ops;
	bool may_call_itself = false; // Through any calls (find_recursive_functions()).
	int initial_line = 0; // The `func` line: where errors before the first statement (default arguments) are reported.
};

struct IRMember {
	StringName name;
	uint32_t index = 0;
	GDScriptDataType type;
	PropertyInfo info; // As the engine sees it: type, hint and usage.
	bool exported = false;
	bool has_accessors = false; // A setter or getter is declared.
	StringName setter; // The setter function's name (e.g. "@x_setter" or "set_x"), or empty.
	StringName getter;
};

// A named constant of a class (`const`, `enum`, a preload), already folded
// to its value by Godot's compiler.
struct IRConstant {
	StringName name;
	Variant value;
	Ref<Fold> fold; // As in IRAddress.
};

struct IRClass {
	String path; // Fully qualified name: the file path, plus "::Inner" for inner classes (the class_name for global classes).
	String script_path; // The res:// file the class is in.
	String base; // Native class name, or the base script's path (fully qualified name for an inner class).
	bool base_is_script = false;
	String native_base; // The engine class at the root of the hierarchy (the instances' class).
	String uid; // "uid://...", or empty if the script has none.
	StringName global_name; // The class_name, or empty.
	Vector<IRMember> members; // Sorted by index.
	Vector<IRMember> statics; // Static variables, sorted by index.
	Vector<IRConstant> constants; // Sorted by name.
	Vector<MethodInfo> signals; // In declaration order.
	Variant rpc_config; // GDScript::get_rpc_config(): the @rpc settings of its functions, base classes' included.
	HashMap<StringName, MethodInfo> method_info; // Each function's signature as GDScript reports it.
	bool is_abstract = false; // Declared @abstract: cannot be instantiated.
	bool is_tool = false; // Its file starts with @tool.
	bool is_inner = false; // An inner class: `path` is its fully qualified name, it has no file of its own.
	Vector<String> inner_classes; // Its direct inner classes' fully qualified names, in declaration order.
	Vector<IRFunction> functions; // In compile order.
	// What the engine prints, as errors ("E") or warnings ("W"; "e" and "w"
	// for a check only debug builds make, which release builds do not print) then the
	// code, a unit separator (\x1f) and the message, while Godot compiles the script as an exported game loads
	// it (a call with constant arguments it folds that fails, such as
	// posmod(5, 0)): the compiled script prints them when it loads. And,
	// for a script that names editor classes or add-on classes, "P" and how
	// it fails to load where they are missing, one entry for each set of
	// them missing (template_load_failures() in gdnc_compiler.cpp).
	//
	// And, in order among them, "R" then the path of each resource the
	// script preloads: GDScript's analyser loads it then
	// (GDScriptAnalyzer::reduce_preload()). Scripts are not among them, the
	// analyser only parses those; they load as dependencies. "C" for one that
	// may load the script itself (mark_cyclic_preloads()).
	Vector<String> load_errors;
	// The scripts' paths it depends on, in the order GDScript names them
	// as it compiles the script (GDScriptCache's `dependencies`):
	// GDScriptCache::finish_compiling() fully loads each in that order,
	// before the script's static initialisation.
	Vector<String> dependency_order;
};

// The field of `p_op` named `p_key`, or nullptr if it has none.
const IRField *find_field(const IROp &p_op, const char *p_key);

// Formats a GDScript type, e.g. "int", "Node", "Array[int]", "res://a.gd",
// "res://a.gd::Inner", or "Variant" when untyped.
String type_to_text(const GDScriptDataType &p_type);

// The name GDNC uses for a script: its path, or for an inner class (which has
// no path of its own) its fully qualified name.
String script_name(const Script *p_script);

// Formats a constant on one line, e.g. `3`, `"a\nb"`, `NodePath("x")`,
// `Resource("uid://...", "res://a.gd")`, or `<GDScript res://a.gd::Inner>` for
// objects that have no file to refer to.
String constant_to_text(const Variant &p_value);

// Formats an address, e.g. "member[2]:Variant" or "const[0]=3:int".
String address_to_text(const IRAddress &p_address);

// The stable text form of a class, as used by `gdnc dump` and the golden files.
String to_text(const IRClass &p_class);

} // namespace gdnc
