// Part of gdnc_runtime.h: indexing, and loops over a Variant.

#include "gdnc_runtime_internal.h"

#include <godot_cpp/core/gdextension_interface_loader.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>

#include <cstring>

using namespace godot;

namespace gdnc {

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

int64_t array_find(const Variant &p_array, const Variant &p_value) {
	if (array_read_only_offset < 0) {
		return ARRAY_FIND_ENGINE;
	}
	const Variant::Type type = type_of(p_value);
	int32_t typed;
	std::memcpy(&typed, reinterpret_cast<const uint8_t *>(&container_refcount(p_array)) + array_typed_offset, sizeof(typed));
	if (typed != Variant::NIL && (typed != type || type == Variant::OBJECT)) {
		return ARRAY_FIND_ENGINE;
	}
	const Variant *elements = array_data(p_array);
	const int64_t size = array_size(p_array);
	const auto search = [&](const auto &p_equals) {
		for (int64_t i = 0; i < size; i++) {
			if (p_equals(elements[i])) {
				return i;
			}
		}
		return int64_t(-1);
	};
	const auto search_bytes = [&](size_t p_bytes) {
		const uint8_t *value = reinterpret_cast<const uint8_t *>(p_value._native_ptr()) + 8;
		return search([=](const Variant &p_element) {
			return type_of(p_element) == type && std::memcmp(reinterpret_cast<const uint8_t *>(p_element._native_ptr()) + 8, value, p_bytes) == 0;
		});
	};
	switch (type) {
		case Variant::NIL:
			return search([](const Variant &p_element) { return type_of(p_element) == Variant::NIL; });
		case Variant::BOOL:
			return search_bytes(sizeof(bool));
		case Variant::INT:
			return search_bytes(sizeof(int64_t));
		case Variant::VECTOR2I:
			return search_bytes(sizeof(Vector2i));
		case Variant::VECTOR3I:
			return search_bytes(sizeof(Vector3i));
		case Variant::VECTOR4I:
			return search_bytes(sizeof(Vector4i));
		case Variant::RECT2I:
			return search_bytes(sizeof(Rect2i));
		case Variant::FLOAT: {
			// hash_compare() finds a NaN equal to a NaN.
			const double value = number_of(p_value);
			return search([=](const Variant &p_element) {
				if (type_of(p_element) != Variant::FLOAT) {
					return false;
				}
				const double element = number_of(p_element);
				return element == value || (element != element && value != value);
			});
		}
		case Variant::STRING: {
			const String &value = *internal_pointer<String>(p_value);
			return search([&](const Variant &p_element) {
				return type_of(p_element) == Variant::STRING ? same_string(*internal_pointer<String>(p_element), value) :
															   type_of(p_element) == Variant::STRING_NAME && same_name_text(*internal_pointer<StringName>(p_element), value);
			});
		}
		case Variant::STRING_NAME: {
			const StringName &value = *internal_pointer<StringName>(p_value);
			return search([&](const Variant &p_element) {
				return type_of(p_element) == Variant::STRING_NAME ? same_name(*internal_pointer<StringName>(p_element), value) :
																	type_of(p_element) == Variant::STRING && same_name_text(value, *internal_pointer<String>(p_element));
			});
		}
		case Variant::OBJECT:
			return search([&](const Variant &p_element) { return type_of(p_element) == Variant::OBJECT && objects_equal(true, p_element, p_value); });
		default:
			return ARRAY_FIND_ENGINE;
	}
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
	if (type_of(r_ret) == Variant::STRING && add_shared_count(element, Variant::STRING, 1, 1)) {
		alignas(Variant) uint8_t old[sizeof(Variant)];
		std::memcpy(old, r_ret._native_ptr(), sizeof(old));
		std::memcpy(reinterpret_cast<uint8_t *>(r_ret._native_ptr()) + 8, view + 8, sizeof(String));
		if (!add_shared_count(*reinterpret_cast<const Variant *>(old), Variant::STRING, 2, -1)) {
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
	if (!add_shared_count(p_value, Variant::STRING, 1, 1)) {
		return false;
	}
	// The old String, viewed as the Variant that would hold it.
	alignas(Variant) uint8_t old[sizeof(Variant)] = {};
	const int32_t type = Variant::STRING;
	std::memcpy(old, &type, sizeof(type));
	std::memcpy(old + 8, element, sizeof(String));
	std::memcpy(element, &characters, sizeof(characters));
	if (!add_shared_count(*reinterpret_cast<const Variant *>(old), Variant::STRING, 2, -1)) {
		destroy_variant[Variant::STRING](old);
	}
	return true;
}

// VariantIndexedSetGet_String::get(): the character, its index negative
// from the end, as String::chr() makes it. False, writing nothing, where
// the engine must: out of bounds, or a character chr() replaces (NUL, a
// lone surrogate or past U+10FFFF), which string_character() would keep.
static bool string_get_char(const Variant &p_string, int64_t p_index, Variant &r_ret) {
	if (!string_size_native) {
		return false;
	}
	const int64_t length = string_length(p_string);
	const int64_t index = p_index < 0 ? p_index + length : p_index;
	if (index < 0 || index >= length) {
		return false;
	}
	const char32_t character = reinterpret_cast<const char32_t *>(held_pointer(p_string))[index];
	if (character == 0 || (character & 0xfffff800) == 0xd800 || character > 0x10ffff) {
		return false;
	}
	if (type_of(r_ret) == Variant::STRING || is_trivial(type_of(r_ret))) {
		string_character(p_string, index, r_ret);
		return true;
	}
	// The old value's release may run code (an object's predelete), so the
	// character is in place before it.
	LocalVariant made;
	string_character(p_string, index, made.get());
	assign(r_ret, std::move(made.get()));
	return true;
}

bool get_indexed_engine(const Variant &p_base, int64_t p_index, Variant &r_ret) {
	switch (type_of(p_base)) {
		case Variant::STRING:
			if (string_get_char(p_base, p_index, r_ret)) {
				return true;
			}
			break;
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

// A String's character written natively (defined below).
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
			case Variant::VECTOR2I:
				array.set(i, static_cast<const Vector2i *>(p_elements)[i]);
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
			return packed_array_offset >= 0 && packed_data_offset >= 0 ? cow_size(pointer_in(held_pointer(p_container), packed_array_offset + packed_data_offset)) : -1;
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
		GDExtensionCallError freed;
		r_valid = !refuse_freed(p_container, freed);
		return r_valid && p_container.iter_init(r_iter, r_valid);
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
	GDExtensionCallError freed; // By the loop's own body.
	r_valid = !refuse_freed(p_container, freed);
	return r_valid && p_container.iter_next(r_iter, r_valid);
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
			const int32_t type = Variant::STRING;
			std::memcpy(r_target._native_ptr(), &type, sizeof(type));
			gdextension_interface::string_new_with_utf32_chars_and_len(internal_pointer<String>(r_target), &character, 1);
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
	GDExtensionCallError freed; // By its own _iter_init() or _iter_next().
	r_valid = !refuse_freed(p_container, freed);
	r_storage = r_valid ? p_container.iter_get(p_iter, r_valid) : Variant();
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
	assign(r_variable, iter_get_other(p_container, p_iter, value, r_valid));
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
