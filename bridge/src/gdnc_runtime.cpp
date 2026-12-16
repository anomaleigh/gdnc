// Runtime support for generated script code. See gdnc_runtime.h.

#include "gdnc_runtime.h"

#include "class_info.h"
#include "gdnc_coroutine.h"
#include "gdnc_debugger.h"
#include "gdnc_instance.h"
#include "gdnc_language.h"
#include "gdnc_script.h"


#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/core/gdextension_interface_loader.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/templates/vector.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <climits>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

using namespace godot;

namespace gdnc {

// Guards the interned constants below (generated code may first use one on
// any thread).
static std::mutex intern_mutex;
// The class names of the GDScriptNativeClass objects intern_native_class()
// made, by object ID: debug_type_name() names such a value by its class,
// as _get_var_type() does, which the object itself cannot tell an extension.
static HashMap<uint64_t, String> *native_class_names = nullptr;
// The values intern_native_class() made, by class name.
static HashMap<String, const Variant *> *native_classes = nullptr;

bool object_is_class(GDExtensionObjectPtr p_object, const StringName &p_class) {
	static MethodBindCache cache = { "Object", "is_class", INT64_C(2619796661), nullptr };
	const void *args[] = { &p_class };
	int8_t ret = 0;
	return ptrcall_method_bind(cache, p_object, args, &ret) && ret != 0;
}

// Whether `p_object` is of engine class `p_class`, for `is`, `as` and typed
// values. A compiled script counts as a GDScript: in a compiled build every
// project script is a GDNCScript, and code testing for GDScript means "a
// script of the project" (my call; reflect_call() answers get_class() and
// is_class() to match). It is a GDScript's classes, then: not a GDNCScript
// or a ScriptExtension, the two classes a GDScript lacks.
bool is_engine_class(GDExtensionObjectPtr p_object, const StringName &p_class) {
	static const StringName gdscript("GDScript");
	static const StringName gdnc_script("GDNCScript");
	static const StringName script_extension("ScriptExtension");
	if ((same_name(p_class, gdscript) || same_name(p_class, gdnc_script) || same_name(p_class, script_extension)) && object_is_class(p_object, gdnc_script)) {
		return same_name(p_class, gdscript);
	}
	return object_is_class(p_object, p_class);
}

void runtime_error(const char *p_path, int p_line, const String &p_message) {
	// The error's own frame on the error's line, for the backtrace printed
	// with it: compiled code stores the line only before calling out
	// (GDNC_CALL_LINE), where the interpreter's OPCODE_LINE stores every one.
	StackFrame *frame = stack_level(0);
	if (frame != nullptr) {
		frame->line = p_line;
	}
#ifdef DEBUG_ENABLED
	// As the interpreter reports a runtime error (the end of
	// GDScriptFunction::call(), gdscript_vm.cpp): a script error at the
	// function and line, then a stop in the debugger, which cannot continue.
	gdextension_interface::print_script_error(p_message.utf8().get_data(), frame != nullptr ? frame->function.name : "", p_path, p_line, false);
	if (debugger_active) {
		GDNCLanguage::get_singleton()->debug_break(p_message, false);
	}
#else
	UtilityFunctions::push_error(vformat("%s:%d: %s", String::utf8(p_path), p_line, p_message));
#endif
}

String script_debug_name(const Object *p_script) {
	const GDNCScript *compiled = Object::cast_to<GDNCScript>(p_script);
	if (compiled != nullptr && compiled->get_compiled_class() != nullptr) {
		// GDScript's local name (the class_name, or an inner class's name),
		// else the file name of its path.
		const ClassInfo *info = compiled->get_compiled_class()->info;
		if (info->global_name[0] != '\0') {
			return String::utf8(info->global_name);
		}
		const String path = String::utf8(info->path);
		return script_path_of(path) != path ? path.get_slice("::", path.get_slice_count("::") - 1) : path.get_file();
	}
	// shortcut: an interpreted GDScript (a mod's) is named by its global
	// name or file, as other scripts are; for its inner classes GDScript uses
	// the class's local name, which extensions cannot read.
	const Script *script = Object::cast_to<Script>(p_script);
	if (script == nullptr) {
		return "<unknown script>";
	}
	if (script->get_global_name() != StringName()) {
		return script->get_global_name();
	}
	if (!script->get_path().is_empty()) {
		return script->get_path().get_file();
	}
	if (!script->get_name().is_empty()) {
		return script->get_name();
	}
	return "<unknown script>";
}

// _get_element_type() in gdscript_vm.cpp.
// shortcut: a script element type counts even if the script is invalid
// (the engine then names the class or builtin type); extensions cannot ask
// Script::is_script_valid(), and compiled builds have no invalid scripts.
static String element_type_name(int64_t p_builtin, const StringName &p_class, const Variant &p_script) {
	const Object *script = p_script.get_validated_object();
	if (script != nullptr) {
		return script_debug_name(script);
	}
	if (p_class != StringName()) {
		return p_class;
	}
	return Variant::get_type_name(Variant::Type(p_builtin));
}

String debug_type_name(const Variant &p_value) {
	switch (type_of(p_value)) {
		case Variant::OBJECT: {
			const Object *object = p_value.get_validated_object();
			if (object == nullptr) {
				return is_freed(p_value) ? "previously freed" : "null instance";
			}
			// A compiled script is a GDScript to compiled code (is_engine_class()),
			// a compiled coroutine's state a GDScriptFunctionState.
			if (Object::cast_to<GDNCScript>(object) != nullptr) {
				return "GDScript";
			}
			if (Object::cast_to<GDNCFunctionState>(object) != nullptr) {
				return "GDScriptFunctionState";
			}
			const String native = native_class_name(object);
			if (!native.is_empty()) {
				return native;
			}
			String name = object->get_class();
			const Variant script = object->get_script();
			if (script.get_validated_object() != nullptr) {
				name += " (" + script_debug_name(script.get_validated_object()) + ")";
			}
			return name;
		}
		case Variant::ARRAY: {
			const Array array = p_value;
			return array.is_typed() ? "Array[" + element_type_name(array.get_typed_builtin(), array.get_typed_class_name(), array.get_typed_script()) + "]" : String("Array");
		}
		case Variant::DICTIONARY: {
			const Dictionary dictionary = p_value;
			if (!dictionary.is_typed()) {
				return "Dictionary";
			}
			return "Dictionary[" + element_type_name(dictionary.get_typed_key_builtin(), dictionary.get_typed_key_class_name(), dictionary.get_typed_key_script()) + ", " +
					element_type_name(dictionary.get_typed_value_builtin(), dictionary.get_typed_value_class_name(), dictionary.get_typed_value_script()) + "]";
		}
		default:
			return Variant::get_type_name(type_of(p_value));
	}
}

String call_error_text(const String &p_where, const Variant **p_args, int p_argc, const Variant &p_ret, const GDExtensionCallError &p_error) {
	switch (p_error.error) {
		case GDEXTENSION_CALL_OK:
			return String();
		case GDEXTENSION_CALL_ERROR_INVALID_METHOD:
			if (p_ret.get_type() == Variant::STRING && !String(p_ret).is_empty()) {
				return "Invalid call " + p_where + ": " + String(p_ret);
			}
			return "Invalid call. Nonexistent " + p_where + ".";
		case GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT: {
			const int argument = p_error.argument;
			if (p_args == nullptr || argument < 0 || argument >= p_argc) {
				return vformat("Invalid type in %s. Cannot convert argument %d to %s.", p_where, argument + 1, Variant::get_type_name(Variant::Type(p_error.expected)));
			}
			const Variant &value = *p_args[argument];
			if (p_error.expected == Variant::OBJECT && value.get_type() == Variant::OBJECT) {
				return vformat("Invalid type in %s. The Object-derived class of argument %d (%s) is not a subclass of the expected argument class.", p_where, argument + 1, debug_type_name(value));
			}
			if (p_error.expected == Variant::ARRAY && value.get_type() == Variant::ARRAY) {
				return vformat("Invalid type in %s. The array of argument %d (%s) does not have the same element type as the expected typed array argument.", p_where, argument + 1, debug_type_name(value));
			}
			if (p_error.expected == Variant::DICTIONARY && value.get_type() == Variant::DICTIONARY) {
				return vformat("Invalid type in %s. The dictionary of argument %d (%s) does not have the same element type as the expected typed dictionary argument.", p_where, argument + 1, debug_type_name(value));
			}
			return vformat("Invalid type in %s. Cannot convert argument %d from %s to %s.", p_where, argument + 1, Variant::get_type_name(value.get_type()), Variant::get_type_name(Variant::Type(p_error.expected)));
		}
		case GDEXTENSION_CALL_ERROR_TOO_MANY_ARGUMENTS:
		case GDEXTENSION_CALL_ERROR_TOO_FEW_ARGUMENTS:
			return vformat("Invalid call to %s. Expected %d argument(s).", p_where, p_error.expected);
		case GDEXTENSION_CALL_ERROR_INSTANCE_IS_NULL:
			return "Attempt to call " + p_where + " on a null instance.";
		case GDEXTENSION_CALL_ERROR_METHOD_NOT_CONST:
			return "Attempt to call " + p_where + " on a const instance.";
	}
	return vformat("Bug: Invalid call error code %d.", int(p_error.error));
}

String engine_call_error_text(GDExtensionObjectPtr p_base, const String &p_script_path, const StringName &p_method, const Variant *const *p_args, int p_argc, const GDExtensionCallError &p_error) {
	String text;
	switch (p_error.error) {
		case GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT:
			text = p_args != nullptr ? vformat("Cannot convert argument %d from %s to %s", p_error.argument + 1, Variant::get_type_name(p_args[p_error.argument]->get_type()), Variant::get_type_name(Variant::Type(p_error.expected)))
									 : vformat("Cannot convert argument %d from [missing argptr, type unknown] to %s", p_error.argument + 1, Variant::get_type_name(Variant::Type(p_error.expected)));
			break;
		case GDEXTENSION_CALL_ERROR_TOO_MANY_ARGUMENTS:
		case GDEXTENSION_CALL_ERROR_TOO_FEW_ARGUMENTS:
			text = vformat("Method expected %d argument(s), but called with %d", p_error.expected, p_argc);
			break;
		case GDEXTENSION_CALL_ERROR_INVALID_METHOD:
			text = "Method not found";
			break;
		case GDEXTENSION_CALL_ERROR_INSTANCE_IS_NULL:
			text = "Instance is null";
			break;
		case GDEXTENSION_CALL_ERROR_METHOD_NOT_CONST:
			text = "Method not const in const instance";
			break;
		case GDEXTENSION_CALL_OK:
			return "Call OK";
		default:
			break;
	}
	String base;
	if (p_base != nullptr) {
		StringName class_name;
		gdextension_interface::object_get_class_name(p_base, gdextension_interface::library, reinterpret_cast<GDExtensionStringNamePtr>(class_name._native_ptr()));
		base = String(class_name);
		if (p_script_path.begins_with("res://") && !p_script_path.contains("::")) { // String::is_resource_file().
			base += "(" + p_script_path.get_file() + ")";
		}
		base += "::";
	}
	return "'" + base + String(p_method) + "': " + text;
}

String call_failure(GDExtensionCallError p_error, const StringName &p_method, const Variant &p_base, const Variant **p_args, int p_argc, const Variant &p_ret) {
	String method = p_method;
	const String base = debug_type_name(p_base);
	if (method == "call") {
		if (p_argc >= 1 && type_of(p_base) != Variant::CALLABLE) {
			method = String(*p_args[0]) + " (via call)";
			if (p_error.error == GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT) {
				p_error.argument += 1;
			}
		} else {
			// _get_callable_call_error(): the arguments as the callable got
			// them, its bound arguments appended.
			const Callable callable = p_base;
			const String where = vformat("function '%s (Callable)'", String(p_base));
			const int unbound = callable.get_unbound_arguments_count();
			if (p_argc - unbound < 0) {
				return vformat("Callable unbinds %d arguments, but called with %d", unbound, p_argc);
			}
			const Array bound = callable.get_bound_arguments();
			std::vector<const Variant *> arguments(p_args, p_args + (p_argc - unbound));
			for (int64_t i = 0; i < bound.size(); i++) {
				arguments.push_back(&bound[i]);
			}
			return call_error_text(where, arguments.data(), int(arguments.size()), p_ret, p_error);
		}
	} else if (method == "free") {
		if (p_error.error == GDEXTENSION_CALL_ERROR_INVALID_METHOD) {
			const RefCounted *counted = Object::cast_to<RefCounted>(p_base.get_validated_object());
			if (counted != nullptr) {
				return "Attempted to free a RefCounted object.";
			}
			if (type_of(p_base) == Variant::OBJECT) {
				return "Attempted to free a locked object (calling or emitting).";
			}
		}
	} else if (method == "call_recursive" && base == "TreeItem" && p_argc >= 1) {
		method = String(*p_args[0]) + " (via TreeItem.call_recursive)";
		if (p_error.error == GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT) {
			p_error.argument += 1;
		}
	}
	return call_error_text(vformat("function '%s' in base '%s'", method, base), p_args, p_argc, p_ret, p_error);
}

static bool read_only_property(const Object *p_object, const String &p_name);
static bool is_read_only(const Variant &p_value);

String get_named_error(const Variant &p_base, const String &p_name) {
	return vformat("Invalid access to property or key '%s' on a base object of type '%s'.", p_name, debug_type_name(p_base));
}

String set_named_error(const Variant &p_base, const String &p_name, const Variant &p_value) {
	if (is_read_only(p_base)) {
		return vformat("Invalid assignment on read-only value (on base: '%s').", debug_type_name(p_base));
	}
	if (read_only_property(p_base.get_validated_object(), p_name)) {
		return vformat(R"(Cannot set value into property "%s" (on base "%s") because it is read-only.)", p_name, debug_type_name(p_base));
	}
	return vformat("Invalid assignment of property or key '%s' with value of type '%s' on a base object of type '%s'.", p_name, debug_type_name(p_value), debug_type_name(p_base));
}

// Variant::get_operator_name(), which godot-cpp does not bind
// (core/variant/variant_op.cpp).
static const char *operator_name(Variant::Operator p_op) {
	static const char *const NAMES[Variant::OP_MAX] = { "==", "!=", "<", "<=", ">", ">=", "+", "-", "*", "/", "unary-", "unary+", "%", "**", "<<", ">>", "&", "|", "^", "~", "and", "or", "xor", "not", "in" };
	return p_op >= 0 && p_op < Variant::OP_MAX ? NAMES[p_op] : "";
}

String operator_error(Variant::Operator p_op, const Variant &p_a, const Variant &p_b) {
	Variant ret;
	bool valid = false;
	Variant::evaluate(p_op, p_a, p_b, ret, valid);
	const String op = operator_name(p_op);
	if (ret.get_type() == Variant::STRING) {
		return String(ret) + " in operator '" + op + "'.";
	}
	return vformat("Invalid operands '%s' and '%s' in operator '%s'.", Variant::get_type_name(p_a.get_type()), Variant::get_type_name(p_b.get_type()), op);
}

// One integer of a division or modulo by zero, as ARM computes it.
static int64_t release_divide(int64_t p_a, int64_t p_b, bool p_modulo) {
	if (p_b == 0) {
		return p_modulo ? p_a : 0;
	}
	return p_modulo ? int_mod(p_a, p_b) : int_div(p_a, p_b);
}

template <typename T, int N>
static Variant release_divide_vector(const Variant &p_a, const Variant &p_b, bool p_modulo) {
	const T a = p_a;
	const T b = p_b.get_type() == Variant::INT ? T() : T(p_b);
	T result;
	for (int i = 0; i < N; i++) {
		// The engine divides by an int as by an int32_t.
		const int64_t divisor = p_b.get_type() == Variant::INT ? int32_t(int64_t(p_b)) : b[i];
		result[i] = int32_t(release_divide(a[i], divisor, p_modulo));
	}
	return result;
}

// The result of the validated evaluator of the operands' types, which
// exists (OPERATOR_VALIDATED, and OPCODE_OPERATOR on the types it cached):
// Variant::evaluate()'s, through evaluate(), but where the validated
// evaluator differs (variant_op.h): it checks no zero divisor (int and int
// vector division and modulo, which only a release build caches: the
// result is ARM's, as release_divide(); an int vector by a float divides as
// float vectors), no formatting error (an engine error, the format string,
// format_validated()), and gives false with an engine error for `in` of a
// String or StringName in a freed object.
static void validated_result(Variant::Operator p_op, const Variant &p_a, const Variant &p_b, Variant &r_target) {
	const Variant::Type a_type = type_of(p_a);
	const Variant::Type b_type = type_of(p_b);
	if (p_op == Variant::OP_IN && b_type == Variant::OBJECT && (a_type == Variant::STRING || a_type == Variant::STRING_NAME) && held_object(p_b) == nullptr) {
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed.", "Invalid base object for 'in'.");
		assign(r_target, false);
		return;
	}
	if (p_op == Variant::OP_MODULE && (a_type == Variant::STRING || a_type == Variant::STRING_NAME)) {
		format_validated(p_a, p_b, r_target);
		return;
	}
	if (p_op == Variant::OP_DIVIDE && b_type == Variant::FLOAT) {
		const double b = p_b;
		switch (a_type) {
			case Variant::VECTOR2I: {
				const Vector2i a = p_a;
				r_target = Vector2(a.x, a.y) / b;
				return;
			}
			case Variant::VECTOR3I: {
				const Vector3i a = p_a;
				r_target = Vector3(a.x, a.y, a.z) / b;
				return;
			}
			case Variant::VECTOR4I: {
				const Vector4i a = p_a;
				r_target = Vector4(a.x, a.y, a.z, a.w) / b;
				return;
			}
			default:
				break;
		}
	}
	if (p_op == Variant::OP_DIVIDE || p_op == Variant::OP_MODULE) {
		const bool modulo = p_op == Variant::OP_MODULE;
		const bool by_int = b_type == Variant::INT;
		switch (a_type) {
			case Variant::INT:
				if (by_int) {
					r_target = release_divide(p_a, p_b, modulo);
					return;
				}
				break;
			case Variant::VECTOR2I:
				if (by_int || b_type == Variant::VECTOR2I) {
					r_target = release_divide_vector<Vector2i, 2>(p_a, p_b, modulo);
					return;
				}
				break;
			case Variant::VECTOR3I:
				if (by_int || b_type == Variant::VECTOR3I) {
					r_target = release_divide_vector<Vector3i, 3>(p_a, p_b, modulo);
					return;
				}
				break;
			case Variant::VECTOR4I:
				if (by_int || b_type == Variant::VECTOR4I) {
					r_target = release_divide_vector<Vector4i, 4>(p_a, p_b, modulo);
					return;
				}
				break;
			default:
				break;
		}
	}
	if (!evaluate(p_op, p_a, p_b, r_target)) {
		bool valid = false;
		Variant result;
		Variant::evaluate(p_op, p_a, p_b, result, valid);
		r_target = result;
	}
}

// evaluate_vector(), for an integer vector type.
template <typename V>
static bool int_vector_result(godot::Variant::Operator p_op, const godot::Variant &p_a, const godot::Variant &p_b, godot::Variant &r_target) {
	const V a = to_value<V>(p_a);
	switch (type_of(p_b)) {
		case godot::internal::VariantInternalType<V>::type: {
			const V b = to_value<V>(p_b);
			if (has_zero(b)) {
				return false;
			}
			assign(r_target, p_op == godot::Variant::OP_DIVIDE ? vector_div(a, b) : vector_mod(a, b));
			return true;
		}
		case godot::Variant::INT: {
			const int64_t b = to_int(p_b);
			if (b == 0) {
				return false;
			}
			assign(r_target, p_op == godot::Variant::OP_DIVIDE ? vector_div(a, b) : vector_mod(a, b));
			return true;
		}
		case godot::Variant::FLOAT: {
			// OperatorEvaluatorDivNZ<Vector2, Vector2i, double>: the vector
			// as floats (validated_result()).
			const double b = to_float(p_b);
			if (p_op != godot::Variant::OP_DIVIDE || b == 0) {
				return false;
			}
			if constexpr (std::is_same_v<V, godot::Vector2i>) {
				assign(r_target, godot::Vector2(a.x, a.y) / b);
			} else if constexpr (std::is_same_v<V, godot::Vector3i>) {
				assign(r_target, godot::Vector3(a.x, a.y, a.z) / b);
			} else {
				assign(r_target, godot::Vector4(a.x, a.y, a.z, a.w) / b);
			}
			return true;
		}
		default:
			return false;
	}
}

// evaluate_vector(), for a float maths type: / by a float or an int (and
// by the same type, `by_same`) is OperatorEvaluatorDiv (variant_op.cpp),
// `a / b` on the engine's types, as inline_operator() emits it for typed
// operands, with godot-cpp's copies of the engine's operators. It checks
// nothing, so its result is Variant::evaluate()'s in both builds.
template <typename V, bool by_same>
static bool float_math_result(Variant::Operator p_op, const Variant &p_a, const Variant &p_b, Variant &r_target) {
	if (p_op != Variant::OP_DIVIDE) {
		return false;
	}
	const V a = to_value<V>(p_a);
	switch (type_of(p_b)) {
		case Variant::FLOAT:
			assign(r_target, a / to_float(p_b));
			return true;
		case Variant::INT:
			assign(r_target, a / to_int(p_b));
			return true;
		default:
			if constexpr (by_same) {
				if (type_of(p_b) == godot::internal::VariantInternalType<V>::type) {
					assign(r_target, a / to_value<V>(p_b));
					return true;
				}
			}
			return false;
	}
}

bool evaluate_vector(Variant::Operator p_op, const Variant &p_a, const Variant &p_b, Variant &r_target) {
	switch (type_of(p_a)) {
		case Variant::VECTOR2:
			return float_math_result<Vector2, true>(p_op, p_a, p_b, r_target);
		case Variant::VECTOR3:
			return float_math_result<Vector3, true>(p_op, p_a, p_b, r_target);
		case Variant::VECTOR4:
			return float_math_result<Vector4, true>(p_op, p_a, p_b, r_target);
		case Variant::COLOR:
			return float_math_result<Color, true>(p_op, p_a, p_b, r_target);
		case Variant::QUATERNION:
			return float_math_result<Quaternion, false>(p_op, p_a, p_b, r_target);
		// Held on the heap: assign() writes into a target already holding
		// one, as the engine's validated evaluator does.
		case Variant::TRANSFORM2D:
			return float_math_result<Transform2D, false>(p_op, p_a, p_b, r_target);
		case Variant::BASIS:
			return float_math_result<Basis, false>(p_op, p_a, p_b, r_target);
		case Variant::TRANSFORM3D:
			return float_math_result<Transform3D, false>(p_op, p_a, p_b, r_target);
		case Variant::VECTOR2I:
			return int_vector_result<Vector2i>(p_op, p_a, p_b, r_target);
		case Variant::VECTOR3I:
			return int_vector_result<Vector3i>(p_op, p_a, p_b, r_target);
		case Variant::VECTOR4I:
			return int_vector_result<Vector4i>(p_op, p_a, p_b, r_target);
		default:
			return false;
	}
}

// evaluate_native_in(), for one packed array type: OperatorEvaluatorInArrayFind
// (variant_op.h), `b.find(a) != -1`, Vector::find() comparing each element
// with `a` converted to the element type (Span::find()).
template <typename A, typename V>
static bool packed_find(const Variant &p_array, const V &p_value, Variant &r_target) {
	if (packed_data_offset < 0) {
		return false;
	}
	using E = PackedElement<A>;
	const E value = E(p_value);
	const uint8_t *data = packed_elements<A>(p_array);
	const int64_t size = cow_size(data);
	bool found = false;
	for (int64_t i = 0; i < size && !found; i++) {
		E element;
		std::memcpy(&element, data + i * int64_t(sizeof(E)), sizeof(E));
		found = element == value;
	}
	assign(r_target, found);
	return true;
}

// A float searched for in an integer packed array: converted as the engine
// converts it, which C++ defines only where the truncated value fits the
// element type (`p_low` < value < `p_high`); NaN and others go to the engine.
template <typename A>
static bool packed_find_float(const Variant &p_array, double p_value, double p_low, double p_high, Variant &r_target) {
	return p_value > p_low && p_value < p_high && packed_find<A>(p_array, p_value, r_target);
}

// `a in b` for two Strings: OperatorEvaluatorInStringFind, `b.find(a) != -1`,
// String::find() finding no empty String and otherwise any run of `a`'s
// characters in `b`'s.
static bool string_has(const uint8_t *p_string, const uint8_t *p_part) {
	const int64_t size = cow_size(p_string);
	const int64_t part_size = cow_size(p_part);
	const int64_t length = size > 0 ? size - 1 : 0;
	const int64_t part_length = part_size > 0 ? part_size - 1 : 0;
	if (part_length == 0 || part_length > length) {
		return false;
	}
	const char32_t *string = reinterpret_cast<const char32_t *>(p_string);
	const char32_t *part = reinterpret_cast<const char32_t *>(p_part);
	return std::search(string, string + length, part, part + part_length) != string + length;
}

// `a in b` for a packed array `b` and an element value `a` of a type its
// evaluator takes, or Strings and StringNames (a StringName's text where
// name_string_offset is known), both builds' result, read in the engine's
// memory (packed_data_offset, string_size_native); false, computing
// nothing, for other operands.
static bool evaluate_native_in(const Variant &p_a, const Variant &p_b, Variant &r_target) {
	const Variant::Type a_type = type_of(p_a);
	// A String's characters, or a StringName's text, as
	// OperatorEvaluatorInStringFind and InArrayFind<StringName,
	// PackedStringArray> convert it to a String; false where unknown.
	const auto text = [](const Variant &p_value, const uint8_t *&r_text) {
		const Variant::Type type = type_of(p_value);
		if (type == Variant::STRING) {
			r_text = held_pointer(p_value);
			return true;
		}
		if (type == Variant::STRING_NAME && name_string_offset >= 0) {
			r_text = name_characters(p_value);
			return true;
		}
		return false;
	};
	const uint8_t *a_text;
	const uint8_t *b_text;
	switch (type_of(p_b)) {
		case Variant::STRING:
		case Variant::STRING_NAME:
			if (!string_size_native || !text(p_a, a_text) || !text(p_b, b_text)) {
				return false;
			}
			assign(r_target, string_has(b_text, a_text));
			return true;
		case Variant::PACKED_BYTE_ARRAY:
			return a_type == Variant::INT ? packed_find<PackedByteArray>(p_b, to_int(p_a), r_target)
					: a_type == Variant::FLOAT && packed_find_float<PackedByteArray>(p_b, to_float(p_a), -1.0, 256.0, r_target);
		case Variant::PACKED_INT32_ARRAY:
			return a_type == Variant::INT ? packed_find<PackedInt32Array>(p_b, to_int(p_a), r_target)
					: a_type == Variant::FLOAT && packed_find_float<PackedInt32Array>(p_b, to_float(p_a), -2147483649.0, 2147483648.0, r_target);
		case Variant::PACKED_INT64_ARRAY:
			// The low bound is the double just below -2^63, which itself converts.
			return a_type == Variant::INT ? packed_find<PackedInt64Array>(p_b, to_int(p_a), r_target)
					: a_type == Variant::FLOAT && packed_find_float<PackedInt64Array>(p_b, to_float(p_a), -9223372036854777856.0, 9223372036854775808.0, r_target);
		case Variant::PACKED_FLOAT32_ARRAY:
			return a_type == Variant::INT ? packed_find<PackedFloat32Array>(p_b, to_int(p_a), r_target)
					: a_type == Variant::FLOAT && packed_find<PackedFloat32Array>(p_b, to_float(p_a), r_target);
		case Variant::PACKED_FLOAT64_ARRAY:
			return a_type == Variant::INT ? packed_find<PackedFloat64Array>(p_b, to_int(p_a), r_target)
					: a_type == Variant::FLOAT && packed_find<PackedFloat64Array>(p_b, to_float(p_a), r_target);
		case Variant::PACKED_VECTOR2_ARRAY:
			return a_type == Variant::VECTOR2 && packed_find<PackedVector2Array>(p_b, to_value<Vector2>(p_a), r_target);
		case Variant::PACKED_VECTOR3_ARRAY:
			return a_type == Variant::VECTOR3 && packed_find<PackedVector3Array>(p_b, to_value<Vector3>(p_a), r_target);
		case Variant::PACKED_COLOR_ARRAY:
			return a_type == Variant::COLOR && packed_find<PackedColorArray>(p_b, to_value<Color>(p_a), r_target);
		case Variant::PACKED_VECTOR4_ARRAY:
			return a_type == Variant::VECTOR4 && packed_find<PackedVector4Array>(p_b, to_value<Vector4>(p_a), r_target);
		case Variant::PACKED_STRING_ARRAY: {
			if (!string_size_native || packed_data_offset < 0 || !text(p_a, a_text)) {
				return false;
			}
			const uint8_t *value = a_text;
			const uint8_t *data = packed_elements<PackedStringArray>(p_b);
			const int64_t size = cow_size(data);
			bool found = false;
			for (int64_t i = 0; i < size && !found; i++) {
				const uint8_t *element;
				std::memcpy(&element, data + i * int64_t(sizeof(element)), sizeof(element));
				found = same_string_data(element, value);
			}
			assign(r_target, found);
			return true;
		}
		default:
			return false;
	}
}

bool evaluate_at_place(Variant::Operator p_op, const Variant &p_a, const Variant &p_b, Variant &r_target, std::atomic<uint32_t> &r_place) {
	const Variant::Type a_type = type_of(p_a);
	const Variant::Type b_type = type_of(p_b);
	const uint32_t types = (uint32_t(a_type) << 8) | uint32_t(b_type);
#ifdef DEBUG_ENABLED
	// A debug build never caches a division or modulo: always the slow path.
	const bool cached_here = p_op != Variant::OP_DIVIDE && p_op != Variant::OP_MODULE;
#else
	const bool cached_here = true;
#endif
	uint32_t cached = r_place.load(std::memory_order_relaxed);
	if (cached == 0) {
		// The first run (also every run of nil with nil, whose types are 0, as in the opcode).
		if (ptr_operator(p_op, a_type, b_type) == nullptr) {
			return false; // Invalid operands: the function stops, in release too.
		}
		// Recorded even where a debug build does not cache (division and
		// modulo), for evaluate_at()'s inline path, whose results are the same.
		r_place.compare_exchange_strong(cached, types, std::memory_order_relaxed);
		cached = r_place.load(std::memory_order_relaxed); // Another thread's first run may have set it.
	}
	// String formatting on the recorded types, where cached (release builds,
	// as the opcode's): the validated evaluator's (format_validated()),
	// without the tests below for other operators and types.
	if (cached_here && cached == types && p_op == Variant::OP_MODULE && (a_type == Variant::STRING || a_type == Variant::STRING_NAME)) {
		format_validated(p_a, p_b, r_target);
		return true;
	}
	// Vectors / (and integer vectors % by no zero): both builds' result,
	// computed here (the engine's evaluators cost a call through the interface).
	if (cached == types && (p_op == Variant::OP_DIVIDE || p_op == Variant::OP_MODULE) && evaluate_vector(p_op, p_a, p_b, r_target)) {
		return true;
	}
	if (cached == types && p_op == Variant::OP_IN) {
		if (evaluate_native_in(p_a, p_b, r_target)) {
			return true;
		}
		// In anything but an object: the engine's evaluator directly, as
		// OperatorEvaluatorInStringFind, InArrayFind and InDictionaryHas
		// (and their Nil and Object variants) give Variant::evaluate() their
		// validated result (variant_op.h, CommonEvaluate), without
		// validated_result()'s and evaluate()'s tests for other operators and
		// types (measured: up to 11 % of the interpreter's time on Arrays and
		// Dictionaries, 37 % on StringNames). An object's evaluators differ
		// for a freed one (validated_result()). A failure (none on these
		// recorded types) takes the path below.
		if (b_type != Variant::OBJECT && evaluate_engine(p_op, p_a, p_b, r_target)) {
			return true;
		}
	}
	if (cached_here && cached == types) {
		validated_result(p_op, p_a, p_b, r_target);
		return true;
	}
	// The slow path: Variant::evaluate(). A debug build stops on its
	// failure; a release build keeps its value (nil, or a message) and goes on.
	if (evaluate_engine(p_op, p_a, p_b, r_target)) {
		return true;
	}
#ifdef DEBUG_ENABLED
	return false;
#else
	bool valid = false;
	Variant result;
	Variant::evaluate(p_op, p_a, p_b, result, valid);
	r_target = result;
	return true;
#endif
}

Variant call_base(void *p_instance, const ClassInfo *p_class) {
	return p_instance != nullptr ? object_variant(static_cast<InstanceHeader *>(p_instance)->owner.object()) : *intern_compiled_script(p_class);
}

// Looks up the cache's method bind on first use.
static bool resolve_bind(MethodBindCache &p_cache, String &r_error) {
	if (p_cache.method_bind() == nullptr) {
		const StringName class_name(p_cache.class_name);
		const StringName method(p_cache.method);
		p_cache.bind.store(gdextension_interface::classdb_get_method_bind(class_name._native_ptr(), method._native_ptr(), p_cache.hash), std::memory_order_relaxed);
		if (p_cache.method_bind() == nullptr) {
			r_error = vformat("Engine method '%s.%s' not found (hash %d); was the code generated for this Godot version?", p_cache.class_name, p_cache.method, p_cache.hash);
			return false;
		}
	}
	return true;
}

// Calls the method bind in `p_cache` on the engine object `p_object` (held
// by `p_base`), which is null for static methods.
// `p_base` is the receiver as the script held it, for the error message;
// null for the script's own object, of which one is built only then.
static bool call_bind(MethodBindCache &p_cache, GDExtensionObjectPtr p_object, const Variant *p_base, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
	if (!resolve_bind(p_cache, r_error)) {
		return false;
	}
	// The call constructs its result in place, so give it a nil Variant (as
	// godot-cpp's own wrappers do) rather than r_ret, which may hold a value.
	GDExtensionCallError error;
	LocalVariant result;
	Variant &ret = result.get();
	gdextension_interface::object_method_bind_call(p_cache.method_bind(), p_object, reinterpret_cast<GDExtensionConstVariantPtr *>(p_args), p_argc, &ret, &error);
	if (error.error != GDEXTENSION_CALL_OK) {
		// OPCODE_CALL_METHOD_BIND and OPCODE_CALL_NATIVE_STATIC.
		r_error = p_object != nullptr ? call_failure(error, StringName(p_cache.method), p_base != nullptr ? *p_base : object_variant(p_object), p_args, p_argc, ret)
									  : call_error_text(vformat("static function '%s' in type '%s'", p_cache.method, p_cache.class_name), p_args, p_argc, ret, error);
		return false;
	}
	assign(r_ret, std::move(ret));
	return true;
}

bool call_super_native(MethodBindCache &p_cache, GDExtensionObjectPtr p_self, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
	if (!resolve_bind(p_cache, r_error)) {
		return false;
	}
	GDExtensionCallError error;
	LocalVariant result;
	Variant &ret = result.get();
	gdextension_interface::object_method_bind_call(p_cache.method_bind(), p_self, reinterpret_cast<GDExtensionConstVariantPtr *>(p_args), p_argc, &ret, &error);
	if (error.error != GDEXTENSION_CALL_OK) {
		// OPCODE_CALL_SELF_BASE: `function 'name'`, no base.
		r_error = call_error_text(vformat("function '%s'", p_cache.method), p_args, p_argc, ret, error);
		return false;
	}
	assign(r_ret, std::move(ret));
	return true;
}

// As GDScript::callp() first: a function of the script or a base script,
// called if static, else refused. False if it has none.
static bool call_script_function(const CompiledClass *p_compiled, const StringName &p_method, const Variant **p_args, int p_argc, Variant &r_ret, GDExtensionCallError &r_error) {
	const MethodDesc *const *method = p_compiled->methods.getptr(p_method);
	if (method == nullptr) {
		return false;
	}
	r_error = {};
	if (((*method)->flags & METHOD_FLAG_STATIC) == 0) {
		r_error.error = GDEXTENSION_CALL_ERROR_INVALID_METHOD;
		r_ret = "Can't call non-static function '" + String(p_method) + "' in script.";
		return true;
	}
	(*method)->fn(nullptr, p_args, p_argc, &r_ret, r_error);
	return true;
}

bool call_held_script_function(const Variant &p_base, const StringName &p_method, const Variant **p_args, int p_argc, Variant &r_ret, GDExtensionCallError &r_error) {
	const CompiledClass *compiled = GDNCScript::compiled_class_of(held_object(p_base));
	return compiled != nullptr && call_script_function(compiled, p_method, p_args, p_argc, r_ret, r_error);
}

bool call_script_static(const Variant &p_base, const StringName &p_method, const Variant **p_args, int p_argc, Variant &r_ret, GDExtensionCallError &r_error) {
	const GDExtensionObjectPtr object = held_object(p_base);
	const CompiledClass *compiled = object != nullptr ? GDNCScript::compiled_class_of(object) : nullptr;
	if (compiled == nullptr) {
		return false;
	}
	// new() is the script's own (GDNCScript::_new()); a failure there, such
	// as an abstract class, is final, as GDScript::callp() decides it
	// before trying the native base.
	if (p_method == StringName("new")) {
		return false;
	}
	// As GDScript::callp(), after the engine found no method of the script
	// object itself: a function of the script or a base script, then the
	// engine class at the root of the hierarchy (its static methods).
	if (call_script_function(compiled, p_method, p_args, p_argc, r_ret, r_error)) {
		return true;
	}
	r_error = {};
	Variant native = *intern_native_class(compiled->info->base_type);
	native.callp(p_method, p_args, p_argc, r_ret, r_error);
	return true;
}

// `script.call(&"name", ...)` and `script.callv(&"name", [...])` on a compiled
// script: its static function, as GDScript::callp() checks those before the
// engine's methods. Returns false if `p_method` is neither, or the script has
// no such static function.
static bool call_script_static_by_name(const char *p_method, const Variant &p_base, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
	const bool callv = strcmp(p_method, "callv") == 0;
	if ((!callv && strcmp(p_method, "call") != 0) || p_argc < 1 || p_argc > (callv ? 2 : INT_MAX)) {
		return false;
	}
	// A compiled script always has its wrapper; any other object gets none.
	const GDNCScript *script = Object::cast_to<GDNCScript>(existing_wrapper(held_object(p_base)));
	if (script == nullptr) {
		return false;
	}
	const Variant &name = *p_args[0];
	if (name.get_type() != Variant::STRING_NAME && name.get_type() != Variant::STRING) {
		return false;
	}
	// The script object's own methods (get_path(), can_instantiate()...)
	// are the engine's, as GDScript::callp() asks Script::callp() before
	// the native base.
	if (script->get_compiled_class() != nullptr && !script->get_compiled_class()->methods.has(name) && ClassDBSingleton::get_singleton()->class_has_method(script->get_class(), name)) {
		return false;
	}
	std::vector<const Variant *> arguments;
	Array array;
	if (callv) {
		if (p_argc < 2 || p_args[1]->get_type() != Variant::ARRAY) {
			return false;
		}
		array = *p_args[1];
		for (int i = 0; i < array.size(); i++) {
			arguments.push_back(&array[i]);
		}
	} else {
		arguments.assign(p_args + 1, p_args + p_argc);
	}
	GDExtensionCallError error;
	if (!call_script_static(p_base, name, arguments.data(), arguments.size(), r_ret, error)) {
		return false;
	}
	if (error.error != GDEXTENSION_CALL_OK) {
		r_error = call_failure(error, StringName(p_method), p_base, p_args, p_argc, r_ret);
	}
	return true;
}

// The receiver of an engine method call: validated in debug builds; read
// straight from the Variant in release builds, as the interpreter does
// (OPCODE_CALL_METHOD_BIND and OPCODE_CALL_METHOD_BIND_VALIDATED_RETURN in
// gdscript_vm.cpp), so calling a method on a freed object is undefined
// behaviour there in both. Null for null, which is reported.
static GDExtensionObjectPtr call_receiver(const Variant &p_base) {
#ifdef DEBUG_ENABLED
	return held_object(p_base);
#else
	if (type_of(p_base) != Variant::OBJECT) {
		return nullptr;
	}
	GDExtensionObjectPtr object; // Variant::ObjData: the ObjectID, then the Object pointer.
	std::memcpy(&object, reinterpret_cast<const uint8_t *>(p_base._native_ptr()) + 16, sizeof(object));
	return object;
#endif
}

bool call_method_bind(MethodBindCache &p_cache, const Variant &p_base, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
	GDExtensionObjectPtr object = call_receiver(p_base);
	if (object == nullptr) {
		r_error = method_bind_error(p_cache, p_base);
		return false;
	}
	int8_t script_call = p_cache.script_call.load(std::memory_order_relaxed);
	if (script_call < 0) {
		script_call = strcmp(p_cache.method, "call") == 0 || strcmp(p_cache.method, "callv") == 0;
		p_cache.script_call.store(script_call, std::memory_order_relaxed);
	}
	if (script_call && call_script_static_by_name(p_cache.method, p_base, p_args, p_argc, r_ret, r_error)) {
		return r_error.is_empty();
	}
	return call_bind(p_cache, object, &p_base, p_args, p_argc, r_ret, r_error);
}

bool call_method_bind(MethodBindCache &p_cache, GDExtensionObjectPtr p_self, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
	return call_bind(p_cache, p_self, nullptr, p_args, p_argc, r_ret, r_error);
}

// Calls the cache's method bind on an engine object with native arguments.
static bool ptrcall_bind(MethodBindCache &p_cache, GDExtensionObjectPtr p_object, const void **p_args, void *r_ret) {
	if (p_object == nullptr) {
		return false;
	}
	GDExtensionMethodBindPtr bind = p_cache.method_bind();
	if (bind == nullptr) {
		String error;
		if (!resolve_bind(p_cache, error)) {
			return false;
		}
		bind = p_cache.method_bind();
	}
	gdextension_interface::object_method_bind_ptrcall(bind, p_object, p_args, r_ret);
	return true;
}

bool ptrcall_method_bind(MethodBindCache &p_cache, GDExtensionObjectPtr p_base, const void **p_args, void *r_ret) {
	return ptrcall_bind(p_cache, p_base, p_args, r_ret);
}

Variant object_variant(GDExtensionObjectPtr p_object) {
	static const GDExtensionVariantFromTypeConstructorFunc construct = gdextension_interface::get_variant_from_type_constructor(GDEXTENSION_VARIANT_TYPE_OBJECT);
	LocalVariant value;
	construct(value.get()._native_ptr(), &p_object);
	return std::move(value.get()); // godot-cpp's move leaves `value` nil (its zeroed bytes).
}

bool ptrcall_method_bind(MethodBindCache &p_cache, const Variant &p_base, const void **p_args, void *r_ret) {
	return ptrcall_bind(p_cache, call_receiver(p_base), p_args, r_ret);
}

// Whether no extension class other than GDNC's own is `p_class` or extends
// it. Object::get()/set() ask an extension instance's own _get/_set before
// the engine class's getters and setters, so where such a class could be
// the object's class, only the lookup by name is exact. GDNC's classes
// (named GDNC*) define no _get/_set.
static bool no_extension_accessors(const char *p_class) {
	ClassDBSingleton *class_db = ClassDBSingleton::get_singleton();
	const StringName class_name(p_class);
	PackedStringArray classes = class_db->get_inheriters_from_class(class_name);
	classes.push_back(class_name);
	for (const String &name : classes) {
		const ClassDBSingleton::APIType api = class_db->class_get_api_type(name);
		if ((api == ClassDBSingleton::API_EXTENSION || api == ClassDBSingleton::API_EDITOR_EXTENSION) && !name.begins_with("GDNC")) {
			return false;
		}
	}
	return true;
}

// Whether a property access on `p_base` may skip Object::get()/set(): the
// call site's class allows it (no_extension_accessors()), and the object's
// script, if any, has no `p_hook` (_get or _set). Script members cannot
// share an engine property's name (the analyser rejects that), so the
// script instance answers such a name only through that hook.
static bool direct_property(PropertyCache &p_cache, GDExtensionObjectPtr p_base, const StringName &p_hook) {
	if (p_base == nullptr) {
		return false;
	}
	int8_t direct = p_cache.direct.load(std::memory_order_relaxed);
	if (direct < 0) {
		String error;
		direct = resolve_bind(p_cache.accessor, error) && no_extension_accessors(p_cache.accessor.class_name) ? 1 : 0;
		p_cache.direct.store(direct, std::memory_order_relaxed);
	}
	if (direct != 1) {
		return false;
	}
	// object_has_script_method() is false without a script instance, which
	// is read natively where its offset is known (InstanceLookup), and for
	// a GDNC one is its class's answer (instance_has_method()), found here
	// without the trip through the engine.
	const int32_t offset = instance_lookup.script_instance_offset.load(std::memory_order_acquire);
	if (offset >= 0) {
		const void *script_instance;
		std::memcpy(&script_instance, static_cast<const uint8_t *>(p_base) + offset, sizeof(script_instance));
		if (script_instance == nullptr) {
			return true;
		}
	}
	if (const CompiledClass *compiled = instance_class(p_base)) {
		return !compiled->methods_by_id.has(name_id(&p_hook));
	}
	return !gdextension_interface::object_has_script_method(p_base, p_hook._native_ptr());
}

bool get_native_property(PropertyCache &p_cache, GDExtensionObjectPtr p_base, void *r_value) {
	static const StringName hook("_get");
	if (!direct_property(p_cache, p_base, hook)) {
		return false;
	}
	gdextension_interface::object_method_bind_ptrcall(p_cache.accessor.method_bind(), p_base, nullptr, r_value);
	return true;
}

bool set_native_property(PropertyCache &p_cache, GDExtensionObjectPtr p_base, const void *p_value) {
	static const StringName hook("_set");
	if (!direct_property(p_cache, p_base, hook)) {
		return false;
	}
	const void *args[] = { p_value };
	gdextension_interface::object_method_bind_ptrcall(p_cache.accessor.method_bind(), p_base, args, nullptr);
	return true;
}

bool get_indexed_property(PropertyCache &p_cache, GDExtensionObjectPtr p_base, int64_t p_index, void *r_value) {
	static const StringName hook("_get");
	if (!direct_property(p_cache, p_base, hook)) {
		return false;
	}
	const void *args[] = { &p_index };
	gdextension_interface::object_method_bind_ptrcall(p_cache.accessor.method_bind(), p_base, args, r_value);
	return true;
}

bool set_indexed_property(PropertyCache &p_cache, GDExtensionObjectPtr p_base, int64_t p_index, const void *p_value) {
	static const StringName hook("_set");
	if (!direct_property(p_cache, p_base, hook)) {
		return false;
	}
	const void *args[] = { &p_index, p_value };
	gdextension_interface::object_method_bind_ptrcall(p_cache.accessor.method_bind(), p_base, args, nullptr);
	return true;
}

String method_bind_error(const MethodBindCache &p_cache, const Variant &p_base) {
	if (p_cache.method_bind() == nullptr) {
		String error;
		MethodBindCache lookup = { p_cache.class_name, p_cache.method, p_cache.hash, nullptr };
		if (!resolve_bind(lookup, error)) {
			return error;
		}
	}
	// METHOD_CALL_ON_FREED_INSTANCE_ERROR and METHOD_CALL_ON_NULL_VALUE_ERROR.
	return vformat(is_freed(p_base) ? "Cannot call method '%s' on a previously freed instance." : "Cannot call method '%s' on a null value.", p_cache.method);
}

void call_utility(UtilityCache &p_cache, const void *const *p_args, int p_argc, void *r_ret) {
	GDExtensionPtrUtilityFunction function = p_cache.function.load(std::memory_order_relaxed);
	if (function == nullptr) {
		const StringName name(p_cache.name);
		function = gdextension_interface::variant_get_ptr_utility_function(name._native_ptr(), p_cache.hash);
		p_cache.function.store(function, std::memory_order_relaxed);
		ERR_FAIL_NULL_MSG(function, vformat("Utility function '%s' not found (hash %d); was the code generated for this Godot version?", p_cache.name, p_cache.hash));
	}
	function(r_ret, p_args, p_argc);
}

bool call_static_method_bind(MethodBindCache &p_cache, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
	return call_bind(p_cache, nullptr, nullptr, p_args, p_argc, r_ret, r_error);
}

bool is_void_method(const Variant &p_base, const char *p_method) {
	const GDExtensionObjectPtr object = held_object(p_base);
	if (object == nullptr) {
		return false;
	}
	// Object::get_class() through its method bind: no godot-cpp wrapper.
	static MethodBindCache get_class = { "Object", "get_class", INT64_C(201670096), nullptr };
	String class_name;
	ptrcall_method_bind(get_class, object, nullptr, &class_name);
	// Asked after every nil result of a call by name of such a method (debug
	// builds), so each class's answer is looked up once.
	// Standard containers: a static of godot-cpp values would be destroyed
	// after the engine at exit.
	static std::mutex known_mutex;
	static std::unordered_map<std::string, bool> known;
	const std::string key = std::string(class_name.utf8().get_data()) + "." + p_method;
	{
		std::lock_guard<std::mutex> lock(known_mutex);
		if (const auto found = known.find(key); found != known.end()) {
			return found->second;
		}
	}
	const StringName method = StringName(String::utf8(p_method));
	bool is_void = false;
	const TypedArray<Dictionary> methods = ClassDBSingleton::get_singleton()->class_get_method_list(class_name, false);
	for (int i = 0; i < methods.size(); i++) {
		const Dictionary info = methods[i];
		if (StringName(info["name"]) == method) {
			// A method bind, as ClassDB::get_method() finds: the list also
			// holds the class's virtual methods (`_ready`), which have none.
			const Dictionary ret = info["return"];
			is_void = !(int(info["flags"]) & METHOD_FLAG_VIRTUAL) && int(ret["type"]) == Variant::NIL && !(int(ret["usage"]) & PROPERTY_USAGE_NIL_IS_VARIANT);
			break;
		}
	}
	std::lock_guard<std::mutex> lock(known_mutex);
	known.emplace(key, is_void);
	return is_void;
}

bool call_builtin_static(Variant::Type p_type, const StringName &p_method, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
	GDExtensionCallError error;
	LocalVariant result;
	Variant &ret = result.get();
	Variant::callp_static(p_type, p_method, p_args, p_argc, ret, error);
	if (error.error != GDEXTENSION_CALL_OK) {
		r_error = call_error_text(vformat("static function '%s' in type '%s'", p_method, Variant::get_type_name(p_type)), p_args, p_argc, ret, error);
		return false;
	}
	assign(r_ret, std::move(ret));
	return true;
}

GDNCScript *compiled_script(const Variant &p_script) {
	// A Variant holding a script holds a reference: its object is live, and,
	// for a compiled one, has its wrapper (existing_wrapper(), no new one).
	return Object::cast_to<GDNCScript>(existing_wrapper(held_object(p_script)));
}

bool script_new(const Variant &p_script, const Variant *const *p_args, int p_argc, Variant &r_ret, String &r_error) {
	return script_new(p_script, compiled_script(p_script), p_args, p_argc, r_ret, r_error);
}

bool script_new(const Variant &p_script, GDNCScript *p_compiled, const Variant *const *p_args, int p_argc, Variant &r_ret, String &r_error) {
	GDExtensionCallError error = {};
	const Variant **args = const_cast<const Variant **>(p_args);
	if (p_compiled == nullptr) {
		// Not a compiled script: a GDScript made at runtime from source
		// (GDScript.new() + reload()), which keeps its own new().
		Variant script = p_script;
		Variant ret;
		script.callp("new", args, p_argc, ret, error);
		r_ret = ret;
		if (error.error != GDEXTENSION_CALL_OK) {
			r_error = call_failure(error, StringName("new"), p_script, args, p_argc, ret);
			return false;
		}
		return true;
	}
	// Empty unless it fails, so no engine call to make or destroy it.
	LocalString message_storage;
	String &message = message_storage.get();
	if (!call_new(p_compiled, p_args, p_argc, r_ret, error, message)) {
		// As GDScript::_new() fails: the message as the call's return value.
		if (!message.is_empty()) {
			r_ret = message;
		}
		r_error = call_failure(message.is_empty() ? error : GDExtensionCallError{ GDEXTENSION_CALL_ERROR_INVALID_METHOD, 0, 0 }, StringName("new"), p_script, args, p_argc, message);
		return false;
	}
	return true;
}

bool construct(Variant::Type p_type, const Variant &p_value, Variant &r_ret) {
	if (type_of(p_value) == p_type) {
		assign(r_ret, p_value); // Some constructors copy (packed arrays); the interpreter skips them too.
		return true;
	}
	// The constructor writes its result in place, so give it a nil Variant.
	LocalVariant result;
	const GDExtensionConstVariantPtr args[] = { &p_value };
	GDExtensionCallError error;
	gdextension_interface::variant_construct(GDExtensionVariantType(p_type), &result.get(), args, 1, &error);
	if (error.error != GDEXTENSION_CALL_OK) {
		return false;
	}
	assign(r_ret, std::move(result.get()));
	return true;
}

// `Callable(Script, &"function")` for a static function of a compiled
// script: the engine calls a Callable through its object, and a script
// object's static functions are answered by GDScript::callp(), which an
// extension's script cannot override. The function's own Callable
// (make_static_callable(), as `Script.function` makes it) calls it, and is
// equal to it. False, with `r_ret` untouched, for anything else.
static bool static_function_callable(const Variant **p_args, int p_argc, Variant &r_ret) {
	if (p_argc != 2 || (type_of(*p_args[1]) != Variant::STRING_NAME && type_of(*p_args[1]) != Variant::STRING)) {
		return false;
	}
	const GDExtensionObjectPtr object = held_object(*p_args[0]);
	const GDNCScript *script = object != nullptr ? Object::cast_to<GDNCScript>(existing_wrapper(object)) : nullptr;
	if (script == nullptr || script->get_compiled_class() == nullptr) {
		return false;
	}
	const MethodDesc *const *method = script->get_compiled_class()->methods.getptr(StringName(*p_args[1]));
	if (method == nullptr || ((*method)->flags & METHOD_FLAG_STATIC) == 0) {
		return false;
	}
	r_ret = make_static_callable((*method)->fn, script->get_compiled_class()->info, (*method)->name, (*method)->argc);
	return true;
}

Variant method_callable(const Variant &p_object, const StringName &p_method) {
	const Variant method = p_method;
	const Variant *args[] = { &p_object, &method };
	Variant callable;
	String error;
	construct_call(Variant::CALLABLE, args, 2, callable, error);
	return callable;
}

bool construct_call(Variant::Type p_type, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
	if (p_type == Variant::CALLABLE && static_function_callable(p_args, p_argc, r_ret)) {
		return true;
	}
	// A value of the type already (`Basis(b)` of an untyped b holding one):
	// a copy, as Variant::construct()'s copy constructor makes it and
	// assign() makes it (as cast_builtin()); not a packed array, whose copy
	// gets its own PackedArrayRef where a Variant copy shares it.
	if (p_argc == 1 && type_of(*p_args[0]) == p_type && !is_packed_array(p_type) && p_type != Variant::OBJECT) {
		assign(r_ret, *p_args[0]);
		return true;
	}
	LocalVariant result;
	GDExtensionCallError error;
	gdextension_interface::variant_construct(GDExtensionVariantType(p_type), &result.get(), reinterpret_cast<const GDExtensionConstVariantPtr *>(p_args), p_argc, &error);
	if (error.error != GDEXTENSION_CALL_OK) {
		r_error = call_error_text(vformat("'%s' constructor", Variant::get_type_name(p_type)), p_args, p_argc, result.get(), error);
		return false;
	}
	assign(r_ret, std::move(result.get()));
	return true;
}

void type_adjust(Variant &r_value, Variant::Type p_type) {
	if (r_value.get_type() != p_type) {
		String error;
		construct_call(p_type, nullptr, 0, r_value, error);
	}
}

bool cast_builtin(const Variant &p_value, Variant::Type p_type, Variant &r_ret, String &r_error) {
	if (is_freed(p_value)) {
		r_error = "Trying to cast a freed object.";
		return false;
	}
	// A value of the type already: Variant::construct() copies it, as
	// assign() does (an Array or Dictionary shared). Not a packed array:
	// its copy gets its own PackedArrayRef, which a Variant copy shares.
	if (type_of(p_value) == p_type && !is_packed_array(p_type)) {
		assign(r_ret, p_value);
		return true;
	}
	const Variant *args[] = { &p_value };
	if (!construct_call(p_type, args, 1, r_ret, r_error)) {
		r_error = vformat("Invalid cast: could not convert value to '%s'.", Variant::get_type_name(p_type));
		return false;
	}
	return true;
}

bool cast_native(const Variant &p_value, const StringName &p_class, Variant &r_ret, String &r_error) {
	const GDExtensionObjectPtr object = held_object(p_value);
	if (object == nullptr && is_freed(p_value)) {
		r_error = "Trying to cast a freed object.";
		return false;
	}
	if (type_of(p_value) != Variant::OBJECT && type_of(p_value) != Variant::NIL) {
		r_error = "Invalid cast: can't convert a non-object value to an object type.";
		return false;
	}
	if (object != nullptr && !is_engine_class(object, p_class)) {
		clear(r_ret);
	} else {
		assign(r_ret, p_value);
	}
	return true;
}

// The GDNCScript of compiled class `p_class`, for typing a container with it.
static const Variant &script_resource(const ClassInfo *p_class) {
	return p_class != nullptr ? *intern_compiled_script(p_class) : nil_variant.get();
}

// GDScriptDataType::is_type_exact() for an element type.
static bool is_element_type(uint32_t p_builtin, const StringName &p_class, const Variant &p_script, ElementType p_expected) {
	if (p_builtin != uint32_t(p_expected.type) || p_class != *p_expected.class_name) {
		return false;
	}
	// A script is reference-counted, so held_object() needs no engine call,
	// and a GDNCScript, an extension object, already has its wrapper.
	const GDExtensionObjectPtr object = held_object(p_script);
	if (p_expected.script == nullptr) {
		// No script: a null object, which godot-cpp's == does not equate with nil.
		return object == nullptr;
	}
	// The usual case, the class's own script, compared without the lookup
	// below, which takes a lock in the engine (the script's instance binding).
	if (object != nullptr && object == held_object(*intern_compiled_script(p_expected.script))) {
		return true;
	}
	const GDNCScript *script = object != nullptr ? Object::cast_to<GDNCScript>(existing_wrapper(object)) : nullptr;
	return script != nullptr && script->get_compiled_class() != nullptr && script->get_compiled_class()->info == p_expected.script;
}

bool is_typed_array(const Variant &p_value, ElementType p_element) {
	if (type_of(p_value) != Variant::ARRAY) {
		return false;
	}
	const Array &array = *internal_value<Array>(p_value); // In place: no copy, no reference.
	return array.is_typed() && is_element_type(array.get_typed_builtin(), array.get_typed_class_name(), array.get_typed_script(), p_element);
}

bool is_typed_dictionary(const Variant &p_value, ElementType p_key, ElementType p_value_type) {
	if (type_of(p_value) != Variant::DICTIONARY) {
		return false;
	}
	// As GDScriptDataType::is_type(): the dictionary must be typed, and only
	// its typed parts are compared.
	const Dictionary &dictionary = *internal_value<Dictionary>(p_value); // In place: no copy, no reference.
	if (!dictionary.is_typed()) {
		return false;
	}
	if (dictionary.is_typed_key() && !is_element_type(dictionary.get_typed_key_builtin(), dictionary.get_typed_key_class_name(), dictionary.get_typed_key_script(), p_key)) {
		return false;
	}
	return !dictionary.is_typed_value() || is_element_type(dictionary.get_typed_value_builtin(), dictionary.get_typed_value_class_name(), dictionary.get_typed_value_script(), p_value_type);
}

bool is_exactly_typed_dictionary(const Variant &p_value, ElementType p_key, ElementType p_value_type) {
	if (type_of(p_value) != Variant::DICTIONARY) {
		return false;
	}
	const Dictionary dictionary = p_value;
	return is_element_type(dictionary.get_typed_key_builtin(), dictionary.get_typed_key_class_name(), dictionary.get_typed_key_script(), p_key) &&
			is_element_type(dictionary.get_typed_value_builtin(), dictionary.get_typed_value_class_name(), dictionary.get_typed_value_script(), p_value_type);
}

Variant typed_example(ElementType p_element) {
	return typed_array(Array(), p_element);
}

Variant typed_example(ElementType p_key, ElementType p_value) {
	return typed_dictionary(Dictionary(), p_key, p_value);
}

bool is_typed_array(const Variant &p_value, const Variant &p_example) {
	// is_same_typed() is false for an untyped Array, as the example is typed.
	return type_of(p_value) == Variant::ARRAY && internal_value<Array>(p_value)->is_same_typed(*internal_value<Array>(p_example));
}

bool is_typed_dictionary(const Variant &p_value, const Variant &p_example) {
	if (type_of(p_value) != Variant::DICTIONARY) {
		return false;
	}
	// As is_typed_dictionary() above: only the typed parts are compared.
	const Dictionary &dictionary = *internal_value<Dictionary>(p_value);
	const Dictionary &example = *internal_value<Dictionary>(p_example);
	if (!dictionary.is_typed()) {
		return false;
	}
	if (dictionary.is_typed_key() && !dictionary.is_same_typed_key(example)) {
		return false;
	}
	return !dictionary.is_typed_value() || dictionary.is_same_typed_value(example);
}

bool is_exactly_typed_dictionary(const Variant &p_value, const Variant &p_example) {
	return type_of(p_value) == Variant::DICTIONARY && internal_value<Dictionary>(p_value)->is_same_typed(*internal_value<Dictionary>(p_example));
}

bool is_typed_array(const Variant &p_value, TypedExample p_example, ElementType p_element) {
	return type_of(p_value) == Variant::ARRAY && (is_typed_array(p_value, p_example()) || is_typed_array(p_value, p_element));
}

bool is_typed_dictionary(const Variant &p_value, TypedExample p_example, ElementType p_key, ElementType p_value_type) {
	return type_of(p_value) == Variant::DICTIONARY && (is_typed_dictionary(p_value, p_example()) || is_typed_dictionary(p_value, p_key, p_value_type));
}

bool is_exactly_typed_dictionary(const Variant &p_value, TypedExample p_example, ElementType p_key, ElementType p_value_type) {
	return type_of(p_value) == Variant::DICTIONARY && (is_exactly_typed_dictionary(p_value, p_example()) || is_exactly_typed_dictionary(p_value, p_key, p_value_type));
}

bool typed_array_argument(const Variant &p_value, ElementType p_element, TypedExample p_example, Variant &r_ret) {
	if (type_of(p_value) == Variant::ARRAY && is_typed_array(p_value, p_example())) {
		assign(r_ret, p_value);
		return true;
	}
	return typed_array_argument(p_value, p_element, r_ret);
}

bool typed_dictionary_argument(const Variant &p_value, ElementType p_key, ElementType p_value_type, TypedExample p_example, Variant &r_ret) {
	if (type_of(p_value) == Variant::DICTIONARY && is_typed_dictionary(p_value, p_example())) {
		assign(r_ret, p_value);
		return true;
	}
	return typed_dictionary_argument(p_value, p_key, p_value_type, r_ret);
}

bool typed_array_argument(const Variant &p_value, ElementType p_element, Variant &r_ret) {
	if (is_typed_array(p_value, p_element)) {
		assign(r_ret, p_value);
		return true;
	}
	if (type_of(p_value) == Variant::ARRAY || !Variant::can_convert_strict(type_of(p_value), Variant::ARRAY)) {
		return false;
	}
	assign(r_ret, typed_array(Array(p_value), p_element));
	return true;
}

bool typed_array_argument(const Variant &p_value, ElementType p_element, const Variant &p_example, Variant &r_ret) {
	if (is_typed_array(p_value, p_example)) {
		assign(r_ret, p_value);
		return true;
	}
	if (type_of(p_value) == Variant::ARRAY || !Variant::can_convert_strict(type_of(p_value), Variant::ARRAY)) {
		return false;
	}
	assign(r_ret, typed_array(Array(p_value), p_element));
	return true;
}

bool typed_dictionary_argument(const Variant &p_value, ElementType p_key, ElementType p_value_type, const Variant &p_example, Variant &r_ret) {
	if (is_typed_dictionary(p_value, p_example)) {
		assign(r_ret, p_value);
		return true;
	}
	if (type_of(p_value) == Variant::DICTIONARY || !Variant::can_convert_strict(type_of(p_value), Variant::DICTIONARY)) {
		return false;
	}
	assign(r_ret, typed_dictionary(Dictionary(p_value), p_key, p_value_type));
	return true;
}

bool typed_dictionary_argument(const Variant &p_value, ElementType p_key, ElementType p_value_type, Variant &r_ret) {
	if (is_typed_dictionary(p_value, p_key, p_value_type)) {
		assign(r_ret, p_value);
		return true;
	}
	if (type_of(p_value) == Variant::DICTIONARY || !Variant::can_convert_strict(type_of(p_value), Variant::DICTIONARY)) {
		return false;
	}
	assign(r_ret, typed_dictionary(Dictionary(p_value), p_key, p_value_type));
	return true;
}

// OPCODE_CONSTRUCT_TYPED_ARRAY: the typed Array, sized, then each element
// set, which converts it or refuses it (leaving nil in its place, with the
// engine's error).
Variant typed_array(const Array &p_elements, ElementType p_element) {
	Array array;
	array.set_typed(p_element.type, *p_element.class_name, script_resource(p_element.script));
	array.resize(p_elements.size());
	for (int64_t i = 0; i < p_elements.size(); i++) {
		array.set(i, p_elements[i]);
	}
	return array;
}

// OPCODE_CONSTRUCT_TYPED_DICTIONARY: the typed Dictionary, then each entry
// set, in order, which converts or refuses its key and value.
Variant typed_dictionary(const Dictionary &p_entries, ElementType p_key, ElementType p_value) {
	Dictionary dictionary;
	dictionary.set_typed(p_key.type, *p_key.class_name, script_resource(p_key.script), p_value.type, *p_value.class_name, script_resource(p_value.script));
	const Array keys = p_entries.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		dictionary.set(keys[i], p_entries[keys[i]]);
	}
	return dictionary;
}

