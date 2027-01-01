// Part of gdnc_runtime.h: Arrays, packed arrays and Strings read and written in the engine's
// memory.

#pragma once

#include "gdnc_runtime_conversions.h"

namespace gdnc {

// Arrays read natively. ArrayPrivate's `array`, a Vector<Variant>, is one
// pointer (CowData::_ptr) to the elements, after its count; CowData keeps
// the size in a header before the elements (core/templates/cowdata.h).
// check_container_refcounts() finds and verifies both offsets; -1 leaves
// arrays to the engine.
[[gnu::visibility("hidden")]] extern int32_t array_data_offset;
[[gnu::visibility("hidden")]] extern int32_t array_size_offset; // From the elements: negative.

inline const godot::Variant *array_data(const godot::Variant &p_array) {
	const godot::Variant *data;
	std::memcpy(&data, reinterpret_cast<const uint8_t *>(&container_refcount(p_array)) + array_data_offset, sizeof(data));
	return data;
}

// The size of the Array `p_array` holds.
inline int64_t array_size(const godot::Variant &p_array) {
	if (array_data_offset < 0) {
		return internal_value<godot::Array>(p_array)->size();
	}
	const godot::Variant *data = array_data(p_array);
	if (data == nullptr) {
		return 0;
	}
	int64_t size;
	std::memcpy(&size, reinterpret_cast<const uint8_t *>(data) + array_size_offset, sizeof(size));
	return size;
}

// Element `p_index`, in range, of the Array `p_array` holds. Through the
// const operator[]: a read-only array refuses the other.
inline const godot::Variant &array_at(const godot::Variant &p_array, int64_t p_index) {
	if (array_data_offset < 0) {
		return static_cast<const godot::Array &>(*internal_value<godot::Array>(p_array))[p_index];
	}
	GDNC_PROVED(uint64_t(p_index) < uint64_t(array_size(p_array)), "an Array's index");
	return array_data(p_array)[p_index];
}

// Packed arrays and Strings read natively. The engine's Vector<T> (what
// internal_pointer() finds for a packed array) holds one pointer,
// `packed_data_offset` bytes in (CowData::_ptr), to its elements, and a
// String is that pointer alone. CowData keeps a header before the elements,
// the same for every element type: the element count `array_size_offset`
// bytes before them (as for an Array's) and the reference count
// `string_refcount_offset` bytes before them (as found for Strings).
// check_packed_layout() verifies all of this for every packed array type
// and for Strings; -1 (packed_data_offset) or false (string_size_native)
// leaves them to godot-cpp, which asks the engine.
[[gnu::visibility("hidden")]] extern int32_t packed_data_offset;
[[gnu::visibility("hidden")]] extern bool string_size_native;

// The element count of the CowData whose elements start at `p_data`.
inline int64_t cow_size(const uint8_t *p_data) {
	if (p_data == nullptr) {
		return 0;
	}
	int64_t size;
	std::memcpy(&size, p_data + array_size_offset, sizeof(size));
	return size;
}

template <typename A>
using PackedElement = std::remove_cv_t<std::remove_reference_t<decltype(std::declval<const A &>()[0])>>;

template <typename A>
inline uint8_t *packed_elements(const godot::Variant &p_array) {
	uint8_t *data;
	std::memcpy(&data, reinterpret_cast<const uint8_t *>(internal_pointer<A>(p_array)) + packed_data_offset, sizeof(data));
	return data;
}

// The size of the packed array of type A that `p_array` holds.
template <typename A>
inline int64_t packed_size(const godot::Variant &p_array) {
	if (packed_data_offset < 0) {
		return internal_value<A>(p_array)->size();
	}
	return cow_size(packed_elements<A>(p_array));
}

// The length of the String `p_string` holds (String::length(): the
// count includes the terminating zero).
inline int64_t string_length(const godot::Variant &p_string) {
	if (!string_size_native) {
		return internal_value<godot::String>(p_string)->length();
	}
	const int64_t size = cow_size(held_pointer(p_string));
	return size > 0 ? size - 1 : 0;
}

// len(p_value) for a String, Array, Dictionary or packed array, read
// natively (GDScriptUtilityFunctions::len()); false for any other value
// (a StringName too), which takes gdscript_utility(GDScriptUtility::LEN).
inline bool length_of(const godot::Variant &p_value, int64_t &r_length) {
	switch (type_of(p_value)) {
		case godot::Variant::STRING:
			r_length = string_length(p_value);
			return true;
		case godot::Variant::ARRAY:
			r_length = array_size(p_value);
			return true;
		case godot::Variant::DICTIONARY:
			r_length = dictionary_size(p_value);
			return true;
		case godot::Variant::PACKED_BYTE_ARRAY:
			r_length = packed_size<godot::PackedByteArray>(p_value);
			return true;
		case godot::Variant::PACKED_INT32_ARRAY:
			r_length = packed_size<godot::PackedInt32Array>(p_value);
			return true;
		case godot::Variant::PACKED_INT64_ARRAY:
			r_length = packed_size<godot::PackedInt64Array>(p_value);
			return true;
		case godot::Variant::PACKED_FLOAT32_ARRAY:
			r_length = packed_size<godot::PackedFloat32Array>(p_value);
			return true;
		case godot::Variant::PACKED_FLOAT64_ARRAY:
			r_length = packed_size<godot::PackedFloat64Array>(p_value);
			return true;
		case godot::Variant::PACKED_STRING_ARRAY:
			r_length = packed_size<godot::PackedStringArray>(p_value);
			return true;
		case godot::Variant::PACKED_VECTOR2_ARRAY:
			r_length = packed_size<godot::PackedVector2Array>(p_value);
			return true;
		case godot::Variant::PACKED_VECTOR3_ARRAY:
			r_length = packed_size<godot::PackedVector3Array>(p_value);
			return true;
		case godot::Variant::PACKED_COLOR_ARRAY:
			r_length = packed_size<godot::PackedColorArray>(p_value);
			return true;
		case godot::Variant::PACKED_VECTOR4_ARRAY:
			r_length = packed_size<godot::PackedVector4Array>(p_value);
			return true;
		default:
			return false;
	}
}

// `p_a == p_b` for the characters of two Strings (CowData::_ptr, null for
// an empty String), as same_string() below; only with string_size_native.
inline bool same_string_data(const uint8_t *p_a, const uint8_t *p_b) {
	if (p_a == p_b) {
		return true;
	}
	const int64_t size = cow_size(p_a);
	const int64_t length = size > 0 ? size - 1 : 0;
	const int64_t other_size = cow_size(p_b);
	if ((other_size > 0 ? other_size - 1 : 0) != length) {
		return false;
	}
	return length == 0 || std::memcmp(p_a, p_b, size_t(length) * sizeof(char32_t)) == 0;
}

// `p_a == p_b` for two Strings, as String::operator== compares them: the
// same length and the same characters (the same characters, if they share
// them).
inline bool same_string(const godot::String &p_a, const godot::String &p_b) {
	if (!string_size_native) {
		return p_a == p_b;
	}
	const uint8_t *a;
	const uint8_t *b;
	std::memcpy(&a, p_a._native_ptr(), sizeof(a));
	std::memcpy(&b, p_b._native_ptr(), sizeof(b));
	return same_string_data(a, b);
}

// `p_a == p_b` for two StringNames: StringName::operator== compares their
// one data pointer, as the same name always has the same data.
static_assert(sizeof(godot::StringName) == sizeof(void *));
inline bool same_name(const godot::StringName &p_a, const godot::StringName &p_b) {
	return std::memcmp(p_a._native_ptr(), p_b._native_ptr(), sizeof(void *)) == 0;
}

// `p_name == p_text` (and `p_text == p_name`), as StringName::operator==(const
// String &) compares them: the name's text, an empty name's being empty. Out
// of line, as a mixed comparison is the rarer one at an untyped place.
bool same_name_text(const godot::StringName &p_name, const godot::String &p_text);

// The length of the text of the StringName `p_name` holds: Godot calls a
// String's methods on a StringName by converting it.
inline int64_t name_length(const godot::Variant &p_name) {
	if (name_string_offset < 0 || !string_size_native) {
		return godot::String(*internal_pointer<godot::StringName>(p_name)).length();
	}
	const int64_t size = cow_size(name_characters(p_name));
	return size > 0 ? size - 1 : 0;
}

// String::begins_with(p_edge), or ends_with() with `p_end`, of the String or
// StringName `p_text` holds.
inline bool text_has_edge(const godot::Variant &p_text, const godot::String &p_edge, bool p_end) {
	if (name_string_offset < 0 || !string_size_native) {
		const godot::String text = p_text;
		return p_end ? text.ends_with(p_edge) : text.begins_with(p_edge);
	}
	const uint8_t *text = type_of(p_text) == godot::Variant::STRING_NAME ? name_characters(p_text) : held_pointer(p_text);
	const uint8_t *edge;
	std::memcpy(&edge, p_edge._native_ptr(), sizeof(edge));
	const int64_t skipped = cow_size(text) - cow_size(edge); // Both sizes count the terminating zero.
	const int64_t length = cow_size(edge) - 1;
	if (length <= 0) {
		return true;
	}
	return skipped >= 0 && std::memcmp(text + (p_end ? size_t(skipped) * sizeof(char32_t) : 0), edge, size_t(length) * sizeof(char32_t)) == 0;
}

// `p_base[p_index]` and `p_base[p_index] = p_value` for the packed array of
// type A (e.g. PackedFloat64Array) `p_base` holds, the element read or
// written as a plain value, with no Variant per element. A negative index
// counts from the end, as in GDScript; out of bounds returns false. The
// elements are read in place; a write goes in place only while this array
// alone holds them (CowData's count is 1), where the engine's own write
// would not copy them first; otherwise through godot-cpp's operator[],
// which unshares them exactly as the engine's indexed setter does.
template <typename A, typename T>
inline bool packed_get(const godot::Variant &p_base, int64_t p_index, T &r_value) {
	if (packed_data_offset >= 0) [[likely]] {
		const uint8_t *data = packed_elements<A>(p_base);
		const int64_t size = cow_size(data);
		if (p_index < 0) {
			p_index += size;
		}
		if (p_index < 0 || p_index >= size) {
			return false;
		}
		PackedElement<A> element;
		std::memcpy(&element, data + p_index * int64_t(sizeof(element)), sizeof(element));
		r_value = static_cast<T>(element);
		return true;
	}
	const A &array = *internal_pointer<A>(p_base);
	const int64_t size = array.size();
	if (p_index < 0) {
		p_index += size;
	}
	if (p_index < 0 || p_index >= size) {
		return false;
	}
	r_value = static_cast<T>(array[p_index]);
	return true;
}

template <typename A, typename T>
inline bool packed_set(godot::Variant &r_base, int64_t p_index, T p_value) {
	if (packed_data_offset >= 0) [[likely]] {
		uint8_t *data = packed_elements<A>(r_base);
		const int64_t size = cow_size(data);
		if (p_index < 0) {
			p_index += size;
		}
		if (p_index < 0 || p_index >= size) {
			return false;
		}
		if (reinterpret_cast<std::atomic<uint64_t> *>(data + string_refcount_offset)->load(std::memory_order_acquire) == 1) {
			const PackedElement<A> element = static_cast<PackedElement<A>>(p_value);
			std::memcpy(data + p_index * int64_t(sizeof(element)), &element, sizeof(element));
			return true;
		}
	}
	A &array = *internal_pointer<A>(r_base);
	const int64_t size = array.size();
	if (p_index < 0) {
		p_index += size;
	}
	if (p_index < 0 || p_index >= size) {
		return false;
	}
	array[p_index] = static_cast<PackedElement<A>>(p_value);
	return true;
}

// A numeric local indexed in a loop that cannot run user code or
// change the array. Both the Variant's packed reference and its data
// must be private. Otherwise each access uses the normal checked path,
// including detaching shared data on the first write.
struct PackedReads {};
template <typename A>
class PackedLoop {
	uint8_t *data = nullptr;
	int64_t size = 0;

