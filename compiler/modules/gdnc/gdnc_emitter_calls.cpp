// ScriptEmitter: calls (engine methods by method bind or pointer call,
// utility functions, compiled functions directly, and calls by name).
// See gdnc_emitter_internal.h.

#include "gdnc_emitter_internal.h"

#include "core/io/file_access.h"

namespace gdnc::emitter_internal {

// A pointer to the value of heap-stored builtin `p_arg` (a String, Array,
// ...), as the engine's pointer calls take it: the value inside a
// variable's or constant's Variant, read in place as the interpreter's
// validated calls read it, or a copy of anything else.
String ScriptEmitter::heap_argument(const IRAddress &p_arg, int p_index) {
	const String type = Variant::get_type_name(p_arg.type.builtin_type);
	if (is_variant_variable(p_arg)) {
		return vformat("gdnc::internal_value<%s>(%s)", type, read(p_arg));
	}
	if (p_arg.mode == Address::CONSTANT) {
		// A constant, in place: the engine's pointer calls take arguments as const.
		return vformat("gdnc::internal_value<%s>(gdnc::as_variant(%s))", type, read(p_arg));
	}
	line(vformat("const %s a%d = %s;", type, p_index, read(p_arg)));
	return vformat("&a%d", p_index);
}

// Whether an engine parameter or result is an Array or Dictionary with
// typed elements, which a pointer call converts (TypedArray's
// constructor makes a new array) where the interpreter's validated call
// passes the value itself.
bool ScriptEmitter::has_typed_elements(const PropertyInfo &p_info) {
	return p_info.hint == PROPERTY_HINT_ARRAY_TYPE || p_info.hint == PROPERTY_HINT_DICTIONARY_TYPE;
}

// Whether an engine parameter or result of type `p_type` is a builtin
// stored on the heap (a String, Array, packed array, ...) that a pointer
// call passes as the value itself (see has_typed_elements()).
bool ScriptEmitter::is_heap_parameter(Variant::Type p_type, const PropertyInfo &p_info) {
	return p_type != Variant::NIL && p_type != Variant::OBJECT && !is_native(kind_of_builtin(p_type)) && !has_typed_elements(p_info);
}

// Whether a heap-stored builtin result of type `p_type` can be stored
// in `p_target` as it is: no target, or a Variant one that is untyped or
// of exactly that type.
bool ScriptEmitter::takes_heap_result(const IRAddress &p_target, Variant::Type p_type) {
	const bool same_type = p_target.type.kind == GDScriptDataType::BUILTIN && p_target.type.builtin_type == p_type && !is_typed_container(p_target.type);
	return p_target.mode == Address::NIL || (kind_of(p_target.type) == Kind::VARIANT && (!p_target.type.has_type() || same_type));
}

// The C++ type in which a ptrcall of property accessor `p_bind` passes
// `p_value` (the setter's argument, or where the getter's result goes),
// or an empty string where it cannot: an int, float, bool or math value
// of the accessor's kind, or a heap-stored builtin (is_heap_parameter())
// of exactly the accessor's type.
String ScriptEmitter::property_storage(const MethodBind *p_bind, bool p_set, const IRAddress &p_value) {
	const int value_argument = p_bind->get_argument_count() - 1; // After an indexed property's index.
	const Variant::Type type = p_set ? p_bind->get_argument_type(value_argument) : p_bind->get_return_info().type;
	const Kind kind = type == Variant::NIL ? Kind::VARIANT : kind_of_builtin(type);
	const Kind value_kind = kind_of(p_value.type);
	if (is_native(kind)) {
		// A set takes a value of the setter's type, an int for a float
		// (converted as the setter's VariantCaster converts it), or an
		// untyped value, which property_argument() checks at run time.
		const bool exact = p_set ? (value_kind == kind || (value_kind == Kind::VARIANT && !p_value.type.has_type()) || (kind == Kind::FLOAT && value_kind == Kind::INT)) : (p_value.mode == Address::NIL || value_kind == Kind::VARIANT || value_kind == kind);
		return exact ? cpp_type(kind) : String();
	}
	if (type == Variant::OBJECT) {
		// The object's pointer: a value of the setter's class (null or not;
		// a freed one takes the lookup, which reports it), or a getter's
		// result stored as gdnc::object_result() makes it.
		const bool exact = p_set ? is_object_argument(p_value, p_bind->get_argument_info(value_argument)) : (p_value.mode == Address::NIL || value_kind == Kind::VARIANT);
		return exact ? String("GDExtensionObjectPtr") : String();
	}
	if (!is_heap_parameter(type, p_set ? p_bind->get_argument_info(value_argument) : p_bind->get_return_info())) {
		return String();
	}
	// Node names and other StringName properties commonly receive Strings.
	if (p_set && type == Variant::STRING_NAME && is_heap_builtin(p_value) && p_value.type.builtin_type == Variant::STRING) {
		return "StringName";
	}
	const bool exact = p_set ? (is_heap_builtin(p_value) && p_value.type.builtin_type == type) : takes_heap_result(p_value, type);
	return exact ? String(Variant::get_type_name(type)) : String();
}

// The kind of the value setter `p_bind` takes (after an indexed
// property's index).
Kind ScriptEmitter::setter_kind(const MethodBind *p_bind) {
	const Variant::Type type = p_bind->get_argument_type(p_bind->get_argument_count() - 1);
	return type == Variant::NIL ? Kind::VARIANT : kind_of_builtin(type);
}

// A pointer to setter argument `p_value`, held as property_storage()
// `p_storage` says. An object's pointer is null until the caller's
// gdnc::object_argument() check sets it.
String ScriptEmitter::property_argument(const IRAddress &p_value, const String &p_storage, Kind p_kind) {
	if (p_storage == "GDExtensionObjectPtr") {
		line("GDExtensionObjectPtr direct = nullptr;");
		return "&direct";
	}
	const Kind value_kind = kind_of(p_value.type);
	if (value_kind == Kind::VARIANT && !p_value.type.has_type() && p_kind != Kind::VARIANT) {
		// An untyped value: direct only where it holds the setter's type
		// (an int too for a float); `property_typed` false takes the
		// lookup by name, which converts or reports it.
		const String value = vformat("gdnc::as_variant(%s)", read(p_value));
		const String test = p_kind == Kind::FLOAT ? vformat("gdnc::is_number(%s)", value) : vformat("gdnc::type_of(%s) == %s", value, type_enum(builtin_type_of(p_kind)));
		const String converted = p_kind == Kind::FLOAT ? vformat("gdnc::number_of(%s)", value) : read_local_variant_expr(value, p_kind);
		line(vformat("const bool property_typed = %s;", test));
		line(vformat("const %s direct = property_typed ? %s : %s;", p_storage, converted, zero_value(p_kind)));
		return "&direct";
	}
	if (p_storage == "StringName" && p_value.type.builtin_type == Variant::STRING) {
		line(vformat("const StringName direct(*gdnc::internal_value<String>(gdnc::as_variant(%s)));", read(p_value)));
		return "&direct";
	}
	if (!is_native(value_kind)) {
		return heap_argument(p_value, 0);
	}
	line(vformat("const %s direct = %s;", p_storage, p_kind == Kind::FLOAT && value_kind == Kind::INT ? vformat("static_cast<double>(%s)", read(p_value)) : read_native(p_value)));
	return "&direct";
}

// Whether argument `p_arg` is an object whose type is the class of
// Object parameter `p_info` or one of its subclasses, as the
// interpreter's exact-type test (_is_exact_type()) has it.
bool ScriptEmitter::is_object_argument(const IRAddress &p_arg, const PropertyInfo &p_info) const {
	const StringName class_name = p_arg.mode == Address::SELF ? StringName(ir.native_base) : engine_class_of(p_arg.type);
	return p_info.type == Variant::OBJECT && class_name != StringName() && (class_name == p_info.class_name || ClassDB::is_parent_class(class_name, p_info.class_name));
}

// Clears the temporary the failed call `p_op` returns to, for a debug build,
// which stops after it: the interpreter's calls store their result before they
// look at the error. `p_called` (C++): whether the call was made, if known.
void ScriptEmitter::clear_failed_result(const IROp &p_op, const String &p_called) {
	const IRAddress &target = address(p_op, "target");
	if (target.mode != Address::TEMPORARY || kind_of(target.type) != Kind::VARIANT || !may_free_object(target.type)) {
		return;
	}
	const String clear = store(target, zero_value(Kind::VARIANT));
	line("#ifdef DEBUG_ENABLED");
	line(p_called.is_empty() ? clear : vformat("if (%s) { %s }", p_called, clear));
	line("#endif");
}

// The engine method call of `p_op` with Variant arguments
// (gdnc::call_method_bind()), its error, and its result.
void ScriptEmitter::emit_variant_method_call(const IROp &p_op, const String &p_class, const String &p_method) {
	line(vformat("static gdnc::MethodBindCache cache = { %s, %s, INT64_C(%d), nullptr };", c_string(p_class), c_string(p_method), (int64_t)p_op.method_hash));
	const Vector<IRAddress> &args = list(p_op, "args");
	const String arguments = argument_array(args);
	declare_storage("Variant", "ret");
	declare_storage("String", "error");
	const IRAddress &base = address(p_op, "base");
	const String receiver = base.mode == Address::SELF ? String("self->owner.object()") : read(base);
	line(vformat("if (!gdnc::call_method_bind(cache, %s, %s, %d, ret, error)) {", receiver, arguments, args.size()));
	depth++;
	clear_failed_result(p_op, base.mode == Address::SELF ? String() : vformat("gdnc::validated_object(gdnc::as_variant(%s)) != nullptr", read(base)));
	// Release: OPCODE_CALL_METHOD_BIND goes on with the call's value; on
	// null it crashes, so that still stops here.
	const String no_object = vformat("if (gdnc::validated_object(gdnc::as_variant(%s)) == nullptr) { %s %s }", read(base), set_empty_result(), leave());
	line(fail_runtime_or("error", (base.mode == Address::SELF ? String() : no_object + " ") + failed_result(address(p_op, "target"), "ret")));
	depth--;
	line("}");
	const IRAddress &target = address(p_op, "target");
	if (target.mode != Address::NIL) {
		line(store_variant(target, "ret"));
	}
}

bool ScriptEmitter::emit_method_bind(const IROp &p_op) {
	const String method = text(p_op, "method");
	const String class_name = method.get_slicec('.', 0);
	const String method_name = method.get_slicec('.', 1);
	const IRAddress &target = address(p_op, "target");
	const Vector<IRAddress> &args = list(p_op, "args");

	line("{");
	depth++;
	if (class_name == "GDScript" && method_name == "new") {
		// A GDScript-typed value may be a compiled script (a GDNCScript,
		// which has no GDScript method binds) or a GDScript made at run
		// time from source, which runs interpreted; script_new() takes
		// either. GDScript's other methods are only for the latter.
		const String arguments = argument_array(args);
		const IRAddress &base = address(p_op, "base");
		String compiled;
		if (base.mode == Address::CONSTANT) {
			// A constant lives as long as the code, so neither it nor its
			// compiled script, found once here, need a reference per call.
			line(vformat("const Variant &script = %s;", read(base)));
			line("static GDNCScript *const compiled = gdnc::compiled_script(script);");
			compiled = "compiled, ";
		} else {
			line(vformat("const Variant script = %s;", read(base)));
		}
		declare_storage("Variant", "ret");
		declare_storage("String", "error");
		line(vformat("if (!gdnc::script_new(script, %s%s, %d, ret, error)) {", compiled, arguments, args.size()));
	} else {
		// Validated or not: the unvalidated call is the one whose
		// arguments need a conversion, which emit_method_ptrcall() turns
		// down.
		const auto variant_call = [&]() { emit_variant_method_call(p_op, class_name, method_name); };
		if (!emit_method_ptrcall(p_op, class_name, method_name, variant_call)) {
			variant_call();
		}
		depth--;
		line("}");
		return true;
	}
	depth++;
	clear_failed_result(p_op);
	// Release: OPCODE_CALL goes on with the call's value.
	line(fail_runtime_or("error", failed_result(target, "ret")));
	depth--;
	line("}");
	if (target.mode != Address::NIL) {
		line(store_variant(target, "ret"));
	}
	depth--;
	line("}");
	return true;
}

// Static engine methods (write_call_native_static[_validated]()). The
// unvalidated form records no hash, so it is looked up here, in the engine
// the code is compiled against.
bool ScriptEmitter::emit_call_native_static(const IROp &p_op) {
	const String method = text(p_op, "method");
	const StringName class_name = method.get_slicec('.', 0);
	const StringName method_name = method.get_slicec('.', 1);
	uint32_t hash = p_op.method_hash;
	if (hash == 0) {
		const MethodBind *bind = ClassDB::get_method(class_name, method_name);
		if (bind == nullptr) {
			return fail(p_op.line, vformat("call to static method %s", method));
		}
		hash = bind->get_hash();
	}
	const Vector<IRAddress> &args = list(p_op, "args");
	line("{");
	depth++;
	line(vformat("static gdnc::MethodBindCache cache = { %s, %s, INT64_C(%d), nullptr };", c_string(class_name), c_string(method_name), (int64_t)hash));
	const String arguments = argument_array(args);
	declare_storage("Variant", "ret");
	declare_storage("String", "error");
	line(vformat("if (!gdnc::call_static_method_bind(cache, %s, %d, ret, error)) {", arguments, args.size()));
	depth++;
	clear_failed_result(p_op);
	line(fail_runtime("error"));
	depth--;
	line("}");
	if (address(p_op, "target").mode != Address::NIL) {
		line(store_variant(address(p_op, "target"), "ret"));
	}
	depth--;
	line("}");
	return true;
}

// `Type.method(args)` on a builtin type (write_call_builtin_type_static()).
// With every argument of exactly its parameter's type (or any value for a
// Variant parameter), the engine's method through its pointer, with no
// base, as the interpreter's write_call_builtin_type() makes the call
// validated (CALL_BUILTIN_TYPE_VALIDATED); otherwise by name, as its
// OPCODE_CALL_BUILTIN_STATIC. An untyped argument passes where it holds the
// parameter's type (any number for a float, converted as the call by name
// converts it), tested at the call, as emit_value_method() does; anything
// else makes the call by name.
bool ScriptEmitter::emit_call_builtin_type_static(const IROp &p_op) {
	const Vector<IRAddress> &args = list(p_op, "args");
	const IRAddress &target = address(p_op, "target");
	const Variant::Type type = Variant::get_type_by_name(text(p_op, "type"));
	const StringName name = text(p_op, "method");
	bool validated = Variant::has_builtin_method(type, name) && Variant::is_builtin_method_static(type, name) && !Variant::is_builtin_method_vararg(type, name);
	const int count = validated ? Variant::get_builtin_method_argument_count(type, name) : 0;
	const Vector<Variant> defaults = validated ? Variant::get_builtin_method_default_arguments(type, name) : Vector<Variant>();
	validated = validated && can_pass_defaults(args.size(), count, defaults, [&](int i) { return Variant::get_builtin_method_argument_type(type, name, i); });
	const auto untyped = [&](int i) { return kind_of(args[i].type) == Kind::VARIANT && !args[i].type.has_type(); };
	Vector<String> guards;
	for (int i = 0; validated && i < args.size(); i++) {
		const Variant::Type parameter = Variant::get_builtin_method_argument_type(type, name, i);
		const Kind kind = kind_of(args[i].type);
		if (parameter != Variant::NIL && parameter != Variant::OBJECT && untyped(i)) {
			const String value = vformat("gdnc::as_variant(%s)", read(args[i]));
			guards.push_back(parameter == Variant::FLOAT ? vformat("gdnc::is_number(%s)", value) : vformat("gdnc::type_of(%s) == %s", value, type_enum(parameter)));
			continue;
		}
		validated = parameter == Variant::NIL || (parameter != Variant::OBJECT && (is_native(kind) ? builtin_type_of(kind) == parameter : is_heap_builtin(args[i]) && args[i].type.builtin_type == parameter));
	}
	const bool returns = validated && Variant::has_builtin_method_return_value(type, name);
	const Variant::Type return_type = returns ? Variant::get_builtin_method_return_type(type, name) : Variant::NIL;
	validated = validated && (returns ? return_type != Variant::OBJECT && return_type != Variant::NIL : target.mode == Address::NIL);
	if (validated) {
		if (!guards.is_empty()) {
			line(vformat("if (%s) {", String(" && ").join(guards)));
			depth++;
		}
		line("{");
		depth++;
		line(vformat("static const GDExtensionPtrBuiltInMethod method = gdnc::ptr_builtin_method(%s, %s, INT64_C(%d));", type_enum(type), cached_name(name), (int64_t)Variant::get_builtin_method_hash(type, name)));
		Vector<String> pointers;
		for (int i = 0; i < args.size(); i++) {
			const Kind kind = kind_of(args[i].type);
			const Variant::Type parameter = Variant::get_builtin_method_argument_type(type, name, i);
			if (parameter != Variant::NIL && untyped(i)) {
				// Guarded above: a number for a float, the parameter's type otherwise.
				const String value = vformat("gdnc::as_variant(%s)", read(args[i]));
				const Kind to = kind_of_builtin(parameter);
				if (to == Kind::FLOAT) {
					line(vformat("const double a%d = gdnc::number_of(%s);", i, value));
					pointers.push_back(vformat("&a%d", i));
				} else if (is_native(to)) {
					line(vformat("const %s a%d = %s;", cpp_type(to), i, read_local_variant_expr(value, to)));
					pointers.push_back(vformat("&a%d", i));
				} else {
					pointers.push_back(vformat("gdnc::internal_value<%s>(%s)", Variant::get_type_name(parameter), value));
				}
			} else if (parameter == Variant::NIL) {
				pointers.push_back(variant_argument(args[i], i)); // A Variant parameter takes a Variant.
			} else if (is_native(kind)) {
				pointers.push_back("&" + native_lvalue(args[i], kind, vformat("a%d", i)));
			} else {
				pointers.push_back(heap_argument(args[i], i));
			}
		}
		for (int i = args.size(); i < count; i++) {
			pointers.push_back(default_argument(Variant::get_builtin_method_argument_type(type, name, i), defaults[i - (count - defaults.size())], i));
		}
		String arguments = "nullptr";
		if (!pointers.is_empty()) {
			line(vformat("const GDExtensionConstTypePtr args[] = { %s };", String(", ").join(pointers)));
			arguments = "args";
		}
		const Kind return_kind = returns ? kind_of_builtin(return_type) : Kind::VARIANT;
		String moved;
		if (returns) {
			// A result with heap storage is a value of that type, which the method assigns (declare_heap_result()).
			const String storage = is_native(return_kind) ? cpp_type(return_kind) : String(Variant::get_type_name(return_type));
			moved = is_native(return_kind) ? String() : declare_heap_result(storage, "ret");
			if (moved.is_empty()) {
				line(vformat("%s ret = %s;", storage, is_native(return_kind) ? zero_value(return_kind) : storage + "()"));
			}
		}
		line(vformat("method(nullptr, %s, %s, %d);", arguments, returns ? "&ret" : "nullptr", count));
		if (returns && target.mode != Address::NIL) {
			line(store(target, is_native(return_kind) ? through_variant("ret", return_kind, kind_of(target.type)) : moved.is_empty() ? String("std::move(ret)") : moved));
		}
		depth--;
		line("}");
		if (guards.is_empty()) {
			return true;
		}
		depth--;
		line("} else {");
		depth++;
	}
	line("{");
	depth++;
	const String arguments = argument_array(args);
	declare_storage("Variant", "ret");
	declare_storage("String", "error");
	line(vformat("if (!gdnc::call_builtin_static(%s, %s, %s, %d, ret, error)) {", type_enum(Variant::get_type_by_name(text(p_op, "type"))), cached_name(text(p_op, "method")), arguments, args.size()));
	depth++;
	// Release: OPCODE_CALL_BUILTIN_STATIC goes on with the call's value.
	line(fail_runtime_or("error", failed_result(address(p_op, "target"), "ret")));
	depth--;
	line("}");
	if (address(p_op, "target").mode != Address::NIL) {
		line(store_variant(address(p_op, "target"), "ret"));
	}
	depth--;
	line("}");
	if (validated) {
		depth--;
		line("}"); // The guards' else.
	}
	return true;
}

// Typed ints and floats pass every check of the functions taking Variants
// (variant_utility_checks(), watched: utility_check_*) but lerp()'s, which
// wants its first two of one type; and any typed parameter's.
static bool numbers_pass_check(const Vector<IRAddress> &p_args, const String &p_name) {
	const bool vararg = Variant::is_utility_function_vararg(p_name);
	if (!vararg && p_args.size() != Variant::get_utility_function_argument_count(p_name)) {
		return false;
	}
	for (int i = 0; i < p_args.size(); i++) {
		const GDScriptDataType &type = p_args[i].type;
		if (type.kind != GDScriptDataType::BUILTIN || (type.builtin_type != Variant::INT && type.builtin_type != Variant::FLOAT)) {
			return false;
		}
		if (!vararg) {
			const Variant::Type parameter = Variant::get_utility_function_argument_type(p_name, i);
			if (parameter != Variant::NIL && !Variant::can_convert_strict(type.builtin_type, parameter)) {
				return false;
			}
		}
	}
	return p_name != "lerp" || p_args[0].type.builtin_type == p_args[1].type.builtin_type;
}

// The interpreter's argument checks, in debug builds, for an engine
// utility call it does not validate at compile time (write_call_utility()
// in gdscript_byte_codegen.cpp: a variadic function, or arguments not all
// of the declared builtin types); gdnc::utility_argument_error() has the
// checks. Calls through GDExtension report no errors of their own.
void ScriptEmitter::emit_utility_argument_check(const IROp &p_op, const String &p_name) {
	const Vector<IRAddress> &args = list(p_op, "args");
	// As write_call_utility() decides (watched: codegen_write_call_utility):
	// a wrong argument count, which the analyser refuses first, counts as
	// validated there.
	const bool vararg = Variant::is_utility_function_vararg(p_name);
	bool validated = !vararg;
	if (!vararg && args.size() == Variant::get_utility_function_argument_count(p_name)) {
		for (int i = 0; validated && i < args.size(); i++) {
			const Variant::Type type = Variant::get_utility_function_argument_type(p_name, i);
			validated = args[i].type.kind == GDScriptDataType::BUILTIN && args[i].type.builtin_type == type && type != Variant::NIL;
		}
	}
	// A variadic function takes any arguments; of those, only max() and
	// min() have checks of their own (variant_utility_checks() in
	// bridge/src/gdnc_runtime_calls.cpp).
	const bool checked = !vararg || p_name == "max" || p_name == "min";
	if (p_name == "str" && args.is_empty()) {
		// The one count the analyser lets through that the function refuses.
		line("#ifdef DEBUG_ENABLED");
		line(fail_runtime("gdnc::utility_argument_error(\"str\", nullptr, 0, nullptr)"));
		line("#endif");
		return;
	}
	if (validated || args.is_empty() || !checked || numbers_pass_check(args, p_name)) {
		return;
	}
	line("#ifdef DEBUG_ENABLED");
	line("{");
	depth++;
	const String arguments = argument_array(args);
	// Ints and floats pass, as in numbers_pass_check(): tested first, as the
	// check itself makes engine calls.
	bool numbers_pass = p_name != "lerp" && (vararg || args.size() == Variant::get_utility_function_argument_count(p_name));
	for (int i = 0; !vararg && numbers_pass && i < args.size(); i++) {
		const Variant::Type type = Variant::get_utility_function_argument_type(p_name, i);
		numbers_pass = type == Variant::NIL || (Variant::can_convert_strict(Variant::INT, type) && Variant::can_convert_strict(Variant::FLOAT, type));
	}
	if (numbers_pass) {
		line(vformat("if (!gdnc::all_numbers(%s, %d)) {", arguments, args.size()));
		depth++;
	}
	String types = "nullptr";
	if (!vararg) {
		Vector<String> names;
		for (int i = 0; i < args.size(); i++) {
			names.push_back(type_enum(Variant::get_utility_function_argument_type(p_name, i)));
		}
		line(vformat("static const Variant::Type types[] = { %s };", String(", ").join(names)));
		types = "types";
	}
	line(vformat("const String error = gdnc::utility_argument_error(%s, %s, %d, %s);", c_string(p_name), arguments, args.size(), types));
	line("if (!error.is_empty()) {");
	depth++;
	line(fail_runtime("error"));
	depth--;
	line("}");
	if (numbers_pass) {
		depth--;
		line("}");
	}
	depth--;
	line("}");
	line("#endif");
}

// absi(), floori(), lerpf() and the other utility functions of a few
// operations, with arguments of exactly their types: computed inline
// (gdnc::utility in bridge/src/gdnc_runtime_builtins.h mirrors the engine's code).
// With `p_untyped`, after the debug build's argument check, untyped
// arguments too: converted to an int or float parameter by to_int() or
// to_float(), the conversion godot-cpp's call made (Variant's operator
// int64_t or double), without the engine's call.
bool ScriptEmitter::emit_inline_utility(const IROp &p_op, const String &p_name, bool p_untyped) {
	static const char *const INLINE[] = { "absi", "absf", "signi", "signf", "maxi", "maxf", "mini", "minf", "clampi", "clampf",
		"floori", "ceili", "roundi", "floorf", "ceilf", "roundf", "posmod", "fposmod", "wrapi", "lerpf", "inverse_lerp", "remap", "move_toward",
		"sqrt", "deg_to_rad", "rad_to_deg", "is_zero_approx", "is_equal_approx", "smoothstep", "wrapf", "snappedf" };
	bool listed = false;
	for (const char *name : INLINE) {
		listed = listed || p_name == name;
	}
	const IRAddress &target = address(p_op, "target");
	if (!listed || target.mode == Address::NIL) {
		return false;
	}
	const StringName name = p_name;
	const Vector<IRAddress> &args = list(p_op, "args");
	if (args.size() != Variant::get_utility_function_argument_count(name)) {
		return false;
	}
	Vector<String> values;
	for (int i = 0; i < args.size(); i++) {
		const Kind parameter = kind_of_builtin(Variant::get_utility_function_argument_type(name, i));
		const Kind argument = kind_of(args[i].type);
		if (rounds_to_int(name) && (argument == Kind::INT || (p_untyped && argument == Kind::VARIANT))) {
			values.push_back(vformat(argument == Kind::INT ? "int64_t(%s)" : "gdnc::as_variant(%s)", read(args[i])));
			continue;
		}
		if (argument == Kind::INT && parameter == Kind::FLOAT) {
			// The call with Variants converts it so (VariantCaster<double>).
			values.push_back(vformat("double(%s)", read(args[i])));
			continue;
		}
		if (p_untyped && argument == Kind::VARIANT && (parameter == Kind::INT || parameter == Kind::FLOAT)) {
			values.push_back(vformat("gdnc::%s(gdnc::as_variant(%s))", parameter == Kind::INT ? "to_int" : "to_float", read(args[i])));
			continue;
		}
		if (argument != parameter) {
			return false;
		}
		values.push_back(read(args[i]));
	}
	const Kind kind = kind_of_builtin(Variant::get_utility_function_return_type(name));
	line(store(target, through_variant(vformat("gdnc::utility::%s(%s)", p_name, String(", ").join(values)), kind, kind_of(target.type))));
	return true;
}

// max(), min() and clamp() of ints only or of floats only, and lerp() of
// two ints or two floats, which the engine computes with Variants, here
// natively as it computes them (watched: utility_max, utility_min,
// utility_clamp, utility_check_lerp): max() and min() keep the first of
// equal values (and a NaN met first), clamp() tests its low bound first,
// and lerp() of either is lerpf() of them, a float. Such arguments pass
// every check of these functions (numbers_pass_check()).
bool ScriptEmitter::emit_number_utility(const IROp &p_op, const String &p_name) {
	const IRAddress &target = address(p_op, "target");
	const Vector<IRAddress> &args = list(p_op, "args");
	const bool lerp = p_name == "lerp" && args.size() == 3;
	if (target.mode == Address::NIL || !(lerp || ((p_name == "max" || p_name == "min") && args.size() >= 2) || (p_name == "clamp" && args.size() == 3))) {
		return false;
	}
	const Kind kind = kind_of(args[0].type);
	for (int i = 0; i < args.size(); i++) {
		const Kind argument = kind_of(args[i].type);
		if ((argument != Kind::INT && argument != Kind::FLOAT) || (argument != kind && !(lerp && i == 2))) {
			return false;
		}
	}
	if (lerp) {
		line(store(target, through_variant(vformat("gdnc::utility::lerpf(double(%s), double(%s), double(%s))", read(args[0]), read(args[1]), read(args[2])), Kind::FLOAT, kind_of(target.type))));
		return true;
	}
	line("{");
	depth++;
	for (int i = 0; i < args.size(); i++) {
		line(vformat("const %s a%d = %s;", cpp_type(kind), i, read(args[i])));
	}
	line(vformat("%s value = a0;", cpp_type(kind)));
	if (p_name == "clamp") {
		// OP_LESS against the low bound, then OP_GREATER against the high one.
		line("if (value < a1) {");
		line("\tvalue = a1;");
		line("}");
		line("if (a2 < value) {");
		line("\tvalue = a2;");
		line("}");
	} else {
		// max(): OP_LESS (`value < arg`); min(): OP_GREATER (`arg < value`).
		for (int i = 1; i < args.size(); i++) {
			line(vformat(p_name == "max" ? "if (value < a%d) {" : "if (a%d < value) {", i));
			line(vformat("\tvalue = a%d;", i));
			line("}");
		}
	}
	line(store(target, through_variant("value", kind, kind_of(target.type))));
	depth--;
	line("}");
	return true;
}

// A utility function with Variant parameters (max, clamp, lerp, print...),
// called through its pointer with the arguments as they are
// (gdnc::call_utility()), its result written into a local: godot-cpp's
// wrappers make every argument and the result a godot-cpp Variant, an
// engine call to build and one to destroy each. The pointer call takes an
// int, float or bool parameter as that value itself, given here from an
// argument held natively (an int converted for a float parameter, as the
// interpreter converts it); a function with another parameter type, an
// argument of another kind for such a parameter, or a return type other
// than Variant, int, float or bool keeps godot-cpp's wrapper.
bool ScriptEmitter::emit_variant_utility(const IROp &p_op, const StringName &p_name) {
	const Vector<IRAddress> &args = list(p_op, "args");
	const bool vararg = Variant::is_utility_function_vararg(p_name);
	bool any_variant = vararg;
	for (int i = 0; i < args.size() && !vararg; i++) {
		const Variant::Type type = Variant::get_utility_function_argument_type(p_name, i);
		const Kind kind = kind_of(args[i].type);
		if (type == Variant::NIL) {
			any_variant = true;
		} else if (!((type == Variant::INT || type == Variant::FLOAT || type == Variant::BOOL) && (kind == kind_of_builtin(type) || (type == Variant::FLOAT && kind == Kind::INT)))) {
			return false;
		}
	}
	// The pointer call writes a value of the return type itself (a String
	// for str()), so only these have storage here.
	const Variant::Type return_type = Variant::has_utility_function_return_value(p_name) ? Variant::get_utility_function_return_type(p_name) : Variant::NIL;
	if (!any_variant || (return_type != Variant::NIL && return_type != Variant::INT && return_type != Variant::FLOAT && return_type != Variant::BOOL)) {
		return false;
	}
	const Kind return_kind = return_type == Variant::NIL ? Kind::VARIANT : kind_of_builtin(return_type);
	const IRAddress &target = address(p_op, "target");
	line("{");
	depth++;
	line(vformat("static gdnc::UtilityCache cache = { %s, INT64_C(%d), nullptr };", c_string(p_name), (int64_t)Variant::get_utility_function_hash(p_name)));
	Vector<String> pointers;
	for (int i = 0; i < args.size(); i++) {
		const Variant::Type type = vararg ? Variant::NIL : Variant::get_utility_function_argument_type(p_name, i);
		if (type == Variant::NIL) {
			pointers.push_back(variant_argument(args[i], i));
		} else {
			const Kind kind = kind_of_builtin(type);
			line(vformat("const %s a%d = %s(%s);", cpp_type(kind), i, cpp_type(kind), read(args[i])));
			pointers.push_back(vformat("&a%d", i));
		}
	}
	String arguments = "nullptr";
	if (!pointers.is_empty()) {
		line(vformat("const void *args[] = { %s };", String(", ").join(pointers)));
		arguments = "args";
	}
	if (!Variant::has_utility_function_return_value(p_name) && target.mode == Address::NIL) {
		// The pointer call of a function returning nothing writes no result.
		line(vformat("gdnc::call_utility(cache, %s, %d, nullptr);", arguments, args.size()));
	} else if (return_kind == Kind::VARIANT) {
		declare_storage("Variant", "ret");
		// max(), min(), clamp(), abs() and sign() of ints and floats, computed
		// inline as the engine computes them (gdnc::utility::max_numbers()).
		String numbers;
		if (p_name == StringName("max") || p_name == StringName("min")) {
			numbers = vformat("gdnc::utility::max_numbers(%s, %d, %s, ret)", arguments, args.size(), p_name == StringName("min") ? "true" : "false");
		} else if (p_name == StringName("clamp") && args.size() == 3) {
			numbers = vformat("gdnc::utility::clamp_numbers(%s, ret)", arguments);
		} else if ((p_name == StringName("abs") || p_name == StringName("sign")) && args.size() == 1) {
			numbers = vformat("gdnc::utility::%s_number(%s, ret)", p_name, arguments);
		}
		if (!numbers.is_empty()) {
			line(vformat("if (!%s) {", numbers));
			depth++;
		}
		line(vformat("gdnc::call_utility(cache, %s, %d, &ret);", arguments, args.size()));
		if (!numbers.is_empty()) {
			depth--;
			line("}");
		}
		if (target.mode != Address::NIL) {
			// A function returning nothing leaves `ret` nil, its value.
			line(store_variant(target, "ret"));
		}
	} else {
		line(vformat("%s ret = %s();", cpp_type(return_kind), cpp_type(return_kind)));
		line(vformat("gdnc::call_utility(cache, %s, %d, &ret);", arguments, args.size()));
		if (target.mode != Address::NIL) {
			line(store(target, through_variant("ret", return_kind, kind_of(target.type))));
		}
	}
	depth--;
	line("}");
	return true;
}

// Fuse str(integer).length() only when no other use can observe the
// String. Retire its previous value at the producer as usual. Require
// one source line and an argument that needs no additional evaluation.
bool ScriptEmitter::emit_decimal_length(int p_start) {
	const Vector<IROp> &ops = function->ops;
	if (coroutine || p_start < 0 || p_start + 1 >= ops.size()) {
		return false;
	}
	const IROp &str = ops[p_start];
	const IROp &length = ops[p_start + 1];
	if (str.op != StringName("call_utility") || length.op != StringName("call_builtin_type") || str.line != length.line ||
			text(str, "function") != "str" || text(length, "method") != "length" ||
			list(str, "args").size() != 1 || !list(length, "args").is_empty()) {
		return false;
	}
	const IRAddress &arg = list(str, "args")[0];
	const IRAddress &temp = address(str, "target");
	const IRAddress &base = address(length, "base");
	const IRAddress &result = address(length, "target");
	HashMap<int, bool> known;
	if (temp.mode != Address::TEMPORARY || base.mode != temp.mode || base.slot != temp.slot ||
			base.type.builtin_type != Variant::STRING || kind_of(arg.type) != Kind::INT || arg.fold.is_valid() ||
			(arg.mode != Address::TEMPORARY && arg.mode != Address::CONSTANT && arg.mode != Address::FUNCTION_PARAMETER && arg.mode != Address::LOCAL_VARIABLE) ||
			result.mode != Address::TEMPORARY || kind_of(result.type) != Kind::INT || !dead_from(temp.slot, p_start + 2, known)) {
		return false;
	}
	line(current_op == p_start ? vformat("gdnc::clear(%s);", write(temp)) : store(result, vformat("gdnc::utility::decimal_length(%s)", read(arg))));
	return true;
}

// An engine utility function (print, floor, lerp...) through godot-cpp.
bool ScriptEmitter::emit_call_utility(const IROp &p_op) {
	const String name = text(p_op, "function");
	for (int i = 0; i < name.length(); i++) {
		const char32_t c = name[i];
		if (!((c >= 'a' && c <= 'z') || c == '_' || (i > 0 && c >= '0' && c <= '9'))) {
			return fail(p_op.line, vformat("utility function '%s'", name));
		}
	}
	// godot-cpp has no is_instance_valid() wrapper (binding_generator.py
	// leaves it out); the bridge has its own.
	if (name == "is_instance_valid" && list(p_op, "args").size() == 1) {
		line(store(address(p_op, "target"), vformat("gdnc::is_instance_valid(gdnc::as_variant(%s))", read(list(p_op, "args")[0]))));
		return true;
	}
	// typeof() reads the type in place (a value held natively has its kind's type).
	if (name == "typeof" && list(p_op, "args").size() == 1) {
		const IRAddress &arg = list(p_op, "args")[0];
		const Kind kind = kind_of(arg.type);
		const String type = is_native(kind) ? vformat("INT64_C(%d)", builtin_type_of(kind)) : vformat("static_cast<int64_t>(gdnc::type_of(gdnc::as_variant(%s)))", read(arg));
		const IRAddress &target = address(p_op, "target");
		if (target.mode != Address::NIL) {
			line(store(target, through_variant(type, Kind::INT, kind_of(target.type))));
			if (is_native(kind) && target.mode == Address::TEMPORARY && kind_of(target.type) == Kind::VARIANT) {
				known_temporaries[target.slot] = builtin_type_of(kind);
			}
		}
		return true;
	}
	if (emit_inline_utility(p_op, name) || emit_number_utility(p_op, name)) {
		return true;
	}
	emit_utility_argument_check(p_op, name);
	if (emit_inline_utility(p_op, name, true) || emit_variant_utility(p_op, name)) {
		return true;
	}
	Vector<String> args;
	const bool vararg = Variant::is_utility_function_vararg(name);
	for (const IRAddress &arg : list(p_op, "args")) {
		// A value held natively that is not the parameter's type (an
		// inferred local's: the analyser checks only typed code) converts
		// as the engine's VariantCaster does, through a Variant, after
		// the debug build's check (emit_utility_argument_check()).
		const int i = args.size();
		const Variant::Type type = vararg || i >= Variant::get_utility_function_argument_count(name) ? Variant::NIL : Variant::get_utility_function_argument_type(name, i);
		const Kind kind = kind_of(arg.type);
		const bool foreign = type != Variant::NIL && is_native(kind) && kind != kind_of_builtin(type) && !(is_scalar(kind) && is_scalar(kind_of_builtin(type)));
		args.push_back(foreign ? vformat("gdnc::as_variant(%s)", read(arg)) : read(arg));
	}
	// str() joins its arguments' operator String() in the runtime (gdnc::utility::str()).
	const String call = name == "str" ? vformat("gdnc::utility::str(%s)", String(", ").join(args)) : vformat("UtilityFunctions::%s(%s)", godot_cpp_identifier(name), String(", ").join(args));
	const IRAddress &target = address(p_op, "target");
	if (Variant::has_utility_function_return_value(name) || target.mode == Address::NIL) {
		line(store(target, call));
	} else {
		// A void function's value (`return print(x)`) is null.
		line(call + ";");
		line(store(target, "Variant()"));
	}
	return true;
}

// GDScript's own utility functions (GDScriptUtilityFunctions), which
// extensions cannot call; bridge/src/gdnc_utility.cpp ports them.
bool ScriptEmitter::emit_call_gdscript_utility(const IROp &p_op) {
	// Every GDScript utility function of the pinned Godot is in one of these
	// lists; tools/conformance.py --self-test checks that against
	// gdscript_utility_functions.cpp, so an upgrade that adds one fails
	// there until it is ported (docs/UPGRADING.md).
	static const char *const SUPPORTED[] = { "convert", "type_exists", "char", "ord", "range", "load", "inst_to_dict", "dict_to_inst", "Color8", "len", "is_instance_of", "print_debug", "print_stack", "get_stack" };
	const String name = text(p_op, "function");
	const Vector<IRAddress> &args = list(p_op, "args");
	bool supported = false;
	for (const char *function : SUPPORTED) {
		supported = supported || name == function;
	}
	if (!supported) {
		return fail(p_op.line, vformat("GDScript utility function '%s'", name));
	}
	// load() of a script the build does not contain, named by a constant.
	// (A path built at runtime is refused by the loader, by name.) A path
	// with no file, such as a script the export leaves out, fails as it does
	// interpreted (GDNCLoader::_recognize_path()).
	if (name == "load" && args.size() == 1 && args[0].mode == Address::CONSTANT && args[0].fold.is_null() && args[0].constant.get_type() == Variant::STRING) {
		const String path = args[0].constant;
		const String absolute = path.begins_with("res://") ? path : ir.script_path.get_base_dir().path_join(path).simplify_path();
		const String extension = absolute.get_extension().to_lower();
		if ((extension == "gd" || extension == "gdc") && !project.index_of_path.has(absolute) && FileAccess::exists(absolute)) {
			return reject(p_op.line, vformat("loading script '%s', which is not part of the build", path), "Add it to the project's scripts (it is not among those GDNC compiled), or remove the load.");
		}
		line("{");
		depth++;
		declare_storage("Variant", "ret");
		line(vformat("gdnc::load_file(gdnc::as_variant(%s), ret);", read(args[0])));
		line(store_variant(address(p_op, "target"), "ret"));
		depth--;
		line("}");
		return true;
	}
	line("{");
	depth++;
	// is_instance_of(value, Script) with a script of the project:
	// answered natively, as `is` is (gdnc::script_instance_of()); the
	// full call through GDExtension crosses into the engine several
	// times, and made it slower than interpreted.
	const int instance_of = name == "is_instance_of" && args.size() == 2 ? script_index(args[1]) : -1;
	if (instance_of >= 0) {
		if (instance_of != index && !extra_includes.has(instance_of)) {
			extra_includes.push_back(instance_of);
		}
		line("bool result = false;");
		line(vformat("if (gdnc::script_instance_of(gdnc::as_variant(%s), &gdnc_script_%d::class_info, result)) {", read(args[0]), project.ids[instance_of]));
		depth++;
		line(store(address(p_op, "target"), through_variant("result", Kind::BOOL, kind_of(address(p_op, "target").type))));
		depth--;
		line("} else {");
		depth++;
	}
	// len(x): the size read natively (gdnc::length_of()); only a value
	// without one takes the call below, which reports it.
	const bool length = name == "len" && args.size() == 1;
	if (length) {
		line("int64_t length;");
		line(vformat("if (gdnc::length_of(gdnc::as_variant(%s), length)) {", read(args[0])));
		depth++;
		line(store(address(p_op, "target"), through_variant("length", Kind::INT, kind_of(address(p_op, "target").type))));
		depth--;
		line("} else {");
		depth++;
	}
	const String arguments = argument_array(args);
	declare_storage("Variant", "ret");
	declare_storage("String", "error");
	// By its value (gdnc::GDScriptUtility: each name upper-cased), not its name.
	line(vformat("if (!gdnc::gdscript_utility(gdnc::GDScriptUtility::%s, %s, %d, ret, error)) {", name.to_upper(), arguments, args.size()));
	depth++;
	line(fail_runtime("error"));
	depth--;
	line("}");
	line(store_variant(address(p_op, "target"), "ret"));
	if (instance_of >= 0 || length) {
		depth--;
		line("}");
	}
	depth--;
	line("}");
	return true;
}

// The Variant variable holding `p_base`, or an empty string when there is
// none (self, a constant, a native-typed value), and a copy must be used.
// Objects have reference semantics, so a copy reaches the same object.
String ScriptEmitter::variable_receiver(const IRAddress &p_base) {
	return is_variable(p_base) && !is_native(kind_of(p_base.type)) ? read(p_base) : String();
}

// The interpreter's check, in debug builds, that a dynamic call whose value
// is used did not call a method returning void (OPCODE_CALL_RETURN): a
// C++ condition on `ret`, as OPCODE_CALL_RETURN's debug check: a nil result
// of a method that returns void. Which builtin types have one is known
// here, as Variant's methods are the same in every build; an object's
// class is asked at run time (gdnc::is_void_method()), as the engine's
// ClassDB there may have classes the compiler's lacks (a GDExtension with
// no library for the build machine). Emits the capture of the base's
// type, which the call may change (free()).
String ScriptEmitter::void_return_check(const String &p_receiver, const StringName &p_method) {
	Vector<String> builtin_types;
	for (int i = 0; i < Variant::VARIANT_MAX; i++) {
		const Variant::Type type = Variant::Type(i);
		if (type != Variant::OBJECT && Variant::has_builtin_method(type, p_method) && !Variant::has_builtin_method_return_value(type, p_method)) {
			builtin_types.push_back(vformat("base_type == %s", type_enum(type)));
		}
	}
	// Debug builds only, as the check.
	line("#ifdef DEBUG_ENABLED");
	line(vformat("const Variant::Type base_type = gdnc::type_of(%s);", p_receiver));
	line("#endif");
	const String object_test = p_method == StringName("free") ? String("base_type == Variant::OBJECT") : vformat("(base_type == Variant::OBJECT && gdnc::is_void_method(%s, %s))", p_receiver, c_string(p_method));
	builtin_types.push_back(object_test);
	return vformat("gdnc::type_of(ret.get()) == Variant::NIL && (%s)", String(" || ").join(builtin_types));
}

// A dynamic call by name: GDScript's `base.function(args)` on a value
// whose type is not known statically.
bool ScriptEmitter::emit_call(const IROp &p_op, const char *p_name_key) {
	if (const int *read = own_signal_emits.getptr(current_op)) {
		return emit_own_signal_emit(p_op, *read);
	}
	const IRAddress &base = address(p_op, "base");
	const IRAddress &target = address(p_op, "target");
	const String name = text(p_op, p_name_key);
	if (const int script = script_index(base); script >= 0) {
		return emit_unless_failed(script, [&]() { return emit_dynamic_call(p_op, name); }, [&]() { return emit_script_call(p_op, script); });
	}
	// A dynamic call on `self` of a function of this class or a base
	// (Godot's compiler calls setters this way): as call_self.
	int unused_function;
	if (base.mode == Address::SELF && String(p_name_key) == "function" && name != "_ready" && !swaps_own_script() && find_function(index, StringName(name), unused_function) >= 0) {
		return emit_resolved_call(p_op, index, "p_self", true);
	}
	if (native_class_name(base) != StringName() && name == "new" && list(p_op, "args").is_empty()) {
		// The class's name made once (cached_name()), not at each call; the
		// object made into the target (a discarded one into a scratch Variant).
		const String made = write(target);
		if (made.is_empty()) {
			line(vformat("{ gdnc::LocalVariant discarded; gdnc::native_new(%s, discarded.get()); }", cached_name(native_class_name(base))));
		} else {
			line(vformat("gdnc::native_new(%s, %s);", cached_name(native_class_name(base)), made));
		}
		return true;
	}
	if (emit_value_method(p_op, name) || emit_variant_builtin_method(p_op, name)) {
		return true;
	}
	if (String(p_name_key) == "function" && p_op.op == StringName("call") && (emit_devirtualized_call(p_op, name) || emit_own_engine_call(p_op, name) || emit_untyped_container_read(p_op, name))) {
		return true;
	}
	return emit_dynamic_call(p_op, name);
}

// `self.method(args)` for a method of the engine class, which the interpreter
// calls by name: as `method(args)`, a pointer call, where no script the object
// can have answers to that name and the arguments need no conversion. Release
// builds only, as emit_devirtualized_call(). Returns false, emitting nothing,
// where it does not apply.
bool ScriptEmitter::emit_own_engine_call(const IROp &p_op, const String &p_name) {
	if (address(p_op, "base").mode != Address::SELF || p_op.op != StringName("call") || family_has_function(p_name)) {
		return false;
	}
	const MethodBind *bind = ClassDB::get_method(StringName(ir.native_base), StringName(p_name));
	if (bind == nullptr || bind->is_static() || bind->is_vararg() || (!bind->has_return() && address(p_op, "target").mode != Address::NIL)) {
		return false;
	}
	// The object may be of a class below; none of the engine's has a method of
	// its own by a name its base has, but an extension's could.
	LocalVector<StringName> below;
	ClassDB::get_inheriters_from_class(StringName(ir.native_base), below);
	for (const StringName &inheriter : below) {
		if (ClassDB::get_method(inheriter, StringName(p_name)) != bind) {
			return false;
		}
	}
	IROp call = p_op;
	call.method_hash = bind->get_hash();
	const int before = out.length();
	line("#ifndef DEBUG_ENABLED");
	line(vformat("if (%s) {", running_self()));
	depth++;
	const bool direct = emit_method_ptrcall(call, bind->get_instance_class(), p_name, [&]() { emit_dynamic_call(p_op, p_name); });
	depth--;
	if (!direct) {
		out = out.left(before);
		return false;
	}
	line("} else");
	line("#endif");
	emit_dynamic_call(p_op, p_name);
	return true;
}

// Guard dynamic container queries with the receiver's actual type.
// Only dictionaries use the keyed helpers. Strings have length() and
// is_empty() but no size(). Other receivers retain dispatch by name.
bool ScriptEmitter::emit_untyped_container_read(const IROp &p_op, const String &p_name) {
	const IRAddress &base = address(p_op, "base");
	const IRAddress &target = address(p_op, "target");
	const Vector<IRAddress> &args = list(p_op, "args");
	const bool get = p_name == "get" && (args.size() == 1 || args.size() == 2);
	const bool has = p_name == "has" && args.size() == 1;
	const bool is_empty = p_name == "is_empty" && args.is_empty();
	const bool length = p_name == "length" && args.is_empty();
	const bool size = (p_name == "size" && args.is_empty()) || is_empty || length;
	if (base.type.has_type() || base.mode == Address::SELF || target.mode == Address::NIL || !(get || has || size)) {
		return false;
	}
	line("{");
	depth++;
	const String dictionary = vformat("gdnc::as_variant(%s)", read(base));
	if (size) {
		const String count = "gdnc_length";
		line("int64_t gdnc_length;");
		const String check = is_empty ? String() : vformat("gdnc::type_of(%s) %s Variant::STRING && ", dictionary, length ? "==" : "!=");
		line(vformat("if (%sgdnc::length_of(%s, gdnc_length)) {", check, dictionary));
		depth++;
		line(store(target, through_variant(is_empty ? "(" + count + " == 0)" : count, is_empty ? Kind::BOOL : Kind::INT, is_variable(target) ? kind_of(target.type) : Kind::VARIANT)));
		depth--;
		line("} else {");
		depth++;
		emit_dynamic_call(p_op, p_name);
		depth--;
		line("}");
		depth--;
		line("}");
		return true;
	}
	const String key = "*" + variant_argument(args[0], 0);
	const Kind result_kind = is_variable(target) ? kind_of(target.type) : Kind::VARIANT;
	if (get) {
		const String fallback = args.size() > 1 ? "*" + variant_argument(args[1], 1) : String(NIL_CONSTANT);
		line("gdnc::LocalVariant found;");
		line(vformat("if (gdnc::type_of(%s) == Variant::DICTIONARY && gdnc::dictionary_get(%s, %s, %s, found.get())) {", dictionary, dictionary, key, fallback));
		depth++;
		emit_function_state_check("found.get()");
		line(store(target, read_local_variant("found", result_kind, true)));
	} else {
		line("bool found = false;");
		line(vformat("if (gdnc::type_of(%s) == Variant::DICTIONARY && gdnc::dictionary_has(%s, %s, found)) {", dictionary, dictionary, key));
		depth++;
		line(store(target, through_variant("found", Kind::BOOL, result_kind)));
	}
	depth--;
	line("} else {");
	depth++;
	emit_dynamic_call(p_op, p_name);
	depth--;
	line("}");
	depth--;
	line("}");
	return true;
}

// A call on a value of a project script's type (`var e: Enemy; e.hit()`):
// a direct call, to the override of the object's class if it has one, when
// the object is an instance of the script or one of its subclasses (its
// script may have been replaced since), the dynamic call
// otherwise, which also reports null and freed objects as the
// interpreter does. Release builds only: in debug builds the engine's
// call by name locks the object (OBJ_DEBUG_LOCK in Object::callp), so a
// callee that frees its own object is refused, as in the interpreter.
// Returns false, emitting nothing, where it does not apply.
bool ScriptEmitter::emit_devirtualized_call(const IROp &p_op, const String &p_name) {
	const IRAddress &base = address(p_op, "base");
	// `_ready` by name also runs the @onready initialisers first
	// (instance_call() in bridge/src/gdnc_instance.cpp).
	if (base.mode == Address::SELF || p_name == "_ready" || (base.type.kind != GDScriptDataType::SCRIPT && base.type.kind != GDScriptDataType::GDSCRIPT)) {
		return false;
	}
	const int declared = script_type_index(base.type);
	if (declared < 0) {
		return false;
	}
	int function = -1;
	const int owner = find_function(declared, StringName(p_name), function);
	if (owner < 0 || project.classes[owner].functions[function].is_static) {
		return false;
	}
	Vector<String> classes;
	for (int candidate = 0; candidate < project.classes.size(); candidate++) {
		if (candidate != declared && !inherits(candidate, declared)) {
			continue;
		}
		classes.push_back(vformat("callee_class == %d", project.ids[candidate]));
	}
	line("{");
	depth++;
	line("#ifndef DEBUG_ENABLED");
	line(vformat("void *callee = gdnc::compiled_self(gdnc::as_variant(%s));", read(base)));
	line("const int32_t callee_class = callee != nullptr ? static_cast<gdnc::InstanceHeader *>(callee)->gdnc_class : -1;");
	line(vformat("if (%s) {", String(" || ").join(classes)));
	depth++;
	if (!emit_resolved_call(p_op, declared, "callee", true)) {
		return false;
	}
	depth--;
	line("} else");
	line("#endif");
	line("{");
	depth++;
	emit_dynamic_call(p_op, p_name);
	depth--;
	line("}");
	depth--;
	line("}");
	return true;
}

// A call by name through the engine (Variant::callp), as the
// interpreter's OPCODE_CALL.
bool ScriptEmitter::emit_dynamic_call(const IROp &p_op, const String &p_name) {
	const IRAddress &base = address(p_op, "base");
	const IRAddress &target = address(p_op, "target");
	line("{");
	depth++;
	// Call on the variable itself when there is one, so methods that
	// modify a value type (e.g. append on an untyped packed array) modify
	// the variable, as in GDScript.
	String receiver = variable_receiver(base);
	if (receiver.is_empty() && base.mode == Address::CONSTANT && base.type.kind == GDScriptDataType::BUILTIN && base.type.builtin_type != Variant::OBJECT && Variant::has_builtin_method(base.type.builtin_type, p_name) && Variant::is_builtin_method_const(base.type.builtin_type, p_name)) {
		// A constant, called in place by a method that leaves it alone; a
		// value_literal() is put in a Variant built in place.
		if (is_value_literal(base)) {
			line(vformat("gdnc::LocalVariant constant_receiver{ %s, %s };", variant_type_enum(kind_of(base.type)), read(base)));
			receiver = "constant_receiver.get()";
		} else {
			receiver = vformat("const_cast<Variant &>(gdnc::as_variant(%s))", read(base));
		}
	}
	if (receiver.is_empty()) {
		line(vformat("Variant receiver = %s;", read(base)));
		receiver = "receiver";
	}
	const String arguments = argument_array(list(p_op, "args"));
	line("gdnc::LocalVariant ret;");
	line("GDExtensionCallError call_error;");
	const String void_check = target.mode != Address::NIL ? void_return_check(receiver, p_name) : String();
	// On a value that may hold an object with a compiled script, release
	// builds call the script's method directly where it has one
	// (gdnc::call_named()), as the engine's call would after its free()
	// check; debug builds lock the object first (OBJ_DEBUG_LOCK).
	const bool may_be_object = !base.type.has_type() || base.type.kind == GDScriptDataType::NATIVE || base.type.kind == GDScriptDataType::SCRIPT || base.type.kind == GDScriptDataType::GDSCRIPT;
	const String refuse = vformat("if (!gdnc::%s(%s, call_error))", p_name == "free" ? "refuse_free" : "refuse_freed", receiver);
	if (may_be_object && (base.mode == Address::SELF || p_name == "free")) {
		line(refuse);
	} else if (may_be_object) {
		line("#ifndef DEBUG_ENABLED");
		// Seed a monomorphic call site with the enclosing class where it
		// defines this name. Check the live class each time. An override,
		// replaced script or missing native layout takes the usual lookup.
		// _ready must go through the bridge for @onready initialisation.
		const int local = !base.type.has_type() && p_name != "_ready" && !p_name.begins_with("@") && kept(p_name) ? function_index(p_name) : -1;
		if (local >= 0 && !is_lambda(ir, local)) {
			line(vformat("gdnc::InstanceHead *head = gdnc::compiled_head(%s);", receiver));
			line(vformat("if (head && head->self && static_cast<gdnc::InstanceHeader *>(head->self)->gdnc_class == %d) {", project.ids[index]));
			depth++;
			line("call_error.error = GDEXTENSION_CALL_OK;");
			line(vformat("%s(head->self, %s, %d, &ret.get(), call_error);", function_symbol(index, local), arguments, list(p_op, "args").size()));
			depth--;
			line(vformat("} else if (!gdnc::call_named(head, %s, %s, %s, %d, ret.get(), call_error))", receiver, cached_name(p_name), arguments, list(p_op, "args").size()));
		} else {
			line(vformat("if (!gdnc::call_named(%s, %s, %s, %d, ret.get(), call_error))", receiver, cached_name(p_name), arguments, list(p_op, "args").size()));
		}
		line("#else");
		line(refuse);
		line("#endif");
	}
	// On a value that may hold a compiled script (`s.twice(1)`, or
	// `s.get_path()` for its own get_path()): the script's function first,
	// as GDScript::callp() looks (gdnc::call_script_function()), where the
	// engine would call into the script and back, or call its own method
	// of that name. Typed bases call an engine method by its bind, as the
	// interpreter does, so they get here only with other names.
	const bool script_base = !base.type.has_type() || (base.type.kind == GDScriptDataType::NATIVE && ClassDB::is_parent_class("ScriptExtension", base.type.native_type));
	if (script_base && p_name != "new") {
		line(vformat("if (!gdnc::call_script_function(%s, %s, %s, %d, ret.get(), call_error))", receiver, cached_name(p_name), arguments, list(p_op, "args").size()));
	}
	line(may_be_object && !list(p_op, "args").is_empty()
					? vformat("gdnc::call_engine(%s, %s, %s, %d, ret.get(), call_error);", receiver, cached_name(p_name), arguments, list(p_op, "args").size())
					: vformat("%s.callp(%s, %s, %d, ret.get(), call_error);", receiver, cached_name(p_name), arguments, list(p_op, "args").size()));
	// A static function of a compiled script held as a value.
	line(vformat("if (call_error.error == GDEXTENSION_CALL_ERROR_INVALID_METHOD) { gdnc::call_script_static(%s, %s, %s, %d, ret.get(), call_error); }", receiver, cached_name(p_name), arguments, list(p_op, "args").size()));
	// Before the call's own error, as OPCODE_CALL_RETURN checks them.
	if (!void_check.is_empty()) {
		line("#ifdef DEBUG_ENABLED");
		line(vformat("if (%s) {", void_check));
		depth++;
		clear_failed_result(p_op);
		line(fail_runtime("String(\"Trying to get a return value of a method that returns \\\"void\\\"\")"));
		depth--;
		line("}");
		line("#endif");
	}
	line("if (call_error.error != GDEXTENSION_CALL_OK) {");
	depth++;
	clear_failed_result(p_op);
	// Release: OPCODE_CALL goes on with the call's value.
	line(fail_runtime_or(vformat("gdnc::call_failure(call_error, %s, %s, %s, %d, ret.get())", cached_name(p_name), receiver, arguments, list(p_op, "args").size()), failed_result(target, "ret.get()")));
	depth--;
	line("}");
	if (target.mode != Address::NIL && p_op.op != StringName("call_async")) {
		emit_function_state_check("ret.get()");
	}
	if (receiver == "receiver" && is_value(kind_of(base.type)) && !Variant::is_builtin_method_const(builtin_type_of(kind_of(base.type)), p_name)) {
		write_back(base);
	}
	if (target.mode != Address::NIL) {
		line(store(target, read_local_variant("ret", is_variable(target) ? kind_of(target.type) : Kind::VARIANT, true)));
	}
	depth--;
	line("}");
	return true;
}

// Whether the function gives its own object another script: set_script(),
// `self.script = s` or set("script", s).
bool ScriptEmitter::swaps_own_script() const {
	for (const IROp &op : function->ops) {
		const bool set = op.op == StringName("set_named");
		const IRField *base = find_field(op, set ? "target" : "base");
		if (base == nullptr || base->address.mode != Address::SELF) {
			continue;
		}
		if (set) {
			if (find_field(op, "name")->text == "script") {
				return true;
			}
			continue;
		}
		const IRField *called = find_field(op, "method");
		called = called != nullptr ? called : find_field(op, "function");
		const String method = called != nullptr ? called->text.get_slice(".", called->text.get_slice_count(".") - 1) : String();
		const IRField *args = find_field(op, "args");
		if (method == "set_script" || (method == "set" && args != nullptr && !args->list.is_empty() && args->list[0].mode == Address::CONSTANT && String(args->list[0].constant) == "script")) {
			return true;
		}
	}
	return false;
}

// A call to a method of this class or a base (call_self, call_self_async).
// `_ready()` is called by name, as the interpreter calls every method of
// self (OPCODE_CALL, OPCODE_CALL_ASYNC): GDScriptInstance::callp() runs the
// @onready initialisers first. free(), no method of any class, is
// Object::callp()'s own. And in a function that gives its object another
// script, that one's functions are called.
// shortcut: a script swapped by a function this one calls is not looked
// for, as each call would have to; docs/debugging.md says so.
bool ScriptEmitter::emit_call_self(const IROp &p_op) {
	const String name = text(p_op, "function");
	int unused_function;
	if (name == "_ready" || swaps_own_script() || (name == "free" && find_function(index, StringName(name), unused_function) < 0)) {
		IROp call = p_op;
		call.op = p_op.op == StringName("call_self_async") ? StringName("call_async") : StringName("call");
		IRField base;
		base.key = "base";
		base.kind = IRField::ADDRESS;
		base.address.mode = Address::SELF;
		call.fields.push_back(base);
		return emit_dynamic_call(call, name);
	}
	return emit_resolved_call(p_op, index, "p_self", true);
}

// `super.f()` and `super(...)`: the implementation the base class sees,
// called directly (write_super_call()).
bool ScriptEmitter::emit_super_call(const IROp &p_op) {
	const int base = base_script(index);
	int function = -1;
	if (base >= 0 && find_function(base, StringName(text(p_op, "function")), function) >= 0) {
		return emit_resolved_call(p_op, base, "p_self", false);
	}
	return emit_native_super_call(p_op);
}

// `super.f()` with no f in any base script: OPCODE_CALL_SELF_BASE calls
// the native base class's method bind on the owner (`_init` does
// nothing; a method the class lacks is an invalid call).
bool ScriptEmitter::emit_native_super_call(const IROp &p_op) {
	const StringName name = text(p_op, "function");
	if (name == StringName("_init")) {
		return true;
	}
	int root = index;
	while (base_script(root) >= 0) {
		root = base_script(root);
	}
	const StringName native = project.classes[root].base;
	const Vector<IRAddress> &args = list(p_op, "args");
	const IRAddress &target = address(p_op, "target");
	const MethodBind *bind = ClassDB::get_method(native, name);
	line("{");
	depth++;
	if (bind == nullptr) {
		line(fail_runtime(vformat("String(%s)", c_string(vformat("Invalid call. Nonexistent function '%s'.", name)))));
	} else {
		line(vformat("static gdnc::MethodBindCache cache = { %s, %s, INT64_C(%d), nullptr };", c_string(native), c_string(name), (int64_t)bind->get_hash()));
		const String arguments = argument_array(args);
		declare_storage("Variant", "ret");
		declare_storage("String", "error");
		line(vformat("if (!gdnc::call_super_native(cache, self->owner.object(), %s, %d, ret, error)) {", arguments, args.size()));
		depth++;
		clear_failed_result(p_op);
		line(fail_runtime("error"));
		depth--;
		line("}");
		if (target.mode != Address::NIL) {
			line(store_variant(target, "ret"));
		}
	}
	depth--;
	line("}");
	return true;
}

// A static function of a project script, called on the script
// (`Helper.twice(1)`, or `twice(1)` from a static function, whose base is
// the `class` address): a direct C++ call without an instance.
bool ScriptEmitter::emit_script_call(const IROp &p_op, int p_script) {
	const String name = text(p_op, "function");
	int function = -1;
	const int owner = find_function(p_script, StringName(name), function);
	if (owner >= 0 && !project.classes[owner].functions[function].is_static) {
		return fail(p_op.line, vformat("call to non-static function '%s' on script %s", name, project.classes[p_script].script_path));
	}
	if (owner < 0) {
		// Not a function of the script: a static method of its engine
		// base (`MyJSON.stringify(x)` where MyJSON extends JSON), which
		// the script finds at run time as GDScript::callp() does.
		return emit_dynamic_call(p_op, name);
	}
	return emit_resolved_call(p_op, p_script, "nullptr", false);
}

// A call to function `function` as class `p_from` sees it (its own or the
// nearest base's), on the instance storage `p_self`. With `p_dispatch`,
// an instance of a descendant that overrides the function calls the
// override: the call dispatches on the instance's class
// (Instance::gdnc_class), known for the whole program, and stays a
// direct C++ call when nothing overrides it. If the callee stops on a
// runtime error it returns nil, and this function carries on, as in the
// interpreter.
bool ScriptEmitter::emit_resolved_call(const IROp &p_op, int p_from, const String &p_self, bool p_dispatch) {
	const String name = text(p_op, "function");
	int function = -1;
	const int owner = find_function(p_from, StringName(name), function);
	if (owner < 0) {
		return fail(p_op.line, vformat("call to '%s', which is not a function of %s", name, p_from == index ? String("this script") : project.classes[p_from].script_path));
	}
	// The overrides an instance of a descendant reaches: symbol -> classes.
	Vector<String> override_symbols;
	Vector<Vector<int>> override_classes;
	Vector<Vector2i> override_functions; // (owner, function) per symbol.
	if (p_dispatch && !project.classes[owner].functions[function].is_static) {
		for (int descendant = 0; descendant < project.classes.size(); descendant++) {
			if (descendant == p_from || !inherits(descendant, p_from)) {
				continue;
			}
			int override_function = -1;
			const int override_owner = find_function(descendant, StringName(name), override_function);
			if (override_owner == owner && override_function == function) {
				continue;
			}
			const String symbol = qualified_symbol(override_owner, override_function);
			int slot = override_symbols.find(symbol);
			if (slot < 0) {
				slot = override_symbols.size();
				override_symbols.push_back(symbol);
				override_classes.push_back(Vector<int>());
				override_functions.push_back(Vector2i(override_owner, override_function));
			}
			override_classes.write[slot].push_back(descendant);
			if (!extra_includes.has(override_owner)) {
				extra_includes.push_back(override_owner);
			}
		}
	}
	if (owner != index && !extra_includes.has(owner)) {
		extra_includes.push_back(owner);
	}
	const Vector<IRAddress> &args = list(p_op, "args");
	// Keep the shared guard and the compact MethodFn switch when all
	// targets agree. A coroutine override, for example, should only cost
	// its own callers the Variant argument array.
	String guard;
	const bool native = native_call_possible(owner, function, args, guard);
	bool mixed = false;
	for (const Vector2i &override : override_functions) {
		String other_guard;
		const bool other = native_call_possible(override.x, override.y, args, other_guard);
		if (other != native || (native && other_guard != guard)) {
			mixed = true;
			break;
		}
	}
	if (mixed) {
		guard = String(); // Each target checks its own arguments below.
	}
	const auto emit_target = [&](int p_owner, int p_function) {
		String check;
		if (mixed && !native_call_possible(p_owner, p_function, args, check)) {
			emit_method_call(p_op, p_owner, p_function, p_self, args, {}, {});
			return;
		}
		if (!check.is_empty()) {
			line(vformat("if (%s) {", check));
			depth++;
		}
		emit_native_call(p_op, p_owner, p_function, p_self, args);
		if (!check.is_empty()) {
			depth--;
			line("} else {");
			depth++;
			emit_method_call(p_op, p_owner, p_function, p_self, args, {}, {});
			depth--;
			line("}");
		}
	};
	if (!mixed && !native) {
		emit_method_call(p_op, owner, function, p_self, args, override_symbols, override_classes);
		return true;
	}
	if (!guard.is_empty()) {
		// An object argument the callee would refuse (a freed object, or
		// one of another class) takes the MethodFn, which reports it.
		line(vformat("if (%s) {", guard));
		depth++;
	}
	if (override_symbols.is_empty()) {
		emit_target(owner, function);
	} else {
		line(vformat("switch (%s) {", instance_class(p_self)));
		for (int i = 0; i < override_symbols.size(); i++) {
			for (int descendant : override_classes[i]) {
				line(vformat("\tcase %d: // %s", project.ids[descendant], project.classes[descendant].path));
			}
			depth += 2;
			emit_target(override_functions[i].x, override_functions[i].y);
			line("break;");
			depth -= 2;
		}
		line("\tdefault:");
		depth += 2;
		emit_target(owner, function);
		depth -= 2;
		line("}");
	}
	if (!guard.is_empty()) {
		depth--;
		line("} else {");
		depth++;
		emit_method_call(p_op, owner, function, p_self, args, override_symbols, override_classes);
		depth--;
		line("}");
	}
	// The numeric leaf proof excludes callbacks, writes, heap values and
	// failing operations. Require an unguarded call on self or a static
	// function and a plain destination too. A dynamic fallback or replacing
	// a Variant result could run arbitrary code, invalidating every lookup.
	if (!self_cache.is_empty() && guard.is_empty() && override_symbols.is_empty() && (p_self == "p_self" || p_self == "nullptr") && !project.track_call_stacks) {
		const IRAddress &target = address(p_op, "target");
		if ((target.mode == Address::NIL || kind_of(target.type) == kind_of(project.classes[owner].functions[function].return_type)) && small_numeric_leaf(project.classes[owner].functions[function])) {
			op_keeps_self_cache = true;
			// A debugger may have run code inside the callee.
			line("#ifdef DEBUG_ENABLED");
			for (const KeyValue<String, int> &kept : self_cache) {
				line(read_self_cache(kept.value, kept.key));
			}
			line("#endif");
		}
	}
	return true;
}

// The class of the compiled instance whose storage is `p_self`.
String ScriptEmitter::instance_class(const String &p_self) {
	return vformat("static_cast<gdnc::InstanceHeader *>(%s)->gdnc_class", p_self);
}

// The call of emit_resolved_call() through the callee's MethodFn (or the
// override of `p_override_symbols` the instance's class has),
// with an argument array and a Variant result.
void ScriptEmitter::emit_method_call(const IROp &p_op, int p_owner, int p_function, const String &p_self, const Vector<IRAddress> &p_args, const Vector<String> &p_override_symbols, const Vector<Vector<int>> &p_override_classes) {
	const String name = text(p_op, "function");
	line("{");
	depth++;
	const String arguments = argument_array(p_args);
	line("GDExtensionCallError call_error = {};");
	line("gdnc::LocalVariant ret;");
	const String call_args = vformat("(%s, %s, %d, &ret.get(), call_error);", p_self, arguments, p_args.size());
	if (p_override_symbols.is_empty()) {
		line(qualified_symbol(p_owner, p_function) + call_args);
	} else {
		line(vformat("switch (%s) {", instance_class(p_self)));
		for (int i = 0; i < p_override_symbols.size(); i++) {
			for (int descendant : p_override_classes[i]) {
				line(vformat("\tcase %d: // %s", project.ids[descendant], project.classes[descendant].path));
			}
			line("\t\t" + p_override_symbols[i] + call_args);
			line("\t\tbreak;");
		}
		line("\tdefault:");
		line("\t\t" + qualified_symbol(p_owner, p_function) + call_args);
		line("}");
	}
	line("if (call_error.error != GDEXTENSION_CALL_OK) {");
	depth++;
	clear_failed_result(p_op);
	// Release: OPCODE_CALL goes on with the call's value.
	line(fail_runtime_or(vformat("gdnc::call_failure(call_error, %s, gdnc::call_base(%s, &gdnc_script_%d::class_info), %s, %d, ret.get())", cached_name(name), p_self, project.ids[p_owner], arguments, p_args.size()), failed_result(address(p_op, "target"), "ret.get()")));
	depth--;
	line("}");
	const IRAddress &target = address(p_op, "target");
	if (target.mode != Address::NIL) {
		line(store(target, read_local_variant("ret", is_variable(target) ? kind_of(target.type) : Kind::VARIANT, true)));
	}
	depth--;
	line("}");
}

// Whether `p_value`, of a packed array's static type, may hold an Array: Godot
// leaves a plain [...] one in a constant Array or Dictionary typed with
// packed arrays (GDScriptAnalyzer::update_array_literal_element_type() converts
// constants only), and what reads such a container has the declared type.
bool ScriptEmitter::may_hold_array(const IRAddress &p_value) {
	const Variant::Type type = p_value.type.builtin_type;
	return p_value.type.kind == GDScriptDataType::BUILTIN && type >= Variant::PACKED_BYTE_ARRAY && type <= Variant::PACKED_VECTOR4_ARRAY &&
			(p_value.mode != Address::CONSTANT || p_value.constant.get_type() != type);
}

// The run-time test that `p_value`, which may_hold_array(), does not.
String ScriptEmitter::holds_packed(const IRAddress &p_value) {
	return vformat("gdnc::type_of(gdnc::as_variant(%s)) == %s", read(p_value), type_enum(p_value.type.builtin_type));
}

// Whether a value of static type `p_value` always passes the check of a
// parameter of builtin type `p_param` unchanged (no conversion): the same
// builtin type, with the same element types for a typed container.
bool ScriptEmitter::same_builtin_type(const GDScriptDataType &p_value, const GDScriptDataType &p_param) const {
	if (p_value.kind != GDScriptDataType::BUILTIN || p_param.kind != GDScriptDataType::BUILTIN || p_value.builtin_type != p_param.builtin_type || p_param.builtin_type == Variant::OBJECT) {
		return false;
	}
	if (p_value.container_element_types.size() != p_param.container_element_types.size()) {
		return false;
	}
	for (int i = 0; i < p_param.container_element_types.size(); i++) {
		const GDScriptDataType &a = p_value.container_element_types[i];
		const GDScriptDataType &b = p_param.container_element_types[i];
		const bool same = a.kind == GDScriptDataType::VARIANT ? b.kind == GDScriptDataType::VARIANT
				: a.kind == GDScriptDataType::BUILTIN		  ? b.kind == GDScriptDataType::BUILTIN && a.builtin_type == b.builtin_type
				: a.kind == GDScriptDataType::NATIVE		  ? b.kind == GDScriptDataType::NATIVE && a.native_type == b.native_type
															  : is_script_type(a) && is_script_type(b) && script_type_index(a) >= 0 && script_type_index(a) == script_type_index(b);
		if (!same) {
			return false;
		}
	}
	return true;
}

// The class indices of script `p_script` and every script extending it, each
// after a comma: gdnc::is_class_in()'s.
String ScriptEmitter::and_subclasses(int p_script) const {
	String classes;
	for (int candidate = 0; candidate < project.classes.size(); candidate++) {
		if (candidate == p_script || inherits(candidate, p_script)) {
			classes += vformat(", %d", project.ids[candidate]);
		}
	}
	return classes;
}

// Whether an object is of engine class `p_class` can be told by the class's
// tag: not an extension's class (its tag is its engine base's), nor one a
// compiled script answers as a GDScript (gdnc::is_engine_class()).
bool ScriptEmitter::tested_by_tag(const StringName &p_class) {
	return ClassDB::get_api_type(p_class) == ClassDB::API_CORE && !ClassDB::is_parent_class(p_class, "ScriptExtension") && !ClassDB::is_parent_class(p_class, "GDScript");
}

// Engine class `p_class` as the runtime's class tests take it: this place's
// gdnc::ObjectClass and the name, or the interned name.
String ScriptEmitter::tested_class(const StringName &p_class) {
	return tested_by_tag(p_class) ? vformat("[]() -> gdnc::ObjectClass & { static gdnc::ObjectClass passed; return passed; }(), %s", c_string(p_class)) : native_class_name(p_class);
}

// The run-time test that `p_value`, a Variant, holds what a variable of
// object type `p_type` (an engine class, or a project script's class)
// takes, as the interpreter checks it (GDScriptDataType::is_type()): a
// MethodFn's arguments, a member's set by name. False, with no test,
// where `p_type` is not such a type.
bool ScriptEmitter::object_value_check(const IRAddress &p_value, const GDScriptDataType &p_type, String &r_check) {
	const String variable = read(p_value);
	if (p_type.kind == GDScriptDataType::NATIVE) {
		const StringName value_class = engine_class_of(p_value.type);
		// Of the type's class or a subclass, as the value's type shows (a
		// script's instances are of its engine class), but tested all the
		// same: a release build can hold an object of another class there.
		const bool shown = value_class != StringName() && ClassDB::is_parent_class(value_class, p_type.native_type);
		r_check = vformat("gdnc::is_native_argument(gdnc::as_variant(%s), %s)", variable, shown ? tested_class(p_type.native_type) : native_class_name(p_type.native_type));
		return true;
	}
	const int declared = script_type_index(p_type);
	if (!is_script_type(p_type) || declared < 0) {
		return false;
	}
	// An instance of the class or a subclass passes without the call, its
	// class read from the kept lookup if there is one.
	const int *cached = self_cache.getptr(variable);
	const String value_class = cached != nullptr ? vformat("class%d", *cached) : vformat("gdnc::compiled_class(gdnc::as_variant(%s))", variable);
	r_check = vformat("(gdnc::is_class_in(%s%s) || gdnc::is_script_argument(gdnc::as_variant(%s), %s))", value_class, and_subclasses(declared), variable, script_class(p_type));
	return true;
}

// Whether a call of function `p_function` of script `p_owner` with
// `p_args` can use its native entry point (has_native_entry()): each
// argument already has its parameter's kind (or is an int for a float
// parameter, converted as GDScript converts it), and a Variant argument
// passes its parameter's check unchanged, as its static type shows or,
// for an object parameter, as `r_guard` checks at run time (the MethodFn's
// own check: the object may have been freed). Otherwise the MethodFn
// checks and converts the arguments, and reports a bad one.
bool ScriptEmitter::native_call_possible(int p_owner, int p_function, const Vector<IRAddress> &p_args, String &r_guard) {
	if (!has_native_entry(p_owner, p_function)) {
		return false;
	}
	const IRFunction &callee = project.classes[p_owner].functions[p_function];
	if (p_args.size() > callee.params.size() || p_args.size() < required_parameters(callee)) {
		return false;
	}
	Vector<String> guards;
	for (int i = 0; i < p_args.size(); i++) {
		const GDScriptDataType &param = callee.params[i].type;
		const Kind from = kind_of(p_args[i].type);
		const Kind to = kind_of(param);
		// An untyped argument for a typed builtin parameter passes where it
		// holds the parameter's type (an int too for a float, converted as
		// the MethodFn converts it); anything else takes the MethodFn, which
		// converts or reports it.
		const bool untyped = from == Kind::VARIANT && !p_args[i].type.has_type();
		if (is_native(to) && untyped) {
			const String value = vformat("gdnc::as_variant(%s)", read(p_args[i]));
			guards.push_back(to == Kind::FLOAT ? vformat("gdnc::is_number(%s)", value) : vformat("gdnc::type_of(%s) == %s", value, type_enum(builtin_type_of(to))));
		} else if (is_native(to)) {
			if (from != to && !(from == Kind::INT && to == Kind::FLOAT)) {
				return false;
			}
		} else if (param.kind == GDScriptDataType::VARIANT) {
			// Untyped: any value.
		} else if (param.kind == GDScriptDataType::BUILTIN && untyped && !is_typed_container(param)) {
			guards.push_back(vformat("gdnc::type_of(gdnc::as_variant(%s)) == %s", read(p_args[i]), type_enum(param.builtin_type)));
		} else if (param.kind == GDScriptDataType::BUILTIN) {
			if (!same_builtin_type(p_args[i].type, param)) {
				return false;
			}
			if (may_hold_array(p_args[i])) {
				guards.push_back(holds_packed(p_args[i]));
			}
		} else if (from != Kind::VARIANT) {
			return false;
		} else if (p_args[i].mode == Address::SELF && param.kind == GDScriptDataType::NATIVE && ClassDB::is_parent_class(StringName(ir.native_base), param.native_type)) {
			// The function's own object, of the parameter's class: it cannot
			// be freed while its function runs (`self->` would be gone).
		} else if (p_args[i].mode == Address::SELF && is_script_type(param) && script_type_index(param) >= 0 && (script_type_index(param) == index || inherits(index, script_type_index(param)))) {
			// The function's own object, of the parameter's script.
		} else if (String check; object_value_check(p_args[i], param, check)) {
			guards.push_back(check);
		} else {
			return false;
		}
	}
	r_guard = String(" && ").join(guards);
	return true;
}

// A call of emit_resolved_call() through the callee's native entry
// point, where native_call_possible(). A Variant argument goes in
// storage of its own, which the callee owns for the call (a temporary
// that is not read again moves there, unless it may hold an object); a missing optional argument is
// the empty value, which the callee's default replaces.
void ScriptEmitter::emit_native_call(const IROp &p_op, int p_owner, int p_function, const String &p_self, const Vector<IRAddress> &p_args) {
	const IRFunction &callee = project.classes[p_owner].functions[p_function];
	line("{");
	depth++;
	String arguments = takes_argc(callee) ? vformat("%d, ", p_args.size()) : String();
	for (int i = 0; i < callee.params.size(); i++) {
		const Kind kind = kind_of(callee.params[i].type);
		const String name = vformat("a%d", i);
		if (i >= p_args.size()) {
			if (is_native(kind)) {
				arguments += zero_value(kind) + ", ";
			} else {
				line(vformat("gdnc::LocalVariant %s;", name));
				arguments += name + ".get(), ";
			}
			continue;
		}
		const IRAddress &arg = p_args[i];
		if (is_native(kind) && kind_of(arg.type) == Kind::VARIANT) {
			// An untyped argument native_call_possible()'s guard checked.
			const String value = vformat("gdnc::as_variant(%s)", read(arg));
			line(vformat("%s %s = %s;", cpp_type(kind), name, kind == Kind::FLOAT ? vformat("gdnc::number_of(%s)", value) : read_local_variant_expr(value, kind)));
			arguments += name + ", ";
			continue;
		}
		if (is_native(kind)) {
			arguments += native_lvalue(arg, kind, name) + ", ";
			continue;
		}
		if (lends_argument(callee, i, arg)) {
			arguments += (arg.mode == Address::CONSTANT ? vformat("gdnc::lent_constant(%s)", read(arg)) : read(arg)) + ", ";
			continue;
		}
		const Kind from = kind_of(arg.type);
		if (arg.mode == Address::SELF) {
			line(self_variant(name));
		} else if (is_scalar(from)) {
			line(vformat("gdnc::LocalVariant %s{ %s(%s) };", name, cpp_type(from), read(arg)));
		} else if (is_value(from) && is_trivial_type(builtin_type_of(from)) && (is_variable(arg) || (arg.mode == Address::CONSTANT && is_value_literal(arg)))) {
			line(vformat("gdnc::LocalVariant %s{ %s, %s };", name, variant_type_enum(from), read(arg)));
		} else {
			// (Another math-type constant is already a Variant.)
			line(vformat("gdnc::LocalVariant %s;", name));
			const bool move = cleared_next(arg) && !passed_twice(p_args, i);
			if (move && may_free_object(arg.type)) {
				// The interpreter's caller keeps its temporary until the call
				// returns: the function counts that reference, and writing
				// over the parameter does not free the object.
				line(vformat(arg.type.has_type() ? "gdnc::assign(%s.get(), gdnc::as_variant(%s));" : "gdnc::pass_temporary(%s.get(), %s);", name, read(arg)));
			} else {
				line(vformat("gdnc::assign(%s.get(), %s);", name, move ? vformat("std::move(%s)", read(arg)) : vformat("gdnc::as_variant(%s)", read(arg))));
			}
		}
		arguments += name + ".get(), ";
	}
	const IRAddress &target = address(p_op, "target");
	if (returns_variant(callee)) {
		line("gdnc::LocalVariant ret;");
		line(vformat("%s_native(%s, %s&ret.get());", qualified_symbol(p_owner, p_function), p_self, arguments));
		if (target.mode != Address::NIL) {
			line(store(target, read_local_variant("ret", is_variable(target) ? kind_of(target.type) : Kind::VARIANT, true)));
		}
	} else {
		line(vformat("gdnc::NativeResult<%s> ret;", native_result_type(callee)));
		line(vformat("%s_native(%s, %s&ret);", qualified_symbol(p_owner, p_function), p_self, arguments));
		if (target.mode != Address::NIL && !is_void(callee)) {
			const Kind result = kind_of(callee.return_type);
			line(store(target, through_variant("ret.value", result, kind_of(target.type))));
		}
	}
	depth--;
	line("}");
}

ScriptEmitter::ParamWrites ScriptEmitter::param_writes(const IRFunction &p_function) {
	ParamWrites writes;
	for (const IROp &op : p_function.ops) {
		for (const IRField &field : op.fields) {
			if (field.kind != IRField::ADDRESS || field.address.mode != Address::FUNCTION_PARAMETER) {
				continue;
			}
			const int position = param_position(p_function, field.address.slot);
			const uint64_t bit = position >= 0 && position < 64 ? uint64_t(1) << position : 0;
			if (strcmp(field.key, "target") == 0 || strcmp(field.key, "variable") == 0 || strcmp(field.key, "address") == 0) {
				writes.written |= bit;
			} else if (strcmp(field.key, "base") == 0) {
				// A validated const builtin call cannot change its receiver.
				// Use the same metadata as calls on constants. A write
				// elsewhere still vetoes lending the caller's argument.
				if (op.op == StringName("call_builtin_type") && field.address.type.kind == GDScriptDataType::BUILTIN) {
					const Variant::Type type = field.address.type.builtin_type;
					const StringName method = text(op, "method");
					if (Variant::has_builtin_method(type, method) && Variant::is_builtin_method_const(type, method)) {
						continue;
					}
				}
				writes.bases |= bit;
			}
		}
	}
	return writes;
}

// Whether parameter `p_position` of `p_function` is never written, so that a
// caller may lend it its own variable (lends_argument()), which the
// function must then not move out (emit_return()).
bool ScriptEmitter::param_unwritten(const IRFunction &p_function, int p_position) {
	return p_position >= 0 && p_position < 64 && !(param_writes(p_function).written & (uint64_t(1) << p_position));
}

// Whether argument `p_arg` of a native call goes as the caller's own
// variable (a local, a parameter or a temporary), not a copy: a String,
// StringName or NodePath, which nothing changes in place, or an Array or
// Dictionary, whose changes the caller sees either way, given to a
// parameter the callee never writes. Its copy and release were two atomic
// operations at least, and engine calls for a String. A String or
// StringName constant goes as itself too (gdnc::lent_constant()), unless
// the device computes it (its Fold). Not an object: a script can see its
// reference count.
bool ScriptEmitter::lends_argument(const IRFunction &p_callee, int p_position, const IRAddress &p_arg) {
	const bool constant = p_arg.mode == Address::CONSTANT && !p_arg.fold.is_valid() && (p_arg.constant.get_type() == Variant::STRING || p_arg.constant.get_type() == Variant::STRING_NAME);
	if (!(constant || p_arg.mode == Address::LOCAL_VARIABLE || p_arg.mode == Address::FUNCTION_PARAMETER || p_arg.mode == Address::TEMPORARY) || kind_of(p_arg.type) != Kind::VARIANT || p_arg.type.kind != GDScriptDataType::BUILTIN) {
		return false;
	}
	const Variant::Type type = constant ? p_arg.constant.get_type() : p_arg.type.builtin_type;
	const bool shared = type == Variant::ARRAY || type == Variant::DICTIONARY;
	// A packed array is copy-on-write. Borrow only for reads, including
	// const builtin calls. Both indexed writes and mutating methods must
	// still receive a copy so that they detach from the caller's value.
	const bool packed = type >= Variant::PACKED_BYTE_ARRAY && type <= Variant::PACKED_VECTOR4_ARRAY;
	if (!shared && !packed && type != Variant::STRING && type != Variant::STRING_NAME && type != Variant::NODE_PATH) {
		return false;
	}
	if (p_position >= 64) {
		return false;
	}
	const ParamWrites writes = param_writes(p_callee);
	const uint64_t bit = uint64_t(1) << p_position;
	// A method called on a String may not be const; one on an Array or a
	// Dictionary changes what the caller holds anyway.
	return !(writes.written & bit) && (shared || !(writes.bases & bit));
}

// Whether the variable passed as argument `p_index` is also passed in
// another position (then it is copied, not moved).
bool ScriptEmitter::passed_twice(const Vector<IRAddress> &p_args, int p_index) {
	for (int i = 0; i < p_args.size(); i++) {
		if (i != p_index && p_args[i].mode == p_args[p_index].mode && p_args[i].slot == p_args[p_index].slot) {
			return true;
		}
	}
	return false;
}

} // namespace gdnc::emitter_internal