// The interpreter's way of naming an index in messages.
static String index_text(const Variant &p_index) {
	const String text = p_index;
	return text.is_empty() ? vformat("of type '%s'", debug_type_name(p_index)) : "'" + text + "'";
}

// The engine constructs the result in place over its destination without
// destroying it, which is safe straight into `r_target` when that holds a
// trivial value (plain bytes, saved for the failure case) and is not also
// an operand; otherwise into a nil local, then moved.
bool evaluate_engine(Variant::Operator p_op, const Variant &p_a, const Variant &p_b, Variant &r_target) {
	// Two Strings or two StringNames, compared natively as their evaluators
	// compare them (OperatorEvaluatorEqual: same_string(), same_name()).
	// Two packed arrays of one type too (packed_equal()). The types compared
	// first, then one test against all of these, so that other operands take
	// no more tests than before (measured: one more made Vector2 == and
	// StringName == String 5 % slower). Two objects too, compared as
	// OperatorEvaluatorEqualObject does: their validated objects, so that
	// two freed ones are equal.
	constexpr uint64_t NATIVE_EQUAL = (uint64_t(1) << Variant::STRING) | (uint64_t(1) << Variant::STRING_NAME) | (uint64_t(1) << Variant::OBJECT) | (uint64_t(1) << Variant::PACKED_BYTE_ARRAY) |
			(uint64_t(1) << Variant::PACKED_INT32_ARRAY) | (uint64_t(1) << Variant::PACKED_INT64_ARRAY) | (uint64_t(1) << Variant::PACKED_FLOAT32_ARRAY) |
			(uint64_t(1) << Variant::PACKED_FLOAT64_ARRAY) | (uint64_t(1) << Variant::PACKED_STRING_ARRAY) | (uint64_t(1) << Variant::PACKED_VECTOR2_ARRAY) |
			(uint64_t(1) << Variant::PACKED_VECTOR3_ARRAY) | (uint64_t(1) << Variant::PACKED_COLOR_ARRAY) | (uint64_t(1) << Variant::PACKED_VECTOR4_ARRAY);
	static_assert(Variant::VARIANT_MAX <= 64);
	const Variant::Type type = type_of(p_a);
	if (type == type_of(p_b) && ((NATIVE_EQUAL >> type) & 1) && (p_op == Variant::OP_EQUAL || p_op == Variant::OP_NOT_EQUAL)) {
		bool same = false;
		bool native = true; // Packed arrays without their layout: the engine's, below.
		if (type == Variant::STRING || type == Variant::STRING_NAME) {
			same = type == Variant::STRING ? same_string(*internal_pointer<String>(p_a), *internal_pointer<String>(p_b)) : same_name(*internal_pointer<StringName>(p_a), *internal_pointer<StringName>(p_b));
		} else if (type == Variant::OBJECT) {
			same = held_object(p_a) == held_object(p_b);
		} else {
			native = packed_equal(p_a, p_b, same);
		}
		if (native) {
			assign(r_target, same == (p_op == Variant::OP_EQUAL));
			return true;
		}
	}
	if (is_trivial(type_of(r_target)) && &r_target != &p_a && &r_target != &p_b) {
		uint8_t old[sizeof(Variant)];
		std::memcpy(old, r_target._native_ptr(), sizeof(old));
		GDExtensionBool valid = false;
		gdextension_interface::variant_evaluate(GDExtensionVariantOperator(p_op), p_a._native_ptr(), p_b._native_ptr(), r_target._native_ptr(), &valid);
		if (!valid) {
			r_target.clear(); // The engine's failure value (nil, or an error message).
			std::memcpy(r_target._native_ptr(), old, sizeof(old));
		}
		return valid;
	}
	LocalVariant result;
	bool valid = false;
	Variant::evaluate(p_op, p_a, p_b, result.get(), valid);
	if (valid) {
		assign(r_target, std::move(result.get()));
	}
	return valid;
}

