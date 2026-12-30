// Part of gdnc_runtime.h: assignments, results of engine calls, and loops over a Variant.

#pragma once

#include "gdnc_runtime_arrays.h"

namespace gdnc {

// Whether this engine's Variant has the layout these helpers assume.
bool check_variant_layout();

// `r_target = Variant()`.
inline void clear(godot::Variant &r_target) {
	release(r_target);
}

// The String `r_target` holds, for an engine operator to write its result
// into (as OPERATOR_VALIDATED writes into its target's String after
// VariantTypeChanger): anything else is released first and replaced with an
// empty String, a null data pointer, as String() is.
inline godot::String *string_in(godot::Variant &r_target) {
	if (type_of(r_target) != godot::Variant::STRING) {
		release(r_target);
		std::memset(reinterpret_cast<uint8_t *>(r_target._native_ptr()) + 8, 0, sizeof(godot::Variant) - 8);
		const int32_t type = godot::Variant::STRING;
		std::memcpy(r_target._native_ptr(), &type, sizeof(type));
	}
	return internal_pointer<godot::String>(r_target);
}

// `r_target = []` or `{}` (OPCODE_CONSTRUCT_ARRAY/DICTIONARY with no
// elements): the engine's constructor with no arguments, run in the target.
inline void construct_empty(godot::Variant &r_target, godot::Variant::Type p_type) {
	release(r_target);
	GDExtensionCallError error;
	godot::gdextension_interface::variant_construct(static_cast<GDExtensionVariantType>(p_type), r_target._native_ptr(), nullptr, 0, &error);
}

// Whether an engine method writes an Array or Dictionary result over a null
// one, and a NodePath over zero bytes, as over an empty value it made
// (find_empty_results()).
[[gnu::visibility("hidden")]] extern bool empty_result_native;

// Where a method writes its Array, Dictionary or NodePath result: a Variant
// of `p_type`, as the interpreter makes a call's result
// (VariantInternal::initialize()), but with no empty Array or Dictionary
// made for the method to release. Array::_ref() and Dictionary::_ref()
// release only what is there, and an empty NodePath is null anyway.
class ResultSlot {
	LocalVariant value;

	// Null data: an Array or Dictionary nothing was written to, which no
	// other code may see, or an empty NodePath, which holds nothing.
	bool is_unwritten() const { return empty_result_native && held_pointer(value.get()) == nullptr; }

public:
	explicit ResultSlot(godot::Variant::Type p_type) {
		if (empty_result_native) {
			const int32_t type = p_type; // Over LocalVariant's zero bytes.
			std::memcpy(value.get()._native_ptr(), &type, sizeof(type));
		} else {
			construct_empty(value.get(), p_type);
		}
	}
	~ResultSlot() {
		if (is_unwritten()) {
			write_nil(value.get());
		}
	}
	ResultSlot(const ResultSlot &) = delete;
	ResultSlot &operator=(const ResultSlot &) = delete;