	// The elements of the array `p_base` holds, no other Variant holding it
	// too (`b = a`, whose writes `a` sees); null otherwise.
	static uint8_t *own_elements(const godot::Variant &p_base) {
		if (packed_data_offset < 0 || packed_refcount_offset < 0 || type_of(p_base) != godot::internal::VariantInternalType<A>::type ||
				reinterpret_cast<const std::atomic<uint32_t> *>(held_pointer(p_base) + packed_refcount_offset)->load(std::memory_order_acquire) != 1) {
			return nullptr;
		}
		return packed_elements<A>(p_base);
	}
	static bool is_unshared(const uint8_t *p_elements) {
		return reinterpret_cast<const std::atomic<uint64_t> *>(p_elements + string_refcount_offset)->load(std::memory_order_acquire) == 1;
	}
	// The elements after a copy of them where shared, as a write makes one
	// (rare, so out of line); null if they are shared still.
	[[gnu::noinline]] static uint8_t *copied_elements(godot::Variant &r_base) {
		internal_pointer<A>(r_base)->ptrw();
		uint8_t *elements = packed_elements<A>(r_base);
		return elements && is_unshared(elements) ? elements : nullptr;
	}

#ifdef GDNC_VERIFY
	// Whether `p_base` still holds the data taken on entry, alone.
	bool unchanged(const godot::Variant &p_base) const {
		return data == nullptr || (type_of(p_base) == godot::internal::VariantInternalType<A>::type && packed_elements<A>(p_base) == data && cow_size(data) == size &&
				reinterpret_cast<const std::atomic<uint64_t> *>(data + string_refcount_offset)->load(std::memory_order_acquire) == 1);
	}
#endif

public:
	explicit PackedLoop(const godot::Variant &p_base) {
#ifndef DEBUG_ENABLED
		uint8_t *elements = own_elements(p_base);
		if (elements && is_unshared(elements)) {
			data = elements;
			size = cow_size(elements);
		}
#endif
	}

