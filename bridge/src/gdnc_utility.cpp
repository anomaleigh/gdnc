// GDScript's own utility functions (range, len, char, ...), for compiled code.
//
// Extensions cannot call GDScript's utility functions (they live in the
// GDScript module, not in the engine's utility-function table), so these
// are ports of modules/gdscript/gdscript_utility_functions.cpp, kept in the
// same order and with the same checks and messages. Compare them with that
// file on Godot upgrades (docs/UPGRADING.md).
//
// Each function reports errors as the original does: a call error, with
// the message as the return value where it gives one. The callers word them
// as the interpreter does at that kind of call (gdscript_utility() for a
// direct call, the utility Callable for a call through a Callable). The
// call-stack functions read the debug frames (gdnc_debugger.h).

#include "class_info.h"
#include "gdnc_instance.h"
#include "gdnc_runtime.h"
#include "gdnc_script.h"

#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cstring>

using namespace godot;

namespace gdnc {

namespace {

// The validation macros of gdscript_utility_functions.cpp. Each returns
// true, with the call error (and message) set, when the call must stop. The
// DEBUG_ ones check only in debug builds, as there.

bool bad_count(int p_argc, int p_min, int p_max, Variant &r_ret, GDExtensionCallError &r_error) {
#ifdef DEBUG_ENABLED
	if (p_argc < p_min || p_argc > p_max) {
		r_ret = Variant();
		r_error.error = p_argc < p_min ? GDEXTENSION_CALL_ERROR_TOO_FEW_ARGUMENTS : GDEXTENSION_CALL_ERROR_TOO_MANY_ARGUMENTS;
		r_error.expected = p_argc < p_min ? p_min : p_max;
		return true;
	}
#endif
	return false;
}

bool bad_type(const Variant **p_args, int p_arg, Variant::Type p_type, Variant &r_ret, GDExtensionCallError &r_error) {
#ifdef DEBUG_ENABLED
	if (!Variant::can_convert_strict(p_args[p_arg]->get_type(), p_type)) {
		r_ret = Variant();
		r_error = { GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT, p_arg, p_type };
		return true;
	}
#endif
	return false;
}

// VALIDATE_ARG_CUSTOM (DEBUG_VALIDATE_ARG_CUSTOM: `p_debug_only`).
bool bad_argument(bool p_condition, int p_arg, Variant::Type p_type, const String &p_message, Variant &r_ret, GDExtensionCallError &r_error, bool p_debug_only = false) {
#ifndef DEBUG_ENABLED
	if (p_debug_only) {
		return false;
	}
#endif
	if (p_condition) {
		r_ret = p_message;
		r_error = { GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT, p_arg, p_type };
		return true;
	}
	return false;
}

// GDFUNC_FAIL_COND_MSG.
bool fails(bool p_condition, const String &p_message, Variant &r_ret, GDExtensionCallError &r_error) {
	if (p_condition) {
		r_ret = p_message;
		r_error.error = GDEXTENSION_CALL_ERROR_INVALID_METHOD;
		return true;
	}
	return false;
}

// Math::division_round_up(), wrapping on overflow as the engine's does
// (range() never passes a denominator of 0 or -1).
int64_t division_round_up(int64_t p_num, int64_t p_den) {
	int64_t offset = (p_num < 0 && p_den < 0) ? 1 : -1;
	return wrap_add(wrap_add(p_num, p_den), offset) / p_den;
}

void range(const Variant **p_args, int p_argc, Variant &r_ret, GDExtensionCallError &r_error) {
	if (bad_count(p_argc, 1, 3, r_ret, r_error)) {
		return;
	}
	for (int i = 0; i < p_argc; i++) {
		if (bad_type(p_args, i, Variant::INT, r_ret, r_error)) {
			return;
		}
	}
	Array array;
	int64_t from = 0;
	int64_t to = 0;
	int64_t step = 1;
	int64_t count = 0;
	if (p_argc == 1) {
		count = *p_args[0];
		to = count;
		if (count <= 0) {
			r_ret = array;
			return;
		}
	} else {
		from = *p_args[0];
		to = *p_args[1];
		if (p_argc == 3) {
			step = *p_args[2];
			if (bad_argument(step == 0, 2, Variant::INT, "Step argument is 0!", r_ret, r_error)) {
				return;
			}
		}
		if ((step > 0 && from >= to) || (step < 0 && from <= to)) {
			r_ret = array;
			return;
		}
		// Wrapping as the engine's: a span that overflows gives a negative
		// count, which fails in resize().
		count = step > 0 ? division_round_up(wrap_sub(to, from), step) : division_round_up(wrap_sub(from, to), wrap_sub(0, step));
	}
	if (fails(count > INT32_MAX, "Range too big.", r_ret, r_error) || fails(array.resize(count) != OK, "Cannot resize array.", r_ret, r_error)) {
		return;
	}
	int64_t index = 0;
	// index < count: where a wrapped count is too small the engine writes past the array.
	for (int64_t i = from; index < count && (step > 0 ? i < to : i > to); i = wrap_add(i, step)) {
		array[index++] = i;
	}
	r_ret = array;
}

// A compiled instance's object, or null (inst_to_dict() takes GDScript
// instances only; compiled scripts stand in for GDScripts).
const CompiledClass *compiled_class_of(const Object *p_object) {
	const GDNCScript *script = Object::cast_to<GDNCScript>(Variant(p_object->get_script()).get_validated_object());
	return script != nullptr && instance_storage(const_cast<Object *>(p_object)) != nullptr ? script->get_compiled_class() : nullptr;
}

void inst_to_dict(const Variant **p_args, int p_argc, Variant &r_ret, GDExtensionCallError &r_error) {
	if (bad_count(p_argc, 1, 1, r_ret, r_error) || bad_type(p_args, 0, Variant::OBJECT, r_ret, r_error)) {
		return;
	}
	Object *object = p_args[0]->get_validated_object();
	if (object == nullptr) {
		r_ret = Variant();
		return;
	}
	const CompiledClass *compiled = compiled_class_of(object);
	if (bad_argument(compiled == nullptr, 0, Variant::OBJECT, "Not a script with an instance.", r_ret, r_error)) {
		return;
	}
	// The script's path, and the inner class names from the outermost
	// ("res://a.gd::Outer::Inner" is res://a.gd with subpath Outer/Inner).
	// A built-in script ("res://a.tscn::GDScript_x1") has no file of its own.
	const String class_path = String::utf8(compiled->info->path);
	const String path = script_path_of(class_path);
	if (bad_argument((!path.begins_with("res://") && !path.begins_with("user://") && !path.begins_with("uid://")) || path.contains("::"), 0, Variant::OBJECT, "Not based on a resource file.", r_ret, r_error)) {
		return;
	}
	// After the first "::": a class_name script's inner class is "Name::Inner".
	const String subpath = class_path.contains("::") ? class_path.substr(class_path.find("::") + 2).replace("::", "/") : String();
	Dictionary dictionary;
	dictionary["@subpath"] = NodePath(subpath);
	dictionary["@path"] = path;
	// GDScript::member_indices in its order: each class's own entries, base
	// classes' first, under StringName keys, the stored values bypassing
	// getters, and the group entries under their names with no value.
	void *self = instance_storage(object);
	for (auto level = compiled->levels.rbegin(); level != compiled->levels.rend(); ++level) {
		for (size_t i = level->properties_begin; i < level->properties_end; i++) {
			const PropertyDesc &property = compiled->info->properties[i];
			LocalVariant value;
			if (property.is_property()) {
				(property.get_stored != nullptr ? property.get_stored : property.get)(self, &value.get());
			}
			dictionary[member_name(property, i - level->properties_begin)] = value.get();
		}
	}
	r_ret = dictionary;
}

void dict_to_inst(const Variant **p_args, int p_argc, Variant &r_ret, GDExtensionCallError &r_error) {
	if (bad_count(p_argc, 1, 1, r_ret, r_error) || bad_type(p_args, 0, Variant::DICTIONARY, r_ret, r_error)) {
		return;
	}
	const Dictionary dictionary = *p_args[0];
	if (bad_argument(!dictionary.has("@path"), 0, Variant::DICTIONARY, "Invalid instance dictionary format (missing @path).", r_ret, r_error)) {
		return;
	}
	const Ref<Script> script = ResourceLoader::get_singleton()->load(dictionary["@path"]);
	if (bad_argument(script.is_null(), 0, Variant::DICTIONARY, "Invalid instance dictionary format (can't load script at @path).", r_ret, r_error)) {
		return;
	}
	const GDNCScript *compiled_script = Object::cast_to<GDNCScript>(script.ptr());
	const CompiledClass *compiled = compiled_script != nullptr ? compiled_script->get_compiled_class() : nullptr;
	if (bad_argument(compiled == nullptr, 0, Variant::DICTIONARY, "Invalid instance dictionary format (invalid script at @path).", r_ret, r_error)) {
		return;
	}
	const NodePath subpath = dictionary.has("@subpath") ? NodePath(dictionary["@subpath"]) : NodePath();
	String path = String::utf8(compiled->info->path);
	for (int64_t i = 0; i < subpath.get_name_count(); i++) {
		path += "::" + String(subpath.get_name(i));
		compiled = find_class(path);
		if (bad_argument(compiled == nullptr, 0, Variant::DICTIONARY, "Invalid instance dictionary (invalid subclasses).", r_ret, r_error)) {
			return;
		}
	}
	// Without running _init() (argument count -1), as GDScript::_new().
	String message;
	if (!instantiate_script(Object::cast_to<GDNCScript>(intern_compiled_script(compiled->info)->get_validated_object()), nullptr, -1, r_ret, r_error, message)) {
		r_ret = "Cannot instantiate GDScript class.";
		return;
	}
	Object *object = r_ret.get_validated_object();
	void *self = instance_storage(object);
	for (const CompiledClass *level = compiled; level != nullptr; level = base_of(level)) {
		for (const PropertyDesc &property : level->info->properties) {
			const String name = String::utf8(property.name);
			// Stored directly, bypassing setters, as the interpreter does. A
			// value a typed member cannot hold is left out: compiled members
			// store their type, where the interpreter's take any Variant.
			if (property.is_property() && dictionary.has(name)) {
				(property.set_stored != nullptr ? property.set_stored : property.set)(self, dictionary[name]);
			}
		}
	}
}

void len(const Variant **p_args, int p_argc, Variant &r_ret, GDExtensionCallError &r_error) {
	if (bad_count(p_argc, 1, 1, r_ret, r_error)) {
		return;
	}
	const Variant &value = *p_args[0];
	switch (value.get_type()) {
		case Variant::STRING:
		case Variant::STRING_NAME:
			r_ret = String(value).length();
			return;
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
		case Variant::PACKED_VECTOR4_ARRAY: {
			Variant receiver = value;
			r_ret = receiver.call("size");
			return;
		}
		default:
			r_ret = vformat("Value of type '%s' can't provide a length.", Variant::get_type_name(value.get_type()));
			r_error = { GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT, 0, Variant::NIL };
	}
}

void is_instance_of(const Variant **p_args, int p_argc, Variant &r_ret, GDExtensionCallError &r_error) {
	if (bad_count(p_argc, 2, 2, r_ret, r_error)) {
		return;
	}
	static const char *const INVALID_TYPE = "Invalid type argument for is_instance_of(), should be a TYPE_* constant, a class, or a script.";
	if (p_args[1]->get_type() == Variant::INT) {
		const int64_t type = *p_args[1];
		if (bad_argument(type < 0 || type >= Variant::VARIANT_MAX, 1, Variant::NIL, "Invalid type argument for is_instance_of(), use TYPE_* constants for built-in types.", r_ret, r_error, true)) {
			return;
		}
		r_ret = p_args[0]->get_type() == type;
		return;
	}
	const Object *type_object = p_args[1]->get_validated_object();
	if (bad_argument(type_object == nullptr && is_freed(*p_args[1]), 1, Variant::NIL, "Type argument is a previously freed instance.", r_ret, r_error) ||
			bad_argument(type_object == nullptr, 1, Variant::NIL, INVALID_TYPE, r_ret, r_error)) {
		return;
	}
	// The engine object: a godot-cpp wrapper would slow its reference counting.
	const GDExtensionObjectPtr value_object = validated_object(*p_args[0]);
	if (bad_argument(value_object == nullptr && is_freed(*p_args[0]), 0, Variant::NIL, "Value argument is a previously freed instance.", r_ret, r_error)) {
		return;
	}
	if (value_object == nullptr) {
		r_ret = false;
		return;
	}
	const String native = native_class_name(type_object);
	if (!native.is_empty()) {
		r_ret = is_engine_class(value_object, native);
		return;
	}
	if (const Script *script_type = Object::cast_to<Script>(type_object)) {
		bool result = false;
		LocalVariant value_script;
		object_script(value_object, value_script.get());
		for (Ref<Script> script = value_script.get(); script.is_valid() && !result; script = script->get_base_script()) {
			result = script.ptr() == script_type;
		}
		r_ret = result;
		return;
	}
	r_ret = INVALID_TYPE;
	r_error = { GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT, 1, Variant::NIL };
}

} // namespace

void call_gdscript_utility(const char *p_name, const Variant **p_args, int p_argc, Variant &r_ret, GDExtensionCallError &r_error) {
	r_error = {};
	const auto is = [p_name](const char *p_function) { return std::strcmp(p_name, p_function) == 0; };
	if (is("convert")) {
		if (bad_count(p_argc, 2, 2, r_ret, r_error) || bad_type(p_args, 1, Variant::INT, r_ret, r_error)) {
			return;
		}
		const int64_t type = *p_args[1];
		if (bad_argument(type < 0 || type >= Variant::VARIANT_MAX, 1, Variant::INT, "Invalid type argument for convert(), use TYPE_* constants.", r_ret, r_error, true)) {
			return;
		}
		Variant result;
		gdextension_interface::variant_construct(GDExtensionVariantType(type), &result, reinterpret_cast<const GDExtensionConstVariantPtr *>(p_args), 1, &r_error);
		r_ret = result;
	} else if (is("type_exists")) {
		if (!bad_count(p_argc, 1, 1, r_ret, r_error) && !bad_type(p_args, 0, Variant::STRING_NAME, r_ret, r_error)) {
			r_ret = ClassDBSingleton::get_singleton()->class_exists(*p_args[0]);
		}
	} else if (is("char")) {
		if (bad_count(p_argc, 1, 1, r_ret, r_error) || bad_type(p_args, 0, Variant::INT, r_ret, r_error)) {
			return;
		}
		const int64_t code = *p_args[0];
		if (!bad_argument(code <= 0 || (code & 0xFFFFF800) == 0xD800 || code > 0x10FFFF, 0, Variant::INT, vformat("%d is not a valid character code.", code), r_ret, r_error)) {
			r_ret = String::chr(char32_t(code));
		}
	} else if (is("ord")) {
		if (bad_count(p_argc, 1, 1, r_ret, r_error) || bad_type(p_args, 0, Variant::STRING, r_ret, r_error)) {
			return;
		}
		const String string = *p_args[0];
		if (!bad_argument(string.length() != 1, 0, Variant::STRING, "Expected a string of length 1 (a character).", r_ret, r_error)) {
			r_ret = int64_t(string[0]);
		}
	} else if (is("range")) {
		range(p_args, p_argc, r_ret, r_error);
	} else if (is("load")) {
		if (!bad_count(p_argc, 1, 1, r_ret, r_error) && !bad_type(p_args, 0, Variant::STRING, r_ret, r_error)) {
			r_ret = ResourceLoader::get_singleton()->load(String(*p_args[0]));
		}
	} else if (is("inst_to_dict")) {
		inst_to_dict(p_args, p_argc, r_ret, r_error);
	} else if (is("dict_to_inst")) {
		dict_to_inst(p_args, p_argc, r_ret, r_error);
	} else if (is("Color8")) {
		if (bad_count(p_argc, 3, 4, r_ret, r_error)) {
			return;
		}
		for (int i = 0; i < p_argc; i++) {
			if (bad_type(p_args, i, Variant::INT, r_ret, r_error)) {
				return;
			}
		}
		const int64_t alpha = p_argc == 4 ? int64_t(*p_args[3]) : 255;
		r_ret = Color::from_rgba8(int64_t(*p_args[0]), int64_t(*p_args[1]), int64_t(*p_args[2]), alpha);
	} else if (is("print_debug")) {
		String text;
		for (int i = 0; i < p_argc; i++) {
			text += p_args[i]->stringify();
		}
		if (const StackFrame *frame = stack_level(0)) {
			text += "\n   At: " + String::utf8(frame->function.source) + ":" + String::num_int64(frame->line) + ":" + String::utf8(frame->function.name) + "()";
		}
		UtilityFunctions::print(text);
		r_ret = Variant();
	} else if (is("print_stack")) {
		// The call stack where it is kept (gdnc_debugger.h): debug builds,
		// and release builds with always_track_call_stacks, as the
		// interpreter keeps it.
		if (bad_count(p_argc, 0, 0, r_ret, r_error)) {
			return;
		}
		for (int i = 0; i < stack_size(); i++) {
			const StackFrame *frame = stack_level(i);
			UtilityFunctions::print("Frame ", i, " - ", String::utf8(frame->function.source), ":", frame->line, " in function '", String::utf8(frame->function.name), "'");
		}
		r_ret = Variant();
	} else if (is("get_stack")) {
		if (bad_count(p_argc, 0, 0, r_ret, r_error)) {
			return;
		}
		r_ret = stack_info("source", "function"); // As get_stack() reports.
	} else if (is("len")) {
		len(p_args, p_argc, r_ret, r_error);
	} else if (is("is_instance_of")) {
		is_instance_of(p_args, p_argc, r_ret, r_error);
	} else {
		r_error.error = GDEXTENSION_CALL_ERROR_INVALID_METHOD;
	}
}

bool gdscript_utility(const char *p_name, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
	GDExtensionCallError error;
	call_gdscript_utility(p_name, p_args, p_argc, r_ret, error);
#ifdef DEBUG_ENABLED
	// As OPCODE_CALL_GDSCRIPT_UTILITY reports a failure (gdscript_vm.cpp);
	// release builds report none, and the call's value stands.
	if (error.error != GDEXTENSION_CALL_OK) {
		const String function = String::utf8(p_name);
		if (r_ret.get_type() == Variant::STRING && !String(r_ret).is_empty()) {
			r_error = vformat(R"*(Error calling GDScript utility function "%s()": %s)*", function, String(r_ret));
		} else {
			r_error = call_error_text(vformat(R"*(GDScript utility function "%s()")*", function), p_args, p_argc, r_ret, error);
		}
		return false;
	}
#endif
	return true;
}

} // namespace gdnc