	godot::Variant &get() { return value.get(); }
	// The result, to move on: an empty value where the method wrote none
	// (a call that failed, in a release build).
	godot::Variant &taken() {
		if (is_unwritten()) [[unlikely]] {
			const godot::Variant::Type type = type_of(value.get());
			write_nil(value.get());
			construct_empty(value.get(), type);
		}
		return value.get();
	}
};

// Takes the reference a copy of `p_value` holds, natively, as the engine's
// copy would; false if only the engine can (the value is then untouched).
inline bool try_copy_reference(const godot::Variant &p_value, godot::Variant::Type p_type) {
	if (is_trivial(p_type)) {
		return true;
	}
	if (p_type == godot::Variant::OBJECT) {
		return (object_id_of(p_value) >> 63) == 0 || try_reference(object_pointer_of(p_value));
	}
	return is_container(p_type) && container_refcount_native && add_if_at_least(container_refcount(p_value), 1u, 1);
}

// `r_target = p_value`: a plain copy, inline, when neither holds a value
// with reference counts; otherwise assign_counted(), out of line, which
// copies any value.
void assign_counted(godot::Variant &r_target, const godot::Variant &p_value);
inline void assign(godot::Variant &r_target, const godot::Variant &p_value) {
	if (is_trivial(type_of(r_target)) && is_trivial(type_of(p_value))) {
		std::memcpy(r_target._native_ptr(), p_value._native_ptr(), sizeof(godot::Variant));
		return;
	}
	assign_counted(r_target, p_value);
}
// From a Variant about to be discarded: swapped in, as godot-cpp's move
// does, so neither a copy nor a destroy goes through the engine here; the
// old value leaves with `p_value`. Inline, and a plain copy for values
// without reference counts, as assign() above.
inline void assign(godot::Variant &r_target, godot::Variant &&p_value) {
	if (is_trivial(type_of(r_target)) && is_trivial(type_of(p_value))) {
		std::memcpy(r_target._native_ptr(), p_value._native_ptr(), sizeof(godot::Variant));
		return;
	}
	uint8_t old[sizeof(godot::Variant)];
	std::memcpy(old, r_target._native_ptr(), sizeof(old));
	std::memcpy(r_target._native_ptr(), p_value._native_ptr(), sizeof(old));
	std::memcpy(p_value._native_ptr(), old, sizeof(old));
}
// The temporary `p_value` given to a function: moved, unless it may hold an
// object, whose reference the caller keeps until the call returns.
inline void pass_temporary(godot::Variant &r_argument, godot::Variant &p_value) {
	const godot::Variant::Type type = type_of(p_value);
	if (type == godot::Variant::OBJECT || type == godot::Variant::CALLABLE || is_container(type)) {
		assign(r_argument, static_cast<const godot::Variant &>(p_value));
	} else {
		assign(r_argument, std::move(p_value));
	}
}
inline LocalVariant &LocalVariant::operator=(const godot::Variant &p_value) {
	assign(get(), p_value);
	return *this;
}
inline LocalVariant &LocalVariant::operator=(godot::Variant &&p_value) {
	assign(get(), std::move(p_value));
	return *this;
}
// String.substr(), found when the library starts (register_types.cpp):
// a String loop's characters (iter_get_other()); null if this engine has none.
extern GDExtensionPtrBuiltInMethod string_substr;
// String.chr() (the same), for char()'s String written in place
// (gdnc_utility.cpp).
extern GDExtensionPtrBuiltInMethod string_chr;
// A String loop's character, `substr(index, 1)`, into `r_target`
// (iter_get_other(), and a typed String loop's).
void string_character(const godot::Variant &p_string, int64_t p_index, godot::Variant &r_target);
// iter_init(), iter_get() and iter_next() for anything but a Dictionary
// or an Array, out of line: a packed array or a String natively, the rest
// from the engine.
bool iter_init_other(const godot::Variant &p_container, godot::Variant &r_iter, bool &r_valid);
const godot::Variant &iter_get_other(const godot::Variant &p_container, const godot::Variant &p_iter, LocalVariant &r_storage, bool &r_valid);
// iter_get_other() straight into the loop's variable (iter_get_into()).
void iter_get_other_into(const godot::Variant &p_container, const godot::Variant &p_iter, godot::Variant &r_variable, bool &r_valid);
bool iter_next_other(const godot::Variant &p_container, godot::Variant &r_iter, bool &r_valid);
// Variant::iter_init() (core/variant/variant_setget.cpp): for an Array,
// index 0 unless it is empty, in place; anything else out of line
// (iter_init_other()).
inline bool iter_init(const godot::Variant &p_container, godot::Variant &r_iter, bool &r_valid) {
	if (type_of(p_container) == godot::Variant::ARRAY) {
		r_valid = true;
		if (array_size(p_container) == 0) {
			return false;
		}
		assign(r_iter, int64_t(0));
		return true;
	}
	return iter_init_other(p_container, r_iter, r_valid);
}
// Variant::iter_get(): for a Dictionary its key, which is the iterator
// itself, and for an Array its element at the index (an int: `int idx`),
// read in place; anything else out of line (iter_get_other()), kept in
// `r_storage`, as an index out of range, which the engine reports. Inline:
// a call per element cost dict_iterate its gain.
[[gnu::always_inline]] inline const godot::Variant &iter_get(const godot::Variant &p_container, const godot::Variant &p_iter, LocalVariant &r_storage, bool &r_valid) {
	if (type_of(p_container) == godot::Variant::DICTIONARY) {
		r_valid = true;
		return p_iter;
	}
	if (type_of(p_container) == godot::Variant::ARRAY) {
		const int index = int(to_int(p_iter));
		if (index >= 0 && index < array_size(p_container)) {
			r_valid = true;
			return array_at(p_container, index);
		}
	}
	return iter_get_other(p_container, p_iter, r_storage, r_valid);
}
// iter_get() into an untyped loop variable, as OPCODE_ITERATE writes its
// iterator: a value made for the element (a String's character, a packed
// array's element...) is made in the variable, not in storage and then
// copied into it.
// One copy inline, of a Dictionary's key or an Array's element.
[[gnu::always_inline]] inline void iter_get_into(const godot::Variant &p_container, const godot::Variant &p_iter, godot::Variant &r_variable, bool &r_valid) {
	const godot::Variant *element = nullptr;
	if (type_of(p_container) == godot::Variant::DICTIONARY) {
		element = &p_iter;
	} else if (type_of(p_container) == godot::Variant::ARRAY) {
		const int index = int(to_int(p_iter));
		if (index >= 0 && index < array_size(p_container)) {
			element = &array_at(p_container, index);
		}
	}
	if (element == nullptr) {
		iter_get_other_into(p_container, p_iter, r_variable, r_valid);
		return;
	}
	r_valid = true;
	assign(r_variable, *element);
}
// Variant::iter_next(): for a Dictionary, Dictionary::next() of the
// iterator's key (the next element's key, or the end; none if the key has
// gone) where dictionary_element() finds it; for an Array, in place;
// anything else out of line (iter_next_other()).
inline bool iter_next(const godot::Variant &p_container, godot::Variant &r_iter, bool &r_valid) {
	if (type_of(p_container) == godot::Variant::DICTIONARY) {
		const uint8_t *element;
		switch (dictionary_element(p_container, r_iter, element)) {
			case DictionaryFind::FOUND: {
				r_valid = true;
				const uint8_t *next = pointer_in(element, 0);
				if (next == nullptr) {
					return false;
				}
				assign(r_iter, *reinterpret_cast<const godot::Variant *>(next + DICTIONARY_KEY));
				return true;
			}
			case DictionaryFind::ABSENT:
				r_valid = true;
				return false;
			case DictionaryFind::ENGINE:
				break;
		}
	}
	// An Array: the next index while there is an element at it.
	if (type_of(p_container) == godot::Variant::ARRAY) {
		r_valid = true;
		const int index = int(to_int(r_iter)) + 1;
		if (index >= array_size(p_container)) {
			return false;
		}
		assign(r_iter, int64_t(index));
		return true;
	}
	return iter_next_other(p_container, r_iter, r_valid);
}
// Dictionary.get(key, default) and Dictionary.has(key) where
// dictionary_element() can tell: true, with the value (or the default) in
// `r_value` or the answer in `r_has`; false for the engine's call.
[[gnu::always_inline]] inline bool dictionary_get(const godot::Variant &p_dictionary, const godot::Variant &p_key, const godot::Variant &p_default, godot::Variant &r_value) {
	const uint8_t *element;
	switch (dictionary_element(p_dictionary, p_key, element)) {
		case DictionaryFind::FOUND:
			assign(r_value, dictionary_value(element));
			return true;
		case DictionaryFind::ABSENT:
			assign_counted(r_value, p_default); // Out of line: the found value's copy is the one kept inline.
			return true;
		default:
			return false;
	}
}
// Dictionary.get(key, []) or get(key, {}): dictionary_get() with the empty
// default, of type `p_empty`, built only if the key is missing (building it
// has no effect anyone can see, and costs an allocation).
[[gnu::always_inline]] inline bool dictionary_get_or_empty(const godot::Variant &p_dictionary, const godot::Variant &p_key, godot::Variant::Type p_empty, godot::Variant &r_value) {
	const uint8_t *element;
	switch (dictionary_element(p_dictionary, p_key, element)) {
		case DictionaryFind::FOUND:
			assign(r_value, dictionary_value(element));
			return true;
		case DictionaryFind::ABSENT:
			construct_empty(r_value, p_empty);
			return true;
		default:
			return false;
	}
}
[[gnu::always_inline]] inline bool dictionary_has(const godot::Variant &p_dictionary, const godot::Variant &p_key, bool &r_has) {
	const uint8_t *element;
	const DictionaryFind found = dictionary_element(p_dictionary, p_key, element);
	r_has = found == DictionaryFind::FOUND;
	return found != DictionaryFind::ENGINE;
}
// A number, written in place; a value with reference counts is released
// first, as the engine's Variant::reference() clears the target first.
inline void assign(godot::Variant &r_target, int64_t p_value) {
	if (!is_trivial(type_of(r_target))) {
		release_counted(r_target);
	}
	write_trivial(r_target, godot::Variant::INT, p_value);
}
inline void assign(godot::Variant &r_target, double p_value) {
	if (!is_trivial(type_of(r_target))) {
		release_counted(r_target);
	}
	write_trivial(r_target, godot::Variant::FLOAT, p_value);
}
inline void assign(godot::Variant &r_target, bool p_value) {
	if (!is_trivial(type_of(r_target))) {
		release_counted(r_target);
	}
	write_trivial(r_target, godot::Variant::BOOL, p_value);
}
// Variant::booleanize() (`if x:`, `while x:`, `x and y`; JUMP_IF in the
// interpreter): !is_zero(), read in place for nil, bool, int, float and
// objects (true for one that has not been freed), the types conditions
// mostly test; anything else asks the engine.
inline bool booleanize(const godot::Variant &p_value) {
	switch (type_of(p_value)) {
		case godot::Variant::NIL:
			return false;
		case godot::Variant::BOOL:
			return to_bool(p_value);
		case godot::Variant::INT:
			return to_int(p_value) != 0;
		case godot::Variant::FLOAT:
			return to_float(p_value) != 0;
		case godot::Variant::OBJECT:
			return held_object(p_value) != nullptr;
		default:
			return p_value.booleanize();
	}
}

// `p_value == null` (OPCODE_OPERATOR, OP_EQUAL with a nil operand, either
// side): the engine has an evaluator for every type against nil, so the
// comparison never fails: nil equals nil (OperatorEvaluatorAlwaysTrue), an
// object equals it when null or freed (OperatorEvaluatorEqualObjectNil:
// get_validated_object()), and anything else does not
// (OperatorEvaluatorAlwaysFalse). `!=` is the negation (NotEqualObjectNil,
// AlwaysFalse for nil, AlwaysTrue for the rest).
inline bool is_null(const godot::Variant &p_value) {
	switch (type_of(p_value)) {
		case godot::Variant::NIL:
			return true;
		case godot::Variant::OBJECT:
			return held_object(p_value) == nullptr;
		default:
			return false;
	}
}

// `p_a == p_b` (`p_equal`) or `p_a != p_b` for two values typed as objects
// (a class, a script, `self`), which hold an object or nil: as
// OperatorEvaluatorEqualObject, EqualObjectNil, EqualNilObject, their
// NotEqual evaluators (variant_op.h) and nil == nil, the validated objects
// compared, so that a freed object equals null and another freed one. A
// value of another type (a release build checks no typed assignment) goes
// to Variant::evaluate() (objects_equal_engine(), out of line).
[[gnu::cold]] bool objects_equal_engine(bool p_equal, const godot::Variant &p_a, const godot::Variant &p_b);
inline bool objects_equal(bool p_equal, const godot::Variant &p_a, const godot::Variant &p_b) {
	constexpr uint64_t objects = (uint64_t(1) << godot::Variant::NIL) | (uint64_t(1) << godot::Variant::OBJECT);
	if (((objects >> type_of(p_a)) & (objects >> type_of(p_b)) & 1) != 0) {
		return (held_object(p_a) == held_object(p_b)) == p_equal;
	}
	return objects_equal_engine(p_equal, p_a, p_b);
}

// `not p_value` (OPCODE_OPERATOR with OP_NOT) into `r_ret`: for the types
// booleanize() reads in place, its negation, which is what the engine's
// evaluators compute (OperatorEvaluatorAlwaysTrue for nil, NotBool,
// NotInt, NotFloat, NotObject); anything else through Variant::evaluate().
inline void evaluate_not(const godot::Variant &p_value, godot::Variant &r_ret, bool &r_valid) {
	switch (type_of(p_value)) {
		case godot::Variant::NIL:
		case godot::Variant::BOOL:
		case godot::Variant::INT:
		case godot::Variant::FLOAT:
		case godot::Variant::OBJECT:
			r_valid = true;
			assign(r_ret, !booleanize(p_value));
			return;
		default:
			godot::Variant::evaluate(godot::Variant::OP_NOT, p_value, nil_variant.get(), r_ret, r_valid);
	}
}

// The Variant type of T when T is a value Variant holds in place with no
// reference count (is_trivial()), NIL otherwise.
template <typename T>
constexpr godot::Variant::Type trivial_type() {
	using V = godot::Variant;
	if constexpr (std::is_same_v<T, godot::Vector2>) {
		return V::VECTOR2;
	} else if constexpr (std::is_same_v<T, godot::Vector2i>) {
		return V::VECTOR2I;
	} else if constexpr (std::is_same_v<T, godot::Rect2>) {
		return V::RECT2;
	} else if constexpr (std::is_same_v<T, godot::Rect2i>) {
		return V::RECT2I;
	} else if constexpr (std::is_same_v<T, godot::Vector3>) {
		return V::VECTOR3;
	} else if constexpr (std::is_same_v<T, godot::Vector3i>) {
		return V::VECTOR3I;
	} else if constexpr (std::is_same_v<T, godot::Vector4>) {
		return V::VECTOR4;
	} else if constexpr (std::is_same_v<T, godot::Vector4i>) {
		return V::VECTOR4I;
	} else if constexpr (std::is_same_v<T, godot::Plane>) {
		return V::PLANE;
	} else if constexpr (std::is_same_v<T, godot::Quaternion>) {
		return V::QUATERNION;
	} else if constexpr (std::is_same_v<T, godot::Color>) {
		return V::COLOR;
	} else if constexpr (std::is_same_v<T, godot::RID>) {
		return V::RID;
	} else {
		return V::NIL;
	}
}

// `p_value` made a Variant by godot-cpp's constructor (one engine call) in
// a local and swapped in, the old value released by the local, natively
// where it can be: godot-cpp's `r_target = p_value`, or assign() of a
// godot::Variant temporary, also destroyed that temporary through the
// engine, nil or not (and godot-cpp's move swaps byte by byte).
template <typename T>
inline void assign_converted(godot::Variant &r_target, const T &p_value) {
	LocalVariant value;
	new (&value.get()) godot::Variant(p_value);
	assign(r_target, std::move(value.get()));
}

// A value of a type a Variant holds in place (a Vector2, a Color...)
// written into the Variant, as assign() writes an int (and a Transform2D,
// AABB, Basis, Transform3D or Projection into one already holding one, in
// its storage): godot-cpp's
// conversion built a temporary Variant through the engine, copied it and
// destroyed it, three engine calls to store a few bytes.
template <typename T>
inline void assign(godot::Variant &r_target, const T &p_value) {
	if constexpr (trivial_type<T>() != godot::Variant::NIL) {
		static_assert(sizeof(T) <= 16, "held in the Variant's 16 bytes of data");
		if (!is_trivial(type_of(r_target))) {
			release_counted(r_target);
		}
		write_trivial(r_target, trivial_type<T>(), p_value);
	} else if constexpr (std::is_same_v<T, godot::Transform2D> || std::is_same_v<T, godot::AABB> || std::is_same_v<T, godot::Basis> || std::is_same_v<T, godot::Transform3D> || std::is_same_v<T, godot::Projection>) {
		// Held behind a pointer: into a Variant already holding one, copied
		// into it, as the engine's Variant::operator=() does, where
		// godot-cpp's conversion made, copied and freed another.
		if (type_of(r_target) == godot::internal::VariantInternalType<T>::type) {
			*internal_pointer<T>(r_target) = p_value;
		} else {
			// One engine call, where `r_target = p_value` also destroyed a
			// temporary; built before the old value is released, as the
			// engine's assignment orders them.
			alignas(godot::Variant) uint8_t built[sizeof(godot::Variant)];
			new (built) godot::Variant(p_value);
			if (!is_trivial(type_of(r_target))) {
				release_counted(r_target);
			}
			std::memcpy(r_target._native_ptr(), built, sizeof(built));
		}
	} else {
		assign_converted(r_target, p_value);
	}
}
// From a String about to be discarded (a method's or str()'s result): into
// a target already holding a String, swapped in place of the old one (as
// the engine's String-to-String assignment leaves the target holding the
// new value), the old one leaving with `p_value`; otherwise as a Variant.
inline void assign(godot::Variant &r_target, godot::String &&p_value) {
	if (type_of(r_target) == godot::Variant::STRING) {
		*internal_pointer<godot::String>(r_target) = std::move(p_value);
		return;
	}
	if (internal_inline_native && empty_string_is_zero) {
		// Into any other target, the String itself moved into a Variant (its
		// data pointer after the type, as string_in() lays it out), leaving
		// `p_value` empty, zero bytes, which LocalString and Constructed
		// release with no engine call: godot-cpp's conversion copied it into
		// a Variant through the engine and the copy left was destroyed by
		// another engine call.
		LocalVariant moved;
		uint8_t *raw = reinterpret_cast<uint8_t *>(moved.get()._native_ptr());
		const int32_t type = godot::Variant::STRING;
		std::memcpy(raw, &type, sizeof(type));
		std::memcpy(raw + 8, static_cast<void *>(&p_value), sizeof(godot::String));
		std::memset(static_cast<void *>(&p_value), 0, sizeof(godot::String));
		assign(r_target, std::move(moved.get()));
		return;
	}
	assign_converted(r_target, p_value);
}
// The same for a StringName about to be discarded (a method's result):
// swapped into a target already holding one, or moved into a Variant (its
// data pointer after the type), leaving `p_value` empty, zero bytes, which
// LocalStringName releases with no engine call.
inline void assign(godot::Variant &r_target, godot::StringName &&p_value) {
	if (type_of(r_target) == godot::Variant::STRING_NAME) {
		*internal_pointer<godot::StringName>(r_target) = std::move(p_value);
		return;
	}
	if (internal_inline_native && empty_string_is_zero) {
		LocalVariant moved;
		uint8_t *raw = reinterpret_cast<uint8_t *>(moved.get()._native_ptr());
		const int32_t type = godot::Variant::STRING_NAME;
		std::memcpy(raw, &type, sizeof(type));
		std::memcpy(raw + 8, static_cast<void *>(&p_value), sizeof(godot::StringName));
		std::memset(static_cast<void *>(&p_value), 0, sizeof(godot::StringName));
		assign(r_target, std::move(moved.get()));
		return;
	}
	assign_converted(r_target, p_value);
}
// `r_target = String(p_name)` for the StringName `p_name` holds
// (VariantConstructor<String, StringName>: a copy of StringName::string()):
// its text read in the engine's memory and copied as assign() copies a
// String (counted before the old value goes, so `r_target` may hold
// `p_name`); where the text or the count is not found, the engine's
// constructor through godot-cpp (assign_name_text_engine(), out of line).
[[gnu::cold]] void assign_name_text_engine(godot::Variant &r_target, const godot::Variant &p_name);
inline void assign_name_text(godot::Variant &r_target, const godot::Variant &p_name) {
	if (name_string_offset >= 0 && string_refcount_offset != 0) {
		// The text viewed as the Variant that would hold it (as packed_string_get()).
		alignas(godot::Variant) uint8_t view[sizeof(godot::Variant)] = {};
		const int32_t type = godot::Variant::STRING;
		std::memcpy(view, &type, sizeof(type));
		const uint8_t *characters = name_characters(p_name);
		std::memcpy(view + 8, &characters, sizeof(characters));
		assign(r_target, *std::launder(reinterpret_cast<const godot::Variant *>(view)));
		return;
	}
	assign_name_text_engine(r_target, p_name);
}
// The same for a packed array about to be discarded (a constructor's or a
// method's result): swapped into a target already holding that type (as a
// loop's temporary does after its first run), where godot-cpp's
// conversion would make, copy and free a Variant through the engine. Only
// where the target is the sole holder of its Variant::PackedArrayRef:
// Variant copies share it (another variable, an array's element), and
// must keep the old array.
template <typename T>
inline std::enable_if_t<!std::is_lvalue_reference_v<T> && is_packed_array(godot::internal::VariantInternalType<std::decay_t<T>>::type)> assign(godot::Variant &r_target, T &&p_value) {
	if (type_of(r_target) == godot::internal::VariantInternalType<std::decay_t<T>>::type && packed_refcount_offset >= 0 &&
			reinterpret_cast<std::atomic<uint32_t> *>(held_pointer(r_target) + packed_refcount_offset)->load(std::memory_order_acquire) == 1) {
		*internal_pointer<std::decay_t<T>>(r_target) = std::move(p_value);
		return;
	}
	assign_converted(r_target, p_value);
}
template <typename T>
inline void assign(godot::Variant &r_target, const Constant<T> &p_value) {
	assign(r_target, p_value.variant);
}

// Variant::can_convert_strict() for the type `p_value` holds, without an
// engine call when it already holds `p_type` (the usual case: a value
// stored in a variable or parameter of its own type).
inline bool can_convert_strict(const godot::Variant &p_value, godot::Variant::Type p_type) {
	const godot::Variant::Type type = type_of(p_value);
	return type == p_type || godot::Variant::can_convert_strict(type, p_type);
}

// construct(), for a value already checked with can_convert_strict(), as
// the source of an assign(): a value that already has the type is assigned
// as it is (as construct() would copy it), with no engine call or
// temporary Variant on the way.
struct Conversion {
	const godot::Variant &value;
	godot::Variant::Type type;
	// `value` itself, when it is a temporary discarded next: a value that
	// already has the type moves rather than being copied.
	godot::Variant *discarded = nullptr;
};
inline Conversion convert(const godot::Variant &p_value, godot::Variant::Type p_type) {
	return Conversion{ p_value, p_type };
}
inline Conversion convert_discarded(godot::Variant &p_value, godot::Variant::Type p_type) {
	return Conversion{ p_value, p_type, &p_value };
}
// The value of another type. Out of line, so that the assign() below is
// inlined where it is used (`var item: String = items[i]`).
[[gnu::noinline]] inline void assign_constructed(godot::Variant &r_target, const godot::Variant &p_value, godot::Variant::Type p_type) {
	// A release build's unchecked ASSIGN_TYPED_BUILTIN: Variant::construct()
	// with no constructor taking the value leaves the variable as it was. A
	// new variable's null, which code after this may not read as its type,
	// becomes an empty value.
	LocalVariant converted;
	if (construct(p_type, p_value, converted.get())) {
		assign(r_target, std::move(converted.get()));
	} else if (type_of(r_target) != p_type) {
		construct_empty(r_target, p_type);
	}
}
inline void assign(godot::Variant &r_target, const Conversion &p_conversion) {
	if (type_of(p_conversion.value) != p_conversion.type) {
		assign_constructed(r_target, p_conversion.value, p_conversion.type);
	} else if (p_conversion.discarded != nullptr) {
		assign(r_target, std::move(*p_conversion.discarded));
	} else {
		assign(r_target, p_conversion.value);
	}
}
// assign() into a variable whose type always holds reference counts (an
// object, a String, an Array...): a Variant value goes straight to
// assign_counted(), past an inline test that would fail and, in a loop,
// keep its type mask in a register; anything else is assign()'s.
template <typename V>
inline void assign_to_counted(godot::Variant &r_target, V &&p_value) {
	if constexpr (std::is_lvalue_reference_v<V> && std::is_same_v<std::decay_t<V>, godot::Variant>) {
		assign_counted(r_target, p_value);
	} else {
		assign(r_target, std::forward<V>(p_value));
	}
}

// The object a compiled instance belongs to. Its godot-cpp wrapper (the
// Object * godot-cpp's API takes) is made only when code first needs one:
// a wrapper is an allocation and an instance binding, and while an object
// has any binding the engine calls it, under a lock, whenever the object's
// reference count passes 1 or 2. Most script objects never need one.
class Owner {
	GDExtensionObjectPtr engine_object = nullptr;
	mutable std::atomic<godot::Object *> wrapper = nullptr;

public:
	Owner() = default;
	Owner(GDExtensionObjectPtr p_object) :
			engine_object(p_object) {}
	Owner(const Owner &) = delete;
	Owner &operator=(const Owner &) = delete;
	Owner &operator=(GDExtensionObjectPtr p_object) {
		engine_object = p_object;
		wrapper.store(nullptr, std::memory_order_relaxed);
		return *this;
	}

