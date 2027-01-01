// Part of gdnc_runtime.h: type checks, conversions, casts and typed containers.

#include "gdnc_runtime.h"

#include "class_info.h"
#include "gdnc_instance.h"
#include "gdnc_script.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/core/gdextension_interface_loader.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <cstdio>
#include <cstdlib>
#if defined(GDNC_VERIFY) && defined(__APPLE__)
#include <execinfo.h>
#include <unistd.h>
#endif

using namespace godot;

namespace gdnc {

bool no_rid_of_freed(Variant::Type p_type, const Variant &p_value) {
	if (p_type != Variant::RID || !is_freed(p_value)) [[likely]] {
		return false;
	}
	ERR_PRINT("Invalid pointer (object was freed).");
	return true;
}

bool construct(Variant::Type p_type, const Variant &p_value, Variant &r_ret) {
	if (no_rid_of_freed(p_type, p_value)) {
		assign(r_ret, Variant(RID()));
		return true;
	}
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
	if (p_argc == 1 && no_rid_of_freed(p_type, *p_args[0])) {
		assign(r_ret, Variant(RID()));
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

// `value as Class` and `value is Class`, `p_is_class` deciding for a live object.
template <typename F>
static bool cast_object(const Variant &p_value, F &&p_is_class, Variant &r_ret, String &r_error) {
	const GDExtensionObjectPtr object = held_object(p_value);
	if (object == nullptr && is_freed(p_value)) {
		r_error = "Trying to cast a freed object.";
		return false;
	}
	if (type_of(p_value) != Variant::OBJECT && type_of(p_value) != Variant::NIL) {
		r_error = "Invalid cast: can't convert a non-object value to an object type.";
		assign(r_ret, p_value); // As a release game goes on with.
		return false;
	}
	if (object != nullptr && !p_is_class(object)) {
		clear(r_ret);
	} else {
		assign(r_ret, p_value);
	}
	return true;
}

template <typename F>
static bool test_object(const Variant &p_value, F &&p_is_class, bool &r_result, String &r_error) {
	const GDExtensionObjectPtr object = held_object(p_value);
	if (object == nullptr && is_freed(p_value)) {
		r_error = "Left operand of 'is' is a previously freed instance.";
		return false;
	}
	r_result = object != nullptr && p_is_class(object);
	return true;
}

bool cast_native(const Variant &p_value, const StringName &p_class, Variant &r_ret, String &r_error) {
	return cast_object(p_value, [&](GDExtensionObjectPtr p_object) { return is_engine_class(p_object, p_class); }, r_ret, r_error);
}

bool cast_native(const Variant &p_value, ObjectClass &p_cache, const char *p_class, Variant &r_ret, String &r_error) {
	return cast_object(p_value, [&](GDExtensionObjectPtr p_object) { return is_of_class(p_cache, p_class, p_object); }, r_ret, r_error);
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

#ifdef GDNC_VERIFY
void proof_failed(const char *p_what) {
	std::fprintf(stderr, "ERROR: GDNC: the compiler left out a check that was needed: %s.\n", p_what);
	std::fflush(stdout);
	std::fflush(stderr);
#ifdef __APPLE__ // The only place such a library is built for (tools/test_targets.py).
	void *frames[24];
	backtrace_symbols_fd(frames, backtrace(frames, 24), STDERR_FILENO);
#endif
	std::_Exit(70); // Not abort(), which opens macOS's crash dialog.
}
#endif

void report_mistyped_variable(Variant::Type p_expected, Variant::Type p_actual) {
#ifdef DEBUG_ENABLED
	if (is_packed_array(p_expected) && p_actual == Variant::ARRAY) {
		return; // Godot's own (ScriptEmitter::may_hold_array()): what the interpreter reads here is no value either.
	}
	ERR_PRINT(vformat("GDNC: a variable typed %s held %s; this is a GDNC bug, please report it.", Variant::get_type_name(p_expected), Variant::get_type_name(p_actual)));
#endif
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
		wrong_class_kept.store(true, std::memory_order_relaxed); // By an assignment, in a release build.
		return fail(internal::get_object_instance_binding(object)->get_class());
	}
	return true;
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
// extending it, from its compiled script instance. Without one it runs none,
// even with a script (one its engine class does not fit), as the interpreter
// decides it (OPCODE_TYPE_TEST_SCRIPT); only the editor makes placeholder
// instances, whose class is their script's.
static bool has_script(GDExtensionObjectPtr p_object, const ClassInfo *p_class) {
	static const bool editor = Engine::get_singleton()->is_editor_hint();
	const CompiledClass *own = instance_class(p_object);
	for (const CompiledClass *compiled = own != nullptr || !editor ? own : script_compiled_class(p_object); compiled != nullptr; compiled = base_of(compiled)) {
		if (compiled->info == p_class) {
			return true;
		}
	}
	return false;
}

// The file name of a compiled class's script, as the interpreter's typed
// assignments name scripts (Script::get_path().get_file()): empty for an
// inner class, which has no resource path of its own.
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
		wrong_class_kept.store(true, std::memory_order_relaxed); // As in check_native().
		Object *object = internal::get_object_instance_binding(held);
		const Variant script = object->get_script();
		const Script *value_script = Object::cast_to<Script>(script.get_validated_object());
		const GDNCScript *compiled = Object::cast_to<GDNCScript>(value_script);
		String value_type = object->get_class();
		if (compiled != nullptr && compiled->get_compiled_class() != nullptr) {
			const String loaded = compiled->get_path(); // Not set yet while x.gd loads.
			value_type = loaded.get_extension() == "gdc" ? loaded.get_file() : script_file(compiled->get_compiled_class()->info);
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
		r_error = vformat("Trying to assign a non-object value to a variable of type '%s'.", script_file(p_class));
		return false;
	}
	// A null object too gives nil (OPCODE_CAST_TO_SCRIPT), where a cast to
	// an engine class keeps it.
	if (object == nullptr || !has_script(object, p_class)) {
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
	return test_object(p_value, [&](GDExtensionObjectPtr p_object) { return is_engine_class(p_object, p_class); }, r_result, r_error);
}

bool is_native(const Variant &p_value, ObjectClass &p_cache, const char *p_class, bool &r_result, String &r_error) {
	return test_object(p_value, [&](GDExtensionObjectPtr p_object) { return is_of_class(p_cache, p_class, p_object); }, r_result, r_error);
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

} // namespace gdnc