void format_validated(const Variant &p_format, const Variant &p_values, Variant &r_target) {
	// The engine constructs the result over its destination without
	// releasing it: straight into `r_target` where that holds a trivial
	// value and is no operand (as evaluate_engine()), else into a nil
	// LocalVariant, then moved (a godot::Variant's constructor and
	// destructor were engine calls).
	LocalVariant result;
	const bool direct = is_trivial(type_of(r_target)) && &r_target != &p_format && &r_target != &p_values;
	Variant &formatted = direct ? r_target : result.get();
	GDExtensionBool valid = false;
	gdextension_interface::variant_evaluate(GDEXTENSION_VARIANT_OP_MODULE, p_format._native_ptr(), p_values._native_ptr(), formatted._native_ptr(), &valid);
	if (!valid) {
		// `formatted` holds the formatting error's text.
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed.", vformat("String formatting error: %s.", formatted));
		r_target = String(p_format);
		return;
	}
	if (!direct) {
		assign(r_target, std::move(result.get()));
	}
}

// PackedByteArray to PackedFloat64Array, consecutive in Variant::Type.
static_assert(Variant::PACKED_FLOAT64_ARRAY - Variant::PACKED_BYTE_ARRAY == 4 && Variant::PACKED_INT32_ARRAY == Variant::PACKED_BYTE_ARRAY + 1 && Variant::PACKED_FLOAT32_ARRAY == Variant::PACKED_INT64_ARRAY + 1);
static bool is_packed_numeric(Variant::Type p_type) {
	return p_type >= Variant::PACKED_BYTE_ARRAY && p_type <= Variant::PACKED_FLOAT64_ARRAY;
}

