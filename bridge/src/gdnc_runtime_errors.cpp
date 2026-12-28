// Part of gdnc_runtime.h: the interpreter's error messages.

#include "gdnc_runtime.h"

#include "class_info.h"
#include "gdnc_coroutine.h"
#include "gdnc_language.h"
#include "gdnc_script.h"

#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/core/gdextension_interface_loader.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cstring>
#include <vector>

using namespace godot;

namespace gdnc {

// GDScript's local name of a class (GDScript::local_name): its class_name, or
// an inner class's name; empty if it has none.
static String local_name(const ClassInfo *p_info) {
	if (p_info->global_name[0] != '\0') {
		return String::utf8(p_info->global_name);
	}
	const String path = String::utf8(p_info->path);
	return script_path_of(path) != path ? path.get_slice("::", path.get_slice_count("::") - 1) : String();
}

void runtime_error(const char *p_path, int p_line, const String &p_message) {
	// The error's own frame on the error's line, for the backtrace printed
	// with it: compiled code stores the line only before calling out
	// (GDNC_CALL_LINE), where the interpreter's OPCODE_LINE stores every one.
	StackFrame *frame = stack_top;
	if (frame != nullptr) {
		frame->line = p_line;
	}
#ifdef DEBUG_ENABLED
	// As the interpreter reports a runtime error (the end of
	// GDScriptFunction::call(), gdscript_vm.cpp): a script error at the
	// function and line, then a stop in the debugger, which cannot continue.
	String function;
	if (frame != nullptr) {
		const String name = local_name(static_cast<DebugFrame *>(frame)->class_info);
		function = (name.is_empty() ? name : name + String(".")) + String::utf8(frame->function.name);
	}
	gdextension_interface::print_script_error(p_message.utf8().get_data(), function.utf8().get_data(), p_path, p_line, false);
	if (debugger_active) {
		GDNCLanguage::get_singleton()->debug_break(p_message, false);
	}
#else
	UtilityFunctions::push_error(vformat("%s:%d: %s", String::utf8(p_path), p_line, p_message));
#endif
}

void stack_overflow(const char *p_path, int p_line) {
	runtime_error(p_path, p_line, "Stack overflow. Check for infinite recursion in your script.");
}

String script_debug_name(const Object *p_script) {
	const GDNCScript *compiled = Object::cast_to<GDNCScript>(p_script);
	if (compiled != nullptr && compiled->get_compiled_class() != nullptr) {
		// Its local name, else the file name of its path: `x.gdc` if loaded so.
		const ClassInfo *info = compiled->get_compiled_class()->info;
		const String name = local_name(info);
		const String loaded = compiled->get_path();
		return !name.is_empty() ? name : (loaded.get_extension() == "gdc" ? loaded : String::utf8(info->path)).get_file();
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

// The interpreter's way of naming an index in messages.
static String index_text(const Variant &p_index) {
	const String text = p_index;
	return text.is_empty() ? vformat("of type '%s'", debug_type_name(p_index)) : "'" + text + "'";
}

String indexed_error(const Variant &p_base, int64_t p_index, bool p_set) {
	if (p_set && type_of(p_base) == Variant::ARRAY && Array(p_base).is_read_only()) {
		return vformat("Invalid assignment on read-only value (on base: '%s').", debug_type_name(p_base));
	}
	return vformat("Out of bounds %s index '%d' (on base: '%s')", p_set ? "set" : "get", p_index, debug_type_name(p_base));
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
		return vformat(R"(Trying to assign a value of type "%s" to a variable of type "%s".)", debug_type_name(p_value), p_expected);
	}
	return vformat(R"(Trying to assign %s of type "%s" to a variable of type "%s".)", is_array ? "an array" : "a dictionary", debug_type_name(p_value), p_expected);
}

} // namespace gdnc