	// For a loop that only reads the array: elements shared with a copy
	// (`b = a.duplicate()`) do too. Nobody writes shared elements: a write
	// through either array copies them first (CowData, copy on write).
	PackedLoop(const godot::Variant &p_base, PackedReads) {
#ifndef DEBUG_ENABLED
		uint8_t *elements = own_elements(p_base);
		if (elements) {
			data = elements;
			size = cow_size(elements);
		}
#endif
	}

	// For a loop certain to write an element of the `p_length` from
	// `p_first` (0: no pass): elements shared with a copy are copied here,
	// as that write would copy them. Not where the span is out of range:
	// the ordinary loop then says which write fails.
	PackedLoop(godot::Variant &r_base, int64_t p_first, uint64_t p_length) {
#ifndef DEBUG_ENABLED
		uint8_t *elements = own_elements(r_base);
		if (!elements) {
			return;
		}
		size = cow_size(elements);
		if (!is_unshared(elements)) {
			if (p_length == 0 || !contains(p_first, p_length)) {
				size = 0;
				return;
			}
			elements = copied_elements(r_base);
			if (!elements) {
				size = 0;
				return;
			}
		}
		data = elements;
#endif
	}

	// Prove the full span once, without overflowing first + length.
	bool contains(int64_t p_first, uint64_t p_length) const {
		return p_first >= 0 && p_first < size && p_length <= uint64_t(size - p_first);
	}

