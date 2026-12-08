// ScriptEmitter: loops, `and`/`or`, ternaries, casts, assert, typed and
// untyped containers, and indexed and keyed access. See
// gdnc_emitter_internal.h.

#include "gdnc_emitter_internal.h"

namespace gdnc::emitter_internal {

// Loops (write_for() and friends in gdscript_byte_codegen.cpp). A `for`
// becomes a C++ `while` over Variant::iter_init/iter_next/iter_get, or an
// int64_t counter for `range()` loops and int containers, or an index
// into an Array container, as the interpreter's per-type opcodes.
// The size a counted loop's index runs to, read at every step as the
// interpreter does: the int, or the Array's or packed array's size.
static String loop_size(bool p_int_container, const char *p_packed_container, const String &p_v) {
	if (p_int_container) {
		return p_v + "size";
	}
	return p_packed_container != nullptr ? vformat("gdnc::packed_size<%s>(%sarray)", p_packed_container, p_v) : vformat("gdnc::array_size(%sarray)", p_v);
}

bool ScriptEmitter::emit_loop_op(const IROp &p_op, const String &p_op_name) {
	if (p_op_name == "start_for") {
		Loop loop;
		loop.id = next_loop_id++;
		loop.is_for = true;
		loop.range = text(p_op, "range") == "true";
		loops.push_back(loop);
		line("{");
		depth++;
		return true;
	}
	if (loops.is_empty()) {
		return fail(p_op.line, vformat("'%s' outside a loop", p_op_name));
	}
	Loop &loop = loops.write[loops.size() - 1];
	const String v = vformat("for%d_", loop.id);
	if (p_op_name == "for_list_assignment") {
		const IRAddress &list = address(p_op, "list");
		const bool builtin = list.type.kind == GDScriptDataType::BUILTIN;
		loop.object_container = engine_class_of(list.type) != StringName();
		loop.int_container = builtin && list.type.builtin_type == Variant::INT && kind_of(list.type) == Kind::INT;
		loop.array_container = builtin && list.type.builtin_type == Variant::ARRAY;
		loop.packed_container = builtin && kind_of(list.type) == Kind::VARIANT ? packed_class(list.type.builtin_type) : nullptr;
		if (loop.packed_container != nullptr) {
			loop.packed_element = kind_of_builtin(Variant::get_indexed_element_type(list.type.builtin_type));
		}
		if (loop.int_container) {
			declare_local("int64_t", v + "size", read(list));
		} else if (loop.array_container || loop.packed_container) {
			// A reference to the array, as the interpreter iterates it even if
			// the variable changes; read natively (gdnc::array_at(),
			// gdnc::packed_get()).
			if (coroutine) {
				declare_local("Variant", v + "array", vformat("gdnc::as_variant(%s)", read(list)));
			} else {
				line(vformat("gdnc::LocalVariant %sarray_storage;", v));
				line(vformat("%sarray_storage = gdnc::as_variant(%s);", v, read(list)));
				line(vformat("const Variant &%sarray = %sarray_storage.get();", v, v));
			}
		} else if (coroutine) {
			declare_local("Variant", v + "container", read(list));
		} else {
			// Over gdnc::LocalVariant, as the counter below: no engine call
			// to make or destroy a Variant that holds no reference count.
			line(vformat("gdnc::LocalVariant %scontainer_storage;", v));
			line(vformat("%scontainer_storage = gdnc::as_variant(%s);", v, read(list)));
			line(vformat("Variant &%scontainer = %scontainer_storage.get();", v, v));
		}
		return true;
	}
	if (p_op_name == "for_range_assignment") {
		GDScriptDataType int_type;
		int_type.kind = GDScriptDataType::BUILTIN;
		int_type.builtin_type = Variant::INT;
		for (const char *key : { "from", "to", "step" }) {
			const IRAddress &value = address(p_op, key);
			const String converted_value = converted(read(value), kind_of(value.type), int_type);
			if (converted_value.is_empty()) {
				return false;
			}
			declare_local("int64_t", v + key, converted_value);
		}
		return true;
	}
	if (p_op_name == "for") {
		const IRAddress &variable = address(p_op, "variable");
		const bool conversion = text(p_op, "conversion") == "true";
		String value;
		Kind value_kind;
		if (loop.range) {
			declare_local("int64_t", v + "count", v + "from");
			declare_local("bool", v + "more", vformat("%sfrom == %sto ? false : (%sfrom < %sto ? %sstep > 0 : %sstep < 0)", v, v, v, v, v, v));
			line(vformat("while (%smore) {", v));
			depth++;
			value = v + "count";
			value_kind = Kind::INT;
		} else if (loop.int_container || loop.array_container || loop.packed_container) {
			declare_local("int64_t", v + "count", "0");
			declare_local("bool", v + "more", vformat("%s > 0", loop_size(loop.int_container, loop.packed_container, v)));
			line(vformat("while (%smore) {", v));
			depth++;
			if (loop.int_container) {
				value = v + "count";
				value_kind = Kind::INT;
			} else if (loop.packed_container) {
				// Always in range: the copy is this loop's alone.
				value_kind = loop.packed_element;
				declare_local(cpp_type(value_kind), v + "element", zero_value(value_kind));
				line(vformat("gdnc::packed_get<%s>(%sarray, %scount, %selement);", loop.packed_container, v, v, v));
				value = v + "element";
			} else {
				// A reference, used at once, saves a copy; a coroutine's locals
				// are fields of its frame, so it keeps one.
				declare_local(coroutine ? "Variant" : "const Variant &", v + "value", vformat("gdnc::array_at(%sarray, %scount)", v, v));
				value = v + "value";
				value_kind = Kind::VARIANT;
			}
		} else {
			if (coroutine) {
				declare_local("Variant", v + "counter", "Variant()");
			} else {
				declare_storage("Variant", v + "counter");
			}
			declare_local("bool", v + "valid", "false");
			declare_local("bool", v + "more", vformat("gdnc::iter_init(%scontainer, %scounter, %svalid)", v, v, v));
			line(vformat("if (!%smore && !%svalid) {", v, v));
			depth++;
			// Release: OPCODE_ITERATE_BEGIN skips the loop, OPCODE_ITERATE ends it, and
				// both go on with what iter_get() gave; the function carries on.
				line(fail_runtime_or(vformat("gdnc::iterate_error(%scontainer, \"init\", %s)", v, loop.object_container ? "true" : "false"), ""));
			depth--;
			line("}");
			if (!coroutine) {
				line(vformat("gdnc::LocalVariant %sstorage;", v));
			}
			line(vformat("while (%smore) {", v));
			depth++;
			// A reference, used at once (a Dictionary's key is read in
			// place, gdnc::iter_get()); a coroutine's locals are fields of
			// its frame, so it keeps a copy.
			if (coroutine) {
				declare_local("Variant", v + "value", vformat("%scontainer.iter_get(%scounter, %svalid)", v, v, v));
			} else {
				line(vformat("const Variant &%svalue = gdnc::iter_get(%scontainer, %scounter, %sstorage, %svalid);", v, v, v, v, v));
			}
			line(vformat("if (!%svalid) {", v));
			depth++;
			line(fail_runtime_or(vformat("gdnc::iterate_error(%scontainer, \"get\", %s)", v, loop.object_container ? "true" : "false"), ""));
			depth--;
			line("}");
			value = v + "value";
			value_kind = Kind::VARIANT;
		}
		if (conversion) {
			value = converted(value, value_kind, variable.type);
			if (value.is_empty()) {
				return false;
			}
		} else if (value_kind == Kind::VARIANT) {
			// An element of a typed array into a variable of its type: read
			// in place (gdnc::to_value() and the others), not by
			// godot-cpp's conversion, an engine call per element.
			value = through_variant(value, value_kind, kind_of(variable.type));
		}
		line(store(variable, value));
		return true;
	}
	if (p_op_name == "endfor") {
		if (!loop.is_for) {
			return fail(p_op.line, "'endfor' closing a while loop");
		}
		if (loop.continued) {
			line(vformat("%snext:;", v));
		}
		if (loop.range) {
			line(vformat("%scount = gdnc::wrap_add(%scount, %sstep);", v, v, v));
			line(vformat("%smore = !((%sstep < 0 && %scount <= %sto) || (%sstep > 0 && %scount >= %sto));", v, v, v, v, v, v, v));
		} else if (loop.int_container || loop.array_container || loop.packed_container) {
			line(vformat("%scount++;", v));
			line(vformat("%smore = %scount < %s;", v, v, loop_size(loop.int_container, loop.packed_container, v)));
		} else {
			line(vformat("%smore = gdnc::iter_next(%scontainer, %scounter, %svalid);", v, v, v, v));
			line(vformat("if (!%smore && !%svalid) {", v, v));
			depth++;
			line(fail_runtime_or(vformat("gdnc::iterate_error(%scontainer, \"next\", %s)", v, loop.object_container ? "true" : "false"), ""));
			depth--;
			line("}");
		}
		depth--;
		line("}");
		depth--;
		line("}");
		loops.resize(loops.size() - 1);
		return true;
	}
	if (p_op_name == "while") {
		line(vformat("if (!(%s)) {", condition(address(p_op, "condition"))));
		line("\tbreak;");
		line("}");
		return true;
	}
	if (p_op_name == "endwhile") {
		if (loop.is_for) {
			return fail(p_op.line, "'endwhile' closing a for loop");
		}
		depth--;
		line("}");
		loops.resize(loops.size() - 1);
		return true;
	}
	if (p_op_name == "break") {
		line("break;");
		return true;
	}
	if (p_op_name == "continue") {
		if (loop.is_for) {
			loop.continued = true;
			line(vformat("goto %snext;", v));
		} else {
			line("continue;");
		}
		return true;
	}
	return fail(p_op.line, vformat("operation '%s'", p_op_name));
}

// The C++ condition for a value used as a boolean (JUMP_IF / JUMP_IF_NOT;
// Variant::booleanize()): an int or float is true when not zero, as C++
// has it; anything else through gdnc::booleanize().
String ScriptEmitter::condition(const IRAddress &p_address) {
	const String value = read(p_address);
	switch (kind_of(p_address.type)) {
		case Kind::BOOL:
			return value;
		case Kind::INT:
		case Kind::FLOAT:
			return vformat("(%s != 0)", value);
		default:
			return vformat("gdnc::booleanize(gdnc::as_variant(%s))", value);
	}
}

// `and`/`or` (write_and_left_operand() ... write_end_and()): the right
// operand's code runs only when the left operand does not decide.
bool ScriptEmitter::emit_logic_op(const IROp &p_op, const String &p_op_name) {
	const bool is_and = p_op_name.begins_with("and") || p_op_name == "end_and";
	if (p_op_name == "and_left_operand" || p_op_name == "or_left_operand") {
		const int id = next_logic_id++;
		logic_ops.push_back(id);
		line("{");
		depth++;
		declare_local("bool", vformat("logic%d", id), is_and ? "false" : "true");
	}
	if (logic_ops.is_empty()) {
		return fail(p_op.line, vformat("'%s' outside and/or", p_op_name));
	}
	const int id = logic_ops[logic_ops.size() - 1];
	if (p_op_name.ends_with("_operand")) {
		const String test = condition(address(p_op, "operand"));
		line(vformat(is_and ? "if (%s) {" : "if (!(%s)) {", test));
		depth++;
		return true;
	}
	// end_and / end_or: both operands passed (and) or failed (or).
	line(vformat("logic%d = %s;", id, is_and ? "true" : "false"));
	depth--;
	line("}");
	depth--;
	line("}");
	line(store(address(p_op, "target"), vformat("logic%d", id)));
	depth--;
	line("}");
	logic_ops.resize(logic_ops.size() - 1);
	return true;
}

// `a if cond else b` (write_start_ternary() ... write_end_ternary()).
bool ScriptEmitter::emit_ternary_op(const IROp &p_op, const String &p_op_name) {
	if (p_op_name == "start_ternary") {
		ternaries.push_back(address(p_op, "target"));
		return true;
	}
	if (ternaries.is_empty()) {
		return fail(p_op.line, vformat("'%s' outside a ternary", p_op_name));
	}
	const IRAddress target = ternaries[ternaries.size() - 1];
	if (p_op_name == "ternary_condition") {
		line(vformat("if (%s) {", condition(address(p_op, "condition"))));
		depth++;
	} else if (p_op_name == "ternary_true_expr") {
		line(store(target, read(address(p_op, "value"))));
		depth--;
		line("} else {");
		depth++;
	} else if (p_op_name == "ternary_false_expr") {
		line(store(target, read(address(p_op, "value"))));
		depth--;
		line("}");
	} else { // end_ternary
		ternaries.resize(ternaries.size() - 1);
	}
	return true;
}

// GDScriptByteCodeGenerator::clear_address(): a typed builtin variable is
// reset to its type's empty value (typed containers stay typed), anything
// else to null. The bytecode generator writes these through its own
// write_* calls, which the IR does not show.
bool ScriptEmitter::emit_clear_address(const IRAddress &p_address) {
	const GDScriptDataType &type = p_address.type;
	const Kind kind = kind_of(type);
	if (is_native(kind) || type.kind != GDScriptDataType::BUILTIN || type.builtin_type == Variant::NIL || type.builtin_type == Variant::OBJECT) {
		line(store(p_address, zero_value(kind)));
		return true;
	}
	if (is_typed_container(type)) {
		// write_construct_typed_array() (or _dictionary()) with no elements.
		const String empty = empty_typed_container(write(p_address), type);
		if (empty.is_empty()) {
			return false;
		}
		line(empty);
		return true;
	}
	// Made by the engine inside the variable (one call), as the
	// interpreter's construct with no arguments, not built in godot-cpp
	// and copied there.
	if (is_variant_variable(p_address)) {
		line(vformat("gdnc::construct_empty(%s, %s);", write(p_address), type_enum(type.builtin_type)));
		return true;
	}
	line(store(p_address, vformat("Variant(%s())", Variant::get_type_name(type.builtin_type))));
	return true;
}

// `value as Type` (write_cast()).
bool ScriptEmitter::emit_cast(const IROp &p_op) {
	const GDScriptDataType &type = type_of(p_op, "type");
	const String value = read(address(p_op, "source"));
	String call;
	// A typed container casts as its plain type: write_cast() emits
	// OPCODE_CAST_TO_BUILTIN with the builtin type only.
	if (type.kind == GDScriptDataType::BUILTIN) {
		call = vformat("gdnc::cast_builtin(gdnc::as_variant(%s), %s, ret, error)", value, type_enum(type.builtin_type));
	} else if (type.kind == GDScriptDataType::NATIVE) {
		call = vformat("gdnc::cast_native(gdnc::as_variant(%s), %s, ret, error)", value, native_class_name(type.native_type));
	} else if (is_script_type(type)) {
		const String script = script_class(type);
		if (script.is_empty()) {
			return false;
		}
		call = vformat("gdnc::cast_script(gdnc::as_variant(%s), %s, ret, error)", value, script);
	} else {
		return fail(p_op.line, vformat("cast to %s", type_to_text(type)));
	}
	line("{");
	depth++;
	declare_storage("Variant", "ret");
	declare_storage("String", "error");
	line(vformat("if (!%s) {", call));
	depth++;
	line(fail_runtime("error"));
	depth--;
	line("}");
	line(store(address(p_op, "target"), "std::move(ret)"));
	depth--;
	line("}");
	return true;
}

// assert() only runs in debug builds, like the interpreter's OPCODE_ASSERT.
bool ScriptEmitter::emit_assert(const IROp &p_op) {
	const IRAddress &message = address(p_op, "message");
	line("#ifdef DEBUG_ENABLED");
	line(vformat("if (!(%s)) {", condition(address(p_op, "test"))));
	depth++;
	if (message.mode == Address::NIL) {
		line(fail_runtime("String(\"Assertion failed.\")"));
	} else {
		line(vformat("const String message = gdnc::as_variant(%s).get_type() == Variant::NIL ? String() : String(gdnc::as_variant(%s));", read(message), read(message)));
		line(fail_runtime("message.is_empty() ? String(\"Assertion failed.\") : String(\"Assertion failed: \") + message"));
	}
	depth--;
	line("}");
	line("#endif");
	return true;
}

// The engine class to type a container with for elements of engine
// class `p_class`. Compiled, project scripts are GDNCScripts, which the
// runtime counts as GDScripts (is_engine_class() in gdnc_runtime.cpp)
// but the engine's own container checks do not; so Array[GDScript]
// holds Scripts. get_typed_class_name() then says Script.
String ScriptEmitter::container_class(const StringName &p_class) {
	return p_class == StringName("GDScript") ? String("Script") : String(p_class);
}

// The engine class name of a container's elements, interned once (a
// class, not a name the scripts use: no effect on name stripping).
String ScriptEmitter::element_class(const String &p_class) {
	return "&" + native_class_name(p_class);
}

// An engine class's name, as a StringName interned once per script.
String ScriptEmitter::native_class_name(const String &p_class) {
	return intern("class", "gdnc::NameConstant", "gdnc::intern_name", p_class);
}

// A typed container's element type as a gdnc::ElementType initialiser,
// or an empty string for script-typed elements (unsupported).
String ScriptEmitter::element_type(const GDScriptDataType &p_element) {
	switch (p_element.kind) {
		case GDScriptDataType::VARIANT:
			return vformat("gdnc::ElementType{ Variant::NIL, %s }", element_class(""));
		case GDScriptDataType::BUILTIN:
			return vformat("gdnc::ElementType{ %s, %s }", type_enum(p_element.builtin_type), element_class(""));
		case GDScriptDataType::NATIVE:
			return vformat("gdnc::ElementType{ Variant::OBJECT, %s }", element_class(container_class(p_element.native_type)));
		case GDScriptDataType::SCRIPT:
		case GDScriptDataType::GDSCRIPT: {
			const String script = script_class(p_element);
			return script.is_empty() ? String() : vformat("gdnc::ElementType{ Variant::OBJECT, %s, %s }", element_class(p_element.native_type), script);
		}
		default:
			fail(op_line, vformat("container element type %s", type_to_text(p_element)));
			return String();
	}
}

// An empty container of typed container type `p_type`, built once per
// script, which the tests compare with (gdnc::typed_example()); or an
// empty string where an element type is a script's (or an Array's is
// untyped, which no example can stand for).
String ScriptEmitter::typed_example(const GDScriptDataType &p_type) {
	const auto plain = [](const GDScriptDataType &p_element, bool p_variant) {
		return p_element.kind == GDScriptDataType::BUILTIN || p_element.kind == GDScriptDataType::NATIVE || (p_variant && p_element.kind == GDScriptDataType::VARIANT);
	};
	String make;
	if (p_type.builtin_type == Variant::ARRAY) {
		const GDScriptDataType element = p_type.get_container_element_type(0);
		if (!plain(element, false)) {
			return String();
		}
		make = vformat("gdnc::typed_example(%s)", element_type(element));
	} else {
		const GDScriptDataType key = p_type.get_container_element_type_or_variant(0);
		const GDScriptDataType value = p_type.get_container_element_type_or_variant(1);
		if (!plain(key, true) || !plain(value, true)) {
			return String();
		}
		make = vformat("gdnc::typed_example(%s, %s)", element_type(key), element_type(value));
	}
	const String key = "typed_example:" + make;
	if (!interned_index.has(key)) {
		const int n = interned.size();
		interned_index[key] = n;
		interned.push_back(vformat("const Variant &typed_example_%d() {\n\tstatic const Variant *value = gdnc::intern_value(%s);\n\treturn *value;\n}\n", n, make));
	}
	return vformat("typed_example_%d()", interned_index[key]);
}

// The check that `p_value` is exactly the typed container `p_type`
// (Array[T] or Dictionary[K, V]), as a C++ boolean expression.
// `p_exact` is the rule of assignments and returns (ASSIGN_TYPED_*,
// RETURN_TYPED_*): key and value types equal. Otherwise GDScriptDataType::
// is_type(), which compares only a dictionary's typed parts.
String ScriptEmitter::typed_container_test(const String &p_value, const GDScriptDataType &p_type, bool p_exact) {
	const String example = typed_example(p_type);
	if (!example.is_empty()) {
		const char *test = p_type.builtin_type == Variant::ARRAY ? "is_typed_array" : p_exact ? "is_exactly_typed_dictionary" : "is_typed_dictionary";
		return vformat("gdnc::%s(gdnc::as_variant(%s), %s)", test, p_value, example);
	}
	if (p_type.builtin_type == Variant::ARRAY) {
		const String element = element_type(p_type.get_container_element_type(0));
		return element.is_empty() ? String() : vformat("gdnc::is_typed_array(gdnc::as_variant(%s), %s)", p_value, element);
	}
	const String key = element_type(p_type.get_container_element_type_or_variant(0));
	const String value = element_type(p_type.get_container_element_type_or_variant(1));
	return key.is_empty() || value.is_empty() ? String() : vformat("gdnc::%s(gdnc::as_variant(%s), %s, %s)", p_exact ? "is_exactly_typed_dictionary" : "is_typed_dictionary", p_value, key, value);
}

// `[a, b]` and `{k: v}`, typed or not (write_construct_array() and friends).
// Whether `p_op` runs with no control flow of its own: what may run
// between a temporary's value and its one use in lazy_default_use().
bool ScriptEmitter::is_straight_line(const IROp &p_op) {
	static const char *const STRAIGHT[] = { "get_named", "get_member", "get_static_variable", "get", "call", "call_self", "call_method_bind",
		"call_method_bind_validated", "call_builtin_type", "call_builtin_type_static", "call_native_static", "call_native_static_validated",
		"call_utility", "call_gdscript_utility", "super_call", "binary_operator", "unary_operator", "assign", "assign_with_conversion",
		"assign_true", "assign_false", "assign_null", "construct", "construct_array", "construct_dictionary", "construct_typed_array",
		"construct_typed_dictionary", "type_test", "cast", "type_adjust" };
	for (const char *name : STRAIGHT) {
		if (p_op.op == StringName(name)) {
			return true;
		}
	}
	return false;
}

// Whether the empty container about to be built in temporary `p_target`
// is only the default of a Dictionary.get() (`d.get(key, {})`), reached
// without leaving straight-line code (only the ops below run before it,
// none reading the temporary), and cleared after it: returns the get's op
// index, or -1. The get then builds the default only if the key is
// missing (gdnc::dictionary_get_or_empty()).
int ScriptEmitter::lazy_default_use(const IRAddress &p_target) const {
	if (p_target.mode != Address::TEMPORARY) {
		return -1;
	}
	const auto reads_target = [&](const IROp &p_op) {
		for (const IRField &field : p_op.fields) {
			if (field.kind == IRField::ADDRESS && field.address.mode == Address::TEMPORARY && field.address.slot == p_target.slot) {
				return true;
			}
			for (const IRAddress &listed : field.list) {
				if (listed.mode == Address::TEMPORARY && listed.slot == p_target.slot) {
					return true;
				}
			}
		}
		return false;
	};
	// After the get: cleared before anything else names it.
	const auto cleared_after = [&](int p_get) {
		for (int i = p_get + 1; i < function->ops.size(); i++) {
			const IROp &op = function->ops[i];
			if (op.op == StringName("clear_temporaries")) {
				if (reads_target(op)) {
					return true;
				}
			} else if (!is_straight_line(op) || reads_target(op)) {
				return false;
			}
		}
		return false;
	};
	for (int i = current_op + 1; i < function->ops.size(); i++) {
		const IROp &op = function->ops[i];
		if (op.op == StringName("call_builtin_type") && reads_target(op)) {
			const IRAddress &base = address(op, "base");
			const IRAddress &target = address(op, "target");
			const Vector<IRAddress> &args = list(op, "args");
			const bool only_default = args.size() == 2 && args[1].mode == Address::TEMPORARY && args[1].slot == p_target.slot && !(args[0].mode == Address::TEMPORARY && args[0].slot == p_target.slot) &&
					!(base.mode == Address::TEMPORARY && base.slot == p_target.slot) && !(target.mode == Address::TEMPORARY && target.slot == p_target.slot);
			const bool dictionary_get = text(op, "method") == "get" && base.type.kind == GDScriptDataType::BUILTIN && base.type.builtin_type == Variant::DICTIONARY && target.mode != Address::NIL;
			return only_default && dictionary_get && cleared_after(i) ? i : -1;
		}
		if (!is_straight_line(op) || reads_target(op)) {
			return -1;
		}
	}
	return -1;
}

bool ScriptEmitter::emit_construct_container(const IROp &p_op, const String &p_op_name) {
	const Vector<IRAddress> &args = list(p_op, "args");
	const bool dictionary = p_op_name.contains("dictionary");
	if (args.is_empty() && (p_op_name == "construct_array" || p_op_name == "construct_dictionary") && is_variant_variable(address(p_op, "target"))) {
		const IRAddress &target = address(p_op, "target");
		const int get_op = lazy_default_use(target);
		if (get_op >= 0) {
			lazy_defaults[target.slot] = LazyDefault{ dictionary ? Variant::DICTIONARY : Variant::ARRAY, get_op };
			return true;
		}
		// `[]` or `{}`: made by the engine inside the target, not built in
		// godot-cpp and copied there.
		line(vformat("gdnc::construct_empty(%s, Variant::%s);", write(target), dictionary ? "DICTIONARY" : "ARRAY"));
		return true;
	}
	if (p_op_name == "construct_dictionary" && is_variant_variable(address(p_op, "target"))) {
		// `{k: v}`: made in the target and filled with Dictionary::set()
		// (one engine call an entry), unless an entry reads the target.
		const String target = write(address(p_op, "target"));
		bool aliased = false;
		for (const IRAddress &arg : args) {
			aliased = aliased || read(arg) == target;
		}
		if (!aliased) {
			line("{");
			depth++;
			line(vformat("gdnc::construct_empty(%s, Variant::DICTIONARY);", target));
			line(vformat("Dictionary *dictionary = gdnc::internal_value<Dictionary>(%s);", target));
			for (int i = 0; i + 1 < args.size(); i += 2) {
				const String key = variant_argument(args[i], i);
				const String value = variant_argument(args[i + 1], i + 1);
				line(vformat("dictionary->set(*%s, *%s);", key, value));
			}
			depth--;
			line("}");
			return true;
		}
	}
	if (p_op_name == "construct_array" && is_variant_variable(address(p_op, "target"))) {
		// `[a, b]`: made in the target, sized once, and filled through
		// set_indexed() (in the engine's memory where it can be), unless
		// an element reads the target itself (`x = [x]`).
		const String target = write(address(p_op, "target"));
		bool aliased = false;
		for (const IRAddress &arg : args) {
			aliased = aliased || read(arg) == target;
		}
		if (!aliased) {
			line("{");
			depth++;
			line(vformat("gdnc::construct_empty(%s, Variant::ARRAY);", target));
			line(vformat("gdnc::internal_value<Array>(%s)->resize(%d);", target, args.size()));
			for (int i = 0; i < args.size(); i++) {
				line(vformat("gdnc::set_indexed(%s, %d, *%s);", target, i, variant_argument(args[i], i)));
			}
			depth--;
			line("}");
			return true;
		}
	}
	const bool typed_array = p_op_name == "construct_typed_array";
	if ((typed_array || p_op_name == "construct_typed_dictionary") && is_variant_variable(address(p_op, "target"))) {
		// One typed container, built as the opcode builds it and then
		// stored (gdnc::construct_typed_array() and _dictionary()).
		const String first = element_type(type_of(p_op, typed_array ? "element" : "key"));
		const String second = typed_array ? String() : element_type(type_of(p_op, "value"));
		if (first.is_empty() || (!typed_array && second.is_empty())) {
			return false;
		}
		line("{");
		depth++;
		Vector<String> elements;
		for (int i = 0; i < args.size(); i++) {
			elements.push_back(variant_argument(args[i], i));
		}
		if (!elements.is_empty()) {
			line(vformat("const Variant *const elements[] = { %s };", String(", ").join(elements)));
		}
		line(vformat("gdnc::%s(%s, %s, %s);", typed_array ? "construct_typed_array" : "construct_typed_dictionary", write(address(p_op, "target")), typed_array ? first : first + ", " + second,
				elements.is_empty() ? String("nullptr, 0") : vformat("elements, %d", typed_array ? args.size() : args.size() / 2)));
		depth--;
		line("}");
		return true;
	}
	line("{");
	depth++;
	line(vformat("%s elements;", dictionary ? "Dictionary" : "Array"));
	for (int i = 0; i < args.size(); i++) {
		if (dictionary && i % 2 == 0) {
			line(vformat("elements[gdnc::as_variant(%s)] = gdnc::as_variant(%s);", read(args[i]), read(args[i + 1])));
		} else if (!dictionary) {
			line(vformat("elements.push_back(gdnc::as_variant(%s));", read(args[i])));
		}
	}
	String value = "elements";
	if (p_op_name == "construct_typed_array") {
		const String element = element_type(type_of(p_op, "element"));
		if (element.is_empty()) {
			return false;
		}
		value = vformat("gdnc::typed_array(elements, %s)", element);
	} else if (p_op_name == "construct_typed_dictionary") {
		const String key = element_type(type_of(p_op, "key"));
		const String value_type = element_type(type_of(p_op, "value"));
		if (key.is_empty() || value_type.is_empty()) {
			return false;
		}
		value = vformat("gdnc::typed_dictionary(elements, %s, %s)", key, value_type);
	}
	line(store(address(p_op, "target"), value));
	depth--;
	line("}");
	return true;
}

// The class of packed array type `p_type` whose elements are plain
// values (numbers, vectors, colours: gdnc::packed_get()), with
// `r_numbers` set for ints and floats; null for any other type.
const char *packed_class(Variant::Type p_type, bool *r_numbers) {
	bool numbers = true;
	const char *packed = nullptr;
	switch (p_type) {
		case Variant::PACKED_BYTE_ARRAY:
			packed = "PackedByteArray";
			break;
		case Variant::PACKED_INT32_ARRAY:
			packed = "PackedInt32Array";
			break;
		case Variant::PACKED_INT64_ARRAY:
			packed = "PackedInt64Array";
			break;
		case Variant::PACKED_FLOAT32_ARRAY:
			packed = "PackedFloat32Array";
			break;
		case Variant::PACKED_FLOAT64_ARRAY:
			packed = "PackedFloat64Array";
			break;
		case Variant::PACKED_VECTOR2_ARRAY:
			packed = "PackedVector2Array";
			numbers = false;
			break;
		case Variant::PACKED_VECTOR3_ARRAY:
			packed = "PackedVector3Array";
			numbers = false;
			break;
		case Variant::PACKED_COLOR_ARRAY:
			packed = "PackedColorArray";
			numbers = false;
			break;
		case Variant::PACKED_VECTOR4_ARRAY:
			packed = "PackedVector4Array";
			numbers = false;
			break;
		default:
			numbers = false;
			break;
	}
	if (r_numbers != nullptr) {
		*r_numbers = numbers;
	}
	return packed;
}

// `source[index]` and `target[index] = source` (write_get()/write_set()).
// write_get()/write_set() with an int index on a typed base held as a
// Variant (Array, packed arrays...), where the interpreter takes
// GET_INDEXED_VALIDATED / SET_INDEXED_VALIDATED: the engine's indexed
// access, without the generic keyed lookup.
bool ScriptEmitter::emit_indexed(const IROp &p_op, bool p_set) {
	const IRAddress &base = address(p_op, p_set ? "target" : "source");
	const IRAddress &index = address(p_op, "index");
	const IRAddress &value = address(p_op, p_set ? "source" : "target");
	if (base.type.kind != GDScriptDataType::BUILTIN || kind_of(base.type) != Kind::VARIANT || index.type.kind != GDScriptDataType::BUILTIN || index.type.builtin_type != Variant::INT) {
		return false;
	}
	const Variant::Type type = base.type.builtin_type;
	// write_set() takes SET_INDEXED_VALIDATED only for a value of exactly
	// the element type (never for an Array, whose element type is nil);
	// otherwise the generic SET_KEYED, whose failures read differently
	// ("Invalid assignment of index ..."): gdnc::keyed_error().
	const Variant::Type element_type = Variant::get_indexed_element_type(type);
	const bool validated_set = element_type != Variant::NIL && value.type.kind == GDScriptDataType::BUILTIN && value.type.builtin_type == element_type;
	const auto set_error = [&](const String &p_base) {
		return validated_set ? vformat("gdnc::indexed_error(%s, %s, true)", p_base, read(index)) : vformat("gdnc::keyed_set_error(%s, gdnc::as_variant(%s), gdnc::as_variant(%s))", p_base, read(index), read(value));
	};
	if (p_set) {
		// An Array takes any value: its indexed setter checks read-only
		// and typed arrays itself, as the keyed path would.
		const Variant::Type element = Variant::get_indexed_element_type(type);
		const bool any_value = type == Variant::ARRAY;
		if (!Variant::get_member_validated_indexed_setter(type) || (!any_value && (element == Variant::NIL || value.type.kind != GDScriptDataType::BUILTIN || value.type.builtin_type != element))) {
			return false;
		}
	} else if (!Variant::get_member_validated_indexed_getter(type)) {
		return false;
	}
	// Packed arrays of ints and floats with a plain value, and of
	// vectors and colours with a value of exactly the element's type:
	// through the array, without a Variant per element
	// (gdnc::packed_get()).
	bool numbers = false;
	const char *packed = packed_class(type, &numbers);
	const Kind value_kind = kind_of(value.type);
	const bool plain = numbers ? (value_kind == Kind::INT || value_kind == Kind::FLOAT) : value_kind == kind_of_builtin(Variant::get_indexed_element_type(type));
	if (packed != nullptr && plain) {
		line("{");
		depth++;
		String base_variant;
		if (p_set) {
			base_variant = variable_receiver(base);
			if (base_variant.is_empty()) {
				line(vformat("Variant receiver = %s;", read(base)));
				base_variant = "receiver";
			}
			line(vformat("if (!gdnc::packed_set<%s>(%s, %s, %s)) {", packed, base_variant, read(index), read(value)));
		} else {
			base_variant = vformat("gdnc::as_variant(%s)", read(base));
			line(vformat("%s element;", cpp_type(value_kind)));
			line(vformat("if (!gdnc::packed_get<%s>(%s, %s, element)) {", packed, base_variant, read(index)));
		}
		depth++;
		// Release: SET_INDEXED_VALIDATED goes on; GET_INDEXED_VALIDATED
		// too, leaving its target as it was.
		line(fail_runtime_or(p_set ? set_error(base_variant) : vformat("gdnc::indexed_error(%s, %s, false)", base_variant, read(index)), ""));
		depth--;
		if (p_set) {
			line("}");
			write_back(base);
		} else {
			line("} else {");
			depth++;
			line(store(value, "element"));
			depth--;
			line("}");
		}
		depth--;
		line("}");
		return true;
	}
	// An Array's element lent to the next op (lends_member()) where it is
	// in place, the temporary emptied first where that runs no code, else
	// (it holds the last reference to an earlier value of the line) the
	// element copied into it, as GDScript reads it.
	if (!p_set && type == Variant::ARRAY && lends_member(value)) {
		const String lent = vformat("lent%d", current_op);
		const String base_variant = vformat("gdnc::as_variant(%s)", read(base));
		// Declared, then set: a loop's `continue` may jump past it.
		line(vformat("const Variant *%s;", lent));
		if (nil_temporaries.has(value.slot)) {
			line(vformat("%s = gdnc::array_element(%s, %s);", lent, base_variant, read(index)));
		} else {
			line(vformat("%s = nullptr;", lent));
			line(vformat("if (gdnc::release_quietly(%s)) {", write(value)));
			line(vformat("\t%s = gdnc::array_element(%s, %s);", lent, base_variant, read(index)));
			line("}");
		}
		line(vformat("if (%s == nullptr) {", lent));
		depth++;
		line(vformat("%s = &gdnc::as_variant(%s);", lent, write(value)));
		line(vformat("if (!gdnc::get_indexed(%s, %s, %s)) {", base_variant, read(index), write(value)));
		depth++;
		line(fail_runtime_or(vformat("gdnc::indexed_error(%s, %s, false)", base_variant, read(index)), ""));
		depth--;
		line("}");
		depth--;
		line("}");
		lent_temporaries[value.slot] = lent;
		lent_op = current_op;
		return true;
	}
	const bool direct = !p_set && is_variant_variable(value); // Read straight into the variable.
	line("{");
	depth++;
	String base_variant = p_set ? variable_receiver(base) : String();
	if (p_set && base_variant.is_empty()) {
		line(vformat("Variant receiver = %s;", read(base)));
		base_variant = "receiver";
	} else if (!p_set) {
		base_variant = vformat("gdnc::as_variant(%s)", read(base));
	}
	if (p_set) {
		line(value_variant("value", value));
		line(vformat("if (!gdnc::set_indexed(%s, %s, value)) {", base_variant, read(index)));
	} else {
		if (!direct) {
			line("gdnc::LocalVariant value;");
		}
		// Into a counted variable, the element's copy skips the inline test.
		line(vformat("if (!gdnc::get_indexed(%s, %s, %s%s)) {", base_variant, read(index), direct ? write(value) : String("value"), direct && is_counted_variable(value) ? ", true" : ""));
	}
	depth++;
	// Release: as above.
	line(fail_runtime_or(p_set ? set_error(base_variant) : vformat("gdnc::indexed_error(%s, %s, false)", base_variant, read(index)), ""));
	depth--;
	if (p_set) {
		line("}");
		write_back(base);
	} else if (!direct) {
		line("} else {");
		depth++;
		line(store(value, read_local_variant("value", kind_of(value.type))));
		depth--;
		line("}");
	} else {
		line("}");
	}
	depth--;
	line("}");
	return true;
}

bool ScriptEmitter::emit_keyed(const IROp &p_op, bool p_set) {
	if (emit_indexed(p_op, p_set)) {
		return true;
	}
	const bool direct = !p_set && is_variant_variable(address(p_op, "target")); // Read straight into the variable.
	line("{");
	depth++;
	String base_variant;
	line(value_variant("key", address(p_op, "index")));
	const String index_variant = "key";
	if (p_set) {
		const IRAddress &base = address(p_op, "target");
		base_variant = variable_receiver(base);
		if (base_variant.is_empty()) {
			line(vformat("Variant receiver = %s;", read(base)));
			base_variant = "receiver";
		}
		line(value_variant("value", address(p_op, "source")));
		line(vformat("if (!gdnc::set_keyed(%s, %s, value)) {", base_variant, index_variant));
	} else {
		base_variant = vformat("gdnc::as_variant(%s)", read(address(p_op, "source")));
		if (!direct) {
			line("gdnc::LocalVariant value;");
		}
		line(vformat("if (!gdnc::get_keyed(%s, %s, %s)) {", base_variant, index_variant, direct ? write(address(p_op, "target")) : String("value")));
	}
	depth++;
	// Release: SET_KEYED goes on; GET_KEYED too, with the engine's
	// failure value (nil).
	line(fail_runtime_or(vformat("gdnc::keyed_error(%s, %s, %s)", base_variant, index_variant, p_set ? "&gdnc::as_variant(value)" : "nullptr"), ""));
	depth--;
	line("}");
	if (p_set) {
		write_back(address(p_op, "target"));
	} else if (!direct) {
		line(store(address(p_op, "target"), read_local_variant("value", kind_of(address(p_op, "target").type))));
	}
	depth--;
	line("}");
	return true;
}

} // namespace gdnc::emitter_internal