bool get_keyed(const Variant &p_base, const Variant &p_index, Variant &r_ret) {
	if (type_of(p_base) == Variant::DICTIONARY) {
		const uint8_t *element;
		switch (dictionary_element(p_base, p_index, element)) {
			case DictionaryFind::FOUND:
				assign(r_ret, dictionary_value(element));
				return true;
			case DictionaryFind::ABSENT:
				return false;
			case DictionaryFind::ENGINE:
				break;
		}
	} else if ((type_of(p_base) == Variant::ARRAY || is_packed_numeric(type_of(p_base))) && type_of(p_index) == Variant::INT) {
		// Variant::get() reads an Array or a packed array at an int index
		// with its indexed getter, which get_indexed() reads natively.
		return get_indexed(p_base, to_int(p_index), r_ret);
	}
	if (is_trivial(type_of(r_ret))) {
		// In place, as evaluate_engine() above: the engine computes the
		// value before constructing it over `r_ret`, so `r_ret` may also be
		// the base or index; its old bytes come back on failure.
		uint8_t old[sizeof(Variant)];
		std::memcpy(old, r_ret._native_ptr(), sizeof(old));
		GDExtensionBool valid = false;
		gdextension_interface::variant_get(p_base._native_ptr(), p_index._native_ptr(), r_ret._native_ptr(), &valid);
		if (valid) {
			return true;
		}
		r_ret.clear();
		std::memcpy(r_ret._native_ptr(), old, sizeof(old));
		return false;
	}
	// The engine constructs the value over `ret` without destroying it,
	// which a LocalVariant (nil, never constructed by the engine) allows.
	LocalVariant ret;
	GDExtensionBool valid = false;
	gdextension_interface::variant_get(p_base._native_ptr(), p_index._native_ptr(), ret.get()._native_ptr(), &valid);
	if (!valid) {
		return false;
	}
	assign(r_ret, std::move(ret.get()));
	return true;
}

// `p_base[p_index]` of a numeric packed array held untyped, read as typed
// code reads one (packed_get()): VariantIndexedSetGet_<array>::get() makes
// an int or a float of the element.
template <typename A, typename T>
static bool packed_get_value(const Variant &p_base, int64_t p_index, Variant &r_ret) {
	T value;
	if (!packed_get<A>(p_base, p_index, value)) {
		return false;
	}
	assign(r_ret, value);
	return true;
}

bool packed_string_get(const Variant &p_array, int64_t p_index, Variant &r_ret) {
	if (packed_data_offset < 0) {
		return get_indexed_engine(p_array, p_index, r_ret);
	}
	const uint8_t *data = packed_elements<PackedStringArray>(p_array);
	const int64_t size = cow_size(data);
	if (p_index < 0) {
		p_index += size;
	}
	if (p_index < 0 || p_index >= size) {
		return false;
	}
	// The element viewed as the Variant that would hold it (its characters'
	// pointer after the type, as string_in() lays it out).
	alignas(Variant) uint8_t view[sizeof(Variant)] = {};
	const int32_t type = Variant::STRING;
	std::memcpy(view, &type, sizeof(type));
	std::memcpy(view + 8, data + p_index * int64_t(sizeof(String)), sizeof(String));
	const Variant &element = *std::launder(reinterpret_cast<const Variant *>(view));
	// Into that String already (the same characters, or both empty):
	// nothing, as CowData::_ref() does for a self-assignment.
	if (type_of(r_ret) == Variant::STRING && std::memcmp(reinterpret_cast<const uint8_t *>(r_ret._native_ptr()) + 8, view + 8, sizeof(String)) == 0) {
		return true;
	}
	// Into a String, as a loop's variable holds after its first element:
	// assign_other() for Strings alone, the element's count up, then the
	// old String's down (through the engine where it is the last).
	if (type_of(r_ret) == Variant::STRING && add_shared_reference(element, Variant::STRING, 1, 1)) {
		alignas(Variant) uint8_t old[sizeof(Variant)];
		std::memcpy(old, r_ret._native_ptr(), sizeof(old));
		std::memcpy(reinterpret_cast<uint8_t *>(r_ret._native_ptr()) + 8, view + 8, sizeof(String));
		if (!add_shared_reference(*reinterpret_cast<const Variant *>(old), Variant::STRING, 2, -1)) {
			destroy_variant[Variant::STRING](old);
		}
		return true;
	}
	assign(r_ret, element);
	return true;
}

// `p_array[p_index] = p_value` for a String into a PackedStringArray, in the
// engine's memory as VariantIndexedSetGet_PackedStringArray::set() writes
// it (INDEXED_SETGET_STRUCT_TYPED): the index negative from the end, then
// the element's String replaced as CowData::_ref() replaces it (nothing for
// the same characters; the new count up, then the old String's down).
// False, writing nothing, where the engine must: the array shared with a
// copy (written after copying it), the index out of bounds (an error), or
// a count not read natively.
static bool packed_string_set(Variant &r_array, int64_t p_index, const Variant &p_value) {
	if (packed_data_offset < 0 || string_refcount_offset == 0) {
		return false;
	}
	uint8_t *data = packed_elements<PackedStringArray>(r_array);
	const int64_t size = cow_size(data);
	const int64_t index = p_index < 0 ? p_index + size : p_index;
	if (index < 0 || index >= size || reinterpret_cast<const std::atomic<uint64_t> *>(data + string_refcount_offset)->load(std::memory_order_acquire) != 1) {
		return false;
	}
	uint8_t *element = data + index * int64_t(sizeof(String));
	const uint8_t *characters = held_pointer(p_value);
	if (std::memcmp(element, &characters, sizeof(characters)) == 0) {
		return true;
	}
	if (!add_shared_reference(p_value, Variant::STRING, 1, 1)) {
		return false;
	}
	// The old String, viewed as the Variant that would hold it.
	alignas(Variant) uint8_t old[sizeof(Variant)] = {};
	const int32_t type = Variant::STRING;
	std::memcpy(old, &type, sizeof(type));
	std::memcpy(old + 8, element, sizeof(String));
	std::memcpy(element, &characters, sizeof(characters));
	if (!add_shared_reference(*reinterpret_cast<const Variant *>(old), Variant::STRING, 2, -1)) {
		destroy_variant[Variant::STRING](old);
	}
	return true;
}

bool get_indexed_engine(const Variant &p_base, int64_t p_index, Variant &r_ret) {
	switch (type_of(p_base)) {
		case Variant::PACKED_STRING_ARRAY:
			if (packed_data_offset >= 0) {
				return packed_string_get(p_base, p_index, r_ret);
			}
			break;
		case Variant::PACKED_BYTE_ARRAY:
			return packed_get_value<PackedByteArray, int64_t>(p_base, p_index, r_ret);
		case Variant::PACKED_INT32_ARRAY:
			return packed_get_value<PackedInt32Array, int64_t>(p_base, p_index, r_ret);
		case Variant::PACKED_INT64_ARRAY:
			return packed_get_value<PackedInt64Array, int64_t>(p_base, p_index, r_ret);
		case Variant::PACKED_FLOAT32_ARRAY:
			return packed_get_value<PackedFloat32Array, double>(p_base, p_index, r_ret);
		case Variant::PACKED_FLOAT64_ARRAY:
			return packed_get_value<PackedFloat64Array, double>(p_base, p_index, r_ret);
		default:
			break;
	}
	GDExtensionBool valid = false;
	GDExtensionBool oob = false;
	if (is_trivial(type_of(r_ret))) {
		// In place, as get_keyed(): its old bytes come back on failure.
		uint8_t old[sizeof(Variant)];
		std::memcpy(old, r_ret._native_ptr(), sizeof(old));
		gdextension_interface::variant_get_indexed(p_base._native_ptr(), p_index, r_ret._native_ptr(), &valid, &oob);
		if (valid && !oob) {
			return true;
		}
		r_ret.clear();
		std::memcpy(r_ret._native_ptr(), old, sizeof(old));
		return false;
	}
	// Nil, so constructing over it in place leaks nothing; built, swapped in
	// and the old value released here, where godot-cpp's Variant made and
	// destroyed it through the engine and moved it out of line.
	LocalVariant ret;
	gdextension_interface::variant_get_indexed(p_base._native_ptr(), p_index, ret.get()._native_ptr(), &valid, &oob);
	if (!valid || oob) {
		return false;
	}
	assign(r_ret, std::move(ret.get()));
	return true;
}

// VariantIndexedSetGet_<type>::set() (INDEXED_SETGET_STRUCT_BUILTIN_NUMERIC,
// variant_setget.cpp) where it succeeds: component `p_index` of a vector,
// Quaternion or Color (of `p_count`), from an int or a float cast to the
// component type C. A float into an integer vector is cast only where C++
// defines it. False, having written nothing, for anything else, which the
// engine then reports.
template <typename V, typename C>
static bool write_component(Variant &r_base, int64_t p_index, const Variant &p_value, int64_t p_count) {
	if (p_index < 0 || p_index >= p_count) {
		return false;
	}
	C number;
	if (type_of(p_value) == Variant::INT) {
		number = C(to_int(p_value));
	} else if (type_of(p_value) == Variant::FLOAT) {
		const double value = to_float(p_value);
		if constexpr (std::is_integral_v<C>) {
			if (!(value > -2147483649.0 && value < 2147483648.0)) {
				return false;
			}
		}
		number = C(value);
	} else {
		return false;
	}
	// The Variant holds a V (the caller's case) in its own bytes.
	uint8_t *data = reinterpret_cast<uint8_t *>(r_base._native_ptr()) + 8;
	V base;
	std::memcpy(&base, data, sizeof(V));
	base[p_index] = number;
	std::memcpy(data, &base, sizeof(V));
	return true;
}

// INDEXED_SETGET_STRUCT_BUILTIN_ACCESSOR and _FUNC's set() where it
// succeeds: column `p_index` of a Transform2D, Basis or Projection (of
// `p_count`) from a value of the column type E, written in the Variant's
// own copy (a Variant never shares one). The engine's set() of a value of
// another type goes on to write it anyway: left to the engine, as is
// anything else.
template <typename T, typename E>
static bool write_column(Variant &r_base, int64_t p_index, const Variant &p_value, int64_t p_count) {
	if (type_of(p_value) != godot::internal::VariantInternalType<E>::type || p_index < 0 || p_index >= p_count) {
		return false;
	}
	T &base = *internal_pointer<T>(r_base);
	if constexpr (std::is_same_v<T, Basis>) {
		base.set_column(int(p_index), to_value<E>(p_value));
	} else {
		base.columns[p_index] = to_value<E>(p_value);
	}
	return true;
}

// A String's character written natively (defined last in the file).
static bool string_set_char(Variant &r_base, int64_t p_index, const Variant &p_value);

bool set_indexed_engine(Variant &r_base, int64_t p_index, const Variant &p_value) {
	// A numeric packed array held untyped, written as typed code writes one
	// (packed_set()): VariantIndexedSetGet_<array>::set() casts an int or a
	// float to the element type. A float into an integer array is left to
	// the engine: casting one out of the element's range is undefined.
	const Variant::Type value_type = type_of(p_value);
	switch (type_of(r_base)) {
		case Variant::PACKED_BYTE_ARRAY:
			if (value_type == Variant::INT) {
				return packed_set<PackedByteArray>(r_base, p_index, to_int(p_value));
			}
			break;
		case Variant::PACKED_INT32_ARRAY:
			if (value_type == Variant::INT) {
				return packed_set<PackedInt32Array>(r_base, p_index, to_int(p_value));
			}
			break;
		case Variant::PACKED_INT64_ARRAY:
			if (value_type == Variant::INT) {
				return packed_set<PackedInt64Array>(r_base, p_index, to_int(p_value));
			}
			break;
		case Variant::PACKED_FLOAT32_ARRAY:
			if (value_type == Variant::INT) {
				return packed_set<PackedFloat32Array>(r_base, p_index, to_int(p_value));
			}
			if (value_type == Variant::FLOAT) {
				return packed_set<PackedFloat32Array>(r_base, p_index, to_float(p_value));
			}
			break;
		case Variant::PACKED_FLOAT64_ARRAY:
			if (value_type == Variant::INT) {
				return packed_set<PackedFloat64Array>(r_base, p_index, to_int(p_value));
			}
			if (value_type == Variant::FLOAT) {
				return packed_set<PackedFloat64Array>(r_base, p_index, to_float(p_value));
			}
			break;
		case Variant::PACKED_STRING_ARRAY:
			if (value_type == Variant::STRING && packed_string_set(r_base, p_index, p_value)) {
				return true;
			}
			break;
		case Variant::STRING:
			if (string_set_char(r_base, p_index, p_value)) {
				return true;
			}
			break;
		case Variant::VECTOR2:
			if (write_component<Vector2, real_t>(r_base, p_index, p_value, 2)) {
				return true;
			}
			break;
		case Variant::VECTOR2I:
			if (write_component<Vector2i, int32_t>(r_base, p_index, p_value, 2)) {
				return true;
			}
			break;
		case Variant::VECTOR3:
			if (write_component<Vector3, real_t>(r_base, p_index, p_value, 3)) {
				return true;
			}
			break;
		case Variant::VECTOR3I:
			if (write_component<Vector3i, int32_t>(r_base, p_index, p_value, 3)) {
				return true;
			}
			break;
		case Variant::VECTOR4:
			if (write_component<Vector4, real_t>(r_base, p_index, p_value, 4)) {
				return true;
			}
			break;
		case Variant::VECTOR4I:
			if (write_component<Vector4i, int32_t>(r_base, p_index, p_value, 4)) {
				return true;
			}
			break;
		case Variant::QUATERNION:
			if (write_component<Quaternion, real_t>(r_base, p_index, p_value, 4)) {
				return true;
			}
			break;
		case Variant::COLOR:
			if (write_component<Color, float>(r_base, p_index, p_value, 4)) {
				return true;
			}
			break;
		case Variant::TRANSFORM2D:
			if (write_column<Transform2D, Vector2>(r_base, p_index, p_value, 3)) {
				return true;
			}
			break;
		case Variant::BASIS:
			if (write_column<Basis, Vector3>(r_base, p_index, p_value, 3)) {
				return true;
			}
			break;
		case Variant::PROJECTION:
			if (write_column<Projection, Vector4>(r_base, p_index, p_value, 4)) {
				return true;
			}
			break;
		default:
			break;
	}
	GDExtensionBool valid = false;
	GDExtensionBool oob = false;
	gdextension_interface::variant_set_indexed(r_base._native_ptr(), p_index, p_value._native_ptr(), &valid, &oob);
	return valid && !oob;
}

Variant native_array_variant(Variant::Type p_type, const void *p_elements, int64_t p_count) {
	const StringName no_class;
	LocalVariant value;
	construct_typed_array(value.get(), ElementType{ p_type, &no_class }, nullptr, 0);
	Array &array = *internal_value<Array>(value.get());
	array.resize(p_count);
	for (int64_t i = 0; i < p_count; i++) {
		switch (p_type) {
			case Variant::BOOL:
				array.set(i, static_cast<const bool *>(p_elements)[i]);
				break;
			case Variant::INT:
				array.set(i, static_cast<const int64_t *>(p_elements)[i]);
				break;
			default:
				array.set(i, static_cast<const double *>(p_elements)[i]);
				break;
		}
	}
	return value.get();
}

int64_t native_array_resize_failed(Variant::Type p_type, int p_size) {
	Variant empty = native_array_variant(p_type, nullptr, 0);
	return internal_value<Array>(empty)->resize(p_size);
}

// Out of memory growing by one element: unreachable in practice, as an
// Array of as many Variants (the interpreter's) runs out of memory first.
void native_array_append_failed() {
	ERR_PRINT("Out of memory: append() left the Array unchanged.");
}

String indexed_error(const Variant &p_base, int64_t p_index, bool p_set) {
	if (p_set && type_of(p_base) == Variant::ARRAY && Array(p_base).is_read_only()) {
		return vformat("Invalid assignment on read-only value (on base: '%s').", debug_type_name(p_base));
	}
	return vformat("Out of bounds %s index '%d' (on base: '%s')", p_set ? "set" : "get", p_index, debug_type_name(p_base));
}

static const uint8_t *dictionary_private(const Variant &p_dictionary);

// Dictionary::set() (VariantKeyedSetGetDictionary::set()) of a key
// `p_dictionary` already holds, in the engine's memory, where all the
// engine would do is store the value: not read-only, the key found as
// dictionary_element() finds it (which leaves a typed key of another type
// to the engine), and the value of the typed value type exactly, or the
// Dictionary untyped, so that ContainerTypeValidate::validate() passes it
// through (objects aside: their class and script are checked). False,
// having done nothing, for anything else.
static bool dictionary_overwrite(const Variant &p_dictionary, const Variant &p_key, const Variant &p_value) {
	if (dictionary_layout.typed_value < 0) {
		return false;
	}
	const uint8_t *dictionary = dictionary_private(p_dictionary);
	int32_t typed;
	std::memcpy(&typed, dictionary + dictionary_layout.typed_value, sizeof(typed));
	const Variant::Type type = type_of(p_value);
	if (pointer_in(dictionary, dictionary_layout.read_only) != nullptr || (typed != Variant::NIL && (typed != type || type == Variant::OBJECT))) {
		return false;
	}
	const uint8_t *element;
	if (dictionary_element(p_dictionary, p_key, element) != DictionaryFind::FOUND) {
		return false;
	}
	assign(const_cast<Variant &>(dictionary_value(element)), p_value);
	return true;
}

bool set_keyed(Variant &r_base, const Variant &p_index, const Variant &p_value) {
	// Variant::set() writes anything but a Dictionary or an Object at an int
	// index with its indexed setter (variant_setget.cpp), which
	// set_indexed() writes natively where it can.
	if (type_of(r_base) != Variant::DICTIONARY && type_of(r_base) != Variant::OBJECT && type_of(p_index) == Variant::INT) {
		return set_indexed(r_base, to_int(p_index), p_value);
	}
	if (type_of(r_base) == Variant::DICTIONARY && dictionary_overwrite(r_base, p_index, p_value)) {
		return true;
	}
	bool valid = false;
	r_base.set(p_index, p_value, &valid);
	return valid;
}

// Whether Variant::get()/set() of `p_index` on `p_base` failed as an
// out-of-bounds index (GET_INDEXED_ERR / SET_INDEXED_ERR in Variant::get()
// and set(), core/variant/variant_setget.cpp).
static bool index_out_of_bounds(const Variant &p_base, const Variant &p_index) {
	if (type_of(p_base) == Variant::DICTIONARY || type_of(p_base) == Variant::OBJECT || (p_index.get_type() != Variant::INT && p_index.get_type() != Variant::FLOAT)) {
		return false;
	}
	Variant ignored;
	GDExtensionBool valid = false;
	GDExtensionBool oob = false;
	gdextension_interface::variant_get_indexed(p_base._native_ptr(), int64_t(p_index), ignored._native_ptr(), &valid, &oob);
	return oob;
}

// The engine class property `p_name` of `p_object` has a getter but no
// setter (ClassDB::has_property() without get_property_setter()).
static bool read_only_property(const Object *p_object, const String &p_name) {
	if (p_object == nullptr) {
		return false;
	}
	ClassDBSingleton *class_db = ClassDBSingleton::get_singleton();
	const StringName class_name = p_object->get_class();
	return class_db->class_get_property_getter(class_name, p_name) != StringName() && class_db->class_get_property_setter(class_name, p_name) == StringName();
}

static bool is_read_only(const Variant &p_value) {
	return (type_of(p_value) == Variant::ARRAY && Array(p_value).is_read_only()) || (type_of(p_value) == Variant::DICTIONARY && Dictionary(p_value).is_read_only());
}

String keyed_error(const Variant &p_base, const Variant &p_index, const Variant *p_value) {
	// As OPCODE_GET_KEYED and OPCODE_SET_KEYED word them.
	if (p_value == nullptr) {
		if (index_out_of_bounds(p_base, p_index)) {
			return vformat("Invalid access of index %s on a base object of type: '%s'.", index_text(p_index), debug_type_name(p_base));
		}
		return vformat("Invalid access to property or key %s on a base object of type '%s'.", index_text(p_index), debug_type_name(p_base));
	}
	if (is_read_only(p_base)) {
		return vformat("Invalid assignment on read-only value (on base: '%s').", debug_type_name(p_base));
	}
	if (read_only_property(p_base.get_validated_object(), p_index)) {
		return vformat(R"(Cannot set value into property "%s" (on base "%s") because it is read-only.)", String(p_index), debug_type_name(p_base));
	}
	if (index_out_of_bounds(p_base, p_index)) {
		return vformat("Invalid assignment of index %s (on base: '%s') with value of type '%s'.", index_text(p_index), debug_type_name(p_base), debug_type_name(*p_value));
	}
	return vformat("Invalid assignment of property or key %s with value of type '%s' on a base object of type '%s'.", index_text(p_index), debug_type_name(*p_value), debug_type_name(p_base));
}

// Makes `p_value` and every container nested in it read-only, as the
// analyzer does for constants (GDScriptAnalyzer::make_array_reduced_value).
static void make_read_only(const Variant &p_value) {
	if (type_of(p_value) == Variant::ARRAY) {
		Array array = p_value;
		for (int i = 0; i < array.size(); i++) {
			make_read_only(array[i]);
		}
		array.make_read_only();
	} else if (type_of(p_value) == Variant::DICTIONARY) {
		Dictionary dictionary = p_value;
		const Array keys = dictionary.keys();
		for (int i = 0; i < keys.size(); i++) {
			make_read_only(keys[i]);
			make_read_only(dictionary[keys[i]]);
		}
		dictionary.make_read_only();
	}
}

// Decoded constants, keyed by the address of their data in the generated code.
static HashMap<const uint8_t *, Variant> *decoded_constants = nullptr;

const Variant &constant(const uint8_t *p_data, int p_size, bool p_read_only) {
	// Accessors of different call sites may decode on different threads.
	std::lock_guard<std::mutex> lock(intern_mutex);
	if (decoded_constants == nullptr) {
		decoded_constants = memnew((HashMap<const uint8_t *, Variant>));
	}
	Variant *value = decoded_constants->getptr(p_data);
	if (value != nullptr) {
		return *value;
	}
	PackedByteArray bytes;
	bytes.resize(p_size);
	memcpy(bytes.ptrw(), p_data, p_size);
	Variant decoded = UtilityFunctions::bytes_to_var(bytes);
	if (p_read_only) {
		make_read_only(decoded);
	}
	return decoded_constants->insert(p_data, decoded)->value;
}

