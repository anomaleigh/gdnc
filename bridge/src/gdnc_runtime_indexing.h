// Part of gdnc_runtime.h: `base[index]`, loops split into batches, and local arrays held natively.

#pragma once

#include "gdnc_runtime_instance.h"

namespace gdnc {

// `base[index]`, as get_indexed_engine(), reading Arrays natively.
// With `p_counted`, `r_ret` is typed as an object, a String, an Array...
// (ScriptEmitter::is_counted_variable()): the element goes straight to
// assign_counted().
// The element at `p_index` (negative from the end) of the Array `p_base`
// holds, in place, as get_indexed() reads it; nullptr for anything else
// (not an Array, an index out of range), which get_indexed() handles.
[[gnu::always_inline]] inline const godot::Variant *array_element(const godot::Variant &p_base, int64_t p_index) {
	if (array_data_offset >= 0 && type_of(p_base) == godot::Variant::ARRAY) {
		const int64_t size = array_size(p_base);
		const int64_t index = p_index < 0 ? p_index + size : p_index;
		if (index >= 0 && index < size) {
			return &array_data(p_base)[index];
		}
	}
	return nullptr;
}
// VariantIndexedSetGet_PackedStringArray::get(): the String at `p_index`
// (negative from the end) of the PackedStringArray `p_array` holds, copied
// into `r_ret`, read in the engine's memory (packed_data_offset); false
// out of bounds. The engine's otherwise (get_indexed_engine()).
bool packed_string_get(const godot::Variant &p_array, int64_t p_index, godot::Variant &r_ret);
[[gnu::always_inline]] inline bool get_indexed(const godot::Variant &p_base, int64_t p_index, godot::Variant &r_ret, bool p_counted = false) {
	if (array_data_offset >= 0 && type_of(p_base) == godot::Variant::ARRAY) {
		const int64_t size = array_size(p_base);
		const int64_t index = p_index < 0 ? p_index + size : p_index;
		if (index >= 0 && index < size) {
			if (p_counted) {
				assign_counted(r_ret, array_data(p_base)[index]);
			} else {
				assign(r_ret, array_data(p_base)[index]);
			}
			return true;
		}
	} else if (type_of(p_base) == godot::Variant::DICTIONARY) {
		// VariantIndexedSetGet_Dictionary::get(): getptr() of the int key.
		const uint8_t *element;
		switch (dictionary_element(p_base, godot::Variant::INT, p_index, nullptr, element)) {
			case DictionaryFind::FOUND:
				assign_counted(r_ret, dictionary_value(element)); // Out of line: an Array's copy above is the one kept inline.
				return true;
			case DictionaryFind::ABSENT:
				return false;
			case DictionaryFind::ENGINE:
				break;
		}
	}
	return get_indexed_engine(p_base, p_index, r_ret);
}

// `base[index]` read into an int, a float, a bool or a value type (Vector2,
// Color...), as get_indexed() and to_int(), to_float(), to_bool() or
// to_value() read it: an Array's element converted in place, without a
// Variant copy; out of bounds and anything else, through get_indexed()
// (array_get_other()).
template <typename T>
inline T to_native(const godot::Variant &p_value) {
	if constexpr (std::is_same_v<T, int64_t>) {
		return to_int(p_value);
	} else if constexpr (std::is_same_v<T, double>) {
		return to_float(p_value);
	} else if constexpr (std::is_same_v<T, bool>) {
		return to_bool(p_value);
	} else {
		return to_value<T>(p_value);
	}
}
template <typename T>
[[gnu::cold, gnu::noinline]] bool array_get_other(const godot::Variant &p_base, int64_t p_index, T &r_value) {
	LocalVariant value;
	if (!get_indexed(p_base, p_index, value.get())) {
		return false;
	}
	r_value = to_native<T>(value.get());
	return true;
}
template <typename T>
[[gnu::always_inline]] inline bool array_get(const godot::Variant &p_base, int64_t p_index, T &r_value) {
	if (const godot::Variant *element = array_element(p_base, p_index)) {
		r_value = to_native<T>(*element);
		return true;
	}
	return array_get_other(p_base, p_index, r_value);
}

// get_keyed() read into an int, a float, a bool or a value type
// (to_native()): a Dictionary's value converted where it is, without a
// Variant copy. On failure `r_value` is what the caller's release build
// stores, get_keyed()'s failure value (nil) converted. Out of line: the
// lookup is large.
template <typename T>
[[gnu::noinline]] bool get_keyed_native(const godot::Variant &p_base, const godot::Variant &p_key, T &r_value) {
	if (type_of(p_base) == godot::Variant::DICTIONARY) {
		const uint8_t *element;
		switch (dictionary_element(p_base, p_key, element)) {
			case DictionaryFind::FOUND:
				r_value = to_native<T>(dictionary_value(element));
				return true;
			case DictionaryFind::ABSENT:
				r_value = to_native<T>(nil_variant.get());
				return false;
			case DictionaryFind::ENGINE:
				break;
		}
	}
	LocalVariant value;
	const bool found = get_keyed(p_base, p_key, value.get());
	r_value = to_native<T>(value.get());
	return found;
}

// Array writes in the engine's memory, as VariantIndexedSetGet_Array::set()
// and Array::set() make them: not read-only, the index in bounds (negative
// from the end), the value of the typed element type exactly (or the Array
// untyped, which takes anything), and written in place while the elements
// are not shared with a copy (CowData's count is 1, as in packed_set()).
// Anything else goes to the engine. check_array_writes() finds ArrayPrivate's
// `read_only` and `typed` and compares native writes with the engine's; -1
// leaves every write to the engine.
[[gnu::visibility("hidden")]] extern int32_t array_read_only_offset;
[[gnu::visibility("hidden")]] extern int32_t array_typed_offset;
[[gnu::always_inline]] inline bool set_indexed(godot::Variant &r_base, int64_t p_index, const godot::Variant &p_value) {
	if (array_read_only_offset >= 0 && type_of(r_base) == godot::Variant::ARRAY) {
		const uint8_t *array = reinterpret_cast<const uint8_t *>(&container_refcount(r_base));
		int32_t typed;
		std::memcpy(&typed, array + array_typed_offset, sizeof(typed));
		const godot::Variant::Type type = type_of(p_value);
		if (pointer_in(array, array_read_only_offset) == nullptr && (typed == godot::Variant::NIL || (typed == type && type != godot::Variant::OBJECT))) {
			const int64_t size = array_size(r_base);
			const int64_t index = p_index < 0 ? p_index + size : p_index;
			if (index < 0 || index >= size) {
				return false;
			}
			godot::Variant *elements = const_cast<godot::Variant *>(array_data(r_base));
			if (reinterpret_cast<const std::atomic<uint64_t> *>(reinterpret_cast<const uint8_t *>(elements) + string_refcount_offset)->load(std::memory_order_acquire) == 1) {
				assign(elements[index], p_value);
				return true;
			}
		}
	}
	return set_indexed_engine(r_base, p_index, p_value);
}

// A loop split into batches of passes, each a call, in web release builds
// (ScriptEmitter::close_loop()). `p_body(state, passes)` runs up to
// `passes` passes, its variables in `p_state` between batches.
enum LoopEnd {
	LOOP_DONE,
	LOOP_PAUSED, // More passes to run.
	LOOP_RETURNED, // The function returns.
};
template <typename State, typename Body>
[[gnu::noinline]] LoopEnd run_batch(State &p_state, const Body &p_body, int64_t p_passes) {
	const Body body = p_body; // A copy no other code sees, so what it captures stays in registers.
	return body(p_state, p_passes);
}
// Whether the function returns. Batches grow: a call costs little beside
// one, and the browser's optimised code, ready some milliseconds later,
// starts with the next. `nested`: a pass runs a loop of its own, so fewer.
// `small`: the first passes run here, in a second copy of the body, so a
// short loop in a function called often costs no call; not for a larger
// body, whose helpers with one caller would no longer be inlined.
template <bool nested, bool small, typename State, typename Body>
[[gnu::always_inline]] inline bool run_loop(State &p_state, const Body &p_body) {
#ifdef GDNC_VERIFY
	// Test builds pause after 1 pass, then 2, then 3...: a short loop too
	// carries its variables from batch to batch.
	LoopEnd paused = LOOP_PAUSED;
	for (int64_t passes = 1; paused == LOOP_PAUSED; passes++) {
		paused = run_batch(p_state, p_body, passes);
	}
	return paused == LOOP_RETURNED;
#endif
	LoopEnd end = small ? p_body(p_state, 256) : LOOP_PAUSED;
	LoopEnd (*batch)(State &, const Body &, int64_t) = &run_batch<State, Body>;
	for (int64_t passes = nested ? 8 : small ? 1024 : 256; end == LOOP_PAUSED; passes = passes < (nested ? 512 : 65536) ? passes * 2 : passes) {
		// Read where the optimiser cannot see its value: Binaryen inlines a
		// function with one caller, whatever its attributes.
		asm("" : "+r"(batch));
		end = batch(p_state, p_body, passes);
	}
	return end == LOOP_RETURNED;
}

// A local Array of bool, int, float or Vector2i the compiler proved
// never leaves its function (ScriptEmitter::find_native_arrays()): its
// elements as plain values, where an Array holds a 24-byte Variant each
// and checks every write (read-only, typed, shared). Nothing else can
// reach it, so it is never read-only or shared, and the compiler lets in
// only values of the element type. It does what the Array's own code does
// (array.cpp): [index] negative from the end, size(), resize() (an int,
// new elements zero-initialised), fill(), clear(), append(). An error
// message, or the debugger, sees an Array copy (variant()).
godot::Variant native_array_variant(godot::Variant::Type p_type, const void *p_elements, int64_t p_count);
int64_t native_array_resize_failed(godot::Variant::Type p_type, int p_size);
void native_array_append_failed();
template <typename T>
class NativeArray {
	static_assert(std::is_same_v<T, bool> || std::is_same_v<T, int64_t> || std::is_same_v<T, double> || std::is_same_v<T, godot::Vector2i>);
	static_assert(std::is_trivially_copyable_v<T>);
	T *elements = nullptr;
	int64_t count = 0;
	int64_t capacity = 0;

