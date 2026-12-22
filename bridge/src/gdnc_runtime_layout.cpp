// Part of gdnc_runtime.h: finding where this engine keeps what compiled code reads
// natively (check_variant_layout()).

#include "gdnc_runtime_internal.h"

#include "gdnc_instance.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/gdextension_interface_loader.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>

#include <cstring>
#include <vector>

using namespace godot;

namespace gdnc {

int32_t refcount_offset = -1;

// Finds RefCounted::refcount in the engine object (refcount_offset): the
// first 32-bit word that equals get_reference_count() while references are
// taken one at a time through the engine, then confirmed by a native
// reference and release that the engine reports back. Anything else leaves
// native reference counting off. The scan stops at the count: past it may
// lie beyond the object, whose size the engine does not tell.
static void find_refcount_offset() {
	refcount_offset = -1;
	Ref<RefCounted> probe;
	probe.instantiate();
	const GDExtensionObjectPtr object = probe->_owner;
	// Held until the end: the native check below needs a count of 2 or more
	// (try_reference()).
	std::vector<Variant> holders;
	const auto follows_count = [&](int p_offset) {
		holders.clear();
		for (int step = 0; step < 6; step++) {
			uint32_t word;
			std::memcpy(&word, static_cast<const uint8_t *>(object) + p_offset, sizeof(word));
			if (word != uint32_t(probe->get_reference_count())) {
				return false;
			}
			holders.push_back(Variant(probe));
		}
		return true;
	};
	// Reached only if the engine no longer keeps the count as such a word.
	constexpr int SCAN_BYTES = 512;
	int found = 8; // Past the object's own header.
	while (!follows_count(found)) {
		found += 4;
		if (found + 4 > SCAN_BYTES) {
			return;
		}
	}
	refcount_offset = found;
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

static void check_shared_refcounts();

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

// Turns on internal_pointer()'s native paths (gdnc_runtime_values.h) if the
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
// and packed_set() expect (gdnc_runtime_arrays.h): `p_offset` bytes into its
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
// packed_set(), packed_size(), string_length() in gdnc_runtime_arrays.h) if every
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

// Turns on native Array writes (set_indexed() in gdnc_runtime_indexing.h) if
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

int32_t name_string_offset = -1;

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

} // namespace gdnc