// Interned names, strings and values (intern_value(): resources, singletons,
// built constants). Lists of pointers, so that addresses handed out stay
// valid as more are added.
static Vector<NameConstant *> *interned_names = nullptr;
static Vector<Variant *> *interned_values = nullptr;
static Vector<StringConstant *> *interned_strings = nullptr;
// Accessors of different call sites may intern on different threads.

const NameConstant *intern_name(const char *p_utf8) {
	std::lock_guard<std::mutex> lock(intern_mutex);
	if (interned_names == nullptr) {
		interned_names = memnew(Vector<NameConstant *>);
	}
	NameConstant *name = memnew(NameConstant(StringName(String::utf8(p_utf8))));
	interned_names->push_back(name);
	return name;
}

const Variant *intern_resource(const char *p_path) {
	return intern_value(load_resource(p_path));
}

const Variant *intern_singleton(const char *p_name) {
	return intern_value(singleton(p_name));
}

const Variant *intern_native_class(const char *p_class) {
	// One per class, also for runtime lookups (call_script_static()). Made
	// one at a time: two threads would each make a value for the same class,
	// and GDScript's parser fills its annotation table on first use without
	// a lock (GDScriptParser::GDScriptParser()), which the interpreter only
	// reaches holding GDScriptCache's.
	static std::mutex making_mutex;
	std::lock_guard<std::mutex> making(making_mutex);
	{
		std::lock_guard<std::mutex> lock(intern_mutex);
		if (native_classes == nullptr) {
			native_classes = memnew((HashMap<String, const Variant *>));
		}
		if (const Variant *const *found = native_classes->getptr(String::utf8(p_class))) {
			return *found;
		}
	}
	Ref<Script> script = ClassDBSingleton::get_singleton()->instantiate("GDScript");
	ERR_FAIL_COND_V_MSG(script.is_null(), intern_value(Variant()), "The GDScript module is needed to use an engine class as a value.");
	script->set_source_code(vformat("extends RefCounted\nstatic func value():\n\treturn %s\n", String::utf8(p_class)));
	ERR_FAIL_COND_V_MSG(script->reload() != OK, intern_value(Variant()), vformat("Engine class '%s' is not available as a value.", String::utf8(p_class)));
	const Variant value = Variant(script).call("value");
	const Object *object = value.get_validated_object();
	if (object != nullptr) {
		std::lock_guard<std::mutex> lock(intern_mutex);
		if (native_class_names == nullptr) {
			native_class_names = memnew((HashMap<uint64_t, String>));
		}
		native_class_names->insert(object->get_instance_id(), String::utf8(p_class));
	}
	const Variant *interned = intern_value(value);
	std::lock_guard<std::mutex> lock(intern_mutex);
	native_classes->insert(String::utf8(p_class), interned);
	return interned;
}

String native_class_name(const Object *p_object) {
	std::lock_guard<std::mutex> lock(intern_mutex);
	const String *name = native_class_names != nullptr && p_object != nullptr ? native_class_names->getptr(p_object->get_instance_id()) : nullptr;
	return name != nullptr ? *name : String();
}

const Variant *intern_value(const Variant &p_value) {
	Variant *value = memnew(Variant(p_value));
	std::lock_guard<std::mutex> lock(intern_mutex);
	if (interned_values == nullptr) {
		interned_values = memnew(Vector<Variant *>);
	}
	interned_values->push_back(value);
	return value;
}

Variant fold_read_only(const Variant &p_value) {
	if (p_value.get_type() == Variant::ARRAY) {
		Array(p_value).make_read_only();
	} else if (p_value.get_type() == Variant::DICTIONARY) {
		Dictionary(p_value).make_read_only();
	}
	return p_value;
}

Variant fold_merged(const Variant &p_own, std::initializer_list<Variant> p_earlier) {
	for (const Variant &earlier : p_earlier) {
		if (earlier.hash_compare(p_own)) {
			return earlier;
		}
	}
	return p_own;
}

Variant fold_construct(Variant::Type p_type, std::initializer_list<Variant> p_args) {
	std::vector<const Variant *> pointers;
	for (const Variant &arg : p_args) {
		pointers.push_back(&arg);
	}
	Variant result;
	GDExtensionCallError error;
	gdextension_interface::variant_construct(static_cast<GDExtensionVariantType>(p_type), result._native_ptr(), reinterpret_cast<const GDExtensionConstVariantPtr *>(pointers.data()), static_cast<int32_t>(pointers.size()), &error);
	return result;
}

Variant fold_gdscript_utility(const char *p_name, std::initializer_list<Variant> p_args) {
	std::vector<const Variant *> pointers;
	for (const Variant &arg : p_args) {
		pointers.push_back(&arg);
	}
	Variant result;
	GDExtensionCallError error;
	call_gdscript_utility(gdscript_utility_of(p_name), pointers.data(), static_cast<int>(pointers.size()), result, error);
	return result;
}

Variant fold_operator(Variant::Operator p_op, const Variant &p_a, const Variant &p_b) {
	Variant result;
	bool valid = false;
	Variant::evaluate(p_op, p_a, p_b, result, valid);
	return result;
}

Variant fold_get_named(const Variant &p_base, const StringName &p_name) {
	bool valid = false;
	return p_base.get_named(p_name, valid);
}

Variant fold_get_indexed(const Variant &p_base, const Variant &p_index) {
	bool valid = false;
	return p_base.get(p_index, &valid);
}

Variant fold_array(const Variant &p_empty, std::initializer_list<Variant> p_elements) {
	Array array = Array(p_empty).duplicate();
	array.resize(p_elements.size());
	int64_t i = 0;
	for (const Variant &element : p_elements) {
		array[i++] = element;
	}
	return array;
}

Variant fold_dictionary(const Variant &p_empty, std::initializer_list<Variant> p_pairs) {
	Dictionary dictionary = Dictionary(p_empty).duplicate();
	for (const Variant *pair = p_pairs.begin(); pair + 1 < p_pairs.end(); pair += 2) {
		dictionary[pair[0]] = pair[1];
	}
	return dictionary;
}

const StringConstant *intern_string(const char *p_utf8) {
	std::lock_guard<std::mutex> lock(intern_mutex);
	if (interned_strings == nullptr) {
		interned_strings = memnew(Vector<StringConstant *>);
	}
	StringConstant *string = memnew(StringConstant(String::utf8(p_utf8)));
	interned_strings->push_back(string);
	return string;
}

// The UTF-8 text of a protected constant, decoded with the build key.
static std::string unprotect(const unsigned char *p_data, int p_size, uint64_t p_nonce) {
	std::string text(reinterpret_cast<const char *>(p_data), p_size);
	protect_keystream(reinterpret_cast<unsigned char *>(text.data()), p_size, gdnc_build_key, p_nonce);
	return text;
}

const NameConstant *intern_protected_name(const unsigned char *p_data, int p_size, uint64_t p_nonce) {
	return intern_name(unprotect(p_data, p_size, p_nonce).c_str());
}

const StringConstant *intern_protected_string(const unsigned char *p_data, int p_size, uint64_t p_nonce) {
	return intern_string(unprotect(p_data, p_size, p_nonce).c_str());
}

#if !defined(__aarch64__) && !defined(__x86_64__)
int64_t float_to_int_engine(double p_value) {
	int64_t result = 0;
	String unused;
	construct_scalar_engine(Variant(p_value), result, unused);
	return result;
}

int32_t float_to_int32_engine(float p_value) {
	const Variant from = Vector2(p_value, 0);
	const Variant *args[] = { &from };
	Variant result;
	String unused;
	construct_call(Variant::VECTOR2I, args, 1, result, unused);
	return Vector2i(result).x;
}
#endif

int64_t shift_engine(Variant::Operator p_op, int64_t p_a, int64_t p_b) {
	static const GDExtensionPtrOperatorEvaluator left = ptr_operator(Variant::OP_SHIFT_LEFT, Variant::INT, Variant::INT);
	static const GDExtensionPtrOperatorEvaluator right = ptr_operator(Variant::OP_SHIFT_RIGHT, Variant::INT, Variant::INT);
	int64_t result = 0;
	(p_op == Variant::OP_SHIFT_LEFT ? left : right)(&p_a, &p_b, &result);
	return result;
}

void report_mistyped_variable(Variant::Type p_expected, Variant::Type p_actual) {
#ifdef DEBUG_ENABLED
	ERR_PRINT(vformat("GDNC: a variable typed %s held %s; this is a GDNC bug, please report it.", Variant::get_type_name(p_expected), Variant::get_type_name(p_actual)));
#endif
}

int32_t refcount_offset = -1;

// Finds RefCounted::refcount in the engine object (refcount_offset): the
// one 32-bit word that equals get_reference_count() while references are
// taken one at a time through the engine, then confirmed by a native
// reference and release that the engine reports back. Anything ambiguous
// leaves native reference counting off.
static void find_refcount_offset() {
	refcount_offset = -1;
	Ref<RefCounted> probe;
	probe.instantiate();
	const GDExtensionObjectPtr object = probe->_owner;
	const auto word = [&](int p_offset) {
		uint32_t value;
		std::memcpy(&value, static_cast<const uint8_t *>(object) + p_offset, sizeof(value));
		return value;
	};
	// Past the object's own header, within what any engine RefCounted spans.
	constexpr int SCAN_BYTES = 512;
	std::vector<int> candidates;
	for (int offset = 8; offset + 4 <= SCAN_BYTES; offset += 4) {
		candidates.push_back(offset);
	}
	std::vector<Variant> holders;
	for (int step = 0; step < 6; step++) {
		const uint32_t expected = uint32_t(probe->get_reference_count());
		std::vector<int> kept;
		for (int offset : candidates) {
			if (word(offset) == expected) {
				kept.push_back(offset);
			}
		}
		candidates = kept;
		holders.push_back(Variant(probe));
	}
	if (candidates.size() != 1) {
		return;
	}
	refcount_offset = candidates[0];
	const int before = probe->get_reference_count();
	const bool referenced = try_reference(object) && probe->get_reference_count() == before + 1;
	const bool released = referenced && try_unreference(object) && probe->get_reference_count() == before;
	if (!released) {
		refcount_offset = -1;
	}
}

int32_t object_id_offset = -1;

// Finds Object::_instance_id (object_id_offset): the one 64-bit word, among
// Object's own fields (before RefCounted::refcount), that holds
// get_instance_id() in a plain object and in two reference-counted ones,
// whose IDs all differ. Anything else leaves it to the engine.
static void find_object_id_offset() {
	object_id_offset = -1;
	if (refcount_offset < 0) {
		return;
	}
	Ref<RefCounted> first;
	first.instantiate();
	Ref<RefCounted> second;
	second.instantiate();
	const GDExtensionObjectPtr objects[] = { Engine::get_singleton()->_owner, first->_owner, second->_owner };
	int32_t found = -1;
	// By 4: 32-bit x86 Linux aligns 64-bit members to 4 bytes only.
	for (int32_t offset = 8; offset + 8 <= refcount_offset; offset += 4) {
		bool matches = true;
		for (const GDExtensionObjectPtr object : objects) {
			uint64_t word;
			std::memcpy(&word, static_cast<const uint8_t *>(object) + offset, sizeof(word));
			matches = matches && word == gdextension_interface::object_get_instance_id(object);
		}
		if (matches) {
			if (found >= 0) {
				return;
			}
			found = offset;
		}
	}
	object_id_offset = found;
}

bool container_refcount_native = false;
bool name_refcount_native = false;
int32_t packed_refcount_offset = -1;

bool empty_string_is_zero = false;
bool empty_packed_is_zero = false;
bool empty_result_native = false;

// Whether a default-constructed `A` is zero bytes.
template <typename A>
static bool empty_is_zero() {
	const A empty;
	const uint8_t zero[sizeof(A)] = {};
	return std::memcmp(&empty, zero, sizeof(A)) == 0;
}

// Whether the word at `p_offset` in the data `p_value` points to (by default
// the start of its container, container_refcount()) is its reference count:
// it follows copies made and destroyed through the engine one at a time,
// then a native reference and release. Nothing is written unless it follows
// the copies.
static bool follows_copies(const Variant &p_value, int32_t p_offset = 0) {
	std::atomic<uint32_t> &count = *reinterpret_cast<std::atomic<uint32_t> *>(held_pointer(p_value) + p_offset);
	const uint32_t start = count.load();
	if (start == 0) {
		return false;
	}
	std::vector<Variant> copies;
	for (uint32_t i = 1; i <= 4; i++) {
		copies.push_back(p_value);
		if (count.load() != start + i) {
			return false;
		}
	}
	copies.clear();
	if (count.load() != start) {
		return false;
	}
	if (!add_if_at_least(count, 1u, 1) || count.load() != start + 1) {
		return false;
	}
	return add_if_at_least(count, 2u, -1) && count.load() == start;
}

int32_t array_data_offset = -1;
int32_t array_size_offset = 0;

// The offset of `p_value` among the pointers in `p_base`'s first `p_bytes`,
// if exactly one holds it; -1 otherwise.
static int32_t only_offset_of(const void *p_base, int32_t p_bytes, const void *p_value) {
	int32_t found = -1;
	for (int32_t offset = 0; offset + int32_t(sizeof(void *)) <= p_bytes; offset += sizeof(void *)) {
		const void *word;
		std::memcpy(&word, static_cast<const uint8_t *>(p_base) + offset, sizeof(word));
		if (word == p_value) {
			if (found >= 0) {
				return -1;
			}
			found = offset;
		}
	}
	return found;
}

// Finds where an Array keeps its elements and their count (array_data_offset,
// array_size_offset), growing one through the engine and following where the
// engine says its first element is; then reads it back natively.
static void find_array_layout() {
	array_data_offset = -1;
	Array array;
	const Variant held = array;
	const uint8_t *array_private = reinterpret_cast<const uint8_t *>(&container_refcount(held));
	int32_t data_offset = -1;
	int32_t size_offset = 0;
	for (int64_t size : { 3, 5, 17, 40 }) {
		while (array.size() < size) {
			array.append(array.size() * 7);
		}
		const Variant *first = &static_cast<const Array &>(array)[0];
		const int32_t offset = only_offset_of(array_private, 32, first);
		if (offset <= 0 || (data_offset >= 0 && offset != data_offset)) {
			return;
		}
		data_offset = offset;
		int32_t found = 0;
		for (int32_t candidate = -8; candidate >= -32; candidate -= 8) {
			int64_t value;
			std::memcpy(&value, reinterpret_cast<const uint8_t *>(first) + candidate, sizeof(value));
			if (value == size && (size_offset == 0 || size_offset == candidate)) {
				found = candidate;
				break;
			}
		}
		if (found == 0) {
			return;
		}
		size_offset = found;
	}
	array_data_offset = data_offset;
	array_size_offset = size_offset;
	bool same = array_size(held) == array.size() && array_size(Variant(Array())) == 0;
	for (int64_t i = 0; same && i < array.size(); i++) {
		same = int64_t(array_at(held, i)) == i * 7;
	}
	if (!same) {
		array_data_offset = -1;
	}
}

static void check_shared_refcounts(); // At the end of this file, after everything compiled code calls.

// Turns on native reference counting of Arrays and Dictionaries
// (container_refcount_native) if both counts are where it expects.
static void check_container_refcounts() {
	check_shared_refcounts();
	container_refcount_native = false;
	const Variant array = Array();
	const Variant other_array = Array();
	const Variant dictionary = Dictionary();
	if (&container_refcount(array) == &container_refcount(other_array)) {
		return;
	}
	container_refcount_native = follows_copies(array) && follows_copies(dictionary);
	if (container_refcount_native) {
		find_array_layout();
	}
}

bool internal_inline_native = false;
int32_t packed_array_offset = -1;
bool internal_heap_native = false;

// Turns on internal_pointer()'s native paths (gdnc_runtime.h) if the
// engine's getters find each type's value where it expects: inside the
// Variant, and at one offset into every packed array type's PackedArrayRef.
static void check_internal_layout() {
	const auto engine_pointer = [](const Variant &p_value) {
		const GDExtensionVariantGetInternalPtrFunc getter = gdextension_interface::variant_get_ptr_internal_getter(GDExtensionVariantType(p_value.get_type()));
		return static_cast<uint8_t *>(getter(p_value._native_ptr()));
	};
	const Variant held_inline[] = { String("GDNC layout check"), StringName("GDNC layout check"), NodePath("gdnc/layout/check"), RID(), Callable(), Signal(), Dictionary(), Array() };
	bool inline_native = true;
	for (const Variant &value : held_inline) {
		inline_native = inline_native && is_held_inline(value.get_type()) && engine_pointer(value) == reinterpret_cast<uint8_t *>(value._native_ptr()) + 8;
	}
	internal_inline_native = inline_native;
	const Variant held_on_heap[] = { Transform2D(1, 2, 3, 4, 5, 6), AABB(Vector3(1, 2, 3), Vector3(4, 5, 6)), Basis(1, 2, 3, 4, 5, 6, 7, 8, 9),
		Transform3D(Basis(), Vector3(1, 2, 3)), Projection(Vector4(1, 2, 3, 4), Vector4(5, 6, 7, 8), Vector4(9, 10, 11, 12), Vector4(13, 14, 15, 16)) };
	bool heap_native = true;
	for (const Variant &value : held_on_heap) {
		heap_native = heap_native && is_held_on_heap(value.get_type()) && held_pointer(value) != nullptr && engine_pointer(value) == held_pointer(value);
	}
	internal_heap_native = heap_native;
	packed_array_offset = -1;
	const Variant packed[] = {
		PackedByteArray({ 1 }),
		PackedInt32Array({ 1 }),
		PackedInt64Array({ 1 }),
		PackedFloat32Array({ 1 }),
		PackedFloat64Array({ 1 }),
		PackedStringArray({ "a" }),
		PackedVector2Array({ Vector2() }),
		PackedVector3Array({ Vector3() }),
		PackedColorArray({ Color() }),
		PackedVector4Array({ Vector4() }),
	};
	constexpr int32_t MAX_OFFSET = 64; // Past the vtable pointer and count, well within PackedArrayRef.
	int32_t offset = -1;
	for (const Variant &value : packed) {
		const uint8_t *ref = held_pointer(value);
		const intptr_t found = ref != nullptr ? engine_pointer(value) - ref : -1;
		if (found <= 0 || found > MAX_OFFSET || (offset >= 0 && found != offset)) {
			return;
		}
		offset = int32_t(found);
	}
	packed_array_offset = offset;
}

int32_t packed_data_offset = -1;
bool string_size_native = false;

// The reference count of the CowData whose elements start at `p_data`.
static uint64_t cow_refcount(const uint8_t *p_data) {
	return reinterpret_cast<const std::atomic<uint64_t> *>(p_data + string_refcount_offset)->load();
}

// Whether the packed array of type A keeps its elements where packed_get()
// and packed_set() expect (gdnc_runtime.h): `p_offset` bytes into its
// Vector, with the count and the reference count before them, both
// followed through the engine (where it says its first element is, a
// resize, and a copy that shares the elements). Finds `p_offset` if it is
// -1.
template <typename A>
static bool packed_layout_matches(int32_t &r_offset) {
	constexpr int64_t SIZE = 5;
	Variant held;
	{
		A array;
		array.resize(SIZE);
		held = array;
	} // Only `held` keeps the elements now.
	A &inside = *internal_pointer<A>(held);
	const uint8_t *first = reinterpret_cast<const uint8_t *>(&static_cast<const A &>(inside)[0]);
	if (r_offset < 0) {
		r_offset = only_offset_of(&inside, int32_t(sizeof(A)), first);
		if (r_offset < 0) {
			return false;
		}
	}
	uint8_t *data;
	std::memcpy(&data, reinterpret_cast<const uint8_t *>(&inside) + r_offset, sizeof(data));
	if (data != first || cow_size(data) != SIZE || cow_refcount(data) != 1) {
		return false;
	}
	{
		const A copy = inside;
		if (cow_refcount(data) != 2) {
			return false;
		}
	}
	return cow_refcount(data) == 1;
}

// Turns on native packed array access and String lengths (packed_get(),
// packed_set(), packed_size(), string_length() in gdnc_runtime.h) if every
// packed array type and Strings keep CowData's header where Arrays and
// Strings were found to (array_size_offset, string_refcount_offset).
static void check_packed_layout() {
	packed_data_offset = -1;
	string_size_native = false;
	if (array_data_offset < 0 || string_refcount_offset == 0) {
		return;
	}
	int32_t offset = -1;
	const bool packed = packed_layout_matches<PackedByteArray>(offset) && packed_layout_matches<PackedInt32Array>(offset) &&
			packed_layout_matches<PackedInt64Array>(offset) && packed_layout_matches<PackedFloat32Array>(offset) &&
			packed_layout_matches<PackedFloat64Array>(offset) && packed_layout_matches<PackedStringArray>(offset) &&
			packed_layout_matches<PackedVector2Array>(offset) && packed_layout_matches<PackedVector3Array>(offset) &&
			packed_layout_matches<PackedColorArray>(offset) && packed_layout_matches<PackedVector4Array>(offset);
	packed_data_offset = packed ? offset : -1;
	string_size_native = true;
	for (const char *text : { "", "a", "GDNC layout", "h\u00e9llo \u2603" }) {
		const Variant held = String::utf8(text);
		string_size_native = string_size_native && string_length(held) == String::utf8(text).length();
	}
}

int32_t array_read_only_offset = -1;
int32_t array_typed_offset = -1;

// Turns on native Array writes (set_indexed() in gdnc_runtime.h) if
// ArrayPrivate keeps `read_only` and the typed element type right after the
// elements, and native writes (in place, from the end, out of bounds,
// read-only, typed, shared with a copy) agree with the engine's.
static void check_array_writes() {
	array_read_only_offset = -1;
	array_typed_offset = -1;
	if (array_data_offset < 0 || string_refcount_offset == 0) {
		return;
	}
	constexpr int32_t P = int32_t(sizeof(void *));
	const auto private_of = [](const Variant &p_array) { return reinterpret_cast<const uint8_t *>(&container_refcount(p_array)); };
	Array untyped;
	for (int64_t i = 0; i < 6; i++) {
		untyped.append(i);
	}
	Array frozen = untyped.duplicate();
	frozen.make_read_only();
	Array typed;
	typed.set_typed(Variant::VECTOR2, StringName(), Variant());
	typed.append(Vector2(1, 2));
	const Variant untyped_held = untyped;
	const Variant frozen_held = frozen;
	const Variant typed_held = typed;
	const int32_t read_only = array_data_offset + P;
	const int32_t typed_at = array_data_offset + 2 * P;
	const auto type_at = [&](const Variant &p_array) {
		int32_t type;
		std::memcpy(&type, private_of(p_array) + typed_at, sizeof(type));
		return type;
	};
	if (pointer_in(private_of(untyped_held), read_only) != nullptr || pointer_in(private_of(frozen_held), read_only) == nullptr || type_at(untyped_held) != Variant::NIL || type_at(typed_held) != Variant::VECTOR2) {
		return;
	}
	array_read_only_offset = read_only;
	array_typed_offset = typed_at;
	Variant target = untyped;
	Variant copy = untyped.duplicate(); // Shares the elements until written.
	Variant typed_target = typed;
	Variant frozen_target = frozen;
	bool matches = set_indexed(target, 1, String("text")) && set_indexed(target, -1, 5.5) && !set_indexed(target, 6, 1) && !set_indexed(target, -7, 1);
	matches = matches && set_indexed(copy, 0, 9) && set_indexed(typed_target, 0, Vector2(3, 4)) && !set_indexed(frozen_target, 0, 1);
	matches = matches && untyped[1] == Variant(String("text")) && untyped[5] == Variant(5.5) && untyped[0] == Variant(0) && Array(copy)[0] == Variant(9);
	matches = matches && typed[0] == Variant(Vector2(3, 4)) && frozen[0] == Variant(0) && untyped.size() == 6;
	if (!matches) {
		array_read_only_offset = -1;
		array_typed_offset = -1;
	}
}