	GDExtensionObjectPtr object() const { return engine_object; }
	// The wrapper, made on first use (the engine returns the same one to
	// every thread that asks).
	godot::Object *get() const {
		godot::Object *found = wrapper.load(std::memory_order_acquire);
		if (found == nullptr && engine_object != nullptr) {
			found = godot::internal::get_object_instance_binding(engine_object);
			wrapper.store(found, std::memory_order_release);
		}
		return found;
	}
	operator godot::Object *() const { return get(); }
	godot::Object *operator->() const { return get(); }
};

// A Variant holding the engine object `p_object` (or null), as godot-cpp's
// Variant(const Object *) makes one, without needing its wrapper.
godot::Variant object_variant(GDExtensionObjectPtr p_object);

// An engine method's object result as a pointer call gives it, stored in
// `r_value` as the interpreter's validated call stores it
// (VariantInternal::object_assign(): ref_pointer(), type OBJECT for null
// too). With `p_owned`, a Ref<T> result, the pointer holds the reference
// the Ref left: it passes to the Variant, whose ID is read once. A raw
// pointer to an object that is not reference-counted (its ID's high bit,
// ObjectID::is_ref_counted()) is stored the same way, all ref_pointer()
// does for one; a reference-counted one goes through the engine's
// constructor, which references it as ref_pointer() does (init_ref()).
// object_result_engine() is all of this through the engine, for a
// reference-counted raw pointer or where the ID is not read natively.
void object_result_engine(GDExtensionObjectPtr p_object, bool p_owned, godot::Variant &r_value);
inline void object_result(GDExtensionObjectPtr p_object, bool p_owned, godot::Variant &r_value) {
	release(r_value);
	struct ObjData {
		uint64_t id;
		GDExtensionObjectPtr object;
	};
	if (p_object == nullptr) {
		write_trivial(r_value, godot::Variant::OBJECT, ObjData{ 0, nullptr });
		return;
	}
	if (object_id_offset >= 0) {
		uint64_t id;
		std::memcpy(&id, static_cast<const uint8_t *>(p_object) + object_id_offset, sizeof(id));
		if (p_owned || (id >> 63) == 0) {
			write_trivial(r_value, godot::Variant::OBJECT, ObjData{ id, p_object });
			return;
		}
	}
	object_result_engine(p_object, p_owned, r_value);
}
// How many instances of compiled scripts were destroyed, from 1: an object
// freed or given another script destroys its instance. Relaxed: only what the
// function's own thread destroys is looked for, as another thread freeing the
// object is a race in GDScript too.
[[gnu::visibility("hidden")]] extern std::atomic<uint64_t> instances_gone;

// `self` as a Variant, for the reads of it in a function that reads it as
// one (Address::SELF), built once per run of the function as
// GDScriptFunction::call() builds stack[ADDR_STACK_SELF], where a Variant
// per read cost two engine calls (godot-cpp's destructor, of the result
// and of its moved-from source). It holds no reference: the function's
// SelfReference holds the one the interpreter's Variant holds (a function
// that reads `self` and can run other code has one, self_reference()), and
// a Variant of an object that is not reference-counted owns nothing; so it
// is dropped without an engine call. Copies of it reference the object as
// any copy does. The ID is read where the start-up probe found it.
class SelfVariant {
	alignas(godot::Variant) uint8_t raw[sizeof(godot::Variant)];

public:
	// instances_gone when the object was last known to be as it was: here, as
	// a run of the function begins, or by is_running_self(). 0 without one.
	uint64_t seen;

	explicit SelfVariant(GDExtensionObjectPtr p_object) :
			seen(p_object != nullptr ? instances_gone.load(std::memory_order_relaxed) : 0) {
		struct ObjData {
			uint64_t id;
			GDExtensionObjectPtr object;
		};
		uint64_t id = 0;
		if (p_object != nullptr && object_id_offset >= 0) {
			std::memcpy(&id, static_cast<const uint8_t *>(p_object) + object_id_offset, sizeof(id));
		} else if (p_object != nullptr) {
			id = uint64_t(godot::gdextension_interface::object_get_instance_id(p_object));
		}
		write_trivial(*reinterpret_cast<godot::Variant *>(raw), godot::Variant::OBJECT, ObjData{ id, p_object });
	}
	SelfVariant(const SelfVariant &) = delete;
	SelfVariant &operator=(const SelfVariant &) = delete;
	const godot::Variant &get() const { return *reinterpret_cast<const godot::Variant *>(raw); }
};

} // namespace gdnc