	PackedElement<A> load(uint64_t p_index) const {
		GDNC_PROVED(p_index < uint64_t(size), "a packed array's index");
		PackedElement<A> element;
		std::memcpy(&element, data + p_index * sizeof(element), sizeof(element));
		return element;
	}

	void save(uint64_t p_index, PackedElement<A> p_value) const {
		GDNC_PROVED(p_index < uint64_t(size), "a packed array's index");
		std::memcpy(data + p_index * sizeof(p_value), &p_value, sizeof(p_value));
	}

	template <typename T>
	[[gnu::always_inline]] bool get(const godot::Variant &p_base, int64_t p_index, T &r_value) const {
		GDNC_PROVED(unchanged(p_base), "a packed array unchanged in a loop");
		if (uint64_t(p_index) >= uint64_t(size)) [[unlikely]] {
			return packed_get<A>(p_base, p_index, r_value);
		}
		PackedElement<A> element;
		std::memcpy(&element, data + p_index * sizeof(element), sizeof(element));
		r_value = static_cast<T>(element);
		return true;
	}

	template <typename T>
	[[gnu::always_inline]] bool set(godot::Variant &r_base, int64_t p_index, T p_value) const {
		GDNC_PROVED(unchanged(r_base), "a packed array unchanged in a loop");
		return try_set(p_index, p_value) || packed_set<A>(r_base, p_index, p_value);
	}

	template <typename T>
	[[gnu::always_inline]] bool try_set(int64_t p_index, T p_value) const {
		if (uint64_t(p_index) >= uint64_t(size)) [[unlikely]] {
			return false;
		}
		const PackedElement<A> element = static_cast<PackedElement<A>>(p_value);
		std::memcpy(data + p_index * sizeof(element), &element, sizeof(element));
		return true;
	}
};

} // namespace gdnc