DictionaryLayout dictionary_layout;

uint32_t string_hash(const uint8_t *p_chars) {
	uint32_t hash = 5381; // djb2, as String::hash().
	if (p_chars != nullptr) {
		for (const char32_t *c = reinterpret_cast<const char32_t *>(p_chars); *c; c++) {
			hash = ((hash << 5) + hash) + uint32_t(*c);
		}
	}
	return hash;
}

DictionaryFind dictionary_string_element(const Variant &p_dictionary, const Variant &p_key, const uint8_t *&r_element) {
	return dictionary_element(p_dictionary, Variant::STRING, 0, pointer_in(reinterpret_cast<const uint8_t *>(internal_pointer<String>(p_key)), 0), r_element);
}

bool string_key_is(const Variant &p_key, const uint8_t *p_chars) {
	return same_string_data(pointer_in(reinterpret_cast<const uint8_t *>(internal_pointer<String>(p_key)), 0), p_chars);
}

// What dictionary_element() finds for `p_key` in `p_dictionary` agrees with
// the engine: FOUND with the engine's value, ABSENT where the engine has no
// such key, ENGINE only where `p_engine_allowed`.
static bool dictionary_read_matches(const Dictionary &p_dictionary, const Variant &p_key, bool p_engine_allowed = false) {
	const Variant held = p_dictionary;
	const uint8_t *element = nullptr;
	switch (dictionary_element(held, p_key, element)) {
		case DictionaryFind::FOUND:
			return p_dictionary.has(p_key) && dictionary_value(element) == p_dictionary[p_key];
		case DictionaryFind::ABSENT:
			return !p_dictionary.has(p_key);
		default:
			return p_engine_allowed;
	}
}

static const uint8_t *dictionary_private(const Variant &p_dictionary) {
	return pointer_in(reinterpret_cast<const uint8_t *>(internal_pointer<Dictionary>(p_dictionary)), 0);
}

// Turns on native Dictionary reads (dictionary_element() in gdnc_runtime.h)
// if StringName's hash, DictionaryPrivate's map and its typed key type are
// found, and every native read of the dictionaries built here (found and
// missing keys, a long probe, a typed key, String keys, a String and a
// StringName with the same text, iteration order) agrees with the engine's.
static void check_dictionary_layout() {
	dictionary_layout = DictionaryLayout();
	constexpr int32_t P = int32_t(sizeof(void *));
	// StringName::_Data::hash, after two counts and the name.
	const StringName probes[] = { StringName("gdnc_probe_a"), StringName("gdnc_probe_b"), StringName("gdnc probe c") };
	for (int32_t offset = 8; offset <= 8 + P + 8 && dictionary_layout.name_hash < 0; offset += 4) {
		bool all = true;
		for (const StringName &name : probes) {
			uint32_t hash;
			std::memcpy(&hash, name_data(name) + offset, sizeof(hash));
			all = all && hash == uint32_t(name.hash());
		}
		dictionary_layout.name_hash = all ? offset : -1;
	}
	if (dictionary_layout.name_hash < 0) {
		return;
	}
	Dictionary untyped;
	for (int64_t i = 0; i < 40; i++) {
		untyped[i] = i * 7;
	}
	for (int i = 0; i < 10; i++) {
		untyped[StringName(vformat("gdnc_probe_%d", i))] = -i;
	}
	untyped[String("gdnc_probe_text")] = 1;
	untyped[2.5] = 2;
	// The map, after the reference count and the read-only pointer: the one
	// whose size is the Dictionary's and whose first element holds key 0.
	const uint8_t *data = dictionary_private(untyped);
	for (int32_t offset = P; offset <= 4 * P && dictionary_layout.map < 0; offset += P) {
		uint32_t capacity_index;
		uint32_t size;
		std::memcpy(&capacity_index, data + offset + 4 * P, sizeof(capacity_index));
		std::memcpy(&size, data + offset + 4 * P + 4, sizeof(size));
		const uint8_t *head = pointer_in(data + offset, 2 * P);
		if (size == uint32_t(untyped.size()) && capacity_index < HASH_TABLE_SIZE_MAX && head != nullptr) {
			const Variant &key = *reinterpret_cast<const Variant *>(head + DICTIONARY_KEY);
			dictionary_layout.map = type_of(key) == Variant::INT && to_int(key) == 0 ? offset : -1;
		}
	}
	if (dictionary_layout.map < 0) {
		return;
	}
	// The typed key type, ContainerType's first field, right after the map.
	Dictionary typed_int;
	typed_int.set_typed(Variant::INT, StringName(), Variant(), Variant::NIL, StringName(), Variant());
	Dictionary typed_name;
	typed_name.set_typed(Variant::STRING_NAME, StringName(), Variant(), Variant::NIL, StringName(), Variant());
	const int32_t typed_key = dictionary_layout.map + 4 * P + 8;
	const auto key_type_at = [typed_key](const Dictionary &p_dictionary) {
		int32_t type;
		std::memcpy(&type, dictionary_private(p_dictionary) + typed_key, sizeof(type));
		return type;
	};
	if (key_type_at(untyped) != Variant::NIL || key_type_at(typed_int) != Variant::INT || key_type_at(typed_name) != Variant::STRING_NAME) {
		dictionary_layout.map = -1;
		return;
	}
	dictionary_layout.typed_key = typed_key;
	dictionary_layout.native = true;
	bool matches = true;
	for (int64_t i = -2; i < 300; i++) {
		matches = matches && dictionary_read_matches(untyped, i);
	}
	for (int i = 0; i < 12; i++) {
		matches = matches && dictionary_read_matches(untyped, StringName(vformat("gdnc_probe_%d", i)));
	}
	// Equal to the String key: the engine's comparison decides.
	matches = matches && dictionary_read_matches(untyped, StringName("gdnc_probe_text"), true);
	// String keys: found, missing, empty, wider than Latin-1, and equal to a
	// StringName key (the engine's comparison decides).
	if (string_size_native) {
		Dictionary texts;
		const String words[] = { String("gdnc_probe_text"), String(), String::utf8("gdnc ü probe"), String::utf8("€ ✓ 🙂") };
		for (int i = 0; i < 4; i++) {
			texts[words[i]] = i;
			untyped[words[i]] = i;
		}
		for (int i = 0; i < 30; i++) {
			texts[vformat("gdnc_probe_word_%d", i)] = i;
		}
		texts[StringName("gdnc_probe_name")] = 0;
		for (const String &word : words) {
			matches = matches && dictionary_read_matches(texts, word) && dictionary_read_matches(untyped, word);
		}
		for (int i = 0; i < 40; i++) {
			matches = matches && dictionary_read_matches(texts, String(vformat("gdnc_probe_word_%d", i)));
		}
		matches = matches && dictionary_read_matches(untyped, String("gdnc_probe_1"), true) && dictionary_read_matches(texts, String("gdnc_probe_name"), true);
		Dictionary typed_text;
		typed_text.set_typed(Variant::STRING, StringName(), Variant(), Variant::NIL, StringName(), Variant());
		typed_text[String("a")] = 1;
		matches = matches && dictionary_read_matches(typed_text, String("a")) && dictionary_read_matches(typed_text, String("b")) && dictionary_read_matches(typed_int, String("a"), true);
	}
	// A long table, with collisions and long probes.
	Dictionary large;
	for (int64_t i = 0; i < 3000; i++) {
		large[i * 37] = i;
	}
	for (int64_t i = 0; i < 4000; i++) {
		matches = matches && dictionary_read_matches(large, i * 37) && dictionary_read_matches(large, i * 37 + 1);
	}
	for (int64_t i = 0; i < 20; i++) {
		typed_int[i] = i;
	}
	for (int64_t i = 0; i < 25; i++) {
		matches = matches && dictionary_read_matches(typed_int, i);
	}
	matches = matches && dictionary_read_matches(typed_int, StringName("gdnc_probe_a"), true);
	// Iteration from the first key, in insertion order.
	const Array keys = untyped.keys();
	Variant counter = keys[0];
	bool valid = false;
	const Variant held = untyped;
	for (int64_t i = 1; matches && i < keys.size(); i++) {
		matches = iter_next(held, counter, valid) && valid && counter == keys[i];
	}
	matches = matches && !iter_next(held, counter, valid) && valid;
	// Sizes (dictionary_size()): empty, emptied, small, typed and long.
	Dictionary emptied = untyped.duplicate();
	emptied.clear();
	for (const Dictionary &dictionary : { Dictionary(), emptied, untyped, typed_int, typed_name, large }) {
		matches = matches && dictionary_size(Variant(dictionary)) == dictionary.size();
	}
	dictionary_layout.native = matches;
}

// Turns on native Dictionary overwrites (dictionary_overwrite()) if
// DictionaryPrivate's read-only pointer (after the reference count) and
// typed value type (a ContainerTypeValidate after the key's) are found, and
// writes through set_keyed() leave the dictionaries built here as the
// engine's writes leave their copies: overwritten keys of every kind, new
// keys, a typed value of another type (converted), and an object. (Writes
// the engine refuses print an error, so none is made here; they never take
// the native path.)
static void check_dictionary_writes() {
	dictionary_layout.read_only = -1;
	dictionary_layout.typed_value = -1;
	if (!dictionary_layout.native) {
		return;
	}
	constexpr int32_t P = int32_t(sizeof(void *));
	Dictionary untyped;
	Dictionary frozen;
	frozen[1] = 1;
	frozen.make_read_only();
	Dictionary typed_value;
	typed_value.set_typed(Variant::NIL, StringName(), Variant(), Variant::FLOAT, StringName(), Variant());
	Dictionary typed_both;
	typed_both.set_typed(Variant::STRING_NAME, StringName(), Variant(), Variant::VECTOR2I, StringName(), Variant());
	const auto int_at = [](const Dictionary &p_dictionary, int32_t p_offset) {
		int32_t value;
		std::memcpy(&value, dictionary_private(p_dictionary) + p_offset, sizeof(value));
		return value;
	};
	if (pointer_in(dictionary_private(untyped), P) != nullptr || pointer_in(dictionary_private(frozen), P) == nullptr) {
		return;
	}
	int32_t typed_at = -1;
	for (int32_t offset = dictionary_layout.typed_key + 4; offset <= dictionary_layout.typed_key + 16 * P && typed_at < 0; offset += 4) {
		if (int_at(untyped, offset) == Variant::NIL && int_at(typed_value, offset) == Variant::FLOAT && int_at(typed_both, offset) == Variant::VECTOR2I) {
			typed_at = offset;
		}
	}
	if (typed_at < 0) {
		return;
	}
	dictionary_layout.read_only = P;
	dictionary_layout.typed_value = typed_at;
	// Each write made through set_keyed() and through the engine on a copy.
	for (int64_t i = 0; i < 30; i++) {
		untyped[i] = i;
		untyped[vformat("gdnc_probe_%d", i)] = i;
		untyped[StringName(vformat("gdnc_probe_name_%d", i))] = i;
		typed_value[i] = double(i);
	}
	typed_both[StringName("a")] = Vector2i(1, 2);
	Dictionary reference = untyped.duplicate(true);
	Dictionary typed_reference = typed_value.duplicate(true);
	Dictionary both_reference = typed_both.duplicate(true);
	Variant targets[] = { untyped, typed_value, typed_both };
	Dictionary *references[] = { &reference, &typed_reference, &both_reference };
	const Ref<RefCounted> object = memnew(RefCounted);
	const Variant writes[][3] = {
		{ 0, int64_t(3), String("three") }, // An int key, a value of another type.
		{ 0, String("gdnc_probe_4"), Array() }, // A String key.
		{ 0, StringName("gdnc_probe_name_5"), 5.5 }, // A StringName key.
		{ 0, int64_t(100), 1 }, // A new key.
		{ 0, StringName("gdnc_probe_7"), 7 }, // A StringName equal to a String key.
		{ 0, int64_t(6), object }, // An object.
		{ 1, int64_t(2), 2.5 }, // A typed value of its type.
		{ 1, int64_t(3), int64_t(3) }, // A typed value of another type, converted.
		{ 2, StringName("a"), Vector2i(3, 4) },
		{ 2, String("a"), Vector2i(5, 6) }, // A key converted to the typed key type.
	};
	bool matches = true;
	for (const Variant *write : writes) {
		const int which = int(write[0]);
		bool engine_valid = false;
		Variant engine_target = *references[which];
		engine_target.set(write[1], write[2], &engine_valid);
		matches = matches && set_keyed(targets[which], write[1], write[2]) == engine_valid;
	}
	matches = matches && untyped.recursive_equal(reference, 2) && typed_value.recursive_equal(typed_reference, 2) && typed_both.recursive_equal(both_reference, 2);
	matches = matches && untyped.keys() == reference.keys() && typed_value[3].get_type() == Variant::FLOAT;
	if (!matches) {
		dictionary_layout.read_only = -1;
		dictionary_layout.typed_value = -1;
	}
}

int32_t name_string_offset = -1;

void assign_name_text_engine(Variant &r_target, const Variant &p_name) {
	assign(r_target, String(*internal_pointer<StringName>(p_name)));
}

// Finds where StringName::_Data keeps its text (name_string_offset): the
// String the engine's String(StringName) copies, sharing its characters,
// at the same offset in names of every kind of text (ASCII, a space,
// beyond Latin-1); none for an empty StringName, which holds no data.
static void find_name_string() {
	name_string_offset = -1;
	const StringName names[] = { StringName("gdnc_name_probe"), StringName("gdnc name probe"), StringName(String::utf8("gdnc \u00e9\u4e2d\U0001f600")) };
	if (held_pointer(Variant(StringName())) != nullptr) {
		return;
	}
	for (int32_t offset = 0; offset <= 4 * int32_t(sizeof(void *)) && name_string_offset < 0; offset += int32_t(sizeof(void *))) {
		bool all = true;
		for (const StringName &name : names) {
			const String text = name;
			const uint8_t *characters = pointer_in(reinterpret_cast<const uint8_t *>(text._native_ptr()), 0);
			all = all && name_data(name) != nullptr && characters != nullptr && pointer_in(name_data(name), offset) == characters;
		}
		name_string_offset = all ? offset : -1;
	}
}

// Sets empty_result_native: the engine's own duplicate() of an Array and of
// a Dictionary, written over null ones as ResultSlot leaves them, must read
// back whole.
static void find_empty_results() {
	empty_result_native = false;
	if (!internal_inline_native || !empty_is_zero<NodePath>()) {
		return;
	}
	const GDExtensionPtrBuiltInMethod duplicate_array = godot::internal::get_builtin_method(GDEXTENSION_VARIANT_TYPE_ARRAY, "duplicate", 636440122);
	const GDExtensionPtrBuiltInMethod duplicate_dictionary = godot::internal::get_builtin_method(GDEXTENSION_VARIANT_TYPE_DICTIONARY, "duplicate", 830099069);
	if (duplicate_array == nullptr || duplicate_dictionary == nullptr) {
		return;
	}
	Array array;
	array.push_back(7);
	Dictionary dictionary;
	dictionary[7] = 8;
	const GDExtensionBool deep = false;
	const GDExtensionConstTypePtr args[] = { &deep };
	LocalVariant results[2];
	const int32_t types[] = { Variant::ARRAY, Variant::DICTIONARY };
	for (int i = 0; i < 2; i++) {
		std::memcpy(results[i].get()._native_ptr(), &types[i], sizeof(types[i]));
	}
	duplicate_array(array._native_ptr(), args, internal_pointer<Array>(results[0].get()), 1);
	duplicate_dictionary(dictionary._native_ptr(), args, internal_pointer<Dictionary>(results[1].get()), 1);
	for (LocalVariant &result : results) {
		if (held_pointer(result.get()) == nullptr) {
			write_nil(result.get());
			return;
		}
	}
	empty_result_native = *internal_pointer<Array>(results[0].get()) == array && *internal_pointer<Dictionary>(results[1].get()) == dictionary;
}

bool check_variant_layout() {
	// An int and a float, read back through the engine's own accessors.
	const int64_t number = INT64_C(0x123456789abcdef);
	Variant value = number;
	GDExtensionVariantGetInternalPtrFunc get_int = gdextension_interface::variant_get_ptr_internal_getter(GDEXTENSION_VARIANT_TYPE_INT);
	if (sizeof(Variant) < 16 || type_of(value) != Variant::INT || get_int(value._native_ptr()) != reinterpret_cast<uint8_t *>(value._native_ptr()) + 8) {
		return false;
	}
	write_trivial(value, Variant::FLOAT, 0.5);
	if (value.get_type() != Variant::FLOAT || double(value) != 0.5) {
		return false;
	}
	// An object, found again from the ID validated_object() reads; and a
	// reference-counted one, whose pointer held_object() reads.
	const Variant object = Engine::get_singleton();
	Ref<RefCounted> counted;
	counted.instantiate();
	const Variant counted_value = counted;
	if (validated_object(object) != Engine::get_singleton()->_owner || held_object(counted_value) != counted->_owner || validated_object(counted_value) != counted->_owner) {
		return false;
	}
	find_refcount_offset();
	find_object_id_offset();
	check_container_refcounts();
	check_internal_layout();
	check_packed_layout();
	check_dictionary_layout();
	find_name_string();
	check_dictionary_writes();
	check_array_writes();
	empty_string_is_zero = empty_is_zero<String>() && empty_is_zero<StringName>();
	empty_packed_is_zero = empty_is_zero<PackedByteArray>() && empty_is_zero<PackedInt32Array>() && empty_is_zero<PackedInt64Array>() &&
			empty_is_zero<PackedFloat32Array>() && empty_is_zero<PackedFloat64Array>() && empty_is_zero<PackedStringArray>() &&
			empty_is_zero<PackedVector2Array>() && empty_is_zero<PackedVector3Array>() && empty_is_zero<PackedColorArray>() &&
			empty_is_zero<PackedVector4Array>();
	find_empty_results();
	return true;
}

void clear_constants() {
	if (native_class_names != nullptr) {
		memdelete(native_class_names);
		native_class_names = nullptr;
	}
	if (native_classes != nullptr) {
		memdelete(native_classes);
		native_classes = nullptr;
	}
	if (interned_values != nullptr) {
		for (Variant *value : *interned_values) {
			memdelete(value);
		}
		memdelete(interned_values);
		interned_values = nullptr;
	}
	if (decoded_constants != nullptr) {
		memdelete(decoded_constants);
		decoded_constants = nullptr;
	}
	if (interned_names != nullptr) {
		for (NameConstant *name : *interned_names) {
			memdelete(name);
		}
		memdelete(interned_names);
		interned_names = nullptr;
	}
	if (interned_strings != nullptr) {
		for (StringConstant *string : *interned_strings) {
			memdelete(string);
		}
		memdelete(interned_strings);
		interned_strings = nullptr;
	}
}

Variant singleton(const char *p_name) {
	// The engine's object, not godot-cpp's wrapper: a wrapper stays bound to
	// it, and the engine frees Time, OS, ClassDB and other core singletons
	// after unloading extensions (unregister_core_types()), calling the
	// wrapper's free callback in unloaded code (a crash at exit on Windows).
	const StringName name = StringName(String::utf8(p_name));
	return object_variant(gdextension_interface::global_get_singleton(name._native_ptr()));
}

bool is_shared(const Variant &p_value) {
	// A copy of Variant::is_type_shared() (core/variant/variant.cpp).
	switch (type_of(p_value)) {
		case Variant::OBJECT:
		case Variant::DICTIONARY:
		case Variant::ARRAY:
		case Variant::PACKED_BYTE_ARRAY:
		case Variant::PACKED_INT32_ARRAY:
		case Variant::PACKED_INT64_ARRAY:
		case Variant::PACKED_FLOAT32_ARRAY:
		case Variant::PACKED_FLOAT64_ARRAY:
		case Variant::PACKED_STRING_ARRAY:
		case Variant::PACKED_VECTOR2_ARRAY:
		case Variant::PACKED_VECTOR3_ARRAY:
		case Variant::PACKED_COLOR_ARRAY:
		case Variant::PACKED_VECTOR4_ARRAY:
			return true;
		default:
			return false;
	}
}

bool objects_equal_engine(bool p_equal, const Variant &p_a, const Variant &p_b) {
	LocalVariant result;
	evaluate_engine(p_equal ? Variant::OP_EQUAL : Variant::OP_NOT_EQUAL, p_a, p_b, result.get());
	return to_bool(result.get());
}

bool is_freed(const Variant &p_value) {
	return type_of(p_value) == Variant::OBJECT && held_object(p_value) == nullptr && object_id_of(p_value) != 0;
}

bool check_native(const Variant &p_value, const StringName &p_class, String &r_error, bool p_return) {
	const auto fail = [&](const String &p_assign_type) {
		// OPCODE_RETURN_TYPED_NATIVE names the value as _get_var_type() does.
		r_error = p_return ? vformat(R"(Trying to return a value of type "%s" from a function whose return type is "%s".)", debug_type_name(p_value), p_class)
						   : vformat("Trying to assign value of type '%s' to a variable of type '%s'.", p_assign_type, p_class);
		return false;
	};
	const Variant::Type type = type_of(p_value);
	if (type == Variant::NIL) {
		return true;
	}
	if (type != Variant::OBJECT) {
		return fail(Variant::get_type_name(type));
	}
	const GDExtensionObjectPtr object = held_object(p_value);
	if (object == nullptr) {
		if (object_id_of(p_value) == 0) {
			return true;
		}
		r_error = p_return ? "Trying to return a previously freed instance." : "Trying to assign invalid previously freed instance.";
		return false;
	}
	if (!is_engine_class(object, p_class)) {
		return fail(internal::get_object_instance_binding(object)->get_class());
	}
	return true;
}

void object_script(GDExtensionObjectPtr p_object, Variant &r_script) {
	static MethodBindCache cache = { "Object", "get_script", INT64_C(1214101251), nullptr };
	ptrcall_method_bind(cache, p_object, nullptr, &r_script);
}

// The compiled class of `p_object`'s script (no godot-cpp wrapper for the object).
static const CompiledClass *script_compiled_class(GDExtensionObjectPtr p_object) {
	LocalVariant script;
	object_script(p_object, script.get());
	const GDExtensionObjectPtr held = held_object(script.get());
	const GDNCScript *compiled = Object::cast_to<GDNCScript>(existing_wrapper(held));
	return compiled != nullptr ? compiled->get_compiled_class() : nullptr;
}

// Whether `p_object` (not null) runs compiled script `p_class` or a script
// extending it: natively from its compiled script instance, or, without one
// (a placeholder instance), from its script.
static bool has_script(GDExtensionObjectPtr p_object, const ClassInfo *p_class) {
	const CompiledClass *own = instance_class(p_object);
	for (const CompiledClass *compiled = own != nullptr ? own : script_compiled_class(p_object); compiled != nullptr; compiled = base_of(compiled)) {
		if (compiled->info == p_class) {
			return true;
		}
	}
	return false;
}

String iterate_error(const Variant &p_container, const char *p_step, bool p_object) {
	const bool get = std::strcmp(p_step, "get") == 0;
	if (p_object) {
		const Object *object = p_container.get_validated_object();
		if (object == nullptr) {
			return is_freed(p_container) ? "Trying to iterate on a previously freed object." : "Trying to iterate on a null value.";
		}
		// The interpreter names _iter_next for a failed _iter_init too.
		return vformat(R"(There was an error calling "%s" on iterator object of type "%s".)", get ? "_iter_get" : "_iter_next", script_debug_name(Variant(object->get_script()).get_validated_object()));
	}
	const String type = Variant::get_type_name(p_container.get_type());
	if (get) {
		return vformat("Unable to obtain iterator object of type '%s'.", type);
	}
	return std::strcmp(p_step, "next") == 0 ? vformat("Unable to iterate on object of type '%s' (type changed since first iteration?).", type) : vformat("Unable to iterate on object of type '%s'.", type);
}

