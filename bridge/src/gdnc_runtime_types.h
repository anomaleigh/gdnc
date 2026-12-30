// Part of gdnc_runtime.h: type checks, conversions and casts as the interpreter makes them, and
// typed containers.

#pragma once

#include "gdnc_runtime_constants.h"

namespace gdnc {

// Variant::is_shared(), which godot-cpp lacks: whether `p_value` is a
// reference type (object, Array, Dictionary, packed array), updated in place.
bool is_shared(const godot::Variant &p_value);

// Whether `p_value` holds an object that has been freed (as opposed to null).
inline bool is_freed(const godot::Variant &p_value);

// The check the interpreter makes before storing `p_value` in a variable
// typed with the engine class `p_class` (ASSIGN_TYPED_NATIVE), or returning
// it from a function of that return type (`p_return`, RETURN_TYPED_NATIVE):
// null or an instance of the class. Returns false with the interpreter's
// message.
bool check_native(const godot::Variant &p_value, const godot::StringName &p_class, godot::String &r_error, bool p_return = false);

// GDScript's `is` with an engine class (TYPE_TEST_NATIVE). Returns false,
// with the interpreter's message, if `p_value` is a freed object.
bool is_native(const godot::Variant &p_value, const godot::StringName &p_class, bool &r_result, godot::String &r_error);
// The same for a class of the engine's own whose objects none of GDNC's
// stand in for (ScriptEmitter::tested_by_tag()), by its tag in ClassDB.
struct ObjectClass; // gdnc_runtime_calls.h
bool is_native(const godot::Variant &p_value, ObjectClass &p_cache, const char *p_class, bool &r_result, godot::String &r_error);

// The script checks for a type that is a compiled script (`var x: Helper`,
// `x is Helper`, `x as Helper`), mirroring the interpreter's *_SCRIPT
// opcodes. `p_class` is that script's ClassInfo. An object matches when its
// script is that compiled script or extends it. `p_return` as for
// check_native().
bool check_script(const godot::Variant &p_value, const ClassInfo *p_class, godot::String &r_error, bool p_return = false);
bool is_script(const godot::Variant &p_value, const ClassInfo *p_class, bool &r_result, godot::String &r_error);
bool cast_script(const godot::Variant &p_value, const ClassInfo *p_class, godot::Variant &r_ret, godot::String &r_error);
// is_instance_of(p_value, <compiled script p_class>), the answer
// GDScriptUtilityFunctions gives (the script chain, as `is` walks it), in
// `r_result`; false for a freed object, whose error only the full call
// (gdscript_utility()) reports.
bool script_instance_of(const godot::Variant &p_value, const ClassInfo *p_class, bool &r_result);
// The same test for an argument (no error message: the call fails).
bool is_script_argument(const godot::Variant &p_value, const ClassInfo *p_class);

// The interpreter's message for a `for` loop whose iteration of
// `p_container` failed at `p_step` ("init", "get" or "next"); `p_object` if
// the container is typed as an object (ITERATE_BEGIN_OBJECT and friends),
// else the generic iteration's (ITERATE_BEGIN).
[[gnu::cold]] godot::String iterate_error(const godot::Variant &p_container, const char *p_step, bool p_object);

// The interpreter's message for a value that is not the typed container
// `p_expected` ("Array[int]") it is assigned to (ASSIGN_TYPED_ARRAY and
// _DICTIONARY) or returned as (`p_return`, RETURN_TYPED_*).
[[gnu::cold]] godot::String container_type_error(const godot::Variant &p_value, const godot::String &p_expected, bool p_return);

// GDScriptDataType::is_type() for an engine class: nil and a null object
// pass, a freed object does not.
bool is_native_argument(const godot::Variant &p_value, const godot::StringName &p_class);

// @GlobalScope.is_instance_valid(), as the engine's VariantUtilityFunctions:
// an object that has not been freed. Defined after validated_object().
inline bool is_instance_valid(const godot::Variant &p_value);

// GDScript's utility functions GDNC ports (gdnc_utility.cpp), named by the
// emitter (emit_call_gdscript_utility()): a switch on them, where comparing
// names made the cheap ones (char(), convert()) slower than interpreted.
enum class GDScriptUtility { LEN, CONVERT, TYPE_EXISTS, CHAR, ORD, RANGE, LOAD, INST_TO_DICT, DICT_TO_INST, COLOR8, PRINT_DEBUG, PRINT_STACK, GET_STACK, IS_INSTANCE_OF, MAX };
// The one named `p_name`, or MAX.
GDScriptUtility gdscript_utility_of(const char *p_name);
// A GDScript utility function (range, len, char, ...; see gdnc_utility.cpp).
bool gdscript_utility(GDScriptUtility p_function, const godot::Variant **p_args, int p_argc, godot::Variant &r_ret, godot::String &r_error);
// The same call, reporting failure as the original function does (a call
// error, with the message as the return value where it gives one).
// GDScript's load() of the String `p_path`, which nothing may change meanwhile
// (a constant), into `r_ret`, which is nil.
void load_file(const godot::Variant &p_path, godot::Variant &r_ret);
void call_gdscript_utility(GDScriptUtility p_function, const godot::Variant **p_args, int p_argc, godot::Variant &r_ret, GDExtensionCallError &r_error);

// `Class.new()` for an engine class (GDScriptNativeClass::_new) into
// `r_target`: a new instance, or null with an engine error if the class
// cannot be instantiated.
void native_new(const godot::StringName &p_class, godot::Variant &r_target);

// Whether `p_value` is a freed object to make a RID of, with the engine's
// error: Variant::operator RID() asks the object for one, and looks for a
// freed one only with a debugger attached; the RID is then empty.
bool no_rid_of_freed(godot::Variant::Type p_type, const godot::Variant &p_value);

// Variant::construct(p_type, p_value): the conversion GDScript applies to
// values stored in typed variables, parameters and members. Returns false
// if no constructor of `p_type` accepts the value.
bool construct(godot::Variant::Type p_type, const godot::Variant &p_value, godot::Variant &r_ret);

// GDScript's `Type(args...)` for a builtin type (OPCODE_CONSTRUCT). Returns
// false with the interpreter's message if no constructor accepts the arguments.
bool construct_call(godot::Variant::Type p_type, const godot::Variant **p_args, int p_argc, godot::Variant &r_ret, godot::String &r_error);

// OPCODE_TYPE_ADJUST: a variable about to hold a value of `p_type` is reset
// to that type's default value if it currently holds another type.
void type_adjust(godot::Variant &r_value, godot::Variant::Type p_type);

// `value as Type` for a builtin type (OPCODE_CAST_TO_BUILTIN).
bool cast_builtin(const godot::Variant &p_value, godot::Variant::Type p_type, godot::Variant &r_ret, godot::String &r_error);

// `value as Class` for an engine class (OPCODE_CAST_TO_NATIVE): the value,
// or null if it is an object of another class.
bool cast_native(const godot::Variant &p_value, const godot::StringName &p_class, godot::Variant &r_ret, godot::String &r_error);
bool cast_native(const godot::Variant &p_value, ObjectClass &p_cache, const char *p_class, godot::Variant &r_ret, godot::String &r_error);

// The element type of a typed container: a builtin type, or OBJECT and an
// engine class; NIL for untyped (Variant) elements.
struct ElementType {
	godot::Variant::Type type;
	const godot::StringName *class_name; // Interned; empty unless `type` is OBJECT.
	// The compiled script elements must have (Array[Item]), or nullptr.
	// `class_name` is then the script's engine base class, as Godot stores it.
	const ClassInfo *script = nullptr;
};

// Whether `p_value` is an Array typed exactly `p_element` (Array[T]), or a
// Dictionary typed exactly `p_key`/`p_value_type` (Dictionary[K, V]): the
// interpreter's GDScriptDataType::is_type() for typed containers.
bool is_typed_array(const godot::Variant &p_value, ElementType p_element);
bool is_typed_dictionary(const godot::Variant &p_value, ElementType p_key, ElementType p_value_type);
// The assignment and return rule (ASSIGN_TYPED_DICTIONARY): typed with
// exactly these key and value types.
bool is_exactly_typed_dictionary(const godot::Variant &p_value, ElementType p_key, ElementType p_value_type);
// The same tests against `p_example`, an empty container of the type
// (typed_example(), built once per type): the containers' own
// is_same_typed() methods (a dictionary's key and value apart) compare the
// element types in one engine call each. For element types that are
// builtin types or engine classes: a script's compares its Script object,
// the tests above its compiled class.
godot::Variant typed_example(ElementType p_element);
godot::Variant typed_example(ElementType p_key, ElementType p_value);
bool is_typed_array(const godot::Variant &p_value, const godot::Variant &p_example);
bool is_typed_dictionary(const godot::Variant &p_value, const godot::Variant &p_example);
bool is_exactly_typed_dictionary(const godot::Variant &p_value, const godot::Variant &p_example);
// The tests where an element type is a script's: first against the example
// container typed with the class's own script (one engine call, the usual
// case), then, if that fails, by compiled class as above, so the answer is
// always the tests' above. The example comes from `p_example`, called only
// once the value is a container of the type's kind: making it may load the
// script (intern_compiled_script()), which the tests above never do for
// other values.
using TypedExample = const godot::Variant &(*)();
bool is_typed_array(const godot::Variant &p_value, TypedExample p_example, ElementType p_element);
bool is_typed_dictionary(const godot::Variant &p_value, TypedExample p_example, ElementType p_key, ElementType p_value_type);
bool is_exactly_typed_dictionary(const godot::Variant &p_value, TypedExample p_example, ElementType p_key, ElementType p_value_type);

// A typed-container argument, as GDScriptFunction::call() accepts it: the
// value itself if it is already of the type, else a convertible value (e.g.
// a PackedStringArray for Array[String]) converted to it. Returns false if
// the argument is invalid.
bool typed_array_argument(const godot::Variant &p_value, ElementType p_element, godot::Variant &r_ret);
bool typed_dictionary_argument(const godot::Variant &p_value, ElementType p_key, ElementType p_value_type, godot::Variant &r_ret);
// The same, tested against `p_example` (typed_example()).
bool typed_array_argument(const godot::Variant &p_value, ElementType p_element, const godot::Variant &p_example, godot::Variant &r_ret);
bool typed_dictionary_argument(const godot::Variant &p_value, ElementType p_key, ElementType p_value_type, const godot::Variant &p_example, godot::Variant &r_ret);
// The same for script element types (the tests with a TypedExample above).
bool typed_array_argument(const godot::Variant &p_value, ElementType p_element, TypedExample p_example, godot::Variant &r_ret);
bool typed_dictionary_argument(const godot::Variant &p_value, ElementType p_key, ElementType p_value_type, TypedExample p_example, godot::Variant &r_ret);

// `r_target = [a, b]` with a declared element type, as
// OPCODE_CONSTRUCT_TYPED_ARRAY makes it: one typed Array, sized, each of the
// `p_count` elements set (which converts it or refuses it with the
// engine's error), then the target's old value released and the Array
// stored. `r_target = {k: v}` likewise (OPCODE_CONSTRUCT_TYPED_DICTIONARY),
// `p_entries` holding each key, then its value. An empty one is also a
// typed container variable's reset (clear_address()).
void construct_typed_array(godot::Variant &r_target, ElementType p_element, const godot::Variant *const *p_elements, int p_count);
void construct_typed_dictionary(godot::Variant &r_target, ElementType p_key, ElementType p_value, const godot::Variant *const *p_entries, int p_count);
// An untyped Array or Dictionary converted to a typed one, as a typed
// argument converts it (typed_array_argument()).
godot::Variant typed_array(const godot::Array &p_elements, ElementType p_element);
godot::Variant typed_dictionary(const godot::Dictionary &p_entries, ElementType p_key, ElementType p_value);

// `base[index]` (OPCODE_GET_KEYED) and `base[index] = value` (OPCODE_SET_KEYED),
// with the interpreter's messages.
// On failure, keyed_error() gives the interpreter's message (`p_value` is
// null for a get).
bool get_keyed(const godot::Variant &p_base, const godot::Variant &p_index, godot::Variant &r_ret);
// Update an existing numeric dictionary entry and both expression temporaries.
// A miss leaves all three values untouched for ordinary dispatch.
bool dictionary_add(const godot::Variant &p_base, const godot::Variant &p_key, int64_t p_delta, godot::Variant &r_old, godot::Variant &r_sum);
bool dictionary_add(const godot::Variant &p_base, const godot::Variant &p_key, double p_delta, godot::Variant &r_old, godot::Variant &r_sum);
bool set_keyed(godot::Variant &r_base, const godot::Variant &p_index, const godot::Variant &p_value);
[[gnu::cold]] godot::String keyed_error(const godot::Variant &p_base, const godot::Variant &p_index, const godot::Variant *p_value);
// keyed_error() of a failed write, for a value held natively (a temporary).
[[gnu::cold]] inline godot::String keyed_set_error(const godot::Variant &p_base, const godot::Variant &p_index, const godot::Variant &p_value) {
	return keyed_error(p_base, p_index, &p_value);
}

// `base[index]` and `base[index] = value` with an int index on a typed base
// (OPCODE_GET_INDEXED_VALIDATED, OPCODE_SET_INDEXED_VALIDATED). On failure
// (out of bounds, a read-only array), indexed_error() gives the
// interpreter's message.
// get_indexed() is inline (gdnc_runtime_indexing.h): Arrays are read natively.
bool get_indexed_engine(const godot::Variant &p_base, int64_t p_index, godot::Variant &r_ret);
// set_indexed() is inline (gdnc_runtime_indexing.h): Arrays are written natively.
bool set_indexed_engine(godot::Variant &r_base, int64_t p_index, const godot::Variant &p_value);
[[gnu::cold]] godot::String indexed_error(const godot::Variant &p_base, int64_t p_index, bool p_set);

} // namespace gdnc