	bool reserve(int64_t p_count) {
		if (p_count <= capacity) {
			return true;
		}
		const int64_t grown = p_count > capacity * 2 ? p_count : capacity * 2;
		if (uint64_t(grown) > SIZE_MAX / sizeof(T)) {
			return false;
		}
		T *moved = static_cast<T *>(std::realloc(elements, size_t(grown) * sizeof(T)));
		if (moved == nullptr) {
			return false;
		}
		elements = moved;
		capacity = grown;
		return true;
	}

public:
	static constexpr godot::Variant::Type TYPE = godot::internal::VariantInternalType<T>::type;

	NativeArray() = default;
	NativeArray(const NativeArray &) = delete;
	NativeArray &operator=(const NativeArray &) = delete;
	NativeArray(NativeArray &&p_from) { *this = std::move(p_from); }
	NativeArray &operator=(NativeArray &&p_from) {
		std::swap(elements, p_from.elements);
		std::swap(count, p_from.count);
		std::swap(capacity, p_from.capacity);
		return *this;
	}
	~NativeArray() { std::free(elements); }

	int64_t size() const { return count; }
	void clear() { count = 0; }
	[[gnu::always_inline]] bool get(int64_t p_index, T &r_value) const {
		const int64_t index = p_index < 0 ? p_index + count : p_index;
		if (index < 0 || index >= count) {
			return false;
		}
		r_value = elements[index];
		return true;
	}
	[[gnu::always_inline]] bool set(int64_t p_index, T p_value) {
		const int64_t index = p_index < 0 ? p_index + count : p_index;
		if (index < 0 || index >= count) {
			return false;
		}
		elements[index] = p_value;
		return true;
	}
	// In a loop that checked its whole range (`p_fits`, range_fits()): the
	// compiler makes one loop without checks and one with them.
	[[gnu::always_inline]] bool get(int64_t p_index, T &r_value, bool p_fits) const {
		if (p_fits) {
			GDNC_PROVED(uint64_t(p_index) < uint64_t(count), "a local Array's index in a range loop");
			r_value = elements[p_index];
			return true;
		}
		return get(p_index, r_value);
	}
	[[gnu::always_inline]] bool set(int64_t p_index, T p_value, bool p_fits) {
		if (p_fits) {
			GDNC_PROVED(uint64_t(p_index) < uint64_t(count), "a local Array's index in a range loop");
			elements[p_index] = p_value;
			return true;
		}
		return set(p_index, p_value);
	}
	void fill(T p_value) {
		for (int64_t i = 0; i < count; i++) {
			elements[i] = p_value;
		}
	}
	// Array::resize(int): the engine's own call reports a negative size,
	// or one it cannot allocate (an Array's elements take more room).
	int64_t resize(int64_t p_size) {
		const int size = int(p_size);
		if (size < 0 || !reserve(size)) {
			return native_array_resize_failed(TYPE, size);
		}
		for (int64_t i = count; i < size; i++) {
			elements[i] = T();
		}
		count = size;
		return 0;
	}
	void append(T p_value) {
		if (count == capacity && !reserve(count + 1)) {
			native_array_append_failed();
			return;
		}
		elements[count++] = p_value;
	}
	[[gnu::cold]] godot::Variant variant() const { return native_array_variant(TYPE, elements, count); }
};

// Whether every index a range() loop reads is inside an array of `p_size`
// elements: those of the loop's variable plus an offset, `p_first` in its
// first pass. Only for a loop going up, and only if its last step does not
// overflow, which would send the variable on from a negative int. False
// just keeps each access's own check.
inline bool range_fits(int64_t p_from, int64_t p_to, int64_t p_step, int64_t p_first, int64_t p_size) {
	int64_t after;
	return p_from < p_to && !__builtin_add_overflow(p_to, p_step, &after) &&
			uint64_t(p_first) <= uint64_t(p_size) && uint64_t(p_to) - uint64_t(p_from) <= uint64_t(p_size) - uint64_t(p_first);
}

// `p_value in p_array` (OperatorEvaluatorInArrayFind: Array::find()) for a
// value whose type compares by its integers alone (int, bool, Vector2i,
// Vector3i, Rect2i, Vector4i: Variant::hash_compare() is then the same type
// and the same bytes, and StringLikeVariantComparator adds nothing), where
// the Array is untyped or typed with that type, so typed.validate() passes
// the value through. Anything else asks the engine (`p_engine`, the
// operator's pointer evaluator), which may convert the value or refuse it.
template <typename T>
inline bool array_has(godot::Variant::Type p_type, const T &p_value, const godot::Variant &p_array, GDExtensionPtrOperatorEvaluator p_engine) {
	if (array_read_only_offset >= 0) {
		int32_t typed;
		std::memcpy(&typed, reinterpret_cast<const uint8_t *>(&container_refcount(p_array)) + array_typed_offset, sizeof(typed));
		if (typed == godot::Variant::NIL || typed == p_type) {
			const godot::Variant *elements = array_data(p_array);
			const int64_t size = array_size(p_array);
			for (int64_t i = 0; i < size; i++) {
				if (type_of(elements[i]) == p_type && std::memcmp(reinterpret_cast<const uint8_t *>(elements[i]._native_ptr()) + 8, &p_value, sizeof(T)) == 0) {
					return true;
				}
			}
			return false;
		}
	}
	GDExtensionBool found = false;
	p_engine(&p_value, internal_value<godot::Array>(p_array), &found);
	return found;
}

// Array::find(p_value) and, where that is not -1, Array::has(p_value): the
// index of the first element equal to `p_value`, or -1. Read natively where
// typed.validate() passes the value through (an untyped Array, or one typed
// with the value's type, not a class) and hash_compare() is simple for its
// type: null, bool, int, float, String, StringName, the integer vectors and
// Rect2i, and an object in an untyped Array. ARRAY_FIND_ENGINE for anything
// else, which the engine must search (it may convert the value or refuse it).
inline constexpr int64_t ARRAY_FIND_ENGINE = -2;
int64_t array_find(const godot::Variant &p_array, const godot::Variant &p_value);

// Whether `p_size` numbers at `p_data` hold `p_value` (Vector::find(); a NaN
// equals none). 64 bytes at a time are compared without a branch between
// them, which the compiler does in a few vector instructions.
template <typename E>
inline bool has_number(const uint8_t *p_data, int64_t p_size, E p_value) {
	static_assert(std::is_arithmetic_v<E>);
	constexpr int64_t BLOCK = 64 / int64_t(sizeof(E));
	int64_t i = 0;
	for (; i + BLOCK <= p_size; i += BLOCK) {
		E block[BLOCK];
		std::memcpy(block, p_data + i * int64_t(sizeof(E)), sizeof(block));
		bool found = false;
		for (const E element : block) {
			found |= element == p_value;
		}
		if (found) {
			return true;
		}
	}
	for (; i < p_size; i++) {
		E element;
		std::memcpy(&element, p_data + i * int64_t(sizeof(E)), sizeof(E));
		if (element == p_value) {
			return true;
		}
	}
	return false;
}

// `p_value in p_array` (OperatorEvaluatorInArrayFind) for a packed array of
// numbers and an int or, in floats, a float: converted to the element type
// first, as Vector::find()'s parameter is. The engine's own evaluator
// (`p_engine`) where its arrays' memory is not known.
template <typename A, typename T>
inline bool packed_has(const T &p_value, const godot::Variant &p_array, GDExtensionPtrOperatorEvaluator p_engine) {
	if (packed_data_offset >= 0) {
		const uint8_t *data = packed_elements<A>(p_array);
		return has_number(data, cow_size(data), static_cast<PackedElement<A>>(p_value));
	}
	GDExtensionBool found = false;
	p_engine(&p_value, internal_value<A>(p_array), &found);
	return found;
}

} // namespace gdnc
