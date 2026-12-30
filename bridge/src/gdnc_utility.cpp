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
#include <iterator>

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

// VALIDATE_ARG_CUSTOM (DEBUG_VALIDATE_ARG_CUSTOM: `p_debug_only`). The
// message (a C string or a String) becomes a String only when the check
// fails: building one on every call made ord() and convert() slower than
// interpreted.
template <typename Message>
bool bad_argument(bool p_condition, int p_arg, Variant::Type p_type, const Message &p_message, Variant &r_ret, GDExtensionCallError &r_error, bool p_debug_only = false) {
#ifndef DEBUG_ENABLED
	if (p_debug_only) {
		return false;
	}
#endif
	if (p_condition) {
		r_ret = String(p_message);
		r_error = { GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT, p_arg, p_type };
		return true;
	}
	return false;
}

// GDFUNC_FAIL_COND_MSG (the message a String only on failure, as above).
bool fails(bool p_condition, const char *p_message, Variant &r_ret, GDExtensionCallError &r_error) {
	if (p_condition) {
		r_ret = String(p_message);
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
	// The Array built in r_ret's own bytes and resized there (construct_in()):
	// a godot-cpp Array, the Variant built from it and its release were an
	// engine call each.
	static const GDExtensionPtrConstructor new_array = gdextension_interface::variant_get_ptr_constructor(GDEXTENSION_VARIANT_TYPE_ARRAY, 0);
	int64_t from = 0;
	int64_t to = 0;
	int64_t step = 1;
	int64_t count = 0;
	if (p_argc == 1) {
		count = to_int(*p_args[0]);
		to = count;
		if (count <= 0) {
			construct_in(r_ret, Variant::ARRAY, new_array, nullptr);
			return;
		}
	} else {
		from = to_int(*p_args[0]);
		to = to_int(*p_args[1]);
		if (p_argc == 3) {
			step = to_int(*p_args[2]);
			if (bad_argument(step == 0, 2, Variant::INT, "Step argument is 0!", r_ret, r_error)) {
				return;
			}
		}
		if ((step > 0 && from >= to) || (step < 0 && from <= to)) {
			construct_in(r_ret, Variant::ARRAY, new_array, nullptr);
			return;
		}
		// Wrapping as the engine's: a span that overflows gives a negative
		// count, which fails in resize().
		count = step > 0 ? division_round_up(wrap_sub(to, from), step) : division_round_up(wrap_sub(from, to), wrap_sub(0, step));
	}
	if (fails(count > INT32_MAX, "Range too big.", r_ret, r_error)) {
		return;
	}
	construct_in(r_ret, Variant::ARRAY, new_array, nullptr);
	if (fails(internal_pointer<Array>(r_ret)->resize(count) != OK, "Cannot resize array.", r_ret, r_error)) {
		return;
	}
	// Each element written natively (set_indexed()): Array::operator[]
	// crossed into the engine for every one.
	LocalVariant element;
	int64_t index = 0;
	// index < count: where a wrapped count is too small the engine writes past the array.
	for (int64_t i = from; index < count && (step > 0 ? i < to : i > to); i = wrap_add(i, step)) {
		assign(element.get(), i);
		set_indexed(r_ret, index++, element.get());
	}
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
	if (bad_argument(!path.begins_with("res://") || path.contains("::"), 0, Variant::OBJECT, "Not based on a resource file.", r_ret, r_error)) { // !String::is_resource_file().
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
	int64_t length;
	if (length_of(value, length)) {
		assign(r_ret, length);
		return;
	}
	switch (type_of(value)) {
		case Variant::STRING_NAME:
			r_ret = String(value).length();
			return;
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
	if (type_of(*p_args[1]) == Variant::INT) {
		const int64_t type = to_int(*p_args[1]);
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
	const GDExtensionObjectPtr value_object = held_object(*p_args[0]);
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

GDExtensionPtrBuiltInMethod string_chr = nullptr;

// In GDScriptUtility's order.
static const char *const GDSCRIPT_UTILITY_NAMES[] = { "len", "convert", "type_exists", "char", "ord", "range", "load", "inst_to_dict", "dict_to_inst", "Color8", "print_debug", "print_stack", "get_stack", "is_instance_of" };
static_assert(std::size(GDSCRIPT_UTILITY_NAMES) == size_t(GDScriptUtility::MAX));

void load_file(const Variant &p_path, Variant &r_ret) {
	const String &path = *internal_pointer<String>(p_path);
	const ResourceLoad load(path); // For a constant read meanwhile.
	// ResourceLoader.load(path, "", CACHE_MODE_REUSE) by its method bind:
	// godot-cpp's gives the resource a wrapper it does not need.
	static MethodBindCache cache = { "ResourceLoader", "load", INT64_C(3358495409), nullptr };
	const LocalString no_hint;
	const int64_t reuse = ResourceLoader::CACHE_MODE_REUSE;
	const void *args[] = { &path, &no_hint.get(), &reuse };
	GDExtensionObjectPtr loaded = nullptr;
	ptrcall_method_bind(cache, ResourceLoader::get_singleton()->_owner, args, &loaded);
	object_result(loaded, true, r_ret);
}

void call_gdscript_utility(GDScriptUtility p_function, const Variant **p_args, int p_argc, Variant &r_ret, GDExtensionCallError &r_error) {
	r_error = {};
	switch (p_function) {
		case GDScriptUtility::LEN: {
			len(p_args, p_argc, r_ret, r_error);
		} break;
		case GDScriptUtility::CONVERT: {
			if (bad_count(p_argc, 2, 2, r_ret, r_error) || bad_type(p_args, 1, Variant::INT, r_ret, r_error)) {
				return;
			}
			const int64_t type = to_int(*p_args[1]);
			if (bad_argument(type < 0 || type >= Variant::VARIANT_MAX, 1, Variant::INT, "Invalid type argument for convert(), use TYPE_* constants.", r_ret, r_error, true)) {
				return;
			}
			// Built into r_ret, emptied first: the engine's variant_construct()
			// builds over its target without releasing it. (r_ret is no argument:
			// both callers pass a Variant of their own.)
			clear(r_ret);
			if (no_rid_of_freed(Variant::Type(type), *p_args[0])) {
				r_ret = RID();
				return;
			}
			gdextension_interface::variant_construct(GDExtensionVariantType(type), &r_ret, reinterpret_cast<const GDExtensionConstVariantPtr *>(p_args), 1, &r_error);
		} break;
		case GDScriptUtility::TYPE_EXISTS: {
			if (!bad_count(p_argc, 1, 1, r_ret, r_error) && !bad_type(p_args, 0, Variant::STRING_NAME, r_ret, r_error)) {
				// A StringName read in place, not converted, and the result written
				// in place: godot-cpp's conversions were engine calls.
				const bool exists = type_of(*p_args[0]) == Variant::STRING_NAME ? ClassDBSingleton::get_singleton()->class_exists(*internal_pointer<StringName>(*p_args[0]))
																				  : ClassDBSingleton::get_singleton()->class_exists(*p_args[0]);
				assign(r_ret, exists);
			}
		} break;
		case GDScriptUtility::CHAR: {
			if (bad_count(p_argc, 1, 1, r_ret, r_error) || bad_type(p_args, 0, Variant::INT, r_ret, r_error)) {
				return;
			}
			const int64_t code = to_int(*p_args[0]);
			// The message is formatted only for a code that fails: formatting it
			// on every call made char() far slower than interpreted.
			if (code <= 0 || (code & 0xFFFFF800) == 0xD800 || code > 0x10FFFF) {
				bad_argument(true, 0, Variant::INT, vformat("%d is not a valid character code.", code), r_ret, r_error);
			} else if (string_chr != nullptr) {
				// Written into r_ret's String by the engine's String.chr(): godot-cpp's
				// String::chr() returned a String the Variant was then built from.
				const GDExtensionConstTypePtr args[] = { &code };
				string_chr(nullptr, args, string_in(r_ret), 1);
			} else {
				assign(r_ret, String::chr(char32_t(code)));
			}
		} break;
		case GDScriptUtility::ORD: {
			if (bad_count(p_argc, 1, 1, r_ret, r_error) || bad_type(p_args, 0, Variant::STRING, r_ret, r_error)) {
				return;
			}
			// A String's one character read in place (no godot-cpp String: its
			// constructor and destructor are engine calls); a StringName converted.
			static const char *const NOT_ONE = "Expected a string of length 1 (a character).";
			if (string_size_native && type_of(*p_args[0]) == Variant::STRING) {
				if (!bad_argument(string_length(*p_args[0]) != 1, 0, Variant::STRING, NOT_ONE, r_ret, r_error)) {
					assign(r_ret, int64_t(reinterpret_cast<const char32_t *>(held_pointer(*p_args[0]))[0]));
				}
			} else {
				const String string = *p_args[0];
				if (!bad_argument(string.length() != 1, 0, Variant::STRING, NOT_ONE, r_ret, r_error)) {
					assign(r_ret, int64_t(string[0]));
				}
			}
		} break;
		case GDScriptUtility::RANGE: {
			range(p_args, p_argc, r_ret, r_error);
		} break;
		case GDScriptUtility::LOAD: {
			if (!bad_count(p_argc, 1, 1, r_ret, r_error) && !bad_type(p_args, 0, Variant::STRING, r_ret, r_error)) {
				// Its own: code the load runs may change the argument.
				LocalVariant held;
				if (type_of(*p_args[0]) == Variant::STRING) {
					assign(held.get(), *p_args[0]);
				} else {
					held = Variant(String(*p_args[0]));
				}
				load_file(held.get(), r_ret);
			}
		} break;
		case GDScriptUtility::INST_TO_DICT: {
			inst_to_dict(p_args, p_argc, r_ret, r_error);
		} break;
		case GDScriptUtility::DICT_TO_INST: {
			dict_to_inst(p_args, p_argc, r_ret, r_error);
		} break;
		case GDScriptUtility::COLOR8: {
			if (bad_count(p_argc, 3, 4, r_ret, r_error)) {
				return;
			}
			for (int i = 0; i < p_argc; i++) {
				if (bad_type(p_args, i, Variant::INT, r_ret, r_error)) {
					return;
				}
			}
			const int64_t alpha = p_argc == 4 ? to_int(*p_args[3]) : 255;
			assign(r_ret, Color::from_rgba8(to_int(*p_args[0]), to_int(*p_args[1]), to_int(*p_args[2]), alpha));
		} break;
		case GDScriptUtility::PRINT_DEBUG: {
			String text;
			for (int i = 0; i < p_argc; i++) {
				text += p_args[i]->stringify();
			}
			if (const StackFrame *frame = stack_level(0)) {
				text += "\n   At: " + String::utf8(frame->function.source) + ":" + String::num_int64(frame->line) + ":" + String::utf8(frame->function.name) + "()";
			}
			UtilityFunctions::print(text);
			r_ret = Variant();
		} break;
		case GDScriptUtility::PRINT_STACK: {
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
		} break;
		case GDScriptUtility::GET_STACK: {
			if (bad_count(p_argc, 0, 0, r_ret, r_error)) {
				return;
			}
			r_ret = stack_info("source", "function"); // As get_stack() reports.
		} break;
		case GDScriptUtility::IS_INSTANCE_OF: {
			is_instance_of(p_args, p_argc, r_ret, r_error);
		} break;
		default:
			r_error.error = GDEXTENSION_CALL_ERROR_INVALID_METHOD;
	}
}

GDScriptUtility gdscript_utility_of(const char *p_name) {
	for (size_t i = 0; i < std::size(GDSCRIPT_UTILITY_NAMES); i++) {
		if (std::strcmp(p_name, GDSCRIPT_UTILITY_NAMES[i]) == 0) {
			return GDScriptUtility(i);
		}
	}
	return GDScriptUtility::MAX;
}

bool gdscript_utility(GDScriptUtility p_function, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
	GDExtensionCallError error;
	call_gdscript_utility(p_function, p_args, p_argc, r_ret, error);
#ifdef DEBUG_ENABLED
	// As OPCODE_CALL_GDSCRIPT_UTILITY reports a failure (gdscript_vm.cpp);
	// release builds report none, and the call's value stands.
	if (error.error != GDEXTENSION_CALL_OK) {
		const String function = String::utf8(GDSCRIPT_UTILITY_NAMES[size_t(p_function)]);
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