String container_type_error(const Variant &p_value, const String &p_expected, bool p_return) {
	if (p_return) {
		return vformat(R"(Trying to return a value of type "%s" from a function whose return type is "%s".)", debug_type_name(p_value), p_expected);
	}
	const bool is_array = p_expected.begins_with("Array");
	if (type_of(p_value) != (is_array ? Variant::ARRAY : Variant::DICTIONARY)) {
		return vformat(R"(Trying to assign a value of type "%s" to a variable of type "%s".)", Variant::get_type_name(type_of(p_value)), p_expected);
	}
	return vformat(R"(Trying to assign %s of type "%s" to a variable of type "%s".)", is_array ? "an array" : "a dictionary", debug_type_name(p_value), p_expected);
}

// The file name of a compiled class's script, as the interpreter's typed
// assignments name scripts (Script::get_path().get_file(); an inner class
// has its outer script's path).
// Script::get_path().get_file(): empty for an inner class, which has no
// resource path of its own.
static String script_file(const ClassInfo *p_class) {
	const String path = String::utf8(p_class->path);
	return script_path_of(path) == path ? path.get_file() : String();
}

bool check_script(const Variant &p_value, const ClassInfo *p_class, String &r_error, bool p_return) {
	// An instance of a compiled class, found without the engine's script
	// lookups: of `p_class` or a subclass, it passes. Anything else (null,
	// freed, another script) takes the checks below, with their messages.
	if (const GDExtensionObjectPtr held = held_object(p_value)) {
		for (const CompiledClass *compiled = instance_class(held); compiled != nullptr; compiled = base_of(compiled)) {
			if (compiled->info == p_class) {
				return true;
			}
		}
	}
	const auto fail = [&](const String &p_assign_message) {
		// OPCODE_RETURN_TYPED_SCRIPT and OPCODE_ASSIGN_TYPED_SCRIPT.
		r_error = p_return ? vformat(R"(Trying to return a value of type "%s" from a function whose return type is "%s".)", debug_type_name(p_value), script_debug_name(intern_compiled_script(p_class)->get_validated_object()))
						   : p_assign_message;
		return false;
	};
	if (type_of(p_value) != Variant::OBJECT && type_of(p_value) != Variant::NIL) {
		return fail(vformat("Trying to assign a non-object value to a variable of type '%s'.", script_file(p_class)));
	}
	const GDExtensionObjectPtr held = held_object(p_value);
	if (held == nullptr && is_freed(p_value)) {
		r_error = p_return ? "Trying to return a previously freed instance." : "Trying to assign invalid previously freed instance.";
		return false;
	}
	if (held != nullptr && !has_script(held, p_class)) {
		Object *object = internal::get_object_instance_binding(held);
		const Variant script = object->get_script();
		const Script *value_script = Object::cast_to<Script>(script.get_validated_object());
		const GDNCScript *compiled = Object::cast_to<GDNCScript>(value_script);
		String value_type = object->get_class();
		if (compiled != nullptr && compiled->get_compiled_class() != nullptr) {
			value_type = script_file(compiled->get_compiled_class()->info);
		} else if (value_script != nullptr) {
			value_type = value_script->get_path().get_file();
		}
		return fail(vformat("Trying to assign value of type '%s' to a variable of type '%s'.", value_type, script_file(p_class)));
	}
	return true;
}

bool is_script(const Variant &p_value, const ClassInfo *p_class, bool &r_result, String &r_error) {
	const GDExtensionObjectPtr object = held_object(p_value);
	if (object == nullptr && is_freed(p_value)) {
		r_error = "Left operand of 'is' is a previously freed instance.";
		return false;
	}
	r_result = object != nullptr && has_script(object, p_class);
	return true;
}

bool script_instance_of(const Variant &p_value, const ClassInfo *p_class, bool &r_result) {
	if (type_of(p_value) != Variant::OBJECT) {
		r_result = false;
		return true;
	}
	const GDExtensionObjectPtr object = held_object(p_value);
	if (object == nullptr) {
		r_result = false;
		return object_id_of(p_value) == 0; // A freed object: the full call reports it.
	}
	r_result = has_script(object, p_class);
	return true;
}

bool cast_script(const Variant &p_value, const ClassInfo *p_class, Variant &r_ret, String &r_error) {
	const GDExtensionObjectPtr object = held_object(p_value);
	if (object == nullptr && is_freed(p_value)) {
		r_error = "Trying to cast a freed object.";
		return false;
	}
	if (type_of(p_value) != Variant::OBJECT && type_of(p_value) != Variant::NIL) {
		r_error = "Invalid cast: can't convert a non-object value to an object type.";
		return false;
	}
	if (object != nullptr && !has_script(object, p_class)) {
		clear(r_ret);
	} else {
		assign(r_ret, p_value);
	}
	return true;
}

// As GDScriptDataType::is_type(): nil and a null object pass, a freed object does not.
bool is_script_argument(const Variant &p_value, const ClassInfo *p_class) {
	if (type_of(p_value) == Variant::NIL) {
		return true;
	}
	if (type_of(p_value) != Variant::OBJECT) {
		return false;
	}
	const GDExtensionObjectPtr object = held_object(p_value);
	return object != nullptr ? has_script(object, p_class) : !is_freed(p_value);
}

bool is_native_argument(const Variant &p_value, const StringName &p_class) {
	if (type_of(p_value) == Variant::NIL) {
		return true;
	}
	if (type_of(p_value) != Variant::OBJECT) {
		return false;
	}
	const GDExtensionObjectPtr object = held_object(p_value);
	return object != nullptr ? is_engine_class(object, p_class) : !is_freed(p_value);
}

bool is_native(const Variant &p_value, const StringName &p_class, bool &r_result, String &r_error) {
	const GDExtensionObjectPtr object = held_object(p_value);
	if (object == nullptr && is_freed(p_value)) {
		r_error = "Left operand of 'is' is a previously freed instance.";
		return false;
	}
	r_result = object != nullptr && is_engine_class(object, p_class);
	return true;
}

bool reflect_call(const char *p_method, const Variant &p_base, const Variant *p_arg, Variant &r_ret) {
	if (std::strcmp(p_method, "get_method") == 0) {
		const StringName method = type_of(p_base) == Variant::CALLABLE ? callable_method(p_base) : StringName();
		if (method == StringName()) {
			return false;
		}
		r_ret = method;
		return true;
	}
	// A compiled script, or a compiled coroutine's state, always has its
	// wrapper; any other object gets none. Both are reference-counted: any
	// other value is neither, without the lookups.
	if (!is_ref_counted(p_base)) {
		return false;
	}
	// is_class() differs for them only with the classes the interpreter's
	// GDScript and GDScriptFunctionState have and theirs lack, or the
	// reverse: any other StringName's answer is the engine's, without the
	// lookups.
	if (std::strcmp(p_method, "is_class") == 0 && p_arg != nullptr && type_of(*p_arg) == Variant::STRING_NAME) {
		static const StringName names[] = { StringName("GDScript"), StringName("GDNCScript"), StringName("ScriptExtension"), StringName("GDScriptFunctionState"), StringName("GDNCFunctionState") };
		const StringName &name = *internal_pointer<StringName>(*p_arg);
		if (std::none_of(std::begin(names), std::end(names), [&](const StringName &p_name) { return same_name(name, p_name); })) {
			return false;
		}
	}
	Object *object = existing_wrapper(held_object(p_base));
	if (Object::cast_to<GDNCFunctionState>(object) != nullptr) {
		// The interpreter's GDScriptFunctionState, as which it shows (_to_string()).
		static const StringName interpreted("GDScriptFunctionState");
		static const StringName compiled("GDNCFunctionState");
		if (std::strcmp(p_method, "get_class") == 0) {
			r_ret = String(interpreted);
			return true;
		}
		if (std::strcmp(p_method, "is_class") == 0 && p_arg != nullptr && (p_arg->get_type() == Variant::STRING || p_arg->get_type() == Variant::STRING_NAME)) {
			const StringName name = *p_arg;
			r_ret = name == interpreted || (name != compiled && object_is_class(object->_owner, name));
			return true;
		}
		return false;
	}
	if (Object::cast_to<GDNCScript>(object) == nullptr) {
		return false;
	}
	if (std::strcmp(p_method, "get_class") == 0) {
		r_ret = String("GDScript");
		return true;
	}
	if (std::strcmp(p_method, "is_class") == 0 && p_arg != nullptr && (p_arg->get_type() == Variant::STRING || p_arg->get_type() == Variant::STRING_NAME)) {
		r_ret = is_engine_class(object->_owner, StringName(*p_arg));
		return true;
	}
	return false;
}

// The checks of VariantUtilityFunctions (core/variant/variant_utility.cpp)
// for the functions taking Variant parameters, as a GDExtensionCallError
// (`r_message` set instead where the function returns its own message).
// Of the variadic functions only max() and min() have checks; the emitter
// emits none for the others (emit_utility_argument_check()).
static void variant_utility_checks(const char *p_function, const Variant **p_args, int p_argc, GDExtensionCallError &r_error, String &r_message) {
	const auto is = [p_function](const char *p_name) { return std::strcmp(p_function, p_name) == 0; };
	const auto invalid = [&](int p_argument, Variant::Type p_expected) {
		r_error.error = GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT;
		r_error.argument = p_argument;
		r_error.expected = p_expected;
	};
	const auto is_number = [](const Variant &p_value) {
		return type_of(p_value) == Variant::INT || type_of(p_value) == Variant::FLOAT;
	};
	const auto is_numeric = [](const Variant &p_value) {
		switch (type_of(p_value)) {
			case Variant::INT:
			case Variant::FLOAT:
			case Variant::VECTOR2:
			case Variant::VECTOR2I:
			case Variant::VECTOR3:
			case Variant::VECTOR3I:
			case Variant::VECTOR4:
			case Variant::VECTOR4I:
				return true;
			default:
				return false;
		}
	};
	static const char *const NUMERIC = R"(Argument "x" must be "int", "float", "Vector2", "Vector2i", "Vector3", "Vector3i", "Vector4", or "Vector4i".)";
	if (is("floor") || is("ceil") || is("round") || is("abs") || is("sign")) {
		if (!is_numeric(*p_args[0])) {
			r_message = NUMERIC;
		}
	} else if (is("snapped")) {
		const Variant &x = *p_args[0];
		const Variant &step = *p_args[1];
		if (!is_numeric(x)) {
			r_message = NUMERIC;
		} else if (x.get_type() != step.get_type()) {
			if (is_number(x)) {
				if (!is_number(step)) {
					r_message = R"(Argument "step" must be "int" or "float".)";
				}
			} else {
				invalid(1, x.get_type());
			}
		}
	} else if (is("lerp")) {
		const Variant &from = *p_args[0];
		switch (from.get_type()) {
			case Variant::INT:
			case Variant::FLOAT:
			case Variant::VECTOR2:
			case Variant::VECTOR3:
			case Variant::VECTOR4:
			case Variant::QUATERNION:
			case Variant::BASIS:
			case Variant::COLOR:
			case Variant::TRANSFORM2D:
			case Variant::TRANSFORM3D:
				if (from.get_type() != p_args[1]->get_type()) {
					invalid(1, from.get_type());
				}
				break;
			default:
				r_message = R"(Argument "from" must be "int", "float", "Vector2", "Vector3", "Vector4", "Color", "Quaternion", "Basis", "Transform2D", or "Transform3D".)";
		}
	} else if (is("wrap")) {
		const Variant::Type x_type = p_args[0]->get_type();
		if (!is_number(*p_args[0])) {
			invalid(0, Variant::FLOAT);
		} else if (!is_number(*p_args[1])) {
			invalid(1, x_type);
		} else if (!is_number(*p_args[2])) {
			invalid(2, x_type);
		}
	} else if (is("max") || is("min")) {
		for (int i = 0; i < p_argc && r_error.error == GDEXTENSION_CALL_OK; i++) {
			if (!is_number(*p_args[i])) {
				invalid(i, Variant::FLOAT);
			}
		}
	} else if (is("clamp")) {
		Variant value = *p_args[0];
		Variant ret;
		bool valid = false;
		Variant::evaluate(Variant::OP_LESS, value, *p_args[1], ret, valid);
		if (!valid) {
			invalid(1, value.get_type());
			return;
		}
		if (ret.booleanize()) {
			value = *p_args[1];
		}
		Variant::evaluate(Variant::OP_GREATER, value, *p_args[2], ret, valid);
		if (!valid) {
			invalid(2, value.get_type());
		}
	} else if (is("weakref")) {
		if (p_args[0]->get_type() != Variant::OBJECT && p_args[0]->get_type() != Variant::NIL) {
			invalid(0, Variant::OBJECT);
		}
	}
}

bool check_utility_call(const char *p_function, const Variant **p_args, int p_argc, const Variant::Type *p_types, int p_count, Variant &r_ret, GDExtensionCallError &r_error) {
	r_error = {};
	if (p_types != nullptr && p_argc != p_count) {
		r_error.error = p_argc < p_count ? GDEXTENSION_CALL_ERROR_TOO_FEW_ARGUMENTS : GDEXTENSION_CALL_ERROR_TOO_MANY_ARGUMENTS;
		r_error.expected = p_count;
		return false;
	}
	// Typed parameters: VariantCasterAndValidate's strict check.
	for (int i = 0; p_types != nullptr && i < p_argc; i++) {
		if (p_types[i] != Variant::NIL && !Variant::can_convert_strict(p_args[i]->get_type(), p_types[i])) {
			r_error = { GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT, i, p_types[i] };
			return false;
		}
	}
	String message;
	variant_utility_checks(p_function, p_args, p_argc, r_error, message);
	if (!message.is_empty()) {
		r_error = { GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT, 0, Variant::NIL };
		r_ret = message;
	}
	return r_error.error == GDEXTENSION_CALL_OK;
}

String utility_argument_error(const char *p_function, const Variant **p_args, int p_argc, const Variant::Type *p_types) {
	Variant ret;
	GDExtensionCallError error;
	if (check_utility_call(p_function, p_args, p_argc, p_types, p_argc, ret, error)) {
		return String();
	}
	// As OPCODE_CALL_UTILITY words them (gdscript_vm.cpp).
	const String function = String::utf8(p_function);
	if (ret.get_type() == Variant::STRING && !String(ret).is_empty()) {
		return vformat(R"*(Error calling utility function "%s()": %s)*", function, String(ret));
	}
	return call_error_text(vformat(R"*(utility function "%s()")*", function), p_args, p_argc, ret, error);
}

void construct_object(const StringName &p_class, Variant &r_object) {
	// ClassDB::instantiate_no_placeholders(), what GDScriptNativeClass::instantiate()
	// calls for `Base.new()` and a script's base (GDScript::_new()); the bound
	// ClassDB.instantiate() would add a method call and a Variant round trip.
	// The deprecated classdb_construct_object, as its replacement
	// classdb_construct_object3 skips NOTIFICATION_POSTINITIALIZE
	// (ClassDB::instantiate_without_postinitialization_with_refcount()); an
	// export template built with deprecated=no lacks it.
	const GDExtensionObjectPtr object = gdextension_interface::classdb_construct_object(p_class._native_ptr());
	// Variant(Object *): a RefCounted's first reference (init_ref()), as Ref<RefCounted>(r) takes it.
	if (object != nullptr) {
		object_result(object, false, r_object);
	}
}

void native_new(const StringName &p_class, Variant &r_target) {
	// Made in a LocalVariant, and the target's old value released after, as
	// the interpreter's assignment does: no godot-cpp Variant, whose
	// get_type() and destruction are engine calls.
	LocalVariant instance;
	construct_object(p_class, instance.get());
	if (type_of(instance.get()) == Variant::NIL) {
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Parameter \"o\" is null.", vformat("Class type: '%s' is not instantiable.", p_class));
	}
	assign(r_target, std::move(instance.get()));
}

Ref<Resource> load_resource(const char *p_path) {
	return ResourceLoader::get_singleton()->load(String::utf8(p_path));
}

Variant rest_arguments(const Variant *const *p_args, GDExtensionInt p_argc, int p_fixed) {
	Array rest;
	for (GDExtensionInt i = p_fixed; i < p_argc; i++) {
		rest.push_back(*p_args[i]);
	}
	return rest;
}

const Variant *global_slot(const StringName &p_name) {
	return GDNCLanguage::get_singleton() != nullptr ? GDNCLanguage::get_singleton()->global_slot(p_name) : &nil_variant.get();
}

// Native reference counting of Strings, StringNames, NodePaths and packed
// arrays (gdnc_runtime.h), last in the file: placed before the functions
// above, it moved them, and the measured speed of benchmarks that call
// them changed with their placement (up to 5% either way).

bool add_shared_reference(const Variant &p_value, Variant::Type p_type, uint32_t p_minimum, int32_t p_delta) {
	uint8_t *data = held_pointer(p_value);
	if (p_type == Variant::STRING) {
		return string_refcount_offset != 0 && (data == nullptr || add_if_at_least(*reinterpret_cast<std::atomic<uint64_t> *>(data + string_refcount_offset), uint64_t(p_minimum), p_delta));
	}
	const int32_t offset = p_type == Variant::STRING_NAME || p_type == Variant::NODE_PATH ? (name_refcount_native ? 0 : -1) : packed_refcount_offset;
	return offset >= 0 && (data == nullptr || add_if_at_least(*reinterpret_cast<std::atomic<uint32_t> *>(data + offset), p_minimum, p_delta));
}

static void destroy_variant_native(GDExtensionVariantPtr p_self) {
	const Variant &value = *static_cast<const Variant *>(p_self);
	if (!add_shared_reference(value, type_of(value), 2, -1)) {
		gdextension_interface::variant_destroy(p_self);
	}
}

// Until check_shared_refcounts() (the engine's function is not known
// before the extension initialises).
static void destroy_variant_engine(GDExtensionVariantPtr p_self) {
	gdextension_interface::variant_destroy(p_self);
}

GDExtensionInterfaceVariantDestroy destroy_variant[Variant::VARIANT_MAX] = {};
static const bool destroy_variant_filled = [] {
	for (GDExtensionInterfaceVariantDestroy &destroy : destroy_variant) {
		destroy = destroy_variant_engine;
	}
	return true;
}();

void release_counted(Variant &r_target) {
	if (is_trivial(type_of(r_target))) {
		write_nil(r_target); // Vectors, colors...: nothing to release.
		return;
	}
	release(r_target);
}

// assign() for values with reference counts: in place when the only counts
// involved are objects' and containers' (try_copy_reference()), or Strings',
// StringNames', NodePaths' and packed arrays' (assign_other()). As the
// engine's assignment: the same object or container again changes nothing;
// the new value is referenced before the old one is released.
void assign_counted(Variant &r_target, const Variant &p_value) {
	const Variant::Type target_type = type_of(r_target);
	const Variant::Type value_type = type_of(p_value);
	if (is_trivial(target_type) && is_trivial(value_type)) {
		std::memcpy(r_target._native_ptr(), p_value._native_ptr(), sizeof(Variant)); // Vectors, colors...: a plain copy too.
		return;
	}
	// A value held behind a pointer, into a Variant already holding one of
	// its type: copied into its storage, as the engine's Variant::operator=()
	// does, where godot-cpp's freed it and allocated another.
	if (target_type == value_type) {
		switch (value_type) {
			case Variant::TRANSFORM2D:
				*internal_pointer<Transform2D>(r_target) = *internal_pointer<Transform2D>(p_value);
				return;
			case Variant::AABB:
				*internal_pointer<AABB>(r_target) = *internal_pointer<AABB>(p_value);
				return;
			case Variant::BASIS:
				*internal_pointer<Basis>(r_target) = *internal_pointer<Basis>(p_value);
				return;
			case Variant::TRANSFORM3D:
				*internal_pointer<Transform3D>(r_target) = *internal_pointer<Transform3D>(p_value);
				return;
			case Variant::PROJECTION:
				*internal_pointer<Projection>(r_target) = *internal_pointer<Projection>(p_value);
				return;
			default:
				break;
		}
	}
	// An object's ID, or a container's data pointer. Likewise a String's,
	// StringName's, NodePath's or packed array's data: the same value, which
	// the engine's assignment would unreference and reference again.
	if (target_type == value_type && (value_type == Variant::OBJECT || is_container(value_type)) && object_id_of(r_target) == object_id_of(p_value)) {
		return;
	}
	if (target_type == value_type && is_shared_counted(value_type) && held_pointer(r_target) == held_pointer(p_value)) {
		return;
	}
	if (try_copy_reference(p_value, value_type)) {
		alignas(Variant) uint8_t old[sizeof(Variant)];
		std::memcpy(old, r_target._native_ptr(), sizeof(old));
		std::memcpy(r_target._native_ptr(), p_value._native_ptr(), sizeof(old));
		release(*reinterpret_cast<Variant *>(old));
		return;
	}
	assign_other(r_target, p_value);
}

void assign_other(Variant &r_target, const Variant &p_value) {
	const Variant::Type type = type_of(p_value);
	if (is_shared_counted(type) && add_shared_reference(p_value, type, 1, 1)) {
		alignas(Variant) uint8_t old[sizeof(Variant)];
		std::memcpy(old, r_target._native_ptr(), sizeof(old));
		std::memcpy(r_target._native_ptr(), p_value._native_ptr(), sizeof(old));
		release(*reinterpret_cast<Variant *>(old));
		return;
	}
	r_target = p_value;
}
template <typename T>
static bool construct_scalar_through_engine(Variant::Type p_type, const Variant &p_value, T &r_value, String &r_error) {
	const Variant *args[] = { &p_value };
	LocalVariant ret;
	if (!construct_call(p_type, args, 1, ret.get(), r_error)) {
		return false;
	}
	r_value = ret.get();
	return true;
}
bool construct_scalar_engine(const Variant &p_value, int64_t &r_value, String &r_error) {
	return construct_scalar_through_engine(Variant::INT, p_value, r_value, r_error);
}
bool construct_scalar_engine(const Variant &p_value, double &r_value, String &r_error) {
	return construct_scalar_through_engine(Variant::FLOAT, p_value, r_value, r_error);
}
bool construct_scalar_engine(const Variant &p_value, bool &r_value, String &r_error) {
	return construct_scalar_through_engine(Variant::BOOL, p_value, r_value, r_error);
}

int32_t string_refcount_offset = 0;
// The offset of a String's reference count from its characters (CowData's
// header before them), if it follows copies made and destroyed through the
// engine, then a native reference and release; 0 otherwise.
static int32_t find_string_refcount() {
	const String check = "GDNC reference count check";
	const Variant text = check;
	uint8_t *characters = held_pointer(text);
	if (characters == nullptr) {
		return 0;
	}
	// CowData's header (cowdata.h): the count, the capacity and the size
	// (with the terminating zero), padded to MAX_ALIGN: 24 or 32 bytes, so
	// the size is 8 or 16 bytes before the characters and the count 16 bytes
	// before the size. Only the header is read: the allocation starts with
	// it, and the memory before it may not be mapped (a release template's
	// String can start a page).
	int32_t found = 0;
	for (const int32_t size_at : { -8, -16 }) {
		uint64_t size;
		std::memcpy(&size, characters + size_at, sizeof(size));
		if (size == uint64_t(check.length() + 1)) {
			found = size_at - 16;
			break;
		}
	}
	if (found == 0) {
		return 0;
	}
	std::atomic<uint64_t> &count = *reinterpret_cast<std::atomic<uint64_t> *>(characters + found);
	const uint64_t start = count.load();
	{
		const std::vector<Variant> copies(3, text);
		if (count.load() != start + 3) {
			return 0;
		}
	}
	if (count.load() != start || !add_if_at_least(count, uint64_t(1), 1) || count.load() != start + 1) {
		return 0;
	}
	return add_if_at_least(count, uint64_t(2), -1) && count.load() == start ? found : 0;
}

