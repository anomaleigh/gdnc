// GDNC C++ emitter. See gdnc_emitter.h for what it produces, and
// tests/emit/spike1/ for reviewed examples.
//
// Naming in the generated code never uses GDScript names as C++ identifiers
// (they may be C++ keywords or Unicode): members are `m<index>`, functions
// `fn<index>`, parameters `p<position>`, locals `l<slot>_<kind>` and
// temporaries `t<slot>_<kind>`. GDScript names appear only in comments and
// escaped string literals.

#include "gdnc_emitter_internal.h"

namespace gdnc {

namespace emitter_internal {

// The builtin types stored as godot-cpp values: fixed size, no heap data,
// the same layout in godot-cpp as in the engine.
// The types a Variant holds without heap storage (the engine's
// Variant::needs_deinit is false; a copy, as that table is private), which
// gdnc::is_trivial() in bridge/src/gdnc_runtime_values.h writes in place. Keep
// the two lists equal; mirror_check.py watches the table
// (variant_needs_deinit).
bool is_trivial_type(Variant::Type p_type) {
	switch (p_type) {
		case Variant::NIL:
		case Variant::BOOL:
		case Variant::INT:
		case Variant::FLOAT:
		case Variant::VECTOR2:
		case Variant::VECTOR2I:
		case Variant::RECT2:
		case Variant::RECT2I:
		case Variant::VECTOR3:
		case Variant::VECTOR3I:
		case Variant::VECTOR4:
		case Variant::VECTOR4I:
		case Variant::PLANE:
		case Variant::QUATERNION:
		case Variant::COLOR:
		case Variant::RID:
			return true;
		default:
			return false;
	}
}

static bool is_value_type(Variant::Type p_type) {
	switch (p_type) {
		case Variant::VECTOR2:
		case Variant::VECTOR2I:
		case Variant::RECT2:
		case Variant::RECT2I:
		case Variant::VECTOR3:
		case Variant::VECTOR3I:
		case Variant::TRANSFORM2D:
		case Variant::VECTOR4:
		case Variant::VECTOR4I:
		case Variant::PLANE:
		case Variant::QUATERNION:
		case Variant::AABB:
		case Variant::BASIS:
		case Variant::TRANSFORM3D:
		case Variant::PROJECTION:
		case Variant::COLOR:
			return true;
		default:
			return false;
	}
}

Kind value_kind(Variant::Type p_type) {
	return Kind(int(Kind::VALUE) + int(p_type));
}

bool is_value(Kind p_kind) {
	return int(p_kind) >= int(Kind::VALUE);
}

// int, float or bool.
bool is_scalar(Kind p_kind) {
	return p_kind == Kind::INT || p_kind == Kind::FLOAT || p_kind == Kind::BOOL;
}

// Stored as a C++ value rather than a Variant.
bool is_native(Kind p_kind) {
	return p_kind != Kind::VARIANT;
}

// The builtin type a native kind holds.
Variant::Type builtin_type_of(Kind p_kind) {
	switch (p_kind) {
		case Kind::INT:
			return Variant::INT;
		case Kind::FLOAT:
			return Variant::FLOAT;
		case Kind::BOOL:
			return Variant::BOOL;
		case Kind::VARIANT:
			return Variant::NIL;
		default:
			return Variant::Type(int(p_kind) - int(Kind::VALUE));
	}
}

Kind kind_of(const GDScriptDataType &p_type) {
	if (p_type.kind == GDScriptDataType::BUILTIN) {
		switch (p_type.builtin_type) {
			case Variant::INT:
				return Kind::INT;
			case Variant::FLOAT:
				return Kind::FLOAT;
			case Variant::BOOL:
				return Kind::BOOL;
			default:
				if (is_value_type(p_type.builtin_type)) {
					return value_kind(p_type.builtin_type);
				}
				break;
		}
	}
	return Kind::VARIANT;
}

// The kind holding a value of builtin type `p_type` (e.g. an operator's result).
Kind kind_of_builtin(Variant::Type p_type) {
	GDScriptDataType type;
	type.kind = GDScriptDataType::BUILTIN;
	type.builtin_type = p_type;
	return kind_of(type);
}

String cpp_type(Kind p_kind) {
	switch (p_kind) {
		case Kind::INT:
			return "int64_t";
		case Kind::FLOAT:
			return "double";
		case Kind::BOOL:
			return "bool";
		case Kind::VARIANT:
			return "Variant";
		default:
			return Variant::get_type_name(builtin_type_of(p_kind)); // godot-cpp uses the engine's names.
	}
}

String kind_suffix(Kind p_kind) {
	switch (p_kind) {
		case Kind::INT:
			return "i";
		case Kind::FLOAT:
			return "f";
		case Kind::BOOL:
			return "b";
		case Kind::VARIANT:
			return "v";
		default:
			return Variant::get_type_name(builtin_type_of(p_kind)).to_lower();
	}
}

bool is_nil_value(const String &p_value) {
	return p_value == "Variant()" || p_value == NIL_CONSTANT;
}

String zero_value(Kind p_kind) {
	switch (p_kind) {
		case Kind::INT:
			return "0";
		case Kind::FLOAT:
			return "0.0";
		case Kind::BOOL:
			return "false";
		case Kind::VARIANT:
			return "Variant()";
		default:
			return cpp_type(p_kind) + "()";
	}
}

// The godot-cpp Variant::Type enumerator for the native kinds.
String variant_type_enum(Kind p_kind) {
	switch (p_kind) {
		case Kind::INT:
			return "Variant::INT";
		case Kind::FLOAT:
			return "Variant::FLOAT";
		case Kind::BOOL:
			return "Variant::BOOL";
		case Kind::VARIANT:
			return "Variant::NIL";
		default:
			return vformat("Variant::Type(%d)", (int)builtin_type_of(p_kind));
	}
}

// The Variant::Operator enumerators, in the engine's order (godot-cpp uses
// the same order and names).
const char *const OPERATOR_ENUMS[Variant::OP_MAX] = {
	"OP_EQUAL", "OP_NOT_EQUAL", "OP_LESS", "OP_LESS_EQUAL", "OP_GREATER", "OP_GREATER_EQUAL",
	"OP_ADD", "OP_SUBTRACT", "OP_MULTIPLY", "OP_DIVIDE", "OP_NEGATE", "OP_POSITIVE", "OP_MODULE", "OP_POWER",
	"OP_SHIFT_LEFT", "OP_SHIFT_RIGHT", "OP_BIT_AND", "OP_BIT_OR", "OP_BIT_XOR", "OP_BIT_NEGATE",
	"OP_AND", "OP_OR", "OP_XOR", "OP_NOT", "OP_IN"
};

// Maps an operator's IR text (Variant::get_operator_name) back to the enum.
Variant::Operator operator_from_name(const String &p_name) {
	for (int i = 0; i < Variant::OP_MAX; i++) {
		if (Variant::get_operator_name(Variant::Operator(i)) == p_name) {
			return Variant::Operator(i);
		}
	}
	return Variant::OP_MAX;
}

// A C++ string literal holding `p_text` as UTF-8. Every byte outside
// printable ASCII, and `"`, `\` and `?` (trigraph-safe), is an octal escape:
// octal escapes stop after three digits, unlike `\x`, which would swallow
// following hex digits.
String c_string(const String &p_text) {
	const CharString utf8 = p_text.utf8();
	String literal = "\"";
	for (int i = 0; i < utf8.length(); i++) {
		const uint8_t c = utf8[i];
		if (c >= 0x20 && c < 0x7f && c != '"' && c != '\\' && c != '?') {
			literal += String::chr(c);
		} else {
			literal += vformat("\\%03o", c);
		}
	}
	return literal + "\"";
}

// godot-cpp renames engine identifiers that are C++ keywords
// (escape_identifier() in thirdparty/godot-cpp/binding_generator.py,
// watched by tools/mirror_check.py).
String godot_cpp_identifier(const String &p_name) {
	static const char *const RENAMED[][2] = {
		{ "class", "_class" }, { "char", "_char" }, { "short", "_short" }, { "bool", "_bool" },
		{ "int", "_int" }, { "default", "_default" }, { "case", "_case" }, { "switch", "_switch" },
		{ "export", "_export" }, { "template", "_template" }, { "new", "new_" }, { "operator", "_operator" },
		{ "typeof", "type_of" }, { "typename", "type_name" }, { "enum", "_enum" }
	};
	for (const auto &renamed : RENAMED) {
		if (p_name == renamed[0]) {
			return renamed[1];
		}
	}
	return p_name;
}

bool is_typed_container(const GDScriptDataType &p_type) {
	return p_type.kind == GDScriptDataType::BUILTIN && (p_type.builtin_type == Variant::ARRAY || p_type.builtin_type == Variant::DICTIONARY) && p_type.has_container_element_types();
}

// A builtin type as a godot-cpp expression, e.g. "Variant::Type(4) /* String */".
String type_enum(Variant::Type p_type) {
	return vformat("Variant::Type(%d) /* %s */", (int)p_type, Variant::get_type_name(p_type));
}

static bool is_ascii(const String &p_text) {
	for (int i = 0; i < p_text.length(); i++) {
		if (p_text[i] > 0x7f) {
			return false;
		}
	}
	return true;
}

// An expression building a godot::String from `p_text`. String(const char *)
// reads Latin-1, so non-ASCII text goes through String::utf8().
String string_expr(const String &p_text) {
	return is_ascii(p_text) ? vformat("String(%s)", c_string(p_text)) : vformat("String::utf8(%s)", c_string(p_text));
}

// Source text for a comment. A control character (a lone CR ends a `//`
// comment for the C++ compiler) becomes a space, and a trailing backslash,
// which would continue the comment onto the next C++ line, is dropped.
String comment_text(const String &p_line) {
	String text;
	for (int i = 0; i < p_line.length(); i++) {
		text += p_line[i] < 0x20 ? char32_t(' ') : p_line[i];
	}
	text = text.strip_edges();
	while (text.ends_with("\\")) {
		text = text.substr(0, text.length() - 1).strip_edges();
	}
	return text;
}

// XORs `p_data` with the keystream of `p_key` (32 bytes) and `p_nonce`: the
// same code as protect_keystream() in bridge/src/gdnc_runtime_constants.h, which
// decodes it; keep the two identical.
void protect_bytes(Vector<uint8_t> &p_data, const Vector<uint8_t> &p_key, uint64_t p_nonce) {
	uint64_t state = p_nonce * 0x9E3779B97F4A7C15ULL;
	for (int i = 0; i < 32; i++) {
		state = (state ^ p_key[i]) * 0x100000001B3ULL;
	}
	uint64_t word = 0;
	for (int i = 0; i < p_data.size(); i++) {
		if (i % 8 == 0) {
			uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
			z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
			z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
			word = z ^ (z >> 31);
		}
		p_data.write[i] ^= static_cast<uint8_t>(word >> (8 * (i % 8)));
	}
}

// Ends a function's #line-mapped code: replaced by resolve_line_markers().
const char *const GENERATED_LINE_MARKER = "#line __GDNC_GENERATED_LINE__";

// Replaces each GENERATED_LINE_MARKER line of `p_cpp` with a #line directive
// pointing back at the generated file itself, so code between functions
// (and compile errors in it) is attributed to `p_file`, not a .gd line.
// Inside a function, repeats each .gd #line directive before every C++ line
// that follows it: a directive numbers the lines after it consecutively, so
// the third C++ line of .gd line 19 would otherwise claim line 21.
static String resolve_line_markers(const String &p_cpp, const String &p_file) {
	Vector<String> out;
	String mapped; // The .gd directive in effect, or empty.
	for (const String &line : p_cpp.split("\n")) {
		if (line == GENERATED_LINE_MARKER) {
			// #line N names the line after the directive; lines count from 1.
			out.push_back(vformat("#line %d \"%s\"", out.size() + 2, p_file));
			mapped = String();
		} else if (line.begins_with("#line ")) {
			out.push_back(line);
			mapped = line;
		} else {
			if (!mapped.is_empty()) {
				out.push_back(mapped);
			}
			out.push_back(line);
		}
	}
	return String("\n").join(out);
}

bool ScriptEmitter::fail(int p_line, const String &p_what) {
	if (error.is_empty()) {
		error = vformat("%s:%d: gdnc: unsupported %s", ir.script_path, p_line, p_what);
	}
	return false;
}

// A pattern GDNC never compiles (requirements.md §2.3): it needs the
// interpreter for project code, which a compiled build does not have.
bool ScriptEmitter::reject(int p_line, const String &p_what, const String &p_workaround) {
	if (error.is_empty()) {
		error = vformat("%s:%d: gdnc: rejected %s: compiled builds run no project code through the interpreter (requirements.md section 2.3). %s", ir.script_path, p_line, p_what, p_workaround);
	}
	return false;
}

void ScriptEmitter::line(const String &p_text) {
	out += String("\t").repeat(depth) + p_text + "\n";
}

// Stores the function's result `p_value` (held as `p_kind`) in `*r_ret`
// (MethodFn in class_info.h): in place for plain values.
String ScriptEmitter::set_result(const String &p_value, Kind p_kind) {
	switch (p_kind) {
		case Kind::INT:
		case Kind::FLOAT:
		case Kind::BOOL:
			return vformat("gdnc::assign(*r_ret, static_cast<%s>(%s));", cpp_type(p_kind), p_value);
		case Kind::VARIANT:
			return is_nil_value(p_value) ? String("gdnc::clear(*r_ret);") : vformat("gdnc::assign(*r_ret, %s);", p_value);
		default:
			if (is_trivial_type(builtin_type_of(p_kind))) {
				return vformat("gdnc::assign_trivial(*r_ret, %s, %s);", variant_type_enum(p_kind), p_value);
			}
			return vformat("*r_ret = %s;", p_value);
	}
}

// The statement storing the empty typed container `p_type` (Array[T] or
// Dictionary[K, V]) in Variant `p_target`, or an empty string if an
// element type is unsupported.
String ScriptEmitter::empty_typed_container(const String &p_target, const GDScriptDataType &p_type) {
	if (p_type.builtin_type == Variant::ARRAY) {
		const String element = element_type(p_type.get_container_element_type(0));
		return element.is_empty() ? String() : vformat("gdnc::construct_typed_array(%s, %s, nullptr, 0);", p_target, element);
	}
	const String key = element_type(p_type.get_container_element_type_or_variant(0));
	const String value = element_type(p_type.get_container_element_type_or_variant(1));
	return key.is_empty() || value.is_empty() ? String() : vformat("gdnc::construct_typed_dictionary(%s, %s, %s, nullptr, 0);", p_target, key, value);
}

// Whether `p_value` is the temporary the op just before built as a typed
// container of exactly the element types of `p_type`: a container just
// built typed passes the assignment's or return's check, which is left out.
bool ScriptEmitter::built_typed_just_before(const IRAddress &p_value, const GDScriptDataType &p_type) {
	if (p_value.mode != Address::TEMPORARY || current_op < 1) {
		return false;
	}
	const IROp &built = function->ops[current_op - 1];
	const bool array = built.op == StringName("construct_typed_array");
	if (!array && built.op != StringName("construct_typed_dictionary")) {
		return false;
	}
	const IRAddress &target = address(built, "target");
	if (target.mode != Address::TEMPORARY || target.slot != p_value.slot || p_type.builtin_type != (array ? Variant::ARRAY : Variant::DICTIONARY)) {
		return false;
	}
	if (array) {
		return element_type(type_of(built, "element")) == element_type(p_type.get_container_element_type(0));
	}
	return element_type(type_of(built, "key")) == element_type(p_type.get_container_element_type_or_variant(0)) &&
			element_type(type_of(built, "value")) == element_type(p_type.get_container_element_type_or_variant(1));
}

// What a function returns when a runtime error aborts it: the empty value
// of its return type, as the interpreter's construct_empty_value_for_data_type().
String ScriptEmitter::set_empty_result() {
	const GDScriptDataType &type = function->return_type;
	if (is_native(kind_of(type))) {
		return set_result(zero_value(kind_of(type)), kind_of(type));
	}
	// A typed container's empty value is typed too.
	if (is_typed_container(type)) {
		return empty_typed_container("*r_ret", type);
	}
	if (type.kind == GDScriptDataType::BUILTIN && type.builtin_type != Variant::NIL) {
		return vformat("gdnc::construct_empty(*r_ret, %s);", type_enum(type.builtin_type));
	}
	return "gdnc::clear(*r_ret);";
}

// Reports a runtime error at the current line and aborts the function with
// its return type's empty value, as the interpreter's OPCODE_BREAK does in
// debug builds. Its release build returns null; compiled code the empty value
// there too: a caller takes a typed result to hold its type
// (docs/debugging.md, "Release builds after a runtime error").
String ScriptEmitter::fail_runtime(const String &p_message_expr) {
	return vformat("GDNC_SNAPSHOT(%s); gdnc::runtime_error(SCRIPT_PATH, %d, %s); %s %s", debug_snapshot(op_line), op_line, p_message_expr, set_empty_result(), leave());
}

// What a release build does after a failed step that goes on: `p_variable`,
// its result for `p_target`, holds the engine's failure value (null or a
// message), which a variable of a builtin type cannot: the type's empty value
// instead. Code after it reads the variable as its type, unchecked.
String ScriptEmitter::failed_result(const IRAddress &p_target, const String &p_variable) {
	const GDScriptDataType &type = p_target.type;
	if (type.kind != GDScriptDataType::BUILTIN || type.builtin_type == Variant::NIL || type.builtin_type == Variant::OBJECT || is_native(kind_of(type))) {
		return String();
	}
	// `await null_node.finished`: an await of null goes on at once, as in
	// Godot, where one of an empty Signal would never end.
	if (type.builtin_type == Variant::SIGNAL && p_target.mode == Address::TEMPORARY && current_op + 1 < function->ops.size()) {
		const IROp &next = function->ops[current_op + 1];
		if (next.op == StringName("await") && address(next, "operand").mode == Address::TEMPORARY && address(next, "operand").slot == p_target.slot) {
			return String();
		}
	}
	return is_typed_container(type) ? empty_typed_container(p_variable, type) : vformat("gdnc::construct_empty(%s, %s);", p_variable, type_enum(type.builtin_type));
}

// Reports a runtime error at the current line. A debug build aborts the
// function, as the interpreter does; a release build runs `p_release`
// and goes on, as Godot's release interpreter does, whose checks are
// debug-only (gdscript_vm.cpp): the operation's own result stands. The
// report reaches every logger, a script's Logger too, whose code may free
// or change an object a kept lookup (self_cache) points into: those go by
// name until read again.
String ScriptEmitter::fail_runtime_or(const String &p_message_expr, const String &p_release) {
	const String indent = "\n" + String("\t").repeat(depth);
	String release = p_release;
	for (const KeyValue<String, int> &kept : self_cache) {
		release += vformat("%sclass%d = -1;", release.is_empty() ? "" : " ", kept.value);
	}
	release = release.is_empty() ? String() : "#else" + indent + release + indent;
	return vformat("GDNC_SNAPSHOT(%s); gdnc::runtime_error(SCRIPT_PATH, %d, %s);%s#ifdef DEBUG_ENABLED%s%s %s%s%s#endif", debug_snapshot(op_line), op_line, p_message_expr,
			indent, indent, set_empty_result(), leave(), indent, release);
}

// Emits a check that `p_value` converts to the builtin `p_type`, running
// `p_on_fail` if not, and returns the converted value as an expression.
String ScriptEmitter::checked_conversion(const String &p_value, Variant::Type p_type, const String &p_on_fail, bool p_discarded) {
	line(vformat("if (!gdnc::can_convert_strict(gdnc::as_variant(%s), %s)) {", p_value, type_enum(p_type)));
	depth++;
	line(p_on_fail);
	depth--;
	line("}");
	// `p_discarded`: `p_value` is a temporary the next op clears (cleared_next()), so it can move.
	return p_discarded ? vformat("gdnc::convert_discarded(%s, %s)", p_value, type_enum(p_type)) : vformat("gdnc::convert(gdnc::as_variant(%s), %s)", p_value, type_enum(p_type));
}

// `p_format` names the value's type: as Variant::get_type_name() for an
// assignment, as _get_var_type() for a return (its message names an
// object's class).
String ScriptEmitter::conversion_error(const char *p_format, const String &p_value, const GDScriptDataType &p_type, const String &p_release) {
	const bool is_return = String(p_format).begins_with("Trying to return");
	const String value_type = is_return ? vformat("gdnc::debug_type_name(gdnc::as_variant(%s))", p_value) : vformat("Variant::get_type_name(gdnc::as_variant(%s).get_type())", p_value);
	const String message = vformat("vformat(\"%s\", %s, %s)", p_format, value_type, string_expr(type_to_text(p_type)));
	// Release: ASSIGN_TYPED_BUILTIN converts unchecked (`p_release`, or
	// the conversion that follows the check); a return stops
	// (RETURN_TYPED_BUILTIN leaves the function with the empty value).
	return is_return ? fail_runtime(message) : fail_runtime_or(message, p_release);
}

// write_assign_with_conversion() into `p_target`: `p_value` (held as
// `p_value_kind`) checked, converted and stored. Into a variable held
// natively, a value of another type converts as ASSIGN_TYPED_BUILTIN
// does: the variable keeps its old value where no constructor of its type
// takes it (a release build; a debug build has stopped).
bool ScriptEmitter::store_converted(const IRAddress &p_target, const String &p_value, Kind p_value_kind, bool p_discarded) {
	const Kind kind = kind_of(p_target.type);
	if (!is_native(kind) || !needs_conversion_check(p_value_kind, kind)) {
		const String value = converted(p_value, p_value_kind, p_target.type, p_discarded);
		if (value.is_empty()) {
			return false;
		}
		line(store(p_target, value));
		return true;
	}
	// A value of the type is read in place; any other is converted as
	// ASSIGN_TYPED_BUILTIN does: checked (a debug build stops; a release
	// build reports it and goes on), then Variant::construct(), which keeps
	// the old value where no constructor takes it (gdnc::converted_or()).
	const String variant = vformat("gdnc::as_variant(%s)", p_value);
	line(vformat("if (likely(gdnc::type_of(%s) == %s)) {", variant, variant_type_enum(kind)));
	depth++;
	line(store(p_target, through_variant(p_value, p_value_kind, kind)));
	depth--;
	line("} else {");
	depth++;
	line(vformat("if (!gdnc::can_convert_strict(%s, %s)) {", variant, variant_type_enum(kind)));
	depth++;
	line(conversion_error("Trying to assign value of type '%s' to a variable of type '%s'.", p_value, p_target.type));
	depth--;
	line("}");
	line(store(p_target, vformat("gdnc::converted_or<%s>(%s, %s, %s)", cpp_type(kind), variant_type_enum(kind), variant, read(p_target))));
	depth--;
	line("}");
	return true;
}

// Whether storing a `p_from` value as `p_to` needs a runtime type check:
// int, float and bool always convert to each other; anything else only
// to its own kind without a check.
bool ScriptEmitter::needs_conversion_check(Kind p_from, Kind p_to) {
	return p_from != p_to && !(is_scalar(p_from) && is_scalar(p_to));
}

// `p_value` (held as `p_from`) as an expression C++ converts to `p_to`:
// between a value type and another native kind it goes through a
// Variant, so a Vector2i stored as a Vector2 converts with the engine's
// rules (and code the type check rules out still compiles).
String ScriptEmitter::through_variant(const String &p_value, Kind p_from, Kind p_to) {
	if (is_scalar(p_from) && is_scalar(p_to)) {
		return scalar_conversion(p_value, p_from, p_to);
	}
	if (p_from == Kind::VARIANT && p_to != Kind::VARIANT) {
		// Read in place when it holds the type (gdnc::to_int() and the
		// others), rather than by godot-cpp's conversion, an engine call.
		return read_local_variant_expr(p_value, p_to);
	}
	if (is_native(p_from) && p_to == Kind::VARIANT) {
		// Only stored (store()): gdnc::assign() writes an int, float, bool
		// or value held in place without a godot-cpp Variant (whose move is
		// out of line, and whose destruction an engine call, nil or not).
		return is_scalar(p_from) ? vformat("%s(%s)", cpp_type(p_from), p_value) : p_value;
	}
	const bool direct = p_from == p_to || p_from == Kind::VARIANT;
	return direct ? p_value : vformat("gdnc::as_variant(%s)", p_value);
}

// `p_value` (an int, float or bool) as an expression of scalar kind
// `p_to`: C++'s conversions are the engine's, except a float to an int,
// undefined in C++ out of int's range (gdnc::float_to_int()).
String ScriptEmitter::scalar_conversion(const String &p_value, Kind p_from, Kind p_to) {
	return p_from == Kind::FLOAT && p_to == Kind::INT ? vformat("gdnc::float_to_int(%s)", p_value) : p_value;
}

// Whether `p_address` is a Variant temporary the next op clears: its
// value is not read again, so it can move rather than be copied (a
// copy and a destroy of an object or container are engine calls).
bool ScriptEmitter::cleared_next(const IRAddress &p_address) {
	if (p_address.mode != Address::TEMPORARY || kind_of(p_address.type) != Kind::VARIANT || current_op + 1 >= function->ops.size()) {
		return false;
	}
	const IROp &next = function->ops[current_op + 1];
	if (next.op != StringName("clear_temporaries")) {
		return false;
	}
	for (const IRAddress &cleared : list(next, "addresses")) {
		if (cleared.mode == Address::TEMPORARY && cleared.slot == p_address.slot) {
			return true;
		}
	}
	return false;
}

// Whether temporary `p_address` (a Variant) is not read again before it is
// written, on every path from the op after the current one.
bool ScriptEmitter::dead_after(const IRAddress &p_address) const {
	if (p_address.mode != Address::TEMPORARY || kind_of(p_address.type) != Kind::VARIANT) {
		return false;
	}
	HashMap<int, bool> known;
	return dead_from(p_address.slot, current_op + 1, known);
}

uint32_t op_flags(const StringName &p_op) {
	constexpr uint32_t W = OP_WRITES, S = OP_STRAIGHT, V = OP_VALUE, O = OP_OPENS, C = OP_CLOSES, I = OP_INSIDE, P = OP_PLAIN, N = OP_NO_SELF;
	static const struct {
		const char *op;
		uint32_t flags;
	} TABLE[] = {
		{ "assign", W | S | V | I | P },
		{ "assign_with_conversion", W | S | V | I },
		{ "assign_null", W | S | V | I },
		{ "assign_true", W | S | V | I },
		{ "assign_false", W | S | V | I },
		{ "assign_default_parameter", I },
		{ "binary_operator", W | S | V | I | P },
		{ "unary_operator", W | S | V | I | P },
		{ "call", W | S | V },
		{ "call_self", W | S | V },
		{ "call_utility", W | S | V },
		{ "call_gdscript_utility", W | S | V },
		{ "call_builtin_type", W | S | V },
		{ "call_builtin_type_static", W | S | V },
		{ "call_method_bind", W | S | V },
		{ "call_method_bind_validated", W | S | V },
		{ "call_native_static", W | S | V },
		{ "call_native_static_validated", W | S | V },
		{ "super_call", W | S | V },
		{ "cast", W | S | V },
		{ "construct", W | S | V | P },
		{ "construct_array", W | S | V },
		{ "construct_dictionary", W | S | V },
		{ "construct_typed_array", W | S | V },
		{ "construct_typed_dictionary", W | S | V },
		{ "get", W | S | V },
		{ "get_named", W | S | V | P },
		{ "get_member", W | S | V },
		{ "get_static_variable", W | S | V },
		{ "type_test", W | S | V },
		{ "store_global", W | S },
		{ "store_named_global", W | S },
		{ "lambda", W | S },
		{ "set", S },
		{ "set_member", S },
		{ "set_named", S },
		{ "set_static_variable", S },
		{ "type_adjust", S | V | I },
		{ "start_block", S | I | N },
		{ "end_block", S | I | N },
		{ "clear_temporaries", P },
		{ "clear_address", P },
		{ "if", O | I | N },
		{ "else", I | N },
		{ "endif", C | I | N },
		{ "return", I | N },
		{ "start_for", O | I },
		{ "for", I },
		{ "for_list_assignment", I },
		{ "for_range_assignment", I },
		{ "endfor", C | I },
		{ "break", I },
		{ "continue", I },
		{ "start_while_condition", O | I },
		{ "endwhile", C | I },
		{ "start_ternary", O | I },
		{ "end_ternary", C | I },
		{ "and_left_operand", O | I },
		{ "and_right_operand", I },
		{ "end_and", C | I },
		{ "or_left_operand", O | I },
		{ "or_right_operand", I },
		{ "end_or", C | I },
		{ "jump_if_shared", O | I },
		{ "end_jump_if_shared", C | I },
	};
	static const HashMap<StringName, uint32_t> flags = [] {
		HashMap<StringName, uint32_t> map;
		for (const auto &row : TABLE) {
			map.insert(StringName(row.op), row.flags);
		}
		return map;
	}();
	const uint32_t *found = flags.getptr(p_op);
	return found != nullptr ? *found : 0;
}

// Whether every path from op `p_from` writes temporary slot `p_slot` (as an
// op's target, or clearing it) before reading it. Control flow is
// structured: an op opening a structure (an if, a loop, a short-circuit or
// ternary expression, a shared-value skip) pairs with its closing op, and
// only a loop's end, continue and break jump other than forward within it.
// So scanning on, a write covers the reads after it until the branch it is
// in ends; at the scan's own level it answers yes. A break or continue
// leaving a loop the scan is inside adds the paths it takes: past the
// loop's end, or back to its iteration. `r_known` holds the answers found
// per op. A scan reaching an op it is still answering has gone round a
// loop without a read, so assumes yes: every answer joins the first with
// "and", so any no found anywhere still makes that one no.
bool ScriptEmitter::dead_from(int p_slot, int p_from, HashMap<int, bool> &r_known) const {
	if (const bool *answer = r_known.getptr(p_from)) {
		return *answer;
	}
	r_known[p_from] = true;
	const Vector<IROp> &ops = function->ops;
	// The index of the op closing the structure that `p_index` is in.
	const auto close_of = [&](int p_index) {
		for (int depth = 0; p_index < ops.size(); p_index++) {
			const uint32_t flags = op_flags(ops[p_index].op);
			depth += (flags & OP_OPENS) ? 1 : ((flags & OP_CLOSES) ? -1 : 0);
			if (depth < 0) {
				break;
			}
		}
		return p_index;
	};
	// The end of the innermost loop that `p_index` is in, past any ifs.
	const auto loop_end = [&](int p_index) {
		int end = close_of(p_index);
		while (end < ops.size() && ops[end].op != StringName("endfor") && ops[end].op != StringName("endwhile")) {
			end = close_of(end + 1);
		}
		return end;
	};
	// Both paths out of the end of an enclosing loop: back to its iteration, and past its end.
	const auto leave_loop = [&](int p_end) {
		ERR_FAIL_COND_V(p_end >= ops.size(), false);
		int head = p_end - 1;
		for (int depth = 0; head >= 0; head--) {
			const uint32_t flags = op_flags(ops[head].op);
			depth += (flags & OP_CLOSES) ? 1 : ((flags & OP_OPENS) ? -1 : 0);
			if (depth < 0) {
				break;
			}
		}
		ERR_FAIL_COND_V(head < 0, false);
		int iteration = head + 1; // A while loop goes back to its condition.
		if (String(ops[head].op) == "start_for") {
			while (iteration < p_end && String(ops[iteration].op) != "for") {
				iteration++;
			}
		}
		return dead_from(p_slot, iteration, r_known) && dead_from(p_slot, p_end + 1, r_known);
	};
	struct Open {
		bool loop = false;
		bool covered = false; // Whether this branch has written the slot so far.
	};
	Vector<Open> open; // The structures opened during the scan, innermost last.
	bool dead = true;
	for (int i = p_from; i < ops.size(); i++) {
		const IROp &op = ops[i];
		const String name = op.op;
		if (name == "await") {
			dead = false;
			break;
		}
		bool covered = false;
		bool in_loop = false;
		for (const Open &structure : open) {
			covered = covered || structure.covered;
			in_loop = in_loop || structure.loop;
		}
		const bool clearing = name == "clear_temporaries" || name == "clear_address";
		const bool writer = clearing || (op_flags(op.op) & OP_WRITES);
		bool read = false;
		bool written = false;
		for (const IRField &field : op.fields) {
			field.for_each_address([&](const IRAddress &used) {
				if (used.mode == Address::TEMPORARY && used.slot == p_slot && kind_of(used.type) == Kind::VARIANT) {
					(writer && (clearing || strcmp(field.key, "target") == 0) ? written : read) = true;
				}
			});
		}
		if (read && !covered) {
			dead = false;
			break;
		}
		if (open.is_empty() && (written || name == "return")) {
			break;
		}
		if (written) {
			open.write[open.size() - 1].covered = true;
		}
		if (op_flags(op.op) & OP_OPENS) {
			open.push_back({ name == "start_for" || name == "start_while_condition", false });
		} else if (op_flags(op.op) & OP_CLOSES) {
			if (!open.is_empty()) {
				open.resize(open.size() - 1);
			} else if (name == "endfor" || name == "endwhile") {
				dead = leave_loop(i);
				break;
			}
		} else if (name == "else") {
			if (open.is_empty()) {
				i = close_of(i + 1); // The path from a branch skips the other branch.
			} else {
				open.write[open.size() - 1].covered = false;
			}
		} else if ((name == "break" || name == "continue") && !in_loop) {
			const int end = loop_end(i + 1);
			if (open.is_empty()) {
				dead = name == "break" ? dead_from(p_slot, end + 1, r_known) : leave_loop(end);
				break;
			}
			if (!covered && !(name == "break" ? dead_from(p_slot, end + 1, r_known) : leave_loop(end))) {
				dead = false;
				break;
			}
		}
	}
	r_known[p_from] = dead;
	return dead;
}

// Mirrors GDScriptByteCodeGenerator::write_assign(): values assigned
// between different builtin types are converted (ASSIGN_TYPED_BUILTIN).
bool ScriptEmitter::emit_assign(const IROp &p_op) {
	const IRAddress &target = address(p_op, "target");
	const IRAddress &source = address(p_op, "source");
	if (source.mode == Address::MEMBER && target.mode == Address::TEMPORARY) {
		for (const IRMember &member : ir.members) {
			if (member.index == source.slot && emit_in_place(target, member, String(), [&]() { line(store(target, read(source))); })) {
				return true;
			}
		}
	}
	// A temporary not read again moves too where the target is typed with a
	// type that cannot hold an object (a String, a packed array...): the
	// move leaves the target's old value in the temporary until it is next
	// written, and releasing such a value runs no code, so when is unseen.
	const bool plain_target = !(target.mode == Address::LOCAL_VARIABLE && kept_slots.has(target.slot)) && target.type.kind == GDScriptDataType::BUILTIN && (target.type.builtin_type == Variant::STRING || target.type.builtin_type == Variant::STRING_NAME || target.type.builtin_type == Variant::NODE_PATH || target.type.builtin_type == Variant::PACKED_STRING_ARRAY || packed_class(target.type.builtin_type) != nullptr);
	const bool move = (cleared_next(source) || (plain_target && source.type.kind == GDScriptDataType::BUILTIN && source.type.builtin_type == target.type.builtin_type && dead_after(source))) && kind_of(target.type) == Kind::VARIANT;
	// Into an untyped variable, from a temporary not read again whose type
	// holds no object, directly or inside (`r = PackedInt32Array()`,
	// `r = a + "!"`; not an Array, Dictionary or Callable): its value
	// swapped in, and the variable's old value, which the swap left in the
	// temporary, released at once, where the copy would release it
	// (OPCODE_ASSIGN's operator=); the temporary's own reference, which the
	// copy would leave until it is next written, is never seen for such a
	// type.
	const Variant::Type source_type = source.type.kind == GDScriptDataType::BUILTIN ? source.type.builtin_type : Variant::NIL;
	const bool holds_no_object = source_type != Variant::NIL && source_type != Variant::OBJECT && source_type != Variant::ARRAY && source_type != Variant::DICTIONARY && source_type != Variant::CALLABLE;
	if (!move && holds_no_object && target.type.kind == GDScriptDataType::VARIANT && is_variant_variable(target) && dead_after(source)) {
		line(vformat("gdnc::assign(%s, std::move(%s));", write(target), read(source)));
		line(vformat("gdnc::release(%s);", write(source)));
		return true;
	}
	const String value = read(source);
	const String moved = move ? vformat("std::move(%s)", value) : value;
	moved_op = move ? current_op : -1;
	if (is_typed_container(target.type)) {
		// write_assign(): ASSIGN_TYPED_ARRAY/DICTIONARY, a check, no conversion.
		if (!built_typed_just_before(source, target.type) && !typed_container_check(value, target.type)) {
			return false;
		}
		line(store(target, moved));
		return true;
	}
	const bool convert = target.type.kind == GDScriptDataType::BUILTIN && source.type.kind == GDScriptDataType::BUILTIN && target.type.builtin_type != source.type.builtin_type;
	if (!convert || (is_scalar(kind_of(target.type)) && is_scalar(kind_of(source.type)))) {
		// int, float and bool convert as C++ does, which matches Variant's
		// rules; a Variant into a native variable is read in place when
		// it holds the variable's type (gdnc::to_float() and the rest).
		const bool from_variant = kind_of(source.type) == Kind::VARIANT && is_native(kind_of(target.type));
		const String native = is_native(kind_of(target.type)) ? read_native(source) : moved;
		line(store(target, from_variant ? read_local_variant_expr(value, kind_of(target.type)) : scalar_conversion(native, kind_of(source.type), kind_of(target.type))));
		return true;
	}
	if (is_native(kind_of(target.type))) {
		return store_converted(target, value, kind_of(source.type));
	}
	const char *message = "Trying to assign value of type '%s' to a variable of type '%s'.";
	line(store(target, checked_conversion(value, target.type.builtin_type, conversion_error(message, value, target.type), move)));
	return true;
}

// Mirrors write_return(): with `conversion`, the value is checked and
// converted to the function's return type (RETURN_TYPED_BUILTIN).
bool ScriptEmitter::emit_return(const IROp &p_op) {
	const IRAddress &value_address = address(p_op, "value");
	if (value_address.mode == Address::NIL) {
		line(leave());
		return true;
	}
	const String value = read(value_address);
	const Kind value_kind = kind_of(value_address.type);
	const GDScriptDataType &type = function->return_type;
	// A Variant the function owns (a local, a temporary, a parameter's
	// copy) is not read after `return`, so it moves to the result: a copy
	// and a destroy of a String or a container are engine calls each.
	// A parameter never written may be a caller's variable (lends_argument()).
	const bool lent = value_address.mode == Address::FUNCTION_PARAMETER && param_unwritten(*function, param_position(value_address.slot));
	const bool owned = (value_address.mode == Address::LOCAL_VARIABLE || value_address.mode == Address::TEMPORARY || value_address.mode == Address::FUNCTION_PARAMETER) && !lent;
	const String result = owned && value_kind == Kind::VARIANT ? vformat("std::move(%s)", value) : value;
	if (text(p_op, "conversion") != "true" || type.kind == GDScriptDataType::VARIANT) {
		line(set_result(result, value_kind) + " " + leave());
		return true;
	}
	if (is_typed_container(type)) {
		if (!built_typed_just_before(value_address, type) && !typed_container_check(value, type, true)) {
			return false;
		}
		line(set_result(result, value_kind) + " " + leave());
		return true;
	}
	if (type.kind == GDScriptDataType::NATIVE || is_script_type(type)) {
		if (!emit_object_check(value, type, true)) {
			return false;
		}
		line(set_result(result, value_kind) + " " + leave());
		return true;
	}
	if (type.kind != GDScriptDataType::BUILTIN) {
		return fail(p_op.line, vformat("return conversion to %s", type_to_text(type)));
	}
	const char *message = "Trying to return a value of type \\\"%s\\\" from a function whose return type is \\\"%s\\\".";
	const Kind kind = kind_of(type);
	if (is_native(kind)) {
		if (needs_conversion_check(value_kind, kind)) {
			line(vformat("if (!gdnc::can_convert_strict(gdnc::as_variant(%s), %s)) {", value, variant_type_enum(kind)));
			depth++;
			line(conversion_error(message, value, type));
			depth--;
			line("}");
		}
		line(set_result(vformat("static_cast<%s>(%s)", cpp_type(kind), through_variant(value, value_kind, kind)), kind) + " " + leave());
		return true;
	}
	line(set_result(checked_conversion(value, type.builtin_type, conversion_error(message, value, type)), Kind::VARIANT) + " " + leave());
	return true;
}

// `p_format` for each of `p_names` (each %s is the name), in a debug build only.
static String debug_only(const Vector<String> &p_names, const char *p_format) {
	if (p_names.is_empty()) {
		return String();
	}
	String out = "#ifdef DEBUG_ENABLED\n";
	for (const String &name : p_names) {
		out += String(p_format).replace("%s", name);
	}
	return out + "#endif\n";
}

// A coroutine frame's field `p_name` of C++ type `p_type`, declared, and
// the expression for it: a Variant or String over gdnc::LocalVariant or
// LocalString (the field `<name>_storage`).
String ScriptEmitter::frame_field(const String &p_type, const String &p_name) {
	if (p_type == "Variant" || p_type == "String") {
		return vformat("\tgdnc::Local%s %s_storage;\n", p_type, p_name);
	}
	return vformat("\t%s %s{};\n", p_type, p_name);
}

String ScriptEmitter::frame_field_access(const String &p_type, const String &p_name) {
	return p_type == "Variant" || p_type == "String" ? vformat("frame->%s_storage.get()", p_name) : "frame->" + p_name;
}

int ScriptEmitter::param_position(uint32_t p_slot) const {
	return param_position(*function, p_slot);
}

int ScriptEmitter::param_position(const IRFunction &p_function, uint32_t p_slot) {
	for (int i = 0; i < p_function.params.size(); i++) {
		if (p_function.params[i].slot == p_slot) {
			return i;
		}
	}
	return -1;
}

// Whether `p_op` gives a member its type's empty value just before a
// constant is assigned to it (`var open := false`, the last or only typed
// member of a script): nothing can see the first value.
bool ScriptEmitter::overwritten_next(const IROp &p_op) const {
	const IRAddress &target = address(p_op, "target");
	if (target.mode != Address::MEMBER || !list(p_op, "args").is_empty() || current_op + 1 >= function->ops.size()) {
		return false;
	}
	const IROp &next = function->ops[current_op + 1];
	return next.op == StringName("assign") && address(next, "target").mode == target.mode && address(next, "target").slot == target.slot &&
			address(next, "source").mode == Address::CONSTANT;
}

bool ScriptEmitter::emit_op(const IROp &p_op) {
	const String op = p_op.op;
	// Code before the first statement (default arguments) runs at the `func` line.
	op_line = p_op.line > 0 ? p_op.line : function->initial_line;
	if (op != "binary_operator") {
		known_temporaries.clear();
	}
	if (op == "start_block" || op == "end_block") {
		return true; // Scopes come from if/else/endif; locals are function-wide.
	}
	if (op == "construct" && overwritten_next(p_op)) {
		return true;
	}
	line(vformat("// %s", op));
	if ((op == "call_utility" || op == "call_builtin_type") && emit_decimal_length(op == "call_utility" ? current_op : current_op - 1)) {
		return true;
	}
	if (const IRAddress *array = native_array_of(p_op)) {
		return emit_native_array_op(p_op, *array);
	}
	if (op == "assign") {
		return emit_assign(p_op);
	}
	if (op == "assign_with_conversion") {
		return emit_assign_with_conversion(p_op);
	}
	if (op == "binary_operator") {
		return emit_binary_operator(p_op);
	}
	if (op == "construct") {
		return emit_construct(p_op);
	}
	if (op == "return") {
		return emit_return(p_op);
	}
	if (op == "if") {
		if (!text(p_op, "debug_only").is_empty()) { // An assert()'s.
			in_assert = true;
			line("#ifdef DEBUG_ENABLED");
			line("{");
			depth++;
			return true;
		}
		line(vformat("if (%s) {", condition(address(p_op, "condition"))));
		depth++;
		return true;
	}
	if (op == "else") {
		depth--;
		line("} else {");
		depth++;
		return true;
	}
	if (op == "endif") {
		depth--;
		line("}");
		if (!text(p_op, "debug_only").is_empty()) {
			line("#endif");
			in_assert = false;
		}
		return true;
	}
	if (op == "call_method_bind" || op == "call_method_bind_validated") {
		return emit_reflected(p_op, text(p_op, "method").get_slicec('.', 1), [&] { return emit_method_bind(p_op); });
	}
	if (op == "call_utility") {
		return emit_call_utility(p_op);
	}
	if (op == "call_native_static" || op == "call_native_static_validated") {
		return emit_call_native_static(p_op);
	}
	if (op == "call_builtin_type_static") {
		return emit_call_builtin_type_static(p_op);
	}
	if (op == "call") {
		return emit_reflected(p_op, text(p_op, "function"), [&] { return emit_call(p_op); });
	}
	if (op == "call_self" || op == "call_self_async") {
		// _async: the callee may be a coroutine; the await that follows
		// handles a function state it returns.
		return emit_call_self(p_op);
	}
	if (op == "call_async") {
		return emit_call(p_op);
	}
	if (op == "await") {
		return emit_await(p_op);
	}
	if (op == "super_call") {
		return emit_super_call(p_op);
	}
	if (op == "lambda") {
		return emit_lambda(p_op);
	}
	if (op == "get_named") {
		return emit_named(p_op, false);
	}
	if (op == "set_named") {
		return emit_named(p_op, true);
	}
	if (op == "store_global" || op == "store_named_global") {
		return emit_store_global(p_op, op == "store_global");
	}
	if (op == "get_static_variable" || op == "set_static_variable") {
		return emit_static_variable(p_op, op == "set_static_variable");
	}
	if (op == "set_member" || op == "get_member") {
		return emit_member(p_op, op == "set_member");
	}
	if (op == "unary_operator") {
		return emit_unary_operator(p_op);
	}
	if (op == "type_test") {
		return emit_type_test(p_op);
	}
	if (op == "call_builtin_type") {
		return emit_reflected(p_op, text(p_op, "method"), [&] { return emit_call(p_op, "method"); });
	}
	if (op == "call_gdscript_utility") {
		return emit_call_gdscript_utility(p_op);
	}
	if (op == "and_left_operand" || op == "and_right_operand" || op == "end_and" || op == "or_left_operand" || op == "or_right_operand" || op == "end_or") {
		return emit_logic_op(p_op, op);
	}
	if (op == "start_ternary" || op == "ternary_condition" || op == "ternary_true_expr" || op == "ternary_false_expr" || op == "end_ternary") {
		return emit_ternary_op(p_op, op);
	}
	if (op == "assign_null" || op == "assign_true" || op == "assign_false") {
		const IRAddress &target = address(p_op, "target");
		const bool null = op == "assign_null";
		line(store(target, null ? String(zero_value(kind_of(target.type))) : String(op == "assign_true" ? "true" : "false")));
		return true;
	}
	if (op == "type_adjust") {
		const IRAddress &target = address(p_op, "target");
		if (!is_native(kind_of(target.type))) {
			line(vformat("gdnc::type_adjust(%s, %s);", write(target), type_enum(Variant::get_type_by_name(text(p_op, "type")))));
		}
		return true;
	}
	if (op == "clear_address") {
		return emit_clear_address(address(p_op, "address"));
	}
	if (op == "cast") {
		return emit_cast(p_op);
	}
	if (op == "assign_default_parameter") {
		return emit_assign_default_parameter(p_op);
	}
	if (op == "construct_array" || op == "construct_dictionary" || op == "construct_typed_array" || op == "construct_typed_dictionary") {
		return emit_construct_container(p_op, op);
	}
	if (op == "get" || op == "set") {
		return emit_keyed(p_op, op == "set");
	}
	if (op == "assert") {
		return emit_assert(p_op);
	}
	if (op == "breakpoint") {
		line(vformat("GDNC_BREAKPOINT(%s);", debug_snapshot(op_line)));
		return true;
	}
	if (op == "jump_if_shared") {
		// A value written back into its container (`a[0].x = 1`) only when it is a copy.
		const IRAddress &value = address(p_op, "value");
		// A variable in place (emit_in_place()) is no copy.
		const InPlace *variable = value.mode == Address::TEMPORARY ? in_place.getptr(value.slot) : nullptr;
		const String copied = variable != nullptr ? vformat("%s == &%s && ", variable->pointer, vformat("t%d_%s", value.slot, kind_suffix(Kind::VARIANT))) : String();
		line(vformat("if (%s!gdnc::is_shared(gdnc::as_variant(%s))) {", copied, read(value)));
		depth++;
		return true;
	}
	if (op == "end_jump_if_shared") {
		depth--;
		line("}");
		return true;
	}
	if (op == "clear_temporaries") {
		// End of a statement: release temporaries that may hold objects. The
		// first is the one the assignment just before moved from, if any: it
		// holds the variable's old value, which GDScript's assignment released.
		const Vector<IRAddress> &temporaries = list(p_op, "addresses");
		const bool moved = moved_op == current_op - 1;
		for (const bool first : { true, false }) {
			for (const IRAddress &temporary : temporaries) {
				if ((moved && temporary.slot == address(function->ops[moved_op], "source").slot) == first) {
					line(store(temporary, zero_value(kind_of(temporary.type))));
				}
			}
		}
		return true;
	}
	if (op == "start_while_condition") {
		Loop loop;
		loop.id = next_loop_id++;
		loop.first_op = current_op;
		loop.split = splits_loop();
		loops.push_back(loop);
		open_loop(loops.write[loops.size() - 1], "true");
		return true;
	}
	if (op == "start_for" || op == "for_list_assignment" || op == "for_range_assignment" || op == "for" || op == "endfor" || op == "while" || op == "endwhile" || op == "break" || op == "continue") {
		return emit_loop_op(p_op, op);
	}
	return fail(p_op.line, vformat("operation '%s'", op));
}

// A Variant or String used within one op (a call's result or error),
// over storage that makes no engine calls while it is empty
// (gdnc::LocalVariant, gdnc::LocalString).
void ScriptEmitter::declare_storage(const String &p_type, const String &p_name) {
	line(vformat("gdnc::Local%s %s_storage;", p_type, p_name));
	line(vformat("%s &%s = %s_storage.get();", p_type, p_name, p_name));
}

// Declares `p_name`, where an engine call writes its result of C++ type
// `p_storage`, a builtin the engine keeps on the heap, and returns what a
// store moves into the result's target; an empty String, declaring
// nothing, for any other storage. A String or StringName is held over
// gdnc::LocalString or LocalStringName, and a packed array over
// gdnc::EmptyPacked, empty without an engine call (gdnc::assign() moves
// them on). Any other is the value inside a Variant made with its type, as
// the interpreter makes a call's result (VariantInternal::initialize()):
// godot-cpp's value would be built, copied into the target and destroyed
// through three engine calls. For an Array, Dictionary or NodePath that is
// gdnc::ResultSlot, made without an engine call; for a Callable or Signal,
// and for any result of another GDExtension's method (`p_bind`) and of an
// engine's that needs an Array to be there,
// `p_name`_variant, made by the engine: godot-cpp destroys the value it
// writes over, and the engine reports a null Dictionary destroyed.
String ScriptEmitter::declare_heap_result(const String &p_storage, const String &p_name, const MethodBind *p_bind) {
	// The engine's methods that resize the Array they are given instead of
	// assigning theirs over it (PtrToArgVectorFromArray): one that is there.
	// mirror_check.py fails if the engine gains another.
	const bool resizes = p_bind != nullptr && p_bind->get_instance_class() == StringName("Animation") && p_bind->get_name() == StringName("method_track_get_params");
	const ClassDB::APIType api = p_bind != nullptr ? ClassDB::get_api_type(p_bind->get_instance_class()) : ClassDB::API_CORE;
	const bool extension = api == ClassDB::API_EXTENSION || api == ClassDB::API_EDITOR_EXTENSION;
	if (p_storage == "String" || p_storage == "StringName") {
		declare_storage(p_storage, p_name);
		return vformat("std::move(%s)", p_name);
	}
	for (int i = Variant::NIL + 1; i < Variant::VARIANT_MAX; i++) {
		const Variant::Type type = Variant::Type(i);
		if (type == Variant::OBJECT || is_native(kind_of_builtin(type)) || p_storage != Variant::get_type_name(type)) {
			continue;
		}
		if (type >= Variant::PACKED_BYTE_ARRAY && type <= Variant::PACKED_VECTOR4_ARRAY) {
			line(vformat("gdnc::EmptyPacked<%s> %s_storage;", p_storage, p_name));
			line(vformat("%s &%s = %s_storage.get();", p_storage, p_name, p_name));
			return vformat("std::move(%s)", p_name);
		}
		if (!extension && !resizes && (type == Variant::ARRAY || type == Variant::DICTIONARY || type == Variant::NODE_PATH)) {
			line(vformat("gdnc::ResultSlot %s_slot(Variant::%s);", p_name, type == Variant::ARRAY ? "ARRAY" : type == Variant::DICTIONARY ? "DICTIONARY" : "NODE_PATH"));
			line(vformat("%s &%s = *gdnc::internal_pointer<%s>(%s_slot.get());", p_storage, p_name, p_storage, p_name));
			return vformat("std::move(%s_slot.taken())", p_name);
		}
		declare_storage("Variant", p_name + "_variant");
		line(vformat("gdnc::construct_empty(%s_variant, %s);", p_name, type_enum(type)));
		line(vformat("%s &%s = *gdnc::internal_pointer<%s>(%s_variant);", p_storage, p_name, p_storage, p_name));
		return vformat("std::move(%s_variant)", p_name);
	}
	return String();
}

// Declares variable `p_name` of C++ type `p_type`, set to `p_init`. In a
// coroutine it is a frame field (bound by reference at the body's start)
// and this only assigns it, so a resume jump never crosses an
// initialisation.
void ScriptEmitter::declare_local(const String &p_type, const String &p_name, const String &p_init) {
	if (coroutine) {
		frame_fields.push_back(p_type + " " + p_name);
		line(vformat("%s = %s;", p_name, p_init));
	} else {
		line(vformat("%s %s = %s;", p_type, p_name, p_init));
		if (loops.size() == 1 && loops[0].split && loops[0].split_at < 0 && p_name.begins_with(vformat("for%d_", loops[0].id))) {
			loops.write[0].controls.push_back(Pair<String, String>(p_type, p_name));
		}
	}
}

// Declares one variable per (slot, kind) used by temporaries and locals.
// Godot reuses slots across scopes and types, so per (slot, kind) is
// always valid. As the function returns, GDScriptFunction::call() releases
// its stack from the first slot (the parameters) up, and C++ its variables
// from the last declared back: those that may free an object, whose script
// may see the order, are declared last slot first.
// shortcut: locals are function-scoped, not block-scoped; GDScript makes
// every (re)initialisation explicit in the IR. Revisit if a difference shows.
void ScriptEmitter::declare_variables() {
	Vector<String> &declared = declared_variables;
	declared.clear();
	freeing_variables.clear();
	find_slot_releases();
	for (int i = 0; i < function->ops.size(); i++) {
		if (loop_slots(i) != 0) {
			// A slot the variables of a later block may share.
			for (const uint32_t slot : { loop_slots(i), loop_slots(i) + 1 }) {
				const String name = vformat("l%d_v", slot);
				if (!declared.has(name)) {
					freeing_variables[slot] = name;
					declared.push_back(name);
					if (coroutine) {
						frame_fields.push_back("Variant " + name);
					}
				}
			}
		}
	}
	for (const IROp &op : function->ops) {
		for (const IRField &field : op.fields) {
			field.for_each_address([&](const IRAddress &a) {
				if (kind_of(a.type) != Kind::VARIANT || !may_free_object(a.type)) {
					return;
				}
				if (a.mode == Address::LOCAL_VARIABLE && !native_arrays.has(a.slot)) {
					freeing_variables[a.slot] = vformat("l%d_v", a.slot);
				} else if (a.mode == Address::TEMPORARY) { // After every local on the stack.
					freeing_variables[FIRST_TEMPORARY + a.slot] = vformat("t%d_v", a.slot);
				}
			});
		}
	}
	for (const IROp &op : function->ops) {
		for (const IRField &field : op.fields) {
			field.for_each_address([&](const IRAddress &a) {
				if (a.mode != Address::LOCAL_VARIABLE && a.mode != Address::TEMPORARY) {
					return;
				}
				const Kind kind = kind_of(a.type);
				const String name = vformat("%s%d_%s", a.mode == Address::TEMPORARY ? "t" : "l", a.slot, variable_suffix(a.mode, a.slot, kind));
				if (!declared.has(name)) {
					declared.push_back(name);
					if (a.mode == Address::LOCAL_VARIABLE && native_arrays.has(a.slot)) {
						line(vformat("gdnc::NativeArray<%s> %s;", cpp_type(native_arrays[a.slot]), name));
					} else if (coroutine) {
						frame_fields.push_back(cpp_type(kind) + " " + name);
					} else if (kind == Kind::VARIANT) {
						// Destroyed without an engine call unless it holds
						// something to release (godot-cpp's ~Variant always
						// calls the engine); a Variant to all other code.
						if (!freeing_variables.has(a.mode == Address::TEMPORARY ? FIRST_TEMPORARY + a.slot : a.slot)) {
							declare_storage("Variant", name);
						}
					} else {
						line(vformat("%s %s = %s;", cpp_type(kind), name, zero_value(kind)));
					}
				}
				const String flag = vformat("l%d_w", a.slot);
				if (a.mode == Address::LOCAL_VARIABLE && written_flag(a.slot) && !declared.has(flag)) {
					declared.push_back(flag);
					if (coroutine) {
						frame_flags.push_back(flag);
					} else {
						line(vformat("[[maybe_unused]] bool %s = false;", flag));
					}
				}
			});
		}
	}
	if (coroutine) {
		return; // Ordered in its frame.
	}
	for (const RBMap<uint32_t, String>::Element *variable = freeing_variables.back(); variable != nullptr; variable = variable->prev()) {
		declare_storage("Variant", variable->value());
	}
	// A parameter written over holds a value of the function's own.
	for (int i = function->params.size() - 1; i >= 0; i--) {
		if (kind_of(function->params[i].type) == Kind::VARIANT && may_free_object(function->params[i].type) && !param_unwritten(*function, i)) {
			line(vformat("const gdnc::ReleasedFirst p%d_released(p%d);", i, i));
		}
	}
}

// The slot of the counter of the `for` whose list op `p_op` assigns, if
// what the loop keeps may free an object; its copy of the list has the next
// one. 0 for any other op. Godot keeps both in hidden locals just after the
// loop's variable (GDScriptByteCodeGenerator::start_for()), which nothing
// clears: the list lives until the function returns or another block's
// variable, or the same loop again, takes the slot.
uint32_t ScriptEmitter::loop_slots(int p_op) const {
	if (function->ops[p_op].op != StringName("for_list_assignment") || !may_free_object(address(function->ops[p_op], "list").type)) {
		return 0;
	}
	int loop = p_op + 1;
	while (function->ops[loop].op != StringName("for")) {
		loop++;
	}
	return address(function->ops[loop], "variable").slot + 1;
}

// Finds the ops that give a slot GDScript left an object in to a variable
// held in another C++ variable, a number's or another loop's: the
// interpreter releases the object as it writes over it. It clears the
// variables of a block that ends, but not a loop's variable, list and counter
// (loop_slots()) or a `match`'s value. Only the first write of each block,
// which declares the variable, takes a slot. One that every pass of a loop
// running no script code writes (which could not see when) is released as the
// first pass begins, so a hot loop makes no check per pass.
void ScriptEmitter::find_slot_releases() {
	slot_releases.clear();
	released_op = -1;
	kept_slots.clear();
	enum Use { HOLDS, CLEARS, TAKES, OVERWRITES }; // OVERWRITES: a String's or packed array's, in the same C++ variable.
	const Vector<IROp> &ops = function->ops;
	HashMap<uint32_t, Vector<Pair<int, Use>>> uses; // Slot -> the ops, in order.
	HashMap<uint32_t, int> taken; // Slot -> the block depth of the variable that has it.
	HashMap<uint32_t, Vector<int>> order; // Slot -> the place of each of its uses among all of them.
	int used = 0;
	int block_depth = 0;
	bool holds = false;
	const auto use = [&](int p_op, uint32_t p_slot, Use p_use) {
		if (p_use >= TAKES) {
			if (taken.has(p_slot)) {
				return;
			}
			taken[p_slot] = block_depth;
		} else {
			taken.erase(p_slot);
			holds = holds || p_use == HOLDS;
		}
		uses[p_slot].push_back({ p_op, p_use });
		order[p_slot].push_back(used++);
	};
	for (int i = 0; i < ops.size(); i++) {
		const IROp &op = ops[i];
		if (op.op == StringName("start_block")) {
			block_depth++;
		} else if (op.op == StringName("end_block")) {
			block_depth--;
			Vector<uint32_t> ended;
			for (const KeyValue<uint32_t, int> &slot : taken) {
				if (slot.value > block_depth) {
					ended.push_back(slot.key);
				}
			}
			for (uint32_t slot : ended) {
				taken.erase(slot);
			}
		} else if (op.op == StringName("for_range_assignment") || op.op == StringName("for_list_assignment")) {
			int loop = i + 1;
			while (ops[loop].op != StringName("for")) {
				loop++;
			}
			const uint32_t counter = address(ops[loop], "variable").slot + 1;
			if (op.op == StringName("for_range_assignment")) { // From, to and step.
				use(i, counter + 1, TAKES);
				use(i, counter + 2, TAKES);
				use(i, counter + 3, TAKES);
			} else {
				use(i, counter + 1, loop_slots(i) != 0 ? HOLDS : TAKES);
			}
			if (!over_dictionary(i)) {
				use(i, counter, TAKES);
				if (loop_slots(i) != 0) {
					use(i, counter, HOLDS);
				}
			}
		} else {
			if (op.op == StringName("for") && over_dictionary(i)) {
				int list_op = i;
				while (ops[list_op].op != StringName("for_list_assignment")) {
					list_op--;
				}
				use(i, address(op, "variable").slot + 1, loop_slots(list_op) != 0 ? HOLDS : TAKES); // A kept counter is written in place.
			}
			if (op.op == StringName("for") && text(op, "conversion") == "true") {
				use(i, address(op, "variable").slot + 3, TAKES); // write_for()'s @iterator_temp, at each element.
			}
			const bool clears = op.op == StringName("clear_address");
			const char *written = clears ? "address" : op.op == StringName("for") ? "variable" : op_flags(op.op) & OP_WRITES ? "target" : nullptr;
			const IRField *target = written != nullptr ? find_field(op, written) : nullptr;
			if (target != nullptr && target->address.mode == Address::LOCAL_VARIABLE) {
				const IRAddress &variable = target->address;
				const bool shared = variable_suffix(Address::LOCAL_VARIABLE, variable.slot, kind_of(variable.type)) == "v";
				use(i, variable.slot, !shared ? TAKES : clears ? CLEARS : may_free_object(variable.type) ? HOLDS : OVERWRITES);
			}
		}
	}
	if (!holds) {
		return;
	}
	struct Loop {
		int start = 0;
		int end = 0;
		int head = -1; // Its `for` op.
		bool quiet = true; // Runs no script code.
		bool has(int p_op) const { return start < p_op && p_op < end; }
	};
	Vector<Loop> all_loops; // An outer one before those in it.
	Vector<int> open;
	for (int i = 0; i < ops.size(); i++) {
		if (ops[i].op == StringName("start_for") || ops[i].op == StringName("start_while_condition")) {
			open.push_back(all_loops.size());
			all_loops.push_back({ i, int(ops.size()) });
		} else if (ops[i].op == StringName("for")) {
			all_loops.write[open[open.size() - 1]].head = i;
		} else if (ops[i].op == StringName("endfor") || ops[i].op == StringName("endwhile")) {
			all_loops.write[open[open.size() - 1]].end = i;
			open.resize(open.size() - 1);
		} else if (!(op_flags(ops[i].op) & OP_INSIDE) && ops[i].op != StringName("clear_address") && ops[i].op != StringName("clear_temporaries") && !runs_no_script(ops[i])) {
			for (int loop : open) {
				all_loops.write[loop].quiet = false;
			}
		}
	}
	// How deep in branches and loops each op is; an `else` as its `if`, which
	// parts the branches on its sides.
	Vector<int> nesting;
	int inside = 0;
	for (const IROp &op : ops) {
		const uint32_t flags = op_flags(op.op);
		inside -= (flags & OP_CLOSES) ? 1 : 0;
		nesting.push_back(op.op == StringName("else") ? inside - 1 : inside);
		inside += (flags & OP_OPENS) ? 1 : 0;
	}
	const auto shallowest = [&](int p_from, int p_to) {
		int least = INT32_MAX;
		for (int i = p_from; i <= p_to; i++) {
			least = MIN(least, nesting[i]);
		}
		return least;
	};
	// Whether a `break` or `continue` may pass by the ops up to p_to.
	const auto leaves = [&](int p_from, int p_to) {
		for (int i = p_from; i < p_to; i++) {
			if (ops[i].op == StringName("break") || ops[i].op == StringName("continue")) {
				return true;
			}
		}
		return false;
	};
	struct Release {
		int order = 0;
		int place = 0;
		uint32_t slot = 0;
		bool operator<(const Release &p_other) const { return order < p_other.order; }
	};
	Vector<Release> releases;
	for (const KeyValue<uint32_t, Vector<Pair<int, Use>>> &slot : uses) {
		const Vector<Pair<int, Use>> &events = slot.value;
		// The op after which what a HOLDS left is gone on every path: the next use, unless a branch, a loop or a jump may pass it by.
		const auto gone_at = [&](int p_event) {
			const bool always = p_event + 1 < events.size() && nesting[events[p_event + 1].first] <= shallowest(events[p_event].first, events[p_event + 1].first) && !leaves(events[p_event].first, events[p_event + 1].first);
			return always ? events[p_event + 1].first : INT32_MAX;
		};
		for (int t = 0; t < events.size(); t++) {
			const int take = events[t].first;
			if (events[t].second < TAKES) {
				continue;
			}
			bool held = false;
			int since = -1; // The last use every path to `take` goes through.
			for (int e = t - 1; e >= 0 && since < 0 && !held; e--) {
				held = events[e].second == HOLDS && (e + 1 == t || gone_at(e) >= take);
				since = nesting[events[e].first] <= shallowest(events[e].first, take) ? events[e].first : -1;
			}
			// A loop's own list, range and first element are set once, before it.
			int own = -1;
			for (int i = 0; String(ops[take].op).begins_with("for") && i < all_loops.size(); i++) {
				own = all_loops[i].has(take) ? i : own;
			}
			int innermost = -1;
			bool kept_in_loop = false; // By the innermost loop.
			for (int i = 0; i < all_loops.size(); i++) {
				if (!all_loops[i].has(take) || i == own) {
					continue;
				}
				bool in_loop = false; // Whether one of the loop's passes leaves an object there.
				for (int e = 0; e < events.size(); e++) {
					in_loop = in_loop || (events[e].second == HOLDS && all_loops[i].has(events[e].first) && gone_at(e) >= all_loops[i].end);
				}
				if (in_loop && since < all_loops[i].start) {
					held = true;
				}
				innermost = i;
				kept_in_loop = in_loop;
			}
			int place = take;
			if (innermost >= 0 && !kept_in_loop && ops[take].op != StringName("for")) {
				const Loop &loop = all_loops[innermost];
				const int at = own >= 0 ? all_loops[own].start : take;
				if (loop.quiet && loop.head >= 0 && nesting[at] == nesting[loop.start] + 1 && !leaves(loop.head, at)) {
					place = loop.head; // Written in every pass.
				}
			}
			if (held) {
				kept_slots.insert(slot.key);
				if (events[t].second == TAKES) {
					releases.push_back({ order[slot.key][t], place, slot.key });
				}
			}
		}
	}
	releases.sort(); // As the interpreter writes over them.
	for (const Release &release : releases) {
		if (!slot_releases[release.place].has(release.slot)) {
			slot_releases[release.place].push_back(release.slot);
		}
	}
}

// Whether `for_list_assignment` or `for` p_op is of a loop over a value typed
// Dictionary: alone, OPCODE_ITERATE_BEGIN_DICTIONARY leaves the counter's slot
// as it is when there is nothing to iterate.
bool ScriptEmitter::over_dictionary(int p_op) const {
	while (p_op >= 0 && function->ops[p_op].op != StringName("for_list_assignment") && function->ops[p_op].op != StringName("for_range_assignment")) {
		p_op--;
	}
	if (p_op < 0 || function->ops[p_op].op != StringName("for_list_assignment")) {
		return false;
	}
	const GDScriptDataType &type = address(function->ops[p_op], "list").type;
	return type.kind == GDScriptDataType::BUILTIN && type.builtin_type == Variant::DICTIONARY;
}

// Releases what `p_op` writes over. For a `for`, that is at its first pass:
// before the loop, if `p_more` (C++) says it makes one, where its first
// element is read without script code; else with the element.
void ScriptEmitter::release_slots(int p_op, const String &p_more) {
	const Vector<uint32_t> *slots = slot_releases.getptr(p_op);
	if (slots == nullptr || released_op == p_op) {
		return;
	}
	released_op = p_op;
	if (!p_more.is_empty()) {
		line(vformat("if (%s) {", p_more));
		depth++;
	}
	for (uint32_t slot : *slots) {
		if (freeing_variables.has(slot)) { // Not a loop's variable typed with a number.
			line(vformat("gdnc::clear(%s);", freeing_variables[slot]));
		}
	}
	if (!p_more.is_empty()) {
		depth--;
		line("}");
	}
	self_cache.clear(); // An object freed may run its script.
}

// Whether an op of the loop that current_op opens releases a slot, which code
// that stands in for its body would miss.
bool ScriptEmitter::releases_in_loop() const {
	int inside = 0;
	for (int i = current_op + 1; i < function->ops.size(); i++) {
		const uint32_t flags = op_flags(function->ops[i].op);
		inside += (flags & OP_OPENS) ? 1 : ((flags & OP_CLOSES) ? -1 : 0);
		if (inside < 0) {
			break;
		}
		if (slot_releases.has(i)) {
			return true;
		}
	}
	return false;
}

// The number of leading parameters without a default value: parameters
// with one get an assign_default_parameter op, and are always last.
int ScriptEmitter::required_parameters() const {
	return required_parameters(*function);
}

int ScriptEmitter::required_parameters(const IRFunction &p_function) {
	int required = p_function.params.size();
	for (const IROp &op : p_function.ops) {
		if (op.op == StringName("assign_default_parameter")) {
			const IRField *target = find_field(op, "target");
			if (target != nullptr) {
				required = MIN(required, param_position(p_function, target->address.slot));
			}
		}
	}
	return MAX(required, 0);
}

// Reads argument `p_position` into `p<position>`, checking and converting
// it to the parameter's type as the interpreter does (GDScriptFunction::call).
// An optional parameter starts at its type's empty value and is read only
// when the argument was passed; assign_default_parameter fills it otherwise.
bool ScriptEmitter::emit_parameter(int p_position, bool p_optional) {
	const IRVariable &param = function->params[p_position];
	const GDScriptDataType &type = param.type;
	const Kind kind = kind_of(type);
	const String arg = vformat("*p_args[%d]", p_position);
	const String name = vformat("p%d", p_position);
	// Fails the call the way the engine does for a bad argument.
	auto invalid = [&](const String &p_expected) {
		depth++;
		line("r_error.error = GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT;");
		line(vformat("r_error.argument = %d;", p_position));
		line(vformat("r_error.expected = %s;", p_expected));
		line(set_empty_result() + " return;");
		depth--;
	};
	// A Variant parameter is declared first, over LocalVariant storage (no
	// engine calls to create and free it), and assigned with gdnc::assign().
	// Otherwise a required parameter is declared where it is read; an
	// optional one is declared first and assigned in `if (p_argc > n)`.
	const bool variant = kind == Kind::VARIANT;
	if (variant) {
		line(vformat("gdnc::LocalVariant %s_storage;", name));
		line(vformat("Variant &%s = %s_storage.get(); // %s", name, name, param.name));
	} else if (p_optional) {
		line(vformat("%s %s = %s; // %s", cpp_type(kind), name, zero_value(kind), param.name));
	}
	if (p_optional) {
		line(vformat("if (p_argc > %d) {", p_position));
		depth++;
	}
	const bool declared = variant || p_optional;
	const String comment = declared ? String() : vformat(" // %s", param.name);
	auto store_parameter = [&](const String &p_value) {
		if (variant) {
			line(vformat("gdnc::assign(%s, %s);", name, p_value));
		} else {
			line(vformat("%s%s = %s;%s", declared ? String() : cpp_type(kind) + " ", name, p_value, comment));
		}
	};
	if (is_typed_container(type)) {
		String call;
		bool scripted = false;
		const String example = typed_example(type, scripted);
		// A script element type's tests take the example's function (gdnc::TypedExample).
		const String example_argument = example.is_empty() ? String() : example + (scripted ? ", " : "(), ");
		if (type.builtin_type == Variant::ARRAY) {
			const String element = element_type(type.get_container_element_type(0));
			call = element.is_empty() ? String() : vformat("gdnc::typed_array_argument(%s, %s, %s%s)", arg, element, example_argument, name);
		} else {
			const String key = element_type(type.get_container_element_type_or_variant(0));
			const String value = element_type(type.get_container_element_type_or_variant(1));
			call = key.is_empty() || value.is_empty() ? String() : vformat("gdnc::typed_dictionary_argument(%s, %s, %s, %s%s)", arg, key, value, example_argument, name);
		}
		if (call.is_empty()) {
			return false;
		}
		line(vformat("if (!%s) {", call));
		invalid(type_enum(type.builtin_type));
		line("}");
	} else if (is_native(kind)) {
		if (!declared) {
			line(vformat("%s %s;%s", cpp_type(kind), name, comment));
		}
		line(vformat("if (!gdnc::read_argument(%s, %s, %s)) {", arg, variant_type_enum(kind), name));
		invalid(variant_type_enum(kind));
		line("}");
	} else if (type.kind == GDScriptDataType::BUILTIN) {
		line(vformat("if (!gdnc::can_convert_strict(*p_args[%d], %s)) {", p_position, type_enum(type.builtin_type)));
		invalid(type_enum(type.builtin_type));
		line("}");
		store_parameter(vformat("gdnc::convert(%s, %s)", arg, type_enum(type.builtin_type)));
	} else if (type.kind == GDScriptDataType::NATIVE) {
		line(vformat("if (!gdnc::is_native_argument(%s, %s)) {", arg, native_class_name(type.native_type)));
		invalid("Variant::OBJECT");
		line("}");
		store_parameter(arg);
	} else if (is_script_type(type)) {
		const String script = script_class(type);
		if (script.is_empty()) {
			return false;
		}
		line(vformat("if (!gdnc::is_script_argument(%s, %s)) {", arg, script));
		invalid("Variant::OBJECT");
		line("}");
		store_parameter(arg);
	} else {
		store_parameter(arg);
	}
	if (p_optional) {
		depth--;
		line("}");
	}
	return true;
}

// write_assign_default_parameter(): stores the default. The op and the
// code computing the default sit in `if (p_argc <= n)` (see emit_function).
bool ScriptEmitter::emit_assign_default_parameter(const IROp &p_op) {
	const IRAddress &target = address(p_op, "target");
	const IRAddress &source = address(p_op, "source");
	if (text(p_op, "conversion") == "true") {
		return store_converted(target, read(source), kind_of(source.type));
	}
	// write_assign(), which converts too where the types differ (`p:
	// PackedInt32Array = [1, 2]`).
	return emit_assign(p_op);
}

String ScriptEmitter::signature_comment(const IRFunction &p_function) const {
	Vector<String> params;
	for (const IRVariable &param : p_function.params) {
		params.push_back(vformat("%s: %s", param.name, type_to_text(param.type)));
	}
	return vformat("// func %s(%s) -> %s", p_function.name, String(", ").join(params), type_to_text(p_function.return_type));
}

// Whether `p_name` is the setter or getter of a member or static variable
// (`@x_setter`, `@x_getter` for inline set/get blocks).
bool ScriptEmitter::is_accessor(const StringName &p_name) const {
	for (const Vector<IRMember> *variables : { &ir.members, &ir.statics }) {
		for (const IRMember &variable : *variables) {
			if (variable.setter == p_name || variable.getter == p_name) {
				return true;
			}
		}
	}
	return false;
}

// Whether function `p_function` of `p_class` is a lambda: the function a
// `lambda` op of the class creates (named lambdas carry their own name,
// so the name alone does not tell).
bool ScriptEmitter::is_lambda(const IRClass &p_class, int p_function) {
	const String id = itos(p_class.functions[p_function].id);
	for (const IRFunction &f : p_class.functions) {
		for (const IROp &op : f.ops) {
			if (op.op == StringName("lambda")) {
				const IRField *field = find_field(op, "function_id");
				if (field != nullptr && field->text == id) {
					return true;
				}
			}
		}
	}
	return false;
}

// `await x` (write_await()) in a coroutine: suspends, returning to the
// caller, until the signal `x` is emitted or the coroutine `x` returned a
// state for completes (gdnc::await_begin()); anything else is the result
// at once. The resume label is where emit_coroutine()'s jump table
// re-enters the function.
bool ScriptEmitter::emit_await(const IROp &p_op) {
	const int point = ++resume_points;
	if (in_assert) {
		assert_resume_points.insert(point);
	}
	line("{");
	depth++;
	// Where it resumes, before a suspension copies the frame (clone()).
	line(vformat("frame->resume_point = %d;", point));
	line(vformat("frame->await_line = %d;", op_line));
	line("gdnc::LocalString await_error;");
	if (const int *read_at = own_signal_awaits.getptr(current_op)) {
		// Freed, or with another script since the function began: by name.
		line(vformat("const bool running = %s;", running_self()));
		line("if (!running) {");
		depth++;
		emit_named_lookup(function->ops[*read_at], false);
		depth--;
		line("}");
		line(vformat("const gdnc::Await awaited = running ? gdnc::await_signal(frame, self->owner.object(), %s, await_error.get()) : gdnc::await_begin(frame, gdnc::as_variant(%s), await_error.get());", cached_name(text(function->ops[*read_at], "name")), read(address(p_op, "operand"))));
	} else {
		line(vformat("const gdnc::Await awaited = gdnc::await_begin(frame, gdnc::as_variant(%s), await_error.get());", read(address(p_op, "operand"))));
	}
	// A freed object, or a signal that cannot be connected to, stops the function.
	line("if (awaited == gdnc::Await::FAILED) {");
	depth++;
	line(fail_runtime("await_error.get()"));
	depth--;
	line("}");
	// Connected: the frame may already run on another thread, so nothing
	// here touches it again (CoroutineFrame::stopped says how it stopped).
	line("if (awaited == gdnc::Await::SUSPENDED) {");
	line("\treturn;");
	line("}");
	depth--;
	line("}");
	out += vformat("resume_%d:\n", point);
	// The run's new frame, at the await's line as the interpreter's is.
	const String at_line = vformat("gdnc_frame.line = %d;", op_line);
	if (project.track_call_stacks) {
		line(at_line);
	} else {
		line("#ifdef DEBUG_ENABLED");
		line(at_line);
		line("#endif");
	}
	const IRAddress &target = address(p_op, "target");
	line(store(target, target.mode != Address::NIL && is_variable(target) ? read_local_variant_expr("frame->await_result.get()", kind_of(target.type)) : String("frame->await_result.get()")));
	return true;
}

// read_local_variant() for a Variant lvalue expression.
String ScriptEmitter::read_local_variant_expr(const String &p_variant, Kind p_kind) {
	switch (p_kind) {
		case Kind::INT:
			return vformat("gdnc::to_int(%s)", p_variant);
		case Kind::FLOAT:
			return vformat("gdnc::to_float(%s)", p_variant);
		case Kind::BOOL:
			return vformat("gdnc::to_bool(%s)", p_variant);
		default:
			return is_value(p_kind) ? vformat("gdnc::to_value<%s>(%s)", cpp_type(p_kind), p_variant) : p_variant;
	}
}

// `func(x): ...` (write_lambda()): a Callable running the lambda's
// function with the captured values, on `self` if it uses it.
bool ScriptEmitter::emit_lambda(const IROp &p_op) {
	const String id = text(p_op, "function_id");
	int callee = -1;
	for (int i = 0; i < ir.functions.size(); i++) {
		if (itos(ir.functions[i].id) == id) {
			callee = i;
		}
	}
	if (callee < 0) {
		return fail(p_op.line, "lambda whose function was not recorded");
	}
	const Vector<IRAddress> &captures = list(p_op, "captures");
	const bool uses_self = text(p_op, "use_self") == "true";
	line("{");
	depth++;
	const String arguments = argument_array(captures);
	line("gdnc::LocalVariant lambda;");
	line(vformat("gdnc::make_lambda(%s, &class_info, %s, %s, %s, %d, %d, lambda.get());", function_symbol(index, callee), c_string(ir.functions[callee].name), uses_self ? "self->owner.object()" : "nullptr", arguments, captures.size(), ir.functions[callee].params.size() - captures.size()));
	line(store(address(p_op, "target"), read_local_variant("lambda", kind_of(address(p_op, "target").type), true)));
	depth--;
	line("}");
	return true;
}

// The function's DebugFunction (bridge/src/gdnc_debugger.h), defined
// before it: the name and place the debugger and profiler show. The
// place is the first line with code, as GDScript's profiler reports it.
String ScriptEmitter::debug_function(int p_index) const {
	int first_line = 0;
	for (const IROp &op : function->ops) {
		if (op.line > 0) {
			first_line = op.line;
			break;
		}
	}
	const String definition = vformat("static gdnc::DebugFunction debug_%s(%s, SCRIPT_PATH, %d);\n", function_symbol(index, p_index), c_string(function->name), first_line);
	// A release build that tracks call stacks names its frames too.
	return project.track_call_stacks ? definition : "#ifdef DEBUG_ENABLED\n" + definition + "#endif\n";
}

// The locals GDScript's debugger lists at line `p_line`, in its order, as
// (GDScript name, C++ variable): GDScriptFunction::debug_get_stack_member_state().
// The variable is "nullptr" for a local no op uses, which is never declared.
// Call after declare_variables().
Vector<Pair<String, String>> ScriptEmitter::debug_locals(int p_line) const {
	struct Listed {
		StringName name;
		Vector<String> variables; // The innermost last: a name may hide an outer block's.
	};
	Vector<Listed> listed;
	for (const IRScopeChange &change : function->scope_changes) {
		if (change.line >= p_line) {
			break;
		}
		const IRVariable &local = change.is_param ? function->params[change.variable] : function->locals[change.variable];
		int position = 0;
		while (position < listed.size() && listed[position].name != local.name) {
			position++;
		}
		if (!change.added) {
			Vector<String> &variables = listed.write[position].variables;
			variables.resize(variables.size() - 1);
			if (variables.is_empty()) {
				listed.remove_at(position);
			}
			continue;
		}
		String variable = change.is_param ? vformat("p%d", change.variable) : vformat("l%d_%s", local.slot, variable_suffix(Address::LOCAL_VARIABLE, local.slot, kind_of(local.type)));
		if (!change.is_param && !declared_variables.has(variable)) {
			variable = "nullptr";
		}
		if (position == listed.size()) {
			listed.push_back({ local.name, {} });
		}
		listed.write[position].variables.push_back(variable);
	}
	Vector<Pair<String, String>> locals;
	for (const Listed &local : listed) {
		locals.push_back({ local.name, local.variables[local.variables.size() - 1] });
	}
	return locals;
}

// The function's DebugFrame, at the start of its code (after its arguments
// are checked and its variables declared). Debug builds only.
String ScriptEmitter::debug_frame(int p_index) const {
	const String indent = String("\t").repeat(depth);
	String text = "#ifdef DEBUG_ENABLED\n";
	text += indent + vformat("gdnc::DebugFrame gdnc_frame(debug_%s, &class_info, self, self != nullptr ? self->owner.object() : nullptr);\n", function_symbol(index, p_index));
	text += indent + "const bool gdnc_debugging = gdnc::debugger_active;\n";
	// Default values are worked out before the first line of code, at the
	// function's own (GDScriptFunction::call()'s _initial_line).
	const String start_line = required_parameters() < function->params.size() ? indent + vformat("gdnc_frame.line = %d;\n", function->initial_line) : String();
	text += start_line;
	if (project.track_call_stacks) {
		text += "#else\n" + indent + vformat("gdnc::StackFrame gdnc_frame(debug_%s);\n", function_symbol(index, p_index)) + start_line;
	}
	return text + "#endif\n";
}

// Ends a function called too deep within others, at the start of its code,
// after debug_frame(): with an empty value, as GDScriptFunction::call() does
// at MAX_CALL_DEPTH. Release builds count the functions that may call
// themselves (gdnc_recursion.cpp).
String ScriptEmitter::depth_check() {
	const String indent = String("\t").repeat(depth);
	const auto check = [&](const String &p_too_deep) {
		return indent + vformat("if (unlikely(%s)) {\n%s\tgdnc::stack_overflow(SCRIPT_PATH, %d);\n%s\t%s\n%s\t%s\n%s}\n", p_too_deep, indent, function->initial_line, indent, set_empty_result(), indent, leave(), indent);
	};
	if (project.track_call_stacks) {
		return check("gdnc_frame.too_deep()");
	}
	String text = "#ifdef DEBUG_ENABLED\n" + check("gdnc_frame.too_deep()");
	if (function->may_call_itself) {
		text += "#else\n" + indent + "const gdnc::CallDepth gdnc_depth;\n" + check("gdnc_depth.too_deep()");
	}
	return text + "#endif\n";
}

// The typed locals held natively (int, Vector2, a NativeArray...), which
// GDScript's debugger shows as null until their declaration runs: it lists
// a block's locals from the block's start.
void ScriptEmitter::find_typed_native_locals() {
	for (const IRVariable &local : function->locals) {
		if (!inferred_locals.has(local.slot) && local.type.has_type() && (is_native(kind_of(local.type)) || native_arrays.has(local.slot))) {
			typed_native_locals.insert(local.slot);
		}
	}
}

// Whether local `p_slot` has a flag saying it was written (l<slot>_w).
bool ScriptEmitter::written_flag(uint32_t p_slot) const {
	return inferred_locals.has(p_slot) || typed_native_locals.has(p_slot);
}

// The statement GDNC_LINE runs to copy the locals the debugger lists at line
// `p_line` into the frame's snapshot: as copies, never references (see
// DebugFrame).
String ScriptEmitter::debug_snapshot(int p_line) const {
	String names;
	String arguments;
	for (const Pair<String, String> &local : debug_locals(p_line)) {
		const String &variable = local.second;
		names += (names.is_empty() ? "" : ",") + local.first;
		// A flagged local (l4_i) as gdnc::debug_written(l4_w, l4_i); one in a
		// Variant (l4_v), which may share a flagged one's slot, starts null.
		const int slot = variable.begins_with("l") && !variable.ends_with("_v") ? variable.substr(1).get_slicec('_', 0).to_int() : -1;
		if (variable == "nullptr") {
			arguments += ", nullptr";
		} else if (slot >= 0 && written_flag(slot)) {
			arguments += vformat(", gdnc::debug_written(l%d_w, %s)", slot, variable);
		} else {
			arguments += vformat(", gdnc::debug_value(%s)", variable);
		}
	}
	return vformat("gdnc_frame.snapshot(%s%s)", c_string(names), arguments);
}

// These operations need no script-local constants, error paths or other
// functions. Keep the header small even when a class has many callers.
bool ScriptEmitter::small_numeric_leaf(const IRFunction &p_function) const {
	const Kind type = kind_of(p_function.return_type);
	if (p_function.ops.size() > 8 || !p_function.locals.is_empty() || (type != Kind::INT && type != Kind::FLOAT)) {
		return false;
	}
	for (const IRVariable &param : p_function.params) {
		if (kind_of(param.type) != type) {
			return false;
		}
	}
	for (const IROp &op : p_function.ops) {
		if (op.op == StringName("binary_operator")) {
			const String symbol = text(op, "operator");
			if (symbol != "+" && symbol != "-" && symbol != "*") {
				return false;
			}
		} else if (op.op != StringName("return") && op.op != StringName("start_block") && op.op != StringName("end_block")) {
			return false;
		}
		for (const IRField &field : op.fields) {
			if (field.kind == IRField::ADDRESS && (kind_of(field.address.type) != type || field.address.fold.is_valid() ||
					(type == Kind::FLOAT && field.address.mode != Address::TEMPORARY && field.address.mode != Address::FUNCTION_PARAMETER && field.address.mode != Address::CONSTANT))) {
				return false;
			}
		}
	}
	return true;
}

// Whether function `p_function` of script `p_script` also gets a native
// entry point, `<symbol>_native(p_self, [p_argc,] p0, p1..., r_ret)`,
// which holds its body; its MethodFn then only checks the arguments
// and calls it. Compiled callers whose arguments have the parameters'
// types call it directly (emit_native_call()): ints, floats, bools and
// the math types (Vector2...) pass as plain values, other parameters as
// a Variant the callee owns, and a result held natively comes back as a
// plain value, so a call needs no argument array and no Variant result
// (requirements.md §6.2). A function with default arguments also takes
// the argument count (its defaults run when an argument is missing, as
// in the MethodFn). Coroutines, lambdas, accessors and functions with a
// rest parameter keep only the MethodFn.
bool ScriptEmitter::has_native_entry(int p_script, int p_function) const {
	const IRFunction &f = project.classes[p_script].functions[p_function];
	if (f.rest_slot >= 0 || String(f.name).begins_with("@") || is_lambda(project.classes[p_script], p_function)) {
		return false;
	}
	for (const IROp &op : f.ops) {
		if (op.op == StringName("await")) {
			return false;
		}
	}
	return true;
}

// Whether the native entry point of `p_function` takes the argument count.
bool ScriptEmitter::takes_argc(const IRFunction &p_function) {
	return required_parameters(p_function) < p_function.params.size();
}

// Whether the native entry point returns through a Variant, `Variant *r_ret`,
// rather than a gdnc::NativeResult.
bool ScriptEmitter::returns_variant(const IRFunction &p_function) {
	return !is_void(p_function) && !is_native(kind_of(p_function.return_type));
}

bool ScriptEmitter::is_void(const IRFunction &p_function) {
	return p_function.return_type.kind == GDScriptDataType::BUILTIN && p_function.return_type.builtin_type == Variant::NIL;
}

// The C++ type of a native entry point's result (bool for none: unused).
String ScriptEmitter::native_result_type(const IRFunction &p_function) {
	return is_void(p_function) ? String("bool") : cpp_type(kind_of(p_function.return_type));
}

// The native entry point's declaration (without the trailing `;` or
// body). A Variant parameter is storage the caller made for the call,
// which the body reads and writes as its own (as the MethodFn's copy).
String ScriptEmitter::native_signature(int p_script, int p_function) const {
	const IRFunction &f = project.classes[p_script].functions[p_function];
	String params = takes_argc(f) ? "GDExtensionInt p_argc, " : "";
	for (int i = 0; i < f.params.size(); i++) {
		const Kind kind = kind_of(f.params[i].type);
		params += is_native(kind) ? vformat("%s p%d, ", cpp_type(kind), i) : vformat("Variant &p%d, ", i);
	}
	const String result = returns_variant(f) ? String("Variant *r_ret") : vformat("gdnc::NativeResult<%s> *r_ret", native_result_type(f));
	return vformat("void %s_native(void *p_self, %s%s)", function_symbol(p_script, p_function), params, result);
}

// An `if` keeps self_cache: its condition runs no code. Each branch starts
// with the lookups made before it (declared outside it), and after the
// `if` those that both branches end with remain (a branch that ran code
// has forgotten them all).
void ScriptEmitter::track_branch_caches(const IROp &p_op) {
	const StringName name = p_op.op;
	if (name == StringName("if")) {
		BranchCache entry;
		entry.at_if = self_cache;
		branch_caches.push_back(entry);
		op_keeps_self_cache = true;
	} else if (name == StringName("else") && !branch_caches.is_empty()) {
		BranchCache &top = branch_caches.write[branch_caches.size() - 1];
		top.first_branch = self_cache;
		top.has_else = true;
		self_cache = top.at_if;
		op_keeps_self_cache = true;
	} else if (name == StringName("endif") && !branch_caches.is_empty()) {
		const BranchCache &top = branch_caches[branch_caches.size() - 1];
		const HashMap<String, int> &other = top.has_else ? top.first_branch : top.at_if;
		HashMap<String, int> kept;
		for (const KeyValue<String, int> &entry : self_cache) {
			const int *before = top.at_if.getptr(entry.key);
			const int *in_other = other.getptr(entry.key);
			if (before != nullptr && *before == entry.value && in_other != nullptr && *in_other == entry.value) {
				kept[entry.key] = entry.value;
			}
		}
		self_cache = kept;
		branch_caches.resize(branch_caches.size() - 1);
		op_keeps_self_cache = true;
	}
}

// Updates nil_temporaries after op `p_op`: a clearing adds its temporaries;
// an op of straight-line code removes those it writes; anything else
// (control flow, a coroutine's resume point) forgets them all.
void ScriptEmitter::track_nil_temporaries(const IROp &p_op) {
	const String name = p_op.op;
	const bool clearing = name == "clear_temporaries" || name == "clear_address";
	if (!clearing && !(op_flags(p_op.op) & OP_STRAIGHT)) {
		nil_temporaries.clear();
		return;
	}
	for (const IRField &field : p_op.fields) {
		field.for_each_address([&](const IRAddress &used) {
			if (used.mode != Address::TEMPORARY) {
				return;
			}
			if (clearing && kind_of(used.type) == Kind::VARIANT) {
				nil_temporaries.insert(used.slot);
			} else if (!clearing && (strcmp(field.key, "target") == 0 || strcmp(field.key, "base") == 0)) {
				nil_temporaries.erase(used.slot);
			}
		});
	}
}

bool ScriptEmitter::emit_function(int p_index) {
	function = &ir.functions[p_index];
	loops.clear();
	in_split_loop = false;
	self_cache.clear();
	branch_caches.clear();
	nil_temporaries.clear();
	in_place.clear();
	lent_temporaries.clear();
	lent_op = -1;
	moved_op = -1;
	own_signal_emits.clear();
	own_signal_awaits.clear();
	lazy_defaults.clear();
	formatted_array = -1;
	paired_property_set = -1;
	next_loop_id = 0;
	logic_ops.clear();
	next_logic_id = 0;
	ternaries.clear();
	op_line = function->ops.is_empty() ? 0 : function->ops[0].line;
	const String name = function->name;

	if (is_lambda(project.classes[index], p_index)) {
		// A lambda: called through its Callable only (emit_lambda()).
	} else if (name.begins_with("@") ? name != "@implicit_new" && name != "@implicit_ready" && name != "@static_initializer" && !is_accessor(function->name) : !name.is_valid_ascii_identifier() && !name.is_valid_unicode_identifier()) {
		return fail(op_line, vformat("function '%s'", name));
	}

	coroutine = false;
	for (const IROp &op : function->ops) {
		coroutine = coroutine || op.op == StringName("await");
	}
	frame_fields.clear();
	frame_flags.clear();
	resume_points = 0;
	assert_resume_points.clear();
	native_arrays.clear();
	range_checks.clear();
	prior_reads.clear();
	inferred_locals.clear();
	numeric_reads.clear();
	keyed_index_ops.clear();
	untyped_format_ops.clear();
	typed_native_locals.clear();
	find_object_locals();
	if (coroutine) {
		find_typed_native_locals();
		return emit_coroutine(p_index);
	}
	infer_local_types();
	find_numeric_reads();
	find_native_arrays();
	find_typed_native_locals();

	out += signature_comment(*function) + "\n";
	out += debug_function(p_index);
	if (has_native_entry(index, p_index)) {
		// The body, with plain parameters and result; then the MethodFn,
		// which reads the arguments and calls it.
		const int body_start = out.length();
		out += native_signature(index, p_index) + " {\n";
		depth = 1;
		line(vformat("%s *self = static_cast<%s *>(p_self);", struct_name(), struct_name()));
		line("(void)self;");
		if (const String reference = self_reference(); !reference.is_empty()) {
			line(reference);
		}
		const int self_variant_at = out.length();
		declare_variables();
		out += debug_frame(p_index);
		out += depth_check();
		if (!emit_ops()) {
			return false;
		}
		if (out.find("self_variant", self_variant_at) != -1) {
			out = out.insert(self_variant_at, "\t" + String(SELF_VARIANT) + "\n");
		}
		out += "}\n";
		if (project.line_map) {
			out += String(GENERATED_LINE_MARKER) + "\n";
		}
		// The debug frame refers to the translation unit's own debug symbol.
		// Give release callers the same emitted body, including its #line map.
		if (!project.track_call_stacks && small_numeric_leaf(*function)) {
			const String body = out.substr(body_start);
			inline_bodies[p_index] = body;
			out = out.left(body_start) + "#ifdef DEBUG_ENABLED\n" + body + "#endif\n";
		}
		out += vformat("\nvoid %s(void *p_self, const Variant *const *p_args, GDExtensionInt p_argc, Variant *r_ret, GDExtensionCallError &r_error) {\n", function_symbol(index, p_index));
		if (!emit_prologue()) {
			return false;
		}
		String arguments = takes_argc(*function) ? "p_argc, " : "";
		for (int i = 0; i < function->params.size(); i++) {
			arguments += vformat("p%d, ", i);
		}
		if (returns_variant(*function)) {
			line(vformat("%s_native(p_self, %sr_ret);", function_symbol(index, p_index), arguments));
		} else {
			line(vformat("gdnc::NativeResult<%s> result;", native_result_type(*function)));
			line(vformat("%s_native(p_self, %s&result);", function_symbol(index, p_index), arguments));
			if (!is_void(*function)) {
				line(set_result("result.value", kind_of(function->return_type)));
			}
		}
		out += "}\n\n";
		return error.is_empty();
	}
	out += vformat("void %s(void *p_self, const Variant *const *p_args, GDExtensionInt p_argc, Variant *r_ret, GDExtensionCallError &r_error) {\n", function_symbol(index, p_index));
	depth = 1;
	if (!emit_prologue()) {
		return false;
	}
	if (const String reference = self_reference(); !reference.is_empty()) {
		line(reference);
	}
	const int self_variant_at = out.length();
	declare_variables();
	if (rest_used()) {
		line(vformat("l%d_v = gdnc::rest_arguments(p_args, p_argc, %d); // ...%s", function->rest_slot, function->params.size(), rest_name()));
	}
	out += debug_frame(p_index);
	out += depth_check();
	if (!emit_ops()) {
		return false;
	}
	if (out.find("self_variant", self_variant_at) != -1) {
		out = out.insert(self_variant_at, "\t" + String(SELF_VARIANT) + "\n");
	}
	out += "}\n";
	if (project.line_map) {
		out += String(GENERATED_LINE_MARKER) + "\n"; // Back to the .cpp file; see resolve_line_markers().
	}
	out += "\n";
	return error.is_empty();
}

// Whether the function has a rest parameter its code reads (only a
// variable the code uses is declared; see declare_variables()).
bool ScriptEmitter::rest_used() const {
	if (function->rest_slot < 0) {
		return false;
	}
	bool used = false;
	for (const IROp &op : function->ops) {
		for (const IRField &field : op.fields) {
			field.for_each_address([&](const IRAddress &a) {
				used = used || (a.mode == Address::LOCAL_VARIABLE && int(a.slot) == function->rest_slot);
			});
		}
	}
	return used;
}

// The rest parameter's name, for comments.
String ScriptEmitter::rest_name() const {
	for (const IRVariable &local : function->locals) {
		if (int(local.slot) == function->rest_slot) {
			return local.name;
		}
	}
	return String();
}

// `self` read as a value (read() of Address::SELF): one Variant per run of
// the function (gdnc::SelfVariant), declared after the self reference
// where the emitted body reads it.
const char *const ScriptEmitter::SELF_VARIANT = "gdnc::SelfVariant self_variant(self != nullptr ? self->owner.object() : nullptr);";

// The reference GDScriptFunction::call() holds on the object of a
// RefCounted script's instance while a function of it runs
// (gdnc::SelfReference; a lambda may run without one), declared before the function's variables so that
// it is released after them. Left out where nothing but the function's own
// code can run while it does: arithmetic, copies and fields of plain
// values, branches and returns cannot free the object or read its count.
String ScriptEmitter::self_reference() const {
	if (function->is_static || !ClassDB::is_parent_class(StringName(ir.native_base), StringName("RefCounted"))) {
		return String();
	}
	const auto plain = [](const IRAddress &p_address) {
		return p_address.mode == Address::NIL || (p_address.mode != Address::SELF && is_native(kind_of(p_address.type)));
	};
	for (const IROp &op : function->ops) {
		const StringName name = op.op;
		const uint32_t flags = op_flags(name);
		if (flags & OP_NO_SELF) {
			continue;
		}
		if (!(flags & OP_PLAIN)) {
			return "gdnc::SelfReference self_reference(self != nullptr ? self->owner.object() : nullptr);";
		}
		for (const IRField &field : op.fields) {
			bool all_plain = field.kind != IRField::ADDRESS || plain(field.address);
			for (const IRAddress &listed : field.list) {
				all_plain = all_plain && plain(listed);
			}
			if (!all_plain) {
				return "gdnc::SelfReference self_reference(self != nullptr ? self->owner.object() : nullptr);";
			}
		}
		// An int division reports a zero divisor, which reaches loggers.
		if (name == StringName("binary_operator")) {
			const Variant::Operator operation = operator_from_name(text(op, "operator"));
			const IRAddress &left = address(op, "left");
			const IRAddress &right = address(op, "right");
			if ((operation == Variant::OP_DIVIDE || operation == Variant::OP_MODULE) && (right.mode != Address::CONSTANT || right.fold.is_valid()) && !(kind_of(left.type) == Kind::FLOAT && kind_of(right.type) == Kind::FLOAT)) {
				return "gdnc::SelfReference self_reference(self != nullptr ? self->owner.object() : nullptr);";
			}
		}
	}
	return String();
}

// The start of a function's MethodFn: the argument count, `self`, and
// each parameter read into p<n>.
bool ScriptEmitter::emit_prologue() {
	const int required = required_parameters();
	if (function->rest_slot >= 0) {
		// A rest parameter takes any number of further arguments.
		line(vformat("if (!gdnc::check_argc(p_argc, %d, INT32_MAX, r_error)) {", required));
	} else if (required == function->params.size()) {
		line(vformat("if (!gdnc::check_argc(p_argc, %d, r_error)) {", function->params.size()));
	} else {
		line(vformat("if (!gdnc::check_argc(p_argc, %d, %d, r_error)) {", required, function->params.size()));
	}
	// As GDScriptFunction::call() fails a call: the empty value of the return type.
	line("\t" + set_empty_result() + " return;");
	line("}");
	line(vformat("%s *self = static_cast<%s *>(p_self);", struct_name(), struct_name()));
	line("(void)self;");
	for (int i = 0; i < function->params.size(); i++) {
		if (!emit_parameter(i, i >= required)) {
			return false;
		}
	}
	return true;
}

// Marks the ops of each `for` over a value that may be an object (not a
// range, an int or an Array): its _iter_init() and _iter_get() run at the
// `for` line, and its _iter_next() after the line last run in the body,
// which is what their callers' frames then show, as in the interpreter.
void ScriptEmitter::find_object_loops() {
	in_object_loop.clear();
	in_object_loop.resize_initialized(function->ops.size()); // resize() leaves a bool uninitialised.
	Vector<int> starts;
	for (int i = 0; i < function->ops.size(); i++) {
		const IROp &op = function->ops[i];
		if (op.op == StringName("start_for")) {
			starts.push_back(i);
		} else if (op.op == StringName("endfor") && !starts.is_empty()) {
			const int start = starts[starts.size() - 1];
			starts.resize(starts.size() - 1);
			bool object = false;
			for (int j = start; j <= i; j++) {
				const IROp &assignment = function->ops[j];
				if (assignment.op == StringName("for_list_assignment")) {
					const IRAddress &list = address(assignment, "list");
					// A builtin value's iteration runs no script code.
					object = !(list.type.kind == GDScriptDataType::BUILTIN && list.type.builtin_type != Variant::NIL && list.type.builtin_type != Variant::OBJECT);
					break;
				}
			}
			for (int j = start; object && j <= i; j++) {
				in_object_loop.write[j] = true;
			}
		}
	}
}

// Whether the ops of the source line starting at `p_start` may leave the
// function (a call, a property or index access that may run a script, an
// await, a line of a loop over an object (find_object_loops())...), so its
// debug frame must record the line first (GDNC_CALL_LINE in
// bridge/src/gdnc_debugger.h). Only plain values and control flow stay
// inside.
bool ScriptEmitter::line_leaves_function(int p_start) const {
	if (in_object_loop[p_start]) {
		return true;
	}
	const int line_number = function->ops[p_start].line;
	int end = p_start;
	while (end < function->ops.size() && function->ops[end].line == line_number) {
		end++;
	}
	for (int i = p_start; i < end; i++) {
		const IROp &op = function->ops[i];
		if (op.op == StringName("clear_temporaries")) {
			// Releasing a temporary frees an object only if it held the
			// last reference: one this line made, which only code outside
			// the function can (the other ops are checked here too). One
			// written on another line (a statement over several) may.
			for (const IRAddress &temporary : list(op, "addresses")) {
				bool written_here = false;
				for (int j = p_start; j < i && !written_here; j++) {
					const IRField *target = find_field(function->ops[j], "target");
					written_here = target != nullptr && target->kind == IRField::ADDRESS && target->address.mode == Address::TEMPORARY && target->address.slot == temporary.slot;
				}
				if (!written_here) {
					return true;
				}
			}
			continue;
		}
		if (!(op_flags(op.op) & OP_INSIDE) && !runs_no_script(op)) {
			return true;
		}
		if (op.op == StringName("binary_operator") && operator_runs_script(op)) {
			return true;
		}
		// A variable written over releases its old value: one that may be an
		// object's last reference, freed with its script's code. (A
		// temporary a statement used is cleared above, by its line.) So does
		// a loop's list, with what the last one kept there.
		if (loop_slots(i) != 0 || slot_releases.has(i)) {
			return true;
		}
		const IRField *target = (op_flags(op.op) & OP_WRITES) ? find_field(op, "target") : nullptr;
		if (target != nullptr && target->kind == IRField::ADDRESS && target->address.mode != Address::TEMPORARY && may_hold_object(target->address)) {
			return true;
		}
	}
	return false;
}

// Whether the ops of the source line starting at `p_start`, which stays
// inside the function (line_leaves_function()), run engine code that may
// print an error of its own (a typed container refusing a value, a String
// format or a conversion failing), so the backtrace under it needs the line
// (GDNC_ENGINE_LINE in bridge/src/gdnc_debugger.h). The script errors of
// compiled code store theirs (gdnc::runtime_error()).
bool ScriptEmitter::line_runs_engine_code(int p_start) const {
	const int line_number = function->ops[p_start].line;
	for (int i = p_start; i < function->ops.size() && function->ops[i].line == line_number; i++) {
		const IROp &op = function->ops[i];
		if (op.op == StringName("clear_temporaries") || op.op == StringName("clear_address")) {
			continue; // Releasing values prints nothing.
		}
		if (!(op_flags(op.op) & OP_INSIDE) || (op.op == StringName("binary_operator") && operator_reports_engine_error(op)) || conversion_runs_engine_code(op)) {
			return true;
		}
	}
	return false;
}

// Whether the assignment or return `p_op` may convert a value to a type whose
// conversion prints an engine error (a String that names no Color, a Basis
// that is no rotation to a Quaternion) or calls an object's get_rid().
bool ScriptEmitter::conversion_runs_engine_code(const IROp &p_op) const {
	const bool returns = p_op.op == StringName("return");
	if (!returns && p_op.op != StringName("assign") && p_op.op != StringName("assign_with_conversion")) {
		return false;
	}
	const GDScriptDataType &to = returns ? function->return_type : address(p_op, "target").type;
	const GDScriptDataType &from = address(p_op, returns ? "value" : "source").type;
	return to.kind == GDScriptDataType::BUILTIN && (to.builtin_type == Variant::COLOR || to.builtin_type == Variant::QUATERNION || to.builtin_type == Variant::RID) && (from.kind != GDScriptDataType::BUILTIN || from.builtin_type != to.builtin_type);
}

// The operators whose evaluation may print an engine error: a String
// format (format_validated() in the runtime) and `in` on a freed object.
bool ScriptEmitter::operator_reports_engine_error(const IROp &p_op) const {
	const auto may_be = [](const IRAddress &p_address, Variant::Type p_type, Variant::Type p_other) {
		const bool constant = p_address.mode == Address::CONSTANT && p_address.type.kind != GDScriptDataType::BUILTIN;
		const Variant::Type type = constant ? p_address.constant.get_type() : p_address.type.builtin_type;
		return (!constant && (p_address.type.kind != GDScriptDataType::BUILTIN || type == Variant::NIL)) || type == p_type || type == p_other;
	};
	switch (operator_from_name(text(p_op, "operator"))) {
		case Variant::OP_IN:
			return may_be(address(p_op, "right"), Variant::OBJECT, Variant::OBJECT);
		case Variant::OP_MODULE:
			return may_be(address(p_op, "left"), Variant::STRING, Variant::STRING_NAME);
		default:
			return false;
	}
}

// The operators that may run a script's code: `name in object` reads the
// property (Object::get(), a script's _get()), and a String format of a
// value that may hold an object stringifies it (_to_string()). The rest
// compare objects by identity or refuse them.
bool ScriptEmitter::operator_runs_script(const IROp &p_op) const {
	const IRAddress &left = address(p_op, "left");
	const IRAddress &right = address(p_op, "right");
	const auto may_be = [](const IRAddress &p_address, std::initializer_list<Variant::Type> p_types) {
		const bool constant = p_address.mode == Address::CONSTANT && p_address.type.kind != GDScriptDataType::BUILTIN;
		const Variant::Type type = constant ? p_address.constant.get_type() : p_address.type.builtin_type;
		if (!constant && (p_address.type.kind != GDScriptDataType::BUILTIN || type == Variant::NIL)) {
			return true; // A Variant, an object of a class or script.
		}
		for (Variant::Type candidate : p_types) {
			if (type == candidate) {
				return true;
			}
		}
		return false;
	};
	switch (operator_from_name(text(p_op, "operator"))) {
		case Variant::OP_IN:
			return may_be(right, { Variant::OBJECT });
		case Variant::OP_MODULE:
			return may_be(left, { Variant::STRING, Variant::STRING_NAME }) && may_hold_object(right);
		default:
			return false;
	}
}

// Whether releasing a value of type `p_type` may free an object, whose
// script may see when: as may_hold_object(), but a Variant holding an
// object that is not reference-counted (a Node) never frees it.
bool ScriptEmitter::may_free_object(const GDScriptDataType &p_type) {
	if (p_type.kind != GDScriptDataType::BUILTIN && p_type.native_type != StringName()) {
		return ClassDB::is_parent_class(p_type.native_type, "RefCounted") || ClassDB::is_parent_class("RefCounted", p_type.native_type);
	}
	IRAddress value;
	value.mode = Address::LOCAL_VARIABLE;
	value.type = p_type;
	return may_hold_object(value);
}

// Whether a value of the address's type may hold a reference to an object:
// an object or Variant, a Callable (a lambda's captures), or an Array or
// Dictionary not typed to hold builtin values only.
bool ScriptEmitter::may_hold_object(const IRAddress &p_address) {
	const auto value_type = [](const GDScriptDataType &p_type) {
		return p_type.kind == GDScriptDataType::BUILTIN && p_type.builtin_type != Variant::NIL && p_type.builtin_type != Variant::OBJECT && p_type.builtin_type != Variant::CALLABLE;
	};
	const GDScriptDataType &type = p_address.type;
	if (p_address.mode == Address::CONSTANT && type.kind != GDScriptDataType::BUILTIN) {
		const Variant::Type constant = p_address.constant.get_type();
		return constant == Variant::OBJECT || constant == Variant::CALLABLE || constant == Variant::ARRAY || constant == Variant::DICTIONARY;
	}
	if (!value_type(type)) {
		return true;
	}
	if (type.builtin_type == Variant::ARRAY) {
		return !type.has_container_element_type(0) || !value_type(type.get_container_element_type(0));
	}
	if (type.builtin_type == Variant::DICTIONARY) {
		return !type.has_container_element_type(0) || !value_type(type.get_container_element_type(0)) || !type.has_container_element_type(1) || !value_type(type.get_container_element_type(1));
	}
	return false;
}

// Whether an op the table does not keep inside (OP_INSIDE) still runs no
// script code for its operands' types, so its line stays inside for
// line_leaves_function(): code that may run a script is one that may stop a
// debugger with this frame below. An Object may run one (_get(), _set(), a
// setter, _to_string(), its script's code when freed), and so may a Callable
// or Signal (call(), emit()), a method taking one (Array.sort_custom()),
// and a Variant parameter, which may hold an object to stringify
// (String.format()). The rest run engine code only:
// - `base[index]` and `base.name` on a base typed as a builtin value
//   (written: one that cannot hold an object);
// - a method of a builtin value with no parameter of those kinds, on one
//   that cannot hold an object (may_hold_object());
// - an engine math or random utility function (maxi(), lerp()...), and
//   another given builtin values that cannot hold objects;
// - a builtin value constructed from those;
// - the GDScript utilities that read their values only.
bool ScriptEmitter::runs_no_script(const IROp &p_op) const {
	const auto builtin = [](const IRAddress &p_address) {
		// A constant by its value's type (its address may carry none).
		const bool constant = p_address.mode == Address::CONSTANT && p_address.type.kind != GDScriptDataType::BUILTIN;
		const Variant::Type type = constant ? p_address.constant.get_type() : p_address.type.builtin_type;
		return (constant || p_address.type.kind == GDScriptDataType::BUILTIN) && type != Variant::NIL && type != Variant::OBJECT && type != Variant::CALLABLE && type != Variant::SIGNAL;
	};
	const auto builtin_value = [](const GDScriptDataType &p_type) {
		return p_type.kind == GDScriptDataType::BUILTIN && p_type.builtin_type != Variant::NIL && p_type.builtin_type != Variant::OBJECT && p_type.builtin_type != Variant::CALLABLE && p_type.builtin_type != Variant::SIGNAL;
	};
	const auto plain_parameter = [](Variant::Type p_type) {
		return p_type != Variant::NIL && p_type != Variant::OBJECT && p_type != Variant::CALLABLE && p_type != Variant::SIGNAL;
	};
	const auto address_of = [&](const char *p_key) -> const IRAddress * {
		const IRField *field = find_field(p_op, p_key);
		return field != nullptr && field->kind == IRField::ADDRESS ? &field->address : nullptr;
	};
	const StringName &op = p_op.op;
	if (op == StringName("get") || op == StringName("get_named")) {
		const IRAddress *base = address_of("source");
		return base != nullptr && builtin(*base);
	}
	if (op == StringName("set") || op == StringName("set_named")) {
		// An element written over is released: in an Array or Dictionary
		// that may hold an object, that may free it and run its script.
		const IRAddress *base = address_of("target");
		if (base == nullptr || !builtin(*base)) {
			return false;
		}
		const Variant::Type type = base->type.builtin_type;
		if (type == Variant::ARRAY) {
			return base->type.has_container_element_type(0) && builtin_value(base->type.get_container_element_type(0));
		}
		if (type == Variant::DICTIONARY) {
			return base->type.has_container_element_type(1) && builtin_value(base->type.get_container_element_type(1));
		}
		return true;
	}
	if (op == StringName("call_builtin_type")) {
		// An Array's or Dictionary's methods may release an element
		// (pop_back(), clear()...) or hand out its last reference.
		const IRAddress *base = address_of("base");
		if (base == nullptr || !builtin(*base) || may_hold_object(*base)) {
			return false;
		}
		const Variant::Type type = base->type.builtin_type;
		const StringName method = text(p_op, "method");
		if (!Variant::has_builtin_method(type, method) || Variant::is_builtin_method_vararg(type, method)) {
			return false;
		}
		for (int i = 0; i < Variant::get_builtin_method_argument_count(type, method); i++) {
			if (!plain_parameter(Variant::get_builtin_method_argument_type(type, method, i))) {
				return false;
			}
		}
		return Variant::get_builtin_method_return_type(type, method) != Variant::OBJECT;
	}
	if (op == StringName("call_utility")) {
		// With builtin values only, nothing reaches the function that could
		// run a script, whatever its parameters take (max(), lerp()...); but
		// printing reaches loggers, which a script may be, and
		// bytes_to_var_with_objects() makes objects.
		const String name = text(p_op, "function");
		if (!Variant::has_utility_function(name) || name.begins_with("print") || name.begins_with("push_") || name == "bytes_to_var_with_objects" || name == "str_to_var") {
			return false;
		}
		// Godot's math and random functions take any value but only compare,
		// compute or refuse it: an object reaching one runs no script.
		if (Variant::get_utility_function_type(name) != Variant::UTILITY_FUNC_TYPE_GENERAL) {
			return true;
		}
		// No container: str() and var_to_str() of one call its objects'
		// _to_string().
		for (const IRAddress &arg : list(p_op, "args")) {
			if (!builtin(arg) || may_hold_object(arg)) {
				return false;
			}
		}
		return true;
	}
	if (op == StringName("construct")) {
		if (!plain_parameter(Variant::get_type_by_name(text(p_op, "type")))) {
			return false;
		}
		// No container: String(array) calls its objects' _to_string().
		for (const IRAddress &arg : list(p_op, "args")) {
			if (!builtin(arg) || may_hold_object(arg)) {
				return false;
			}
		}
		return true;
	}
	if (op == StringName("call_gdscript_utility")) {
		const String name = text(p_op, "function");
		return name == "len" || name == "range" || name == "char" || name == "ord" || name == "Color8" || name == "type_exists" || name == "is_instance_of";
	}
	return false;
}

// The function's ops.
bool ScriptEmitter::emit_ops() {
	const int start = out.length();
	divisor_copies.clear();
	const bool done = emit_ops_body();
	if (!divisor_copies.is_empty()) {
		String test;
		for (const Pair<String, String> &divisor : divisor_copies) {
			test += String(test.is_empty() ? "" : " && ") + vformat("%s == %s", divisor.first, divisor.second);
		}
		out = out.insert(start, vformat("\tconst bool divisors_here = %s;\n", test));
	}
	return done;
}

bool ScriptEmitter::emit_ops_body() {
	// Each default argument's code runs only when that argument was not
	// passed: the interpreter jumps over it (OPCODE_JUMP_TO_DEF_ARGUMENT).
	// The code for parameter n runs from the previous default's
	// assign_default_parameter (or the start) up to its own.
	HashMap<int, int> default_starts; // Op index -> parameter position.
	int segment_start = 0;
	for (int i = 0; i < function->ops.size(); i++) {
		if (function->ops[i].op == StringName("assign_default_parameter")) {
			const IRField *target = find_field(function->ops[i], "target");
			default_starts[segment_start] = target != nullptr ? param_position(target->address.slot) : -1;
			segment_start = i + 1;
		}
	}

	find_object_loops();
	// Every temporary starts nil (gdnc::LocalVariant).
	for (const IROp &op : function->ops) {
		for (const IRField &field : op.fields) {
			field.for_each_address([&](const IRAddress &used) {
				if (used.mode == Address::TEMPORARY && kind_of(used.type) == Kind::VARIANT) {
					nil_temporaries.insert(used.slot);
				}
			});
		}
	}
	int last_line = -1;
	// A typed local's flag is set by the first write of each block that
	// declares it; later writes, deeper in that block, run after it.
	int block_depth = 0;
	HashMap<uint32_t, int> flag_set_at;
	int dictionary_end = -1;
	int join_end = -1;
	for (int op_index = 0; op_index < function->ops.size(); op_index++) {
		const IROp &op = function->ops[op_index];
		current_op = op_index;
		if (op.op == StringName("start_block")) {
			block_depth++;
		} else if (op.op == StringName("end_block")) {
			block_depth--;
			Vector<uint32_t> ended;
			for (const KeyValue<uint32_t, int> &set : flag_set_at) {
				if (set.value > block_depth) {
					ended.push_back(set.key);
				}
			}
			for (uint32_t slot : ended) {
				flag_set_at.erase(slot);
			}
		}
		if (const int *position = default_starts.getptr(op_index)) {
			known_temporaries.clear(); // Code here can be skipped.
			line(vformat("if (p_argc <= %d) { // Default argument.", *position));
			depth++;
		}
		if (op.line != last_line && op.line > 0 && op.op != StringName("start_block") && op.op != StringName("end_block")) {
			last_line = op.line;
			const String source = op.line <= source_lines.size() ? comment_text(source_lines[op.line - 1]) : String();
			line(vformat("// L%d: %s", op.line, source));
			if (project.line_map) {
				out += vformat("#line %d %s\n", op.line, c_string(project.source_files[index]));
			}
			const char *kind = "GDNC_LINE";
			if (line_leaves_function(op_index)) {
				kind = project.track_call_stacks ? "GDNC_TRACKED_CALL_LINE" : "GDNC_CALL_LINE";
			} else if (coroutine || line_runs_engine_code(op_index)) {
				// A coroutine's every line: its last is read after it ends,
				// under the functions awaiting it (gdnc::CoroutineFinish).
				kind = project.track_call_stacks ? "GDNC_TRACKED_ENGINE_LINE" : "GDNC_ENGINE_LINE";
			}
			line(vformat("%s(%d, %s);", kind, op.line, debug_snapshot(op.line)));
			// A new line runs no code, but an attached debugger may stop at it
			// and evaluate some: the kept lookups are read again then.
			if (!self_cache.is_empty()) {
				line("#ifdef DEBUG_ENABLED");
				line("if (unlikely(gdnc_debugging)) {");
				for (const KeyValue<String, int> &kept : self_cache) {
					line("\t" + read_self_cache(kept.value, kept.key));
				}
				line("}");
				line("#endif");
			}
		}
		current_line = op.line;
		op_keeps_self_cache = false;
		if ((op.op == StringName("get") || op.op == StringName("call_builtin_type")) && open_dictionary_add()) {
			dictionary_end = op_index + 2;
		}
		if (op.op == StringName("start_for") && (join_end = decimal_join_end()) >= 0) {
			const IRAddress &separator = address(function->ops[join_end], "base");
			line("#ifndef DEBUG_ENABLED");
			line("{");
			line(vformat("gdnc::DecimalJoin joined(gdnc::as_variant(%s));", read(separator)));
			line("#endif");
		}
		const bool decimal = op_index == join_end - 5;
		const bool append = op_index == join_end - 4;
		const bool join = op_index == join_end;
		if (decimal || append || join) {
			line("#ifdef DEBUG_ENABLED");
		}
		if (!emit_op(op)) {
			return false;
		}
		if (decimal) {
			line("#else");
			line(vformat("joined.append(%s);", read(list(op, "args")[0])));
			line(vformat("gdnc::clear(%s);", write(address(op, "target"))));
		} else if (join) {
			line("#else");
			line(store(address(op, "target"), "joined.finish()"));
			line("}");
			join_end = -1;
		}
		if (decimal || append || join) {
			line("#endif");
		}
		if (op_index == dictionary_end) {
			depth--;
			line("}");
			depth--;
			line("}");
		}
		// A local's flag for the debugger: written (a `for` writes its
		// variable at the top of each pass), or, for an inferred local,
		// null again; clear_address() gives a typed one its type's empty
		// value.
		const bool clears = op.op == StringName("clear_address");
		const char *written = clears ? "address" : op.op == StringName("for") ? "variable" : op_flags(op.op) & OP_WRITES ? "target" : nullptr;
		if (const IRField *target = written != nullptr ? find_field(op, written) : nullptr; target != nullptr && target->address.mode == Address::LOCAL_VARIABLE) {
			const uint32_t slot = target->address.slot;
			if (inferred_locals.has(slot)) {
				line(vformat("GDNC_WRITTEN(l%d_w, %s);", slot, clears ? "false" : "true"));
			} else if (typed_native_locals.has(slot) && !flag_set_at.has(slot)) {
				line(vformat("GDNC_WRITTEN(l%d_w, true);", slot));
				flag_set_at[slot] = block_depth;
			}
		}
		if (formatted_array >= 0 && formatted_array < op_index) {
			return fail(op.line, "a formatted Array left out (a GDNC bug)");
		}
		for (const KeyValue<uint32_t, LazyDefault> &lazy : lazy_defaults) {
			if (lazy.value.get_op <= op_index) {
				return fail(op.line, "use of a deferred empty container (a GDNC bug)");
			}
		}
		// Arithmetic and copies of plain values run no other code.
		if (op.op == StringName("binary_operator") || op.op == StringName("unary_operator") || op.op == StringName("assign")) {
			bool plain = true;
			for (const IRField &field : op.fields) {
				plain = plain && (field.kind != IRField::ADDRESS || field.address.mode == Address::NIL || (field.address.mode != Address::SELF && is_native(kind_of(field.address.type))));
			}
			op_keeps_self_cache = plain;
		}
		// Nor does releasing a container that holds no object.
		if (op.op == StringName("clear_temporaries")) {
			bool plain = true;
			for (const IRAddress &temporary : list(op, "addresses")) {
				plain = plain && !may_hold_object(temporary);
			}
			op_keeps_self_cache = plain;
		}
		if (op.op == StringName("start_block") || op.op == StringName("end_block")) {
			op_keeps_self_cache = true; // Nothing emitted: C++ scopes are the if's.
		}
		track_branch_caches(op);
		if (!op_keeps_self_cache) {
			self_cache.clear();
		}
		release_slots(op_index);
		track_nil_temporaries(op);
		Vector<uint32_t> ended;
		for (const KeyValue<uint32_t, InPlace> &variable : in_place) {
			if (op_index >= variable.value.last) {
				ended.push_back(variable.key);
			}
		}
		for (const uint32_t slot : ended) {
			in_place.erase(slot);
		}
		if (op_index > lent_op) {
			lent_temporaries.clear(); // Read through by the op after the one that lent it only.
		}
		if (op.op == StringName("assign_default_parameter")) {
			depth--;
			line("}");
		}
	}
	return true;
}

// A coroutine (a function that awaits), as a resumable state machine:
// - Frame<k>: its parameters, variables and loop state, on the caller's
//   stack, copied to the heap (clone()) by the first await that suspends,
//   so they survive it;
// - fn<k>_<name>_body(): the function's code on that frame, entered at
//   the start or, through a jump table, at the resume label of the await
//   it suspended at;
// - fn<k>_<name>(): the MethodFn, which checks the arguments, fills a
//   frame on its stack and starts it (gdnc::run_coroutine()). A caller then gets the
//   result, or a function state if the coroutine suspended, as GDScript
//   returns a GDScriptFunctionState.
bool ScriptEmitter::emit_coroutine(int p_index) {
	const String symbol = function_symbol(index, p_index);
	const String frame_type = vformat("Frame%d", p_index);
	const String saved = out;

	// The body first: it decides the frame's fields.
	out = String();
	depth = 1;
	declare_variables();
	if (!emit_ops()) {
		out = saved;
		return false;
	}
	if (!out.ends_with("return;\n")) {
		line("return;"); // A statement for a resume label at the end.
	}
	const String body = out;

	out = String();
	depth = 1;
	if (!emit_prologue()) {
		out = saved;
		return false;
	}
	// On the stack: the first await that suspends copies it (clone()).
	line(vformat("%s frame_on_stack;", frame_type));
	line(vformat("%s *frame = &frame_on_stack;", frame_type));
	line("frame->self = self;");
	line("frame->argc = p_argc;");
	for (int i = 0; i < function->params.size(); i++) {
		const String type = cpp_type(kind_of(function->params[i].type));
		const String field = frame_field_access(type, vformat("p%d", i));
		// The prologue owns the converted value, and the caller its argument
		// until the call returns: moved to the frame, one reference as on
		// GDScript's stack.
		if (type != "Variant") {
			line(vformat("%s = p%d;", field, i));
		} else {
			line(vformat("gdnc::assign(%s, std::move(p%d));", field, i));
		}
	}
	if (rest_used()) {
		line(vformat("gdnc::assign(%s, gdnc::rest_arguments(p_args, p_argc, %d)); // ...%s", frame_field_access("Variant", vformat("l%d_v", function->rest_slot)), function->params.size(), rest_name()));
	}
	line("frame->instance = self;");
	line(vformat("frame->resume = &%s_body;", symbol));
	line(vformat("frame->function_name = %s;", c_string(kept(function->name) ? String(function->name) : String())));
	line("frame->script_path = SCRIPT_PATH;");
	line("gdnc::run_coroutine(frame, r_ret);");
	const String wrapper = out;

	out = saved;
	out += signature_comment(*function) + " (a coroutine)\n";
	out += debug_function(p_index);
	out += vformat("struct %s : gdnc::CoroutineFrame {\n\t%s *self = nullptr;\n", frame_type, struct_name());
	Vector<String> freeing;
	for (const KeyValue<uint32_t, String> &variable : freeing_variables) {
		freeing.push_back(variable.value);
	}
	// A Variant or String field is a gdnc::LocalVariant or LocalString
	// (frame_field()), which costs no engine call while empty.
	// Released as declare_variables() describes: the parameters first.
	for (const String &field : frame_fields) {
		const String name = field.get_slicec(' ', field.get_slice_count(" ") - 1);
		if (!freeing.has(name)) {
			out += frame_field(field.substr(0, field.length() - name.length() - 1), name);
		}
	}
	for (int i = freeing.size() - 1; i >= 0; i--) {
		out += frame_field("Variant", freeing[i]);
	}
	for (int i = function->params.size() - 1; i >= 0; i--) {
		out += frame_field(cpp_type(kind_of(function->params[i].type)), vformat("p%d", i));
	}
	out += debug_only(frame_flags, "\tbool %s{};\n");
	// Every field copied, a Variant by gdnc::assign() (no engine call for a
	// value without reference counts), and the class that declares the
	// function, for its script's reload (gdnc::cancel_suspended()).
	out += vformat("\tgdnc::CoroutineFrame *clone() const override {\n\t\t%s *copy = new %s;\n\t\tcopy_into(*copy);\n\t\tcopy->self = self;\n\t\tcopy->declared_by = &class_info;\n", frame_type, frame_type);
	Vector<String> copied;
	for (int i = 0; i < function->params.size(); i++) {
		copied.push_back(cpp_type(kind_of(function->params[i].type)) + vformat(" p%d", i));
	}
	copied.append_array(frame_fields);
	for (const String &field : copied) {
		const String name = field.get_slicec(' ', field.get_slice_count(" ") - 1);
		const String type = field.substr(0, field.length() - name.length() - 1);
		if (type == "Variant") {
			out += vformat("\t\tgdnc::assign(copy->%s_storage.get(), %s_storage.get());\n", name, name);
		} else if (type == "String") {
			out += vformat("\t\tcopy->%s_storage.get() = %s_storage.get();\n", name, name);
		} else {
			out += vformat("\t\tcopy->%s = %s;\n", name, name);
		}
	}
	out += debug_only(frame_flags, "\t\tcopy->%s = %s;\n");
	out += "\t\treturn copy;\n\t}\n};\n\n";
	out += vformat("void %s_body(gdnc::CoroutineFrame *p_frame) {\n", symbol);
	out += vformat("\t%s *frame = static_cast<%s *>(p_frame);\n", frame_type, frame_type);
	out += vformat("\t%s *self = frame->self;\n\t(void)self;\n\tvoid *p_self = self;\n\t(void)p_self;\n", struct_name());
	// Each run of the body (the start and every resume) holds it, as each
	// GDScriptFunction::call() does; a suspended coroutine holds none.
	if (const String reference = self_reference(); !reference.is_empty()) {
		out += "\t" + reference + "\n";
	}
	if (body.contains("self_variant")) {
		out += "\t" + String(SELF_VARIANT) + "\n";
	}
	out += "\tGDExtensionInt &p_argc = frame->argc;\n\t(void)p_argc;\n\tVariant *r_ret = &frame->result.get();\n";
	for (int i = 0; i < function->params.size(); i++) {
		const String type = cpp_type(kind_of(function->params[i].type));
		out += vformat("\t%s &p%d = %s;\n", type, i, frame_field_access(type, vformat("p%d", i)));
	}
	for (const String &field : frame_fields) {
		const String name = field.get_slicec(' ', field.get_slice_count(" ") - 1);
		const String type = field.substr(0, field.length() - name.length() - 1);
		out += vformat("\t%s &%s = %s;\n\t(void)%s;\n", type, name, frame_field_access(type, name), name);
	}
	out += debug_only(frame_flags, "\tbool &%s = frame->%s;\n");
	// The frame is re-created on every resume, before the jump table, so
	// no jump crosses its construction.
	depth = 1;
	out += debug_frame(p_index);
	out += "\tconst gdnc::CoroutineFinish gdnc_finish(frame->run);\n";
	out += depth_check(); // Once the frame is sure to finish.
	out += "\tswitch (frame->resume_point) {\n";
	for (int point = 1; point <= resume_points; point++) {
		const String jump = vformat("\t\tcase %d:\n\t\t\tgoto resume_%d;\n", point, point);
		out += assert_resume_points.has(point) ? "#ifdef DEBUG_ENABLED\n" + jump + "#endif\n" : jump;
	}
	out += "\t\tdefault:\n\t\t\tbreak;\n\t}\n";
	out += body + "}\n\n";
	out += vformat("void %s(void *p_self, const Variant *const *p_args, GDExtensionInt p_argc, Variant *r_ret, GDExtensionCallError &r_error) {\n", symbol);
	out += wrapper + "}\n";
	if (project.line_map) {
		out += String(GENERATED_LINE_MARKER) + "\n";
	}
	out += "\n";
	coroutine = false;
	return error.is_empty();
}

String ScriptEmitter::member_storage(const IRMember &p_member) const {
	const Kind kind = kind_of(p_member.type);
	if (kind == Kind::VARIANT) {
		// Created and freed with every instance: no engine calls while nil.
		return vformat("\tgdnc::LocalVariant m%d; // %s: %s\n", p_member.index, p_member.name, type_to_text(p_member.type));
	}
	return vformat("\t%s m%d = %s; // %s: %s\n", cpp_type(kind), p_member.index, zero_value(kind), p_member.name, type_to_text(p_member.type));
}

// The index of this script's function `p_name`, or -1.
int ScriptEmitter::function_index(const StringName &p_name) const {
	for (int i = 0; i < ir.functions.size(); i++) {
		if (ir.functions[i].name == p_name) {
			return i;
		}
	}
	return -1;
}

// The body of a member's (or static variable's) engine-side setter, as
// GDScriptInstance::set() and GDScript::_set(): converts the value to the
// variable's type with its constructor, then calls the variable's setter
// function if it has one, on `p_self`, or stores it in `p_field`.
// Returns whether the value was accepted.
// `p_from`: the class whose functions the accessors are looked up from
// (this one by default; a static variable's own class).
// `p_through_setter`: call the variable's setter if it has one (any
// assignment from outside the class); otherwise store directly.
String ScriptEmitter::member_set_body(const IRMember &p_member, const String &p_field, const String &p_self, int p_from, bool p_through_setter) {
	const GDScriptDataType &type = p_member.type;
	const Kind kind = kind_of(type);
	// The variable's setter function, called with the value instead of storing it.
	String setter_symbol;
	if (p_through_setter && p_member.setter != StringName()) {
		int setter = -1;
		const int owner = find_function(p_from >= 0 ? p_from : index, p_member.setter, setter);
		if (owner < 0) {
			fail(1, vformat("setter '%s' of '%s', which is not a function of this script", p_member.setter, p_member.name));
			return String();
		}
		if (owner != index && !extra_includes.has(owner)) {
			extra_includes.push_back(owner);
		}
		setter_symbol = qualified_symbol(owner, setter);
	}
	// Hands the accepted value `p_value` (a Variant) to the setter, or
	// stores it with `p_store`.
	const auto finish = [&](const String &p_value, const String &p_store) -> String {
		if (!setter_symbol.is_empty()) {
			return vformat("GDExtensionCallError call_error = {}; const Variant *args[] = { &%s }; gdnc::LocalVariant ret; %s(%s, args, 1, &ret.get(), call_error); return call_error.error == GDEXTENSION_CALL_OK;", p_value, setter_symbol, p_self);
		}
		return p_store + " return true;";
	};
	// The stored value: `p_value` read as the variable's kind, written in
	// place (no godot-cpp Variant to create, assign and destroy).
	const String store = kind == Kind::VARIANT ? vformat("gdnc::assign(%s, p_value);", p_field) : vformat("%s = %s;", p_field, read_local_variant_expr("p_value", kind));
	String check;
	if (is_script_type(type)) {
		const String script = script_class(type);
		if (script.is_empty()) {
			return String();
		}
		check = vformat("String error; if (!gdnc::check_script(p_value, %s, error)) { return false; }", script);
	} else if (is_typed_container(type)) {
		const String test = typed_container_test("p_value", type);
		if (test.is_empty()) {
			return String();
		}
		check = vformat("if (!%s) { return false; }", test);
	} else if (type.kind == GDScriptDataType::BUILTIN) {
		// As GDScriptInstance::set(): a value of another type is converted
		// by the type's constructor. One of the type is taken as it is, here
		// without gdnc::construct()'s call and copy; but a setter given a
		// Variant gets the copy GDScriptInstance::set() makes, since it could
		// change what `p_value` refers to (a member of the caller) before
		// reading it.
		const String converted = kind == Kind::VARIANT ? vformat("gdnc::assign(%s, std::move(value.get()));", p_field) : vformat("%s = %s;", p_field, read_local_variant("value", kind));
		const String general = vformat("gdnc::LocalVariant value; if (!gdnc::construct(%s, p_value, value.get())) { return false; } %s", type_enum(type.builtin_type), finish("value.get()", converted));
		if (!setter_symbol.is_empty() && kind == Kind::VARIANT) {
			return general;
		}
		return vformat("if (gdnc::type_of(p_value) == %s) { %s } %s", type_enum(type.builtin_type), finish("p_value", store), general);
	} else if (type.kind == GDScriptDataType::NATIVE) {
		check = vformat("if (!gdnc::is_native_argument(p_value, %s)) { return false; }", native_class_name(type.native_type));
	}
	if (!check.is_empty()) {
		check += " ";
	}
	return check + finish("p_value", store);
}

// The expression reading a member or static variable from outside the
// class: through its getter function, on `p_self`, if it has one.
// The body of a PropertyDesc::get: writes variable `p_member`, stored in
// `p_field`, to `*r_ret` in place (through its getter, if it has one).
String ScriptEmitter::member_get_body(const IRMember &p_member, const String &p_field, const String &p_self, int p_from) {
	if (p_member.getter == StringName()) {
		return set_result(p_field, kind_of(p_member.type));
	}
	int getter = -1;
	const int owner = find_function(p_from >= 0 ? p_from : index, p_member.getter, getter);
	if (owner < 0) {
		fail(1, vformat("getter '%s' of '%s', which is not a function of this script", p_member.getter, p_member.name));
		return String();
	}
	if (owner != index && !extra_includes.has(owner)) {
		extra_includes.push_back(owner);
	}
	return vformat("GDExtensionCallError call_error = {}; %s(%s, nullptr, 0, r_ret, call_error);", qualified_symbol(owner, getter), p_self);
}

String ScriptEmitter::property_desc(const IRMember &p_member) {
	const PropertyInfo &info = p_member.info;
	const String hints = vformat("%d, %s, %s", (int)info.hint, c_string(info.hint_string), c_string(info.class_name));
	if (info.usage & (PROPERTY_USAGE_CATEGORY | PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP)) {
		// An @export_group/category/subgroup: listed under its own name
		// (the member's is "@group_<n>_<name>"), not a property.
		return vformat("\t\t{ %s, Variant::NIL, %d, nullptr, nullptr, %s },\n", c_string(info.name), (int64_t)info.usage, hints);
	}
	// As Godot's compiler made it: exactly what the interpreter reports.
	const uint32_t usage = p_member.info.usage;
	const String field = member_field(vformat("static_cast<%s *>(p_self)", struct_name()), p_member);
	const String get = member_get_body(p_member, field, "p_self");
	const String set = member_set_body(p_member, field, "p_self");
	// The stored value directly, for a variable with a getter or setter.
	String stored;
	if (p_member.getter != StringName() || p_member.setter != StringName()) {
		stored = vformat(", [](void *p_self, Variant *r_ret) { %s }, [](void *p_self, const Variant &p_value) -> bool { %s }", set_result(field, kind_of(p_member.type)), member_set_body(p_member, field, "p_self", -1, false));
	}
	return vformat("\t\t{ %s, Variant::Type(%d) /* %s */, %d, [](void *p_self, Variant *r_ret) { %s }, [](void *p_self, const Variant &p_value) -> bool { %s }, %s%s },\n",
			c_string(p_member.name), (int)p_member.info.type, Variant::get_type_name(p_member.info.type), (int64_t)usage, get, set, hints, stored);
}

// Collects `dependencies`: every other project script a constant or a
// static type of this script's code refers to, or GDScript names compiling
// it. Godot loads (and so statically initialises) such a script before the
// one referring to it, in the order it named them.
void ScriptEmitter::collect_dependencies() {
	const auto add_script = [&](int p_script) {
		if (p_script >= 0 && p_script != index && !dependencies.has(p_script)) {
			dependencies.push_back(p_script);
		}
	};
	const auto add_type = [&](const GDScriptDataType &p_type) {
		add_script(script_type_index(p_type));
	};
	const auto add = [&](const IRAddress &p_address) {
		add_script(script_index(p_address));
		add_type(p_address.type);
	};
	// Values the class emits outside its code: named constants, which may
	// hold another class (`const A = Other.Inner`).
	const auto add_value = [&](const Variant &p_value) {
		if (const Script *script = Object::cast_to<Script>(p_value.get_validated_object())) {
			const int *found = project.index_of_path.getptr(script_name(script));
			add_script(found != nullptr ? *found : -1);
		}
	};
	// The base class loads, and so statically initialises, first.
	add_script(base_script(index));
	for (const IRConstant &constant : ir.constants) {
		add_value(constant.value);
	}
	for (const IRMember &member : ir.members) {
		add_type(member.type);
	}
	for (const IRMember &variable : ir.statics) {
		add_type(variable.type);
	}
	for (const IRFunction &f : ir.functions) {
		add_type(f.return_type);
		for (const IRVariable &variable : f.params) {
			add_type(variable.type);
		}
		for (const IRVariable &variable : f.locals) {
			add_type(variable.type);
		}
		for (const IROp &op : f.ops) {
			for (const IRField &field : op.fields) {
				add_type(field.type);
				if (field.kind == IRField::ADDRESS) {
					add(field.address);
				} else if (field.kind == IRField::ADDRESS_LIST) {
					for (const IRAddress &address : field.list) {
						add(address);
					}
				}
			}
		}
	}
	for (const String &path : ir.dependency_order) {
		const int *found = project.index_of_path.getptr(path);
		add_script(found != nullptr ? *found : -1);
	}
	dependencies.sort();
	// GDScriptCache::finish_compiling() loads them in the order GDScript
	// named them (IRClass::dependency_order); the others follow, by path.
	Vector<int> ordered;
	for (const String &path : ir.dependency_order) {
		for (int dependency : dependencies) {
			if (project.classes[dependency].script_path == path && !ordered.has(dependency)) {
				ordered.push_back(dependency);
			}
		}
	}
	for (int dependency : dependencies) {
		if (!ordered.has(dependency)) {
			ordered.push_back(dependency);
		}
	}
	dependencies = ordered;
}

// The header: what other scripts may use of this one.
String ScriptEmitter::header() const {
	const String ns = vformat("gdnc_script_%d", project.ids[index]);
	String h;
	h += vformat("// Generated by gdnc from %s. Do not edit: changes are lost on the next export.\n", ir.script_path);
	h += "//\n// What other compiled scripts may use of this one: its functions, called\n// directly, and its static variables, read and written in place.\n\n";
	h += "#pragma once\n\n#include \"class_info.h\"\n#include \"gdnc_runtime.h\"\n";
	const int base = base_script(index);
	if (base >= 0) {
		h += vformat("\n#include \"script_%d.h\" // extends %s\n", project.ids[base], project.classes[base].path);
	}
	h += vformat("\nnamespace %s {\n\nusing namespace godot;\n\n", ns);
	h += "extern const gdnc::ClassInfo class_info;\n\n";
	// Instance storage. A derived class's extends its base's, whose code
	// then works on it unchanged: GDScript numbers members across the
	// hierarchy, so the m<index> names never clash.
	if (base >= 0) {
		h += vformat("// extends %s\nstruct Instance : gdnc_script_%d::Instance {\n", ir.base, project.ids[base]);
	} else {
		// The owner, the class index and the waiting coroutines first, as the
		// runtime reads them (gdnc::InstanceHeader).
		h += vformat("// extends %s\nstruct Instance : gdnc::InstanceHeader {\n", ir.base);
	}
	for (int i = first_own_member(index); i < ir.members.size(); i++) {
		h += member_storage(ir.members[i]);
	}
	h += "};\n\n";
	h += "// Static variables. Allocated at registration (ClassInfo::static_create),\n// initialised when the script is first loaded (ClassInfo::static_init).\n";
	h += "struct Statics {\n";
	for (const IRMember &variable : ir.statics) {
		const Kind kind = kind_of(variable.type);
		h += vformat("\t%s s%d = %s; // %s: %s\n", cpp_type(kind), variable.index, zero_value(kind), variable.name, type_to_text(variable.type));
	}
	h += "};\nextern Statics *statics;\n\n";
	for (const IRMember &variable : ir.statics) {
		h += vformat("// Sets static variable %s from outside the script, converting the value as\n// GDScript::_set() does; returns false (and changes nothing) if it cannot.\n", variable.name);
		h += vformat("bool set_static_%d(const Variant &p_value);\n", variable.index);
	}
	h += "\n";
	for (int i = 0; i < ir.functions.size(); i++) {
		h += signature_comment(ir.functions[i]) + "\n";
		h += vformat("void %s(void *p_self, const Variant *const *p_args, GDExtensionInt p_argc, Variant *r_ret, GDExtensionCallError &r_error);\n", function_symbol(index, i));
		if (has_native_entry(index, i)) {
			if (const String *body = inline_bodies.getptr(i)) {
				h += "#ifndef DEBUG_ENABLED\ninline " + *body + "#else\n" + native_signature(index, i) + ";\n#endif\n";
			} else {
				h += native_signature(index, i) + ";\n";
			}
		}
	}
	h += vformat("\n} // namespace %s\n", ns);
	return h;
}

Error ScriptEmitter::emit(String &r_cpp, String &r_header, String &r_error) {
	collect_dependencies();

	String functions;
	for (int i = 0; error.is_empty() && i < ir.functions.size(); i++) {
		out = String();
		if (!emit_function(i)) {
			break;
		}
		functions += out;
	}
	const int static_initializer = function_index("@static_initializer");
	// The classes of the hierarchy, this one first, then its bases.
	Vector<int> chain;
	for (int level = index; level >= 0; level = base_script(level)) {
		chain.push_back(level);
	}

	// Its own members first, then each base's, as
	// GDScriptInstance::get_property_list() lists them.
	String properties;
	for (int level : chain) {
		for (int i = first_own_member(level); i < project.classes[level].members.size(); i++) {
			if (kept(ir.members[i].name)) {
				properties += property_desc(ir.members[i]);
			}
		}
	}
	String static_setters;
	String static_properties;
	for (const IRMember &variable : ir.statics) {
		const String body = member_set_body(variable, static_variable(index, variable.index), "nullptr");
		static_setters += vformat("bool set_static_%d(const Variant &p_value) {\n\t%s\n}\n\n", variable.index, body);
	}
	// The static variables an instance answers by name, the bases' first
	// (each in its own class's storage), the order GDScript lists them in
	// the script's property list.
	Vector<StringName> listed_statics;
	for (int i = chain.size() - 1; i >= 0; i--) {
		const int level = chain[i];
		for (const IRMember &variable : project.classes[level].statics) {
			if (listed_statics.has(variable.name) || !kept(variable.name)) {
				continue;
			}
			listed_statics.push_back(variable.name);
			const PropertyInfo &info = variable.info;
			static_properties += vformat("\t\t{ %s, Variant::Type(%d) /* %s */, %d, [](void *, Variant *r_ret) { %s }, [](void *, const Variant &p_value) -> bool { return gdnc_script_%d::set_static_%d(p_value); }, %d, %s, %s },\n",
					c_string(variable.name), (int)info.type, Variant::get_type_name(info.type), (int64_t)info.usage, member_get_body(variable, static_variable(level, variable.index), "nullptr", level), project.ids[level], variable.index, (int)info.hint, c_string(info.hint_string), c_string(info.class_name));
		}
	}
	// shortcut: a constant whose value cannot be generated (a Callable,
	// an object without a file) is left out, so reading it by name from
	// an instance fails; code naming it directly still compiles, since
	// Godot's compiler folds such reads to the value.
	String constants;
	Vector<StringName> listed_constants;
	for (int level : chain) {
		for (const IRConstant &constant : project.classes[level].constants) {
			if (listed_constants.has(constant.name) || !kept(constant.name)) {
				continue;
			}
			listed_constants.push_back(constant.name);
			const String value = constant.fold.is_valid() ? folded_value(constant.fold, constant.value) : constant_expr(constant.value);
			if (!value.is_empty()) {
				constants += vformat("\t\t{ %s, []() -> Variant { return %s; } },\n", c_string(constant.name), value);
			}
		}
	}

	// Member initialisers and @implicit_ready of every level, base first
	// (GDScript::_super_implicit_constructor(),
	// GDScriptInstance::_call_implicit_ready_recursively()); _init() the
	// nearest one up the chain (GDScript::_super_constructor()).
	Vector<String> implicit_news;
	Vector<String> implicit_readies;
	Vector<String> notifications;
	for (int i = chain.size() - 1; i >= 0; i--) {
		const int level = chain[i];
		for (int f = 0; f < project.classes[level].functions.size(); f++) {
			const StringName &name = project.classes[level].functions[f].name;
			if (name == StringName("@implicit_new")) {
				implicit_news.push_back(qualified_symbol(level, f));
			} else if (name == StringName("@implicit_ready")) {
				implicit_readies.push_back(qualified_symbol(level, f));
			} else if (name == StringName("_notification")) {
				notifications.push_back(qualified_symbol(level, f));
			}
		}
		if (level != index && !extra_includes.has(level)) {
			extra_includes.push_back(level);
		}
	}
	// Its own methods, then each base's, overridden ones included, as
	// GDScriptInstance::get_method_list() lists them; a call by name finds
	// the first, the most derived (gdnc::register_class()). Built before
	// the file is assembled: default values may intern constants.
	String methods;
	for (int level : chain) {
		for (int i = 0; i < project.classes[level].functions.size(); i++) {
			const IRFunction &f = project.classes[level].functions[i];
			if (!String(f.name).begins_with("@") && !is_lambda(project.classes[level], i) && kept(f.name)) {
				methods += vformat("\t\t{ %s, %d, %s, %s },\n", c_string(f.name), f.params.size(), qualified_symbol(level, i), method_signature(project.classes[level].method_info.getptr(f.name)));
			}
		}
	}

	int initializer_function = -1;
	const int initializer_owner = find_function(index, StringName("_init"), initializer_function);
	String implicit_ready_fn = "nullptr";
	if (implicit_readies.size() == 1) {
		implicit_ready_fn = implicit_readies[0];
	} else if (implicit_readies.size() > 1) {
		implicit_ready_fn = "implicit_ready_chain";
	}
	if (!error.is_empty()) {
		r_error = error;
		return ERR_UNAVAILABLE;
	}

	String cpp;
	cpp += vformat("// Generated by gdnc from %s. Do not edit: changes are lost on the next export.\n", ir.script_path);
	cpp += "//\n// Each function is preceded by its GDScript signature, each source line by\n// its text, and each operation by the name of the IR op it implements\n// (see compiler/modules/gdnc/gdnc_emitter.h).\n\n";
	cpp += vformat("#include \"script_%d.h\"\n", project.ids[index]);
	// The referenced classes' headers, and their inner classes', which
	// code can reach by name (`Outer.Inner.new()`).
	Vector<int> includes = dependencies;
	for (int include : extra_includes) {
		if (!includes.has(include)) {
			includes.push_back(include);
		}
	}
	const auto add_inner_classes = [&](const IRClass &p_class) {
		for (const String &inner : p_class.inner_classes) {
			const int *found = project.index_of_path.getptr(inner);
			if (found != nullptr && *found != index && !includes.has(*found)) {
				includes.push_back(*found);
			}
		}
	};
	add_inner_classes(ir);
	for (int i = 0; i < includes.size(); i++) { // Grows while it runs: nested inner classes.
		add_inner_classes(project.classes[includes[i]]);
	}
	includes.sort();
	for (int include : includes) {
		cpp += vformat("#include \"script_%d.h\" // %s\n", project.ids[include], class_key(include));
	}
	cpp += "\n#include <godot_cpp/variant/utility_functions.hpp>\n\n";
	// Embedded like any constant (before the constants are written out);
	// its method names are kept by name stripping (note_constant()), as
	// remote peers call them by name.
	const String rpc_config = Dictionary(ir.rpc_config).is_empty() ? String() : constant_expr(ir.rpc_config);
	// The constants other classes take from this one.
	String shared_accessors;
	for (const KeyValue<const void *, SharedConstant> &shared : project.shared_constants) {
		if (shared.value.owner == index && shared.value.accessor >= 0) {
			const String value = constant_expr(shared.value.value);
			if (!value.is_empty()) { // Else no class takes it: supported_elements().
				shared_accessors += vformat("const Variant &shared_constant_%d() {\n\treturn %s;\n}\n\n", shared.value.accessor, value);
			}
		}
	}
	for (const String &declaration : shared_declarations) {
		cpp += declaration + "\n";
	}
	cpp += vformat("namespace gdnc_script_%d {\n\nnamespace {\n\n", project.ids[index]);
	cpp += vformat("const char *const SCRIPT_PATH = %s;\n\n", c_string(ir.script_path));
	for (const String &data : constant_data) {
		cpp += data + "\n";
	}
	for (const String &accessor : interned) {
		cpp += accessor + "\n";
	}
	cpp += "} // namespace\n\n";
	cpp += shared_accessors;
	cpp += "Statics *statics = nullptr;\n\n";
	cpp += static_setters;
	cpp += functions;
	if (implicit_readies.size() > 1) {
		cpp += "// Every level's @onready initialisers, base first.\nvoid implicit_ready_chain(void *p_self, const Variant *const *p_args, GDExtensionInt p_argc, Variant *r_ret, GDExtensionCallError &r_error) {\n";
		for (const String &ready : implicit_readies) {
			cpp += vformat("\t%s(p_self, p_args, p_argc, r_ret, r_error);\n", ready);
		}
		cpp += "}\n\n";
	}

	cpp += "extern const gdnc::ClassInfo class_info = {\n";
	cpp += vformat("\t%s,\n", c_string(class_key(index)));
	cpp += vformat("\t%s,\n", ir.uid.is_empty() ? String("nullptr") : c_string(ir.uid));
	cpp += vformat("\t%s,\n", c_string(ir.native_base));
	cpp += base_script(index) >= 0 ? vformat("\t/* base_script */ %s,\n", c_string(class_key(base_script(index)))) : String("\t/* base_script */ nullptr,\n");
	cpp += vformat("\t/* global_name */ %s,\n", c_string(ir.global_name));
	cpp += vformat("\t/* is_abstract */ %s,\n", ir.is_abstract ? "true" : "false");
	cpp += vformat("\t/* is_tool */ %s,\n", ir.is_tool ? "true" : "false");
	cpp += vformat("\t/* size */ sizeof(%s),\n", struct_name());
	cpp += vformat("\t/* create */ [](void *p_self, GDExtensionObjectPtr p_owner) {\n\t\tstatic_assert(alignof(%s) <= alignof(std::max_align_t));\n\t\t%s *self = new (p_self) %s;\n\t\tself->owner = p_owner;\n\t\tself->gdnc_class = %d;\n\t},\n", struct_name(), struct_name(), struct_name(), project.ids[index]);
	// GDScriptInstance's `members` (a Vector) release their values in order,
	// the base class's first; C++ would destroy them last first. The last
	// that may free an object needs no help.
	Vector<String> freeing;
	for (const IRMember &member : ir.members) {
		if (kind_of(member.type) == Kind::VARIANT && may_free_object(member.type)) {
			freeing.push_back(vformat("\t\tgdnc::release_held(self->m%d.get());\n", member.index));
		}
	}
	if (freeing.size() < 2) {
		cpp += vformat("\t/* destroy */ [](void *p_self) { static_cast<%s *>(p_self)->~%s(); },\n", struct_name(), struct_name());
	} else {
		freeing.resize(freeing.size() - 1);
		cpp += vformat("\t/* destroy */ [](void *p_self) {\n\t\t%s *self = static_cast<%s *>(p_self);\n%s\t\tself->~%s();\n\t},\n", struct_name(), struct_name(), String().join(freeing), struct_name());
	}
	if (implicit_news.is_empty()) {
		cpp += "\t/* construct */ nullptr,\n";
	} else {
		// As GDScript::_super_implicit_constructor(): base first, and an
		// error stops it.
		cpp += "\t/* construct */ [](void *p_self, const Variant *const *, GDExtensionInt, Variant *r_ret, GDExtensionCallError &r_error) {\n";
		for (int i = 0; i < implicit_news.size(); i++) {
			cpp += vformat("\t\t%s(p_self, nullptr, 0, r_ret, r_error);\n", implicit_news[i]);
			if (i + 1 < implicit_news.size()) {
				cpp += "\t\tif (r_error.error != GDEXTENSION_CALL_OK) {\n\t\t\treturn;\n\t\t}\n";
			}
		}
		cpp += "\t},\n";
	}
	cpp += initializer_owner >= 0 ? vformat("\t/* initializer */ %s,\n", qualified_symbol(initializer_owner, initializer_function)) : String("\t/* initializer */ nullptr,\n");
	cpp += "\t/* properties */ {\n" + properties + "\t},\n";
	cpp += "\t/* methods */ {\n" + methods + "\t},\n";
	cpp += vformat("\t/* implicit_ready */ %s,\n", implicit_ready_fn);
	if (ir.statics.is_empty()) {
		cpp += "\t/* static_create */ nullptr,\n\t/* static_free */ nullptr,\n";
	} else {
		cpp += "\t/* static_create */ []() -> void * { return std::exchange(statics, memnew(Statics)); },\n";
		String released; // In order, as the instance's members.
		for (const IRMember &variable : ir.statics) {
			if (kind_of(variable.type) == Kind::VARIANT && may_free_object(variable.type)) {
				released += vformat("gdnc::release_held(old->s%d); ", variable.index);
			}
		}
		cpp += vformat("\t/* static_free */ [](void *p_statics) { Statics *old = p_statics != nullptr ? static_cast<Statics *>(p_statics) : std::exchange(statics, nullptr); %smemdelete(old); },\n", released);
	}
	if (static_initializer >= 0) {
		cpp += vformat("\t/* static_init */ []() {\n\t\tGDExtensionCallError error = {};\n\t\tgdnc::LocalVariant ignored;\n\t\t%s(nullptr, nullptr, 0, &ignored.get(), error); // Static variables' initial values, then _static_init().\n\t},\n", function_symbol(index, static_initializer));
	} else {
		cpp += "\t/* static_init */ nullptr,\n";
	}
	// GDScript::_static_default_init(): each static variable of a builtin
	// type its type's empty value, a typed container's typed. Those of a
	// value type already are (Statics' zero values).
	Vector<String> static_defaults;
	for (const IRMember &variable : ir.statics) {
		const GDScriptDataType &type = variable.type;
		if (type.kind != GDScriptDataType::BUILTIN || type.builtin_type == Variant::NIL || kind_of(type) != Kind::VARIANT) {
			continue;
		}
		const String target = vformat("statics->s%d", variable.index);
		const String typed = is_typed_container(type) ? empty_typed_container(target, type) : String();
		static_defaults.push_back(typed.is_empty() ? vformat("gdnc::construct_empty(%s, %s);", target, type_enum(type.builtin_type)) : typed);
	}
	cpp += static_defaults.is_empty() ? String("\t/* static_default */ nullptr,\n") : vformat("\t/* static_default */ []() {\n\t\t%s\n\t},\n", String("\n\t\t").join(static_defaults));
	cpp += folded_inits.is_empty() ? String("\t/* init_folded */ nullptr,\n") : vformat("\t/* init_folded */ []() {\n\t\t%s\n\t},\n", String("\n\t\t").join(folded_inits));
	Vector<String> static_dependencies;
	if (const Vector<String> *loads = project.first_loads.getptr(ir.script_path)) {
		// An inner class's are its file's, which initialises first.
		const int *file = project.index_of_path.getptr(ir.script_path);
		for (const String &path : file != nullptr && *file == index ? *loads : Vector<String>()) {
			if (const int *found = project.index_of_path.getptr(path)) {
				static_dependencies.push_back(c_string(class_key(*found)));
			}
		}
	} else {
		for (int dependency : dependencies) {
			if (!is_own_inner_class(dependency)) {
				static_dependencies.push_back(c_string(class_key(dependency)));
			}
		}
	}
	cpp += static_dependencies.is_empty() ? String("\t/* dependencies */ {},\n") : vformat("\t/* dependencies */ { %s },\n", String(", ").join(static_dependencies));
	cpp += "\t/* static_properties */ {\n" + static_properties + "\t},\n";
	cpp += "\t/* constants */ {\n" + constants + "\t},\n";
	Vector<String> inner_names;
	for (const String &inner : ir.inner_classes) {
		inner_names.push_back(c_string(inner));
	}
	cpp += inner_names.is_empty() ? String("\t/* inner_classes */ {},\n") : vformat("\t/* inner_classes */ { %s },\n", String(", ").join(inner_names));
	cpp += "\t/* notifications */ {";
	cpp += notifications.is_empty() ? String("},\n") : vformat(" %s },\n", String(", ").join(notifications));
	cpp += "\t/* signals */ {\n";
	for (const MethodInfo &signal : ir.signals) {
		cpp += vformat("\t\t{ %s, {", c_string(signal.name));
		for (int i = 0; i < signal.arguments.size(); i++) {
			const PropertyInfo &arg = signal.arguments[i];
			cpp += vformat("%s { %s, Variant::Type(%d), %s, %d, %s, %d }", i > 0 ? "," : "", c_string(project.strip_names ? String() : arg.name), (int)arg.type, c_string(arg.class_name), (int)arg.hint, c_string(arg.hint_string), (int64_t)arg.usage);
		}
		cpp += signal.arguments.is_empty() ? "} },\n" : " } },\n";
	}
	cpp += "\t},\n";
	cpp += rpc_config.is_empty() ? String("\t/* rpc_config */ nullptr,\n") : vformat("\t/* rpc_config */ []() -> const Variant & { return %s; },\n", rpc_config);
	if (!ir.load_errors.is_empty()) {
		Vector<String> load_errors;
		for (const String &message : ir.load_errors) {
			load_errors.push_back(c_string(message));
		}
		cpp += vformat("\t/* load_errors */ { %s },\n", String(", ").join(load_errors));
	} else if (!folded_loads.is_empty()) {
		cpp += "\t/* load_errors */ {},\n";
	}
	if (!folded_loads.is_empty()) {
		cpp += vformat("\t/* load_folded */ []() {\n\t\t%s\n\t},\n", String("\n\t\t").join(folded_loads));
	}
	cpp += "};\n\n";
	cpp += vformat("} // namespace gdnc_script_%d\n", project.ids[index]);
	r_cpp = project.line_map ? resolve_line_markers(cpp, vformat("script_%d.cpp", project.ids[index])) : cpp;
	r_header = project.line_map ? resolve_line_markers(header(), vformat("script_%d.h", project.ids[index])) : header();
	return OK;
}

} // namespace emitter_internal

Error Emitter::emit_script(const Project &p_project, int p_index, const String &p_source, String &r_cpp, String &r_header, String &r_error, HashMap<String, String> *r_used_names) {
	emitter_internal::ScriptEmitter emitter(p_project, p_index, p_source);
	emitter.used_names = r_used_names;
	return emitter.emit(r_cpp, r_header, r_error);
}

String Emitter::emit_register(const Project &p_project) {
	String cpp = "// Generated by gdnc: registers every compiled script of this build.\n\n#include \"class_info.h\"\n\n";
	for (const int64_t id : p_project.ids) {
		cpp += vformat("namespace gdnc_script_%d {\nextern const gdnc::ClassInfo class_info;\n}\n", id);
	}
	// The first function of the generated code (objects are linked in name
	// order, after the runtime's): on a 64-byte boundary, so the generated
	// code keeps its alignment whatever the runtime's size. Otherwise any
	// runtime change moved every game function and loop within its cache
	// line (identical code a few per cent slower or faster: docs/benchmarks.md).
	cpp += "\n__attribute__((aligned(64))) void gdnc_register_compiled() {\n";
	for (const int64_t id : p_project.ids) {
		cpp += vformat("\tgdnc::register_class(&gdnc_script_%d::class_info);\n", id);
	}
	cpp += "}\n";
	return cpp;
}

const void *container_identity(const Variant &p_value) {
	return p_value.get_type() == Variant::ARRAY ? Array(p_value).id() : p_value.get_type() == Variant::DICTIONARY ? Dictionary(p_value).id() : nullptr;
}

void find_shared_constants(Project &r_project) {
	HashMap<const void *, SharedConstant> &found = r_project.shared_constants;
	found.clear();
	HashMap<int, int> accessors; // How many each class has.
	const auto share = [&](SharedConstant &r_shared, int p_user) {
		if (r_shared.owner == p_user || r_shared.users.has(p_user)) {
			return;
		}
		if (r_shared.accessor < 0) {
			r_shared.accessor = accessors[r_shared.owner]++;
		}
		r_shared.users.push_back(p_user);
	};
	const auto visit = [&](const auto &p_self, const Variant &p_value, int p_class, bool p_inside) -> void {
		const void *identity = container_identity(p_value);
		if (identity == nullptr) {
			return;
		}
		const bool known = found.has(identity);
		SharedConstant &shared = found[identity];
		if (!known) {
			shared.value = p_value;
			shared.owner = p_class;
		} else if (r_project.classes[shared.owner].script_path == r_project.classes[p_class].script_path) {
			// The classes of one file, which Godot analyses once. Another file
			// naming the constant may have analysed this one again, or not,
			// as the scripts happened to load: it gets its own.
			share(shared, p_class);
		}
		if (p_inside) {
			shared.uses_inside++;
		} else {
			shared.used_alone = true;
		}
		if (known) {
			return; // What is inside is counted.
		}
		if (p_value.get_type() == Variant::ARRAY) {
			for (const Variant &element : Array(p_value)) {
				p_self(p_self, element, p_class, true);
			}
		} else {
			for (const KeyValue<Variant, Variant> &entry : Dictionary(p_value)) {
				p_self(p_self, entry.key, p_class, true);
				p_self(p_self, entry.value, p_class, true);
			}
		}
	};
	// One computed on the device (a fold) is left out: each class computes its own.
	for (int i = 0; i < r_project.classes.size(); i++) {
		for (const IRConstant &constant : r_project.classes[i].constants) {
			if (constant.fold.is_null()) {
				visit(visit, constant.value, i, false);
			}
		}
		for (const IRFunction &function : r_project.classes[i].functions) {
			for (const IROp &op : function.ops) {
				for (const IRField &field : op.fields) {
					field.for_each_address([&](const IRAddress &p_address) {
						if (p_address.mode == GDScriptCodeGenerator::Address::CONSTANT && p_address.fold.is_null()) {
							visit(visit, p_address.constant, i, false);
						}
					});
				}
			}
		}
	}
	// A script's constants by name are its base scripts' too, in any file.
	for (int i = 0; i < r_project.classes.size(); i++) {
		HashSet<int> seen;
		for (int level = i; level >= 0 && !seen.has(level);) {
			seen.insert(level);
			const IRClass &ir_class = r_project.classes[level];
			for (const IRConstant &constant : ir_class.constants) {
				if (SharedConstant *shared = constant.fold.is_null() ? found.getptr(container_identity(constant.value)) : nullptr) {
					share(*shared, i);
				}
			}
			const int *base = ir_class.base_is_script ? r_project.index_of_path.getptr(ir_class.base) : nullptr;
			level = base != nullptr ? *base : -1;
		}
	}
}

void assign_class_ids(Project &r_project) {
	HashSet<int64_t> taken;
	r_project.ids.clear();
	for (const IRClass &ir_class : r_project.classes) {
		// SHA-256 rather than String::hash(), which may change between engine
		// releases; a clash (rare) moves the later class in path order on.
		int64_t id = 0;
		for (int attempt = 0; id == 0 || taken.has(id); attempt++) {
			const String hash = (attempt == 0 ? ir_class.path : vformat("%s#%d", ir_class.path, attempt)).sha256_text();
			id = hash.substr(0, 8).hex_to_int() & 0x7fffffff;
		}
		taken.insert(id);
		r_project.ids.push_back(id);
	}
}

} // namespace gdnc