// Turns on native reference counting of StringNames and NodePaths
// (name_refcount_native) if each count is where it expects, and finds
// packed arrays' (packed_refcount_offset: the same for every packed array
// type, after PackedArrayRefBase's vtable pointer) and Strings'
// (string_refcount_offset).
static void check_shared_refcounts() {
	for (GDExtensionInterfaceVariantDestroy &destroy : destroy_variant) {
		destroy = gdextension_interface::variant_destroy;
	}
	const Variant name = StringName("GDNC reference count check");
	const Variant path = NodePath("gdnc/reference/count");
	name_refcount_native = held_pointer(name) != nullptr && held_pointer(path) != nullptr && follows_copies(name) && follows_copies(path);
	const Variant packed[] = {
		PackedByteArray({ 1 }),
		PackedInt32Array({ 1 }),
		PackedInt64Array({ 1 }),
		PackedFloat32Array({ 1 }),
		PackedFloat64Array({ 1 }),
		PackedStringArray({ "a" }),
		PackedVector2Array({ Vector2() }),
		PackedVector3Array({ Vector3() }),
		PackedColorArray({ Color() }),
		PackedVector4Array({ Vector4() }),
	};
	packed_refcount_offset = -1;
	for (const int32_t offset : { 0, int32_t(sizeof(void *)) }) {
		bool all = true;
		for (const Variant &value : packed) {
			all = all && held_pointer(value) != nullptr && follows_copies(value, offset);
		}
		if (all) {
			packed_refcount_offset = offset;
			break;
		}
	}
	string_refcount_offset = find_string_refcount();
	for (int type = 0; type < Variant::VARIANT_MAX; type++) {
		const bool native = type == Variant::STRING							 ? string_refcount_offset != 0
				: type == Variant::STRING_NAME || type == Variant::NODE_PATH ? name_refcount_native
																			 : is_shared_counted(Variant::Type(type)) && packed_refcount_offset >= 0;
		if (native) {
			destroy_variant[type] = destroy_variant_native;
		}
	}
}

int64_t utility::posmod_engine(int64_t p_x, int64_t p_y) {
	return UtilityFunctions::posmod(p_x, p_y);
}

// OPCODE_CONSTRUCT_TYPED_ARRAY and _DICTIONARY (declared beside typed_array()):
// here at the end, after the functions compiled code calls most, so that
// adding them moves none of those (docs/benchmarks.md, code placement).
void construct_typed_array(Variant &r_target, ElementType p_element, const Variant *const *p_elements, int p_count) {
	LocalVariant value;
	construct_empty(value.get(), Variant::ARRAY);
	Array &array = *internal_value<Array>(value.get());
	array.set_typed(p_element.type, *p_element.class_name, script_resource(p_element.script));
	if (p_count > 0) {
		array.resize(p_count);
		for (int i = 0; i < p_count; i++) {
			array.set(i, *p_elements[i]);
		}
	}
	assign(r_target, std::move(value.get()));
}

void construct_typed_dictionary(Variant &r_target, ElementType p_key, ElementType p_value, const Variant *const *p_entries, int p_count) {
	LocalVariant value;
	construct_empty(value.get(), Variant::DICTIONARY);
	Dictionary &dictionary = *internal_value<Dictionary>(value.get());
	dictionary.set_typed(p_key.type, *p_key.class_name, script_resource(p_key.script), p_value.type, *p_value.class_name, script_resource(p_value.script));
	for (int i = 0; i < p_count; i++) {
		dictionary.set(*p_entries[2 * i], *p_entries[2 * i + 1]);
	}
	assign(r_target, std::move(value.get()));
}

// A Signal or Callable made by its builtin constructor from an object and a
// name (constructor 2 of both, as godot-cpp's Signal(Object *, StringName)
// calls it), built in `r_target`'s value, where a Variant holds either
// (Variant(const Callable &)): no copy, no temporary to destroy.
static void object_and_name(GDExtensionPtrConstructor p_construct, Variant::Type p_type, GDExtensionObjectPtr p_object, const StringName &p_name, Variant &r_target) {
	release(r_target);
	const GDExtensionConstTypePtr args[] = { &p_object, p_name._native_ptr() };
	p_construct(reinterpret_cast<uint8_t *>(r_target._native_ptr()) + 8, args);
	const int32_t type = p_type;
	std::memcpy(r_target._native_ptr(), &type, sizeof(type));
}

void object_signal(GDExtensionObjectPtr p_object, const StringName &p_name, Variant &r_target) {
	static const GDExtensionPtrConstructor construct = gdextension_interface::variant_get_ptr_constructor(GDEXTENSION_VARIANT_TYPE_SIGNAL, 2);
	object_and_name(construct, Variant::SIGNAL, p_object, p_name, r_target);
}

void object_callable(GDExtensionObjectPtr p_object, const StringName &p_name, Variant &r_target) {
	static const GDExtensionPtrConstructor construct = gdextension_interface::variant_get_ptr_constructor(GDEXTENSION_VARIANT_TYPE_CALLABLE, 2);
	object_and_name(construct, Variant::CALLABLE, p_object, p_name, r_target);
}

Variant class_get_property(GDExtensionObjectPtr p_object, const StringName &p_name) {
	static MethodBindCache cache = { "ClassDB", "class_get_property", INT64_C(2498641674), nullptr };
	const void *args[] = { &p_object, &p_name };
	LocalVariant ret;
	ptrcall_method_bind(cache, ClassDBSingleton::get_singleton()->_owner, args, &ret.get());
	return std::move(ret.get());
}

Error class_set_property(GDExtensionObjectPtr p_object, const StringName &p_name, const Variant &p_value) {
	static MethodBindCache cache = { "ClassDB", "class_set_property", INT64_C(1690314931), nullptr };
	const void *args[] = { &p_object, &p_name, &p_value };
	int64_t ret = ERR_UNAVAILABLE;
	ptrcall_method_bind(cache, ClassDBSingleton::get_singleton()->_owner, args, &ret);
	return Error(ret);
}

void object_result_engine(GDExtensionObjectPtr p_object, bool p_owned, Variant &r_value) {
	if (p_owned) {
		struct ObjData {
			uint64_t id;
			GDExtensionObjectPtr object;
		};
		write_trivial(r_value, Variant::OBJECT, ObjData{ gdextension_interface::object_get_instance_id(p_object), p_object });
		return;
	}
	static const GDExtensionVariantFromTypeConstructorFunc construct = gdextension_interface::get_variant_from_type_constructor(GDEXTENSION_VARIANT_TYPE_OBJECT);
	construct(r_value._native_ptr(), &p_object);
}

// Last in the file, so as not to move the functions above.

GDExtensionPtrBuiltInMethod string_substr = nullptr;

// The numbers and vectors a `for` counts through (Variant::iter_init(),
// iter_next(); iter_get() returns the count itself): an int or a float from
// 0 below it, a Vector2 or Vector2i from x below y, a Vector3 or Vector3i
// from x towards y by z (in double for the float vectors). Returns -1 for
// any other type, else whether there is a first or next count.
static int native_iter_count(const Variant &p_container, Variant &r_iter, bool p_first) {
	switch (type_of(p_container)) {
		case Variant::INT: {
			const int64_t to = to_int(p_container);
			const int64_t index = p_first ? 0 : to_int(r_iter) + 1; // Below `to`: no overflow.
			if (p_first) {
				assign(r_iter, index);
				return index < to;
			}
			if (index >= to) {
				return false;
			}
			assign(r_iter, index);
			return true;
		}
		case Variant::FLOAT: {
			const double to = to_float(p_container);
			const double index = p_first ? 0.0 : to_float(r_iter) + 1;
			if (p_first) {
				assign(r_iter, index);
				return index < to;
			}
			if (index >= to) {
				return false;
			}
			assign(r_iter, index);
			return true;
		}
		case Variant::VECTOR2:
		case Variant::VECTOR2I: {
			const bool ints = type_of(p_container) == Variant::VECTOR2I;
			const Vector2 vector = ints ? Vector2() : to_value<Vector2>(p_container);
			const Vector2i vector_i = ints ? to_value<Vector2i>(p_container) : Vector2i();
			if (p_first) {
				if (ints) {
					assign(r_iter, int64_t(vector_i.x));
					return int64_t(vector_i.x) < int64_t(vector_i.y);
				}
				assign(r_iter, double(vector.x));
				return double(vector.x) < double(vector.y);
			}
			if (ints) {
				const int64_t index = to_int(r_iter) + 1;
				if (index >= int64_t(vector_i.y)) {
					return false;
				}
				assign(r_iter, index);
				return true;
			}
			const double index = to_float(r_iter) + 1;
			if (index >= double(vector.y)) {
				return false;
			}
			assign(r_iter, index);
			return true;
		}
		case Variant::VECTOR3: {
			const Vector3 vector = to_value<Vector3>(p_container);
			const double to = vector.y;
			const double step = vector.z;
			if (p_first) {
				const double from = vector.x;
				assign(r_iter, from);
				return from == to ? false : (from < to ? step > 0 : step < 0);
			}
			const double index = to_float(r_iter) + step;
			if ((step < 0 && index <= to) || (step > 0 && index >= to)) {
				return false;
			}
			assign(r_iter, index);
			return true;
		}
		case Variant::VECTOR3I: {
			const Vector3i vector = to_value<Vector3i>(p_container);
			const int64_t to = vector.y;
			const int64_t step = vector.z;
			if (p_first) {
				const int64_t from = vector.x;
				assign(r_iter, from);
				return from == to ? false : (from < to ? step > 0 : step < 0);
			}
			const int64_t index = to_int(r_iter) + step; // Counts stay near the int32 bounds: no overflow.
			if ((step < 0 && index <= to) || (step > 0 && index >= to)) {
				return false;
			}
			assign(r_iter, index);
			return true;
		}
		default:
			return -1;
	}
}

// Variant::iter_init()'s and iter_next()'s packed arrays and String: index
// 0 unless empty, then the next index while there is an element at it (the
// engine counts in an int, a PackedInt64Array's in an int64_t: the same
// below 2^31 elements). The size where it can be read here, else -1.
static int64_t native_iter_size(const Variant &p_container) {
	switch (type_of(p_container)) {
		case Variant::STRING:
			return string_length(p_container);
		case Variant::PACKED_BYTE_ARRAY:
		case Variant::PACKED_INT32_ARRAY:
		case Variant::PACKED_INT64_ARRAY:
		case Variant::PACKED_FLOAT32_ARRAY:
		case Variant::PACKED_FLOAT64_ARRAY:
		case Variant::PACKED_STRING_ARRAY:
		case Variant::PACKED_VECTOR2_ARRAY:
		case Variant::PACKED_VECTOR3_ARRAY:
		case Variant::PACKED_COLOR_ARRAY:
		case Variant::PACKED_VECTOR4_ARRAY:
			// Every element type keeps its elements at the same place.
			return packed_data_offset >= 0 ? cow_size(packed_elements<PackedByteArray>(p_container)) : -1;
		default:
			return -1;
	}
}

static bool is_counted_iteration(Variant::Type p_type) {
	return p_type == Variant::INT || p_type == Variant::FLOAT || p_type == Variant::VECTOR2 || p_type == Variant::VECTOR2I || p_type == Variant::VECTOR3 || p_type == Variant::VECTOR3I;
}

bool iter_init_other(const Variant &p_container, Variant &r_iter, bool &r_valid) {
	if (is_counted_iteration(type_of(p_container))) {
		r_valid = true;
		return native_iter_count(p_container, r_iter, true);
	}
	const int64_t size = native_iter_size(p_container);
	if (size < 0) {
		return p_container.iter_init(r_iter, r_valid);
	}
	r_valid = true;
	if (size == 0) {
		return false;
	}
	assign(r_iter, int64_t(0));
	return true;
}

bool iter_next_other(const Variant &p_container, Variant &r_iter, bool &r_valid) {
	const int64_t size = native_iter_size(p_container);
	if (size >= 0) {
		r_valid = true;
		const int64_t index = to_int(r_iter) + 1;
		if (index >= size) {
			return false;
		}
		assign(r_iter, index);
		return true;
	}
	if (is_counted_iteration(type_of(p_container))) {
		r_valid = true;
		return native_iter_count(p_container, r_iter, false);
	}
	return p_container.iter_next(r_iter, r_valid);
}

// ITERATE_STRING's character, `str->substr(idx, 1)`, into `r_target`.
// Where the target holds a one-character String no copy shares (CowData's
// count 1, as string_set_char()), the character is written over its own,
// as substr() copies it (append_utf32_unchecked()): no String is made.
// Else a character the engine's UTF-32 constructor keeps as it is (not
// NUL, a lone surrogate or past U+10FFFF, which it replaces) is made by
// that constructor in the target's String, saving the copy out of
// substr()'s return; anything else by substr() itself.
void string_character(const Variant &p_string, int64_t p_index, Variant &r_target) {
	if (string_size_native && p_index >= 0 && p_index < string_length(p_string)) {
		const char32_t character = reinterpret_cast<const char32_t *>(held_pointer(p_string))[p_index];
		if (string_refcount_offset != 0 && type_of(r_target) == Variant::STRING && string_length(r_target) == 1) {
			uint8_t *own = const_cast<uint8_t *>(held_pointer(r_target));
			if (reinterpret_cast<const std::atomic<uint64_t> *>(own + string_refcount_offset)->load(std::memory_order_acquire) == 1) {
				reinterpret_cast<char32_t *>(own)[0] = character;
				return;
			}
		}
		if (character != 0 && (character & 0xfffff800) != 0xd800 && character <= 0x10ffff) {
			release(r_target);
			std::memset(reinterpret_cast<uint8_t *>(r_target._native_ptr()) + 8, 0, sizeof(Variant) - 8);
			gdextension_interface::string_new_with_utf32_chars_and_len(internal_pointer<String>(r_target), &character, 1);
			const int32_t type = Variant::STRING;
			std::memcpy(r_target._native_ptr(), &type, sizeof(type));
			return;
		}
	}
	if (string_substr != nullptr) {
		const int64_t length = 1;
		const GDExtensionConstTypePtr args[] = { &p_index, &length };
		string_substr(internal_value<String>(p_string), args, string_in(r_target), 2);
		return;
	}
	assign(r_target, Variant(internal_value<String>(p_string)->substr(p_index, 1)));
}

// Variant::iter_get(): a count is itself (native_iter_count()); a packed
// array's element, `arr->get(idx)`, the Variant it returns (an int, a
// float, a String, a vector or a Color), read in place; a String's
// character, `str->substr(r_iter, 1)`, made in the value
// (string_character(), as a typed loop's). Anything else, a negative index (which packed_get() would
// count from the end) or one out of range (which the engine reports), from
// the engine.
// The natively read part of iter_get_other() and iter_get_other_into():
// the element, in `r_value` or (numbers and vectors) the iterator itself;
// null where the engine must give it.
static const Variant *iter_get_native(const Variant &p_container, const Variant &p_iter, Variant &r_value, bool &r_valid) {
	Variant &value = r_value;
	bool native = false;
	switch (type_of(p_container)) {
		case Variant::INT:
		case Variant::FLOAT:
		case Variant::VECTOR2:
		case Variant::VECTOR2I:
		case Variant::VECTOR3:
		case Variant::VECTOR3I:
			r_valid = true;
			return &p_iter;
		case Variant::STRING:
			string_character(p_container, to_int(p_iter), value);
			native = true;
			break;
		case Variant::PACKED_BYTE_ARRAY:
			native = to_int(p_iter) >= 0 && packed_get_value<PackedByteArray, int64_t>(p_container, to_int(p_iter), value);
			break;
		case Variant::PACKED_INT32_ARRAY:
			native = to_int(p_iter) >= 0 && packed_get_value<PackedInt32Array, int64_t>(p_container, to_int(p_iter), value);
			break;
		case Variant::PACKED_INT64_ARRAY:
			native = to_int(p_iter) >= 0 && packed_get_value<PackedInt64Array, int64_t>(p_container, to_int(p_iter), value);
			break;
		case Variant::PACKED_FLOAT32_ARRAY:
			native = to_int(p_iter) >= 0 && packed_get_value<PackedFloat32Array, double>(p_container, to_int(p_iter), value);
			break;
		case Variant::PACKED_FLOAT64_ARRAY:
			native = to_int(p_iter) >= 0 && packed_get_value<PackedFloat64Array, double>(p_container, to_int(p_iter), value);
			break;
		case Variant::PACKED_STRING_ARRAY:
			native = to_int(p_iter) >= 0 && packed_string_get(p_container, to_int(p_iter), value);
			break;
		case Variant::PACKED_VECTOR2_ARRAY:
			native = to_int(p_iter) >= 0 && packed_get_value<PackedVector2Array, Vector2>(p_container, to_int(p_iter), value);
			break;
		case Variant::PACKED_VECTOR3_ARRAY:
			native = to_int(p_iter) >= 0 && packed_get_value<PackedVector3Array, Vector3>(p_container, to_int(p_iter), value);
			break;
		case Variant::PACKED_COLOR_ARRAY:
			native = to_int(p_iter) >= 0 && packed_get_value<PackedColorArray, Color>(p_container, to_int(p_iter), value);
			break;
		case Variant::PACKED_VECTOR4_ARRAY:
			native = to_int(p_iter) >= 0 && packed_get_value<PackedVector4Array, Vector4>(p_container, to_int(p_iter), value);
			break;
		default:
			break;
	}
	if (native) {
		r_valid = true;
		return &value;
	}
	return nullptr;
}

const Variant &iter_get_other(const Variant &p_container, const Variant &p_iter, LocalVariant &r_storage, bool &r_valid) {
	if (const Variant *value = iter_get_native(p_container, p_iter, r_storage.get(), r_valid)) {
		return *value;
	}
	r_storage = p_container.iter_get(p_iter, r_valid);
	return r_storage.get();
}

void iter_get_other_into(const Variant &p_container, const Variant &p_iter, Variant &r_variable, bool &r_valid) {
	if (const Variant *value = iter_get_native(p_container, p_iter, r_variable, r_valid)) {
		if (value != &r_variable) {
			assign(r_variable, *value);
		}
		return;
	}
	LocalVariant value;
	value = p_container.iter_get(p_iter, r_valid);
	assign(r_variable, std::move(value.get()));
}

// `a == b` for two packed arrays of one type: OperatorEvaluatorEqual
// (variant_op.h), Vector::operator== (vector.h), are_spans_equal()
// (span.h): equal sizes, then every element equal, integers by memcmp(),
// others by their operator!= (no shortcut for the same elements: a NaN
// equals nothing), a String by its characters (same_string_data()).
template <typename A>
static bool same_packed(const uint8_t *p_a, const uint8_t *p_b) {
	using E = PackedElement<A>;
	const int64_t size = cow_size(p_a);
	if (size != cow_size(p_b)) {
		return false;
	}
	if constexpr (std::is_integral_v<E>) {
		return size == 0 || std::memcmp(p_a, p_b, size_t(size) * sizeof(E)) == 0;
	} else if constexpr (std::is_same_v<E, String>) {
		for (int64_t i = 0; i < size; i++) {
			const uint8_t *a;
			const uint8_t *b;
			std::memcpy(&a, p_a + i * int64_t(sizeof(a)), sizeof(a));
			std::memcpy(&b, p_b + i * int64_t(sizeof(b)), sizeof(b));
			if (!same_string_data(a, b)) {
				return false;
			}
		}
		return true;
	} else {
		for (int64_t i = 0; i < size; i++) {
			E a;
			E b;
			std::memcpy(&a, p_a + i * int64_t(sizeof(E)), sizeof(E));
			std::memcpy(&b, p_b + i * int64_t(sizeof(E)), sizeof(E));
			if (a != b) {
				return false;
			}
		}
		return true;
	}
}

bool packed_equal(const Variant &p_a, const Variant &p_b, bool &r_equal) {
	if (packed_data_offset < 0) {
		return false;
	}
	switch (type_of(p_a)) {
		case Variant::PACKED_BYTE_ARRAY:
			r_equal = same_packed<PackedByteArray>(packed_elements<PackedByteArray>(p_a), packed_elements<PackedByteArray>(p_b));
			return true;
		case Variant::PACKED_INT32_ARRAY:
			r_equal = same_packed<PackedInt32Array>(packed_elements<PackedInt32Array>(p_a), packed_elements<PackedInt32Array>(p_b));
			return true;
		case Variant::PACKED_INT64_ARRAY:
			r_equal = same_packed<PackedInt64Array>(packed_elements<PackedInt64Array>(p_a), packed_elements<PackedInt64Array>(p_b));
			return true;
		case Variant::PACKED_FLOAT32_ARRAY:
			r_equal = same_packed<PackedFloat32Array>(packed_elements<PackedFloat32Array>(p_a), packed_elements<PackedFloat32Array>(p_b));
			return true;
		case Variant::PACKED_FLOAT64_ARRAY:
			r_equal = same_packed<PackedFloat64Array>(packed_elements<PackedFloat64Array>(p_a), packed_elements<PackedFloat64Array>(p_b));
			return true;
		case Variant::PACKED_STRING_ARRAY:
			if (!string_size_native) {
				return false;
			}
			r_equal = same_packed<PackedStringArray>(packed_elements<PackedStringArray>(p_a), packed_elements<PackedStringArray>(p_b));
			return true;
		case Variant::PACKED_VECTOR2_ARRAY:
			r_equal = same_packed<PackedVector2Array>(packed_elements<PackedVector2Array>(p_a), packed_elements<PackedVector2Array>(p_b));
			return true;
		case Variant::PACKED_VECTOR3_ARRAY:
			r_equal = same_packed<PackedVector3Array>(packed_elements<PackedVector3Array>(p_a), packed_elements<PackedVector3Array>(p_b));
			return true;
		case Variant::PACKED_COLOR_ARRAY:
			r_equal = same_packed<PackedColorArray>(packed_elements<PackedColorArray>(p_a), packed_elements<PackedColorArray>(p_b));
			return true;
		case Variant::PACKED_VECTOR4_ARRAY:
			r_equal = same_packed<PackedVector4Array>(packed_elements<PackedVector4Array>(p_a), packed_elements<PackedVector4Array>(p_b));
			return true;
		default:
			return false;
	}
}

// VariantIndexedSetGet_String::set() and validated_set() (variant_setget.cpp)
// for their common case: a String value with a first character, an index
// in range (negative from the end), and characters not shared with a copy
// (CowData's count 1, so String::set()'s copy on write copies nothing): the
// value's first character written in place. False, writing nothing, for
// anything else (an empty value removes the character, a shared String is
// copied first, an index out of range fails), which the engine does.
static bool string_set_char(Variant &r_base, int64_t p_index, const Variant &p_value) {
	if (!string_size_native || string_refcount_offset == 0 || type_of(p_value) != Variant::STRING || string_length(p_value) == 0) {
		return false;
	}
	const int64_t length = string_length(r_base);
	const int64_t index = p_index < 0 ? p_index + length : p_index;
	if (index < 0 || index >= length) {
		return false;
	}
	uint8_t *characters = const_cast<uint8_t *>(held_pointer(r_base));
	if (reinterpret_cast<const std::atomic<uint64_t> *>(characters + string_refcount_offset)->load(std::memory_order_acquire) != 1) {
		return false;
	}
	reinterpret_cast<char32_t *>(characters)[index] = reinterpret_cast<const char32_t *>(held_pointer(p_value))[0];
	return true;
}

} // namespace gdnc
