// Part of gdnc_runtime.h: `base[key]`, and Dictionaries read and written in
// the engine's memory, with the checks that find their layout. Kept in one
// file with dictionary_layout: the inline lookups compiled here are the ones
// the linker keeps, and they read it directly.

#include "gdnc_runtime_internal.h"

#include <godot_cpp/core/gdextension_interface_loader.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <cstring>

using namespace godot;

namespace gdnc {

DictionaryLayout dictionary_layout;

// PackedByteArray to PackedFloat64Array, consecutive in Variant::Type.
static_assert(Variant::PACKED_FLOAT64_ARRAY - Variant::PACKED_BYTE_ARRAY == 4 && Variant::PACKED_INT32_ARRAY == Variant::PACKED_BYTE_ARRAY + 1 && Variant::PACKED_FLOAT32_ARRAY == Variant::PACKED_INT64_ARRAY + 1);
static bool is_packed_numeric(Variant::Type p_type) {
	return p_type >= Variant::PACKED_BYTE_ARRAY && p_type <= Variant::PACKED_FLOAT64_ARRAY;
}

bool get_keyed(const Variant &p_base, const Variant &p_index, Variant &r_ret) {
	if (type_of(p_base) == Variant::DICTIONARY) {
		const uint8_t *element;
		switch (dictionary_element(p_base, p_index, element)) {
			case DictionaryFind::FOUND:
				assign(r_ret, dictionary_value(element));
				return true;
			case DictionaryFind::ABSENT:
				return false;
			case DictionaryFind::ENGINE:
				break;
		}
	} else if ((type_of(p_base) == Variant::ARRAY || is_packed_numeric(type_of(p_base))) && type_of(p_index) == Variant::INT) {
		// Variant::get() reads an Array or a packed array at an int index
		// with its indexed getter, which get_indexed() reads natively.
		return get_indexed(p_base, to_int(p_index), r_ret);
	}
	if (is_trivial(type_of(r_ret))) {
		// In place, as evaluate_engine(): the engine computes the
		// value before constructing it over `r_ret`, so `r_ret` may also be
		// the base or index; its old bytes come back on failure.
		uint8_t old[sizeof(Variant)];
		std::memcpy(old, r_ret._native_ptr(), sizeof(old));
		GDExtensionBool valid = false;
		gdextension_interface::variant_get(p_base._native_ptr(), p_index._native_ptr(), r_ret._native_ptr(), &valid);
		if (valid) {
			return true;
		}
		r_ret.clear();
		std::memcpy(r_ret._native_ptr(), old, sizeof(old));
		return false;
	}
	// The engine constructs the value over `ret` without destroying it,
	// which a LocalVariant (nil, never constructed by the engine) allows.
	LocalVariant ret;
	GDExtensionBool valid = false;
	gdextension_interface::variant_get(p_base._native_ptr(), p_index._native_ptr(), ret.get()._native_ptr(), &valid);
	if (!valid) {
		return false;
	}
	assign(r_ret, std::move(ret.get()));
	return true;
}

// Dictionary::set() (VariantKeyedSetGetDictionary::set()) of a key
// `p_dictionary` already holds, in the engine's memory, where all the
// engine would do is store the value: not read-only, the key found as
// dictionary_element() finds it (which leaves a typed key of another type
// to the engine), and the value of the typed value type exactly, or the
// Dictionary untyped, so that ContainerTypeValidate::validate() passes it
// through (objects aside: their class and script are checked). False,
// having done nothing, for anything else.
static bool can_overwrite(const Variant &p_dictionary, Variant::Type p_type) {
	if (dictionary_layout.typed_value < 0) {
		return false;
	}
	const uint8_t *dictionary = dictionary_private(p_dictionary);
	int32_t typed;
	std::memcpy(&typed, dictionary + dictionary_layout.typed_value, sizeof(typed));
	return pointer_in(dictionary, dictionary_layout.read_only) == nullptr &&
			(typed == Variant::NIL || (typed == p_type && p_type != Variant::OBJECT));
}

// A key a Dictionary has is written as set_keyed() writes it.
void set_named_not_member(Variant &p_base, const StringName &p_name, const Variant &p_value, bool &r_valid) {
	if (is_freed(p_value)) [[unlikely]] {
		set_named_freed(p_base, p_name, p_value, r_valid);
		return;
	}
	if (type_of(p_base) == Variant::OBJECT) { // The engine's call, with nothing after it (it stores 0 or 1).
		static_assert(sizeof(GDExtensionBool) == sizeof(bool));
		gdextension_interface::variant_set_named(p_base._native_ptr(), p_name._native_ptr(), p_value._native_ptr(), reinterpret_cast<GDExtensionBool *>(&r_valid));
		return;
	}
	const uint8_t *element;
	if (type_of(p_base) == Variant::DICTIONARY && can_overwrite(p_base, type_of(p_value)) &&
			dictionary_named_element(p_base, p_name, element) == DictionaryFind::FOUND) {
		assign(const_cast<Variant &>(dictionary_value(element)), p_value);
		r_valid = true;
		return;
	}
	p_base.set_named(p_name, p_value, r_valid);
}

static bool dictionary_overwrite(const Variant &p_dictionary, const Variant &p_key, const Variant &p_value) {
	if (!can_overwrite(p_dictionary, type_of(p_value))) {
		return false;
	}
	const uint8_t *element;
	if (dictionary_element(p_dictionary, p_key, element) != DictionaryFind::FOUND) {
		return false;
	}
	assign(const_cast<Variant &>(dictionary_value(element)), p_value);
	return true;
}

// One lookup for d[k] += amount or d[k] = d.get(k, default) + amount.
// The element is borrowed only while writing trivial values. In particular,
// releasing an Object from a previous temporary could invalidate the map.
template <typename T>
static bool add_number(const Variant &p_base, const Variant &p_key, T p_delta, Variant &r_old, Variant &r_sum) {
	constexpr Variant::Type type = std::is_same_v<T, int64_t> ? Variant::INT : Variant::FLOAT;
	if (type_of(p_base) != Variant::DICTIONARY || !is_trivial(type_of(r_old)) || !is_trivial(type_of(r_sum)) || !can_overwrite(p_base, type)) {
		return false;
	}
	const uint8_t *element;
	if (dictionary_element(p_base, p_key, element) != DictionaryFind::FOUND || type_of(dictionary_value(element)) != type) {
		return false;
	}
	Variant &value = const_cast<Variant &>(dictionary_value(element));
	const T old = to_native<T>(value);
	T sum;
	if constexpr (std::is_same_v<T, int64_t>) {
		sum = wrap_add(old, p_delta);
	} else {
		sum = old + p_delta;
	}
	write_trivial(r_old, type, old);
	write_trivial(r_sum, type, sum);
	write_trivial(value, type, sum);
	GDNC_PROVED(internal_pointer<Dictionary>(p_base)->get(p_key, Variant()).get_type() == type && (sum != sum || to_native<T>(internal_pointer<Dictionary>(p_base)->get(p_key, Variant())) == sum), "a Dictionary's number added to");
	return true;
}

bool dictionary_add(const Variant &p_base, const Variant &p_key, int64_t p_delta, Variant &r_old, Variant &r_sum) {
	return add_number(p_base, p_key, p_delta, r_old, r_sum);
}

bool dictionary_add(const Variant &p_base, const Variant &p_key, double p_delta, Variant &r_old, Variant &r_sum) {
	return add_number(p_base, p_key, p_delta, r_old, r_sum);
}

bool set_keyed(Variant &r_base, const Variant &p_index, const Variant &p_value) {
	// Variant::set() writes anything but a Dictionary or an Object at an int
	// index with its indexed setter (variant_setget.cpp), which
	// set_indexed() writes natively where it can.
	if (type_of(r_base) != Variant::DICTIONARY && type_of(r_base) != Variant::OBJECT && type_of(p_index) == Variant::INT) {
		return set_indexed(r_base, to_int(p_index), p_value);
	}
	if (type_of(r_base) == Variant::DICTIONARY && dictionary_overwrite(r_base, p_index, p_value)) {
		return true;
	}
	bool valid = false;
	if (type_of(r_base) == Variant::OBJECT && is_freed(p_value) && (type_of(p_index) == Variant::STRING || type_of(p_index) == Variant::STRING_NAME)) [[unlikely]] {
		set_named_freed(r_base, p_index, p_value, valid);
		return valid;
	}
	r_base.set(p_index, p_value, &valid);
	return valid;
}

uint32_t string_hash(const uint8_t *p_chars) {
	uint32_t hash = 5381; // djb2, as String::hash().
	if (p_chars != nullptr) {
		for (const char32_t *c = reinterpret_cast<const char32_t *>(p_chars); *c; c++) {
			hash = ((hash << 5) + hash) + uint32_t(*c);
		}
	}
	return hash;
}

DictionaryFind dictionary_string_element(const Variant &p_dictionary, const Variant &p_key, const uint8_t *&r_element) {
	return dictionary_element(p_dictionary, Variant::STRING, 0, pointer_in(reinterpret_cast<const uint8_t *>(internal_pointer<String>(p_key)), 0), r_element);
}

bool string_key_is(const Variant &p_key, const uint8_t *p_chars) {
	return same_string_data(pointer_in(reinterpret_cast<const uint8_t *>(internal_pointer<String>(p_key)), 0), p_chars);
}

DictionaryFind text_key_is_name(const Variant &p_key, const uint8_t *p_name) {
	if (name_string_offset < 0 || !string_size_native) {
		return DictionaryFind::ENGINE;
	}
	return string_key_is(p_key, pointer_in(p_name, name_string_offset)) ? DictionaryFind::FOUND : DictionaryFind::ABSENT;
}

DictionaryFind other_text_element(const Variant &p_dictionary, const StringName &p_name, const uint8_t *&r_element) {
	return dictionary_element<true>(p_dictionary, Variant::STRING_NAME, 0, name_data(p_name), r_element);
}

// What dictionary_element() finds for `p_key` in `p_dictionary` agrees with
// the engine: FOUND with the engine's value, ABSENT where the engine has no
// such key, ENGINE only where `p_engine_allowed`.
static bool dictionary_read_matches(const Dictionary &p_dictionary, const Variant &p_key, bool p_engine_allowed = false) {
	const Variant held = p_dictionary;
	const uint8_t *element = nullptr;
	switch (type_of(p_key) == Variant::STRING_NAME ? dictionary_named_element(held, *internal_pointer<StringName>(p_key), element) : dictionary_element(held, p_key, element)) {
		case DictionaryFind::FOUND:
			return p_dictionary.has(p_key) && dictionary_value(element) == p_dictionary[p_key];
		case DictionaryFind::ABSENT:
			return !p_dictionary.has(p_key);
		default:
			return p_engine_allowed;
	}
}

// Turns on native Dictionary reads (dictionary_element() in gdnc_runtime_dictionary.h)
// if StringName's hash, DictionaryPrivate's map and its typed key type are
// found, and every native read of the dictionaries built here (found and
// missing keys, a long probe, a typed key, String keys, a String and a
// StringName with the same text, iteration order) agrees with the engine's.
void check_dictionary_layout() {
	dictionary_layout = DictionaryLayout();
	constexpr int32_t P = int32_t(sizeof(void *));
	// StringName::_Data::hash, after two counts and the name.
	const StringName probes[] = { StringName("gdnc_probe_a"), StringName("gdnc_probe_b"), StringName("gdnc probe c") };
	for (int32_t offset = 8; offset <= 8 + P + 8 && dictionary_layout.name_hash < 0; offset += 4) {
		bool all = true;
		for (const StringName &name : probes) {
			uint32_t hash;
			std::memcpy(&hash, name_data(name) + offset, sizeof(hash));
			all = all && hash == uint32_t(name.hash());
		}
		dictionary_layout.name_hash = all ? offset : -1;
	}
	if (dictionary_layout.name_hash < 0) {
		return;
	}
	Dictionary untyped;
	for (int64_t i = 0; i < 40; i++) {
		untyped[i] = i * 7;
	}
	for (int i = 0; i < 10; i++) {
		untyped[StringName(vformat("gdnc_probe_%d", i))] = -i;
	}
	untyped[String("gdnc_probe_text")] = 1;
	untyped[2.5] = 2;
	// The map, after the reference count and the read-only pointer: the one
	// whose size is the Dictionary's and whose first element holds key 0.
	const uint8_t *data = dictionary_private(untyped);
	for (int32_t offset = P; offset <= 4 * P && dictionary_layout.map < 0; offset += P) {
		uint32_t capacity_index;
		uint32_t size;
		std::memcpy(&capacity_index, data + offset + 4 * P, sizeof(capacity_index));
		std::memcpy(&size, data + offset + 4 * P + 4, sizeof(size));
		const uint8_t *head = pointer_in(data + offset, 2 * P);
		if (size == uint32_t(untyped.size()) && capacity_index < HASH_TABLE_SIZE_MAX && head != nullptr) {
			const Variant &key = *reinterpret_cast<const Variant *>(head + DICTIONARY_KEY);
			dictionary_layout.map = type_of(key) == Variant::INT && to_int(key) == 0 ? offset : -1;
		}
	}
	if (dictionary_layout.map < 0) {
		return;
	}
	// The typed key type, ContainerType's first field, right after the map.
	Dictionary typed_int;
	typed_int.set_typed(Variant::INT, StringName(), Variant(), Variant::NIL, StringName(), Variant());
	Dictionary typed_name;
	typed_name.set_typed(Variant::STRING_NAME, StringName(), Variant(), Variant::NIL, StringName(), Variant());
	const int32_t typed_key = dictionary_layout.map + 4 * P + 8;
	const auto key_type_at = [typed_key](const Dictionary &p_dictionary) {
		int32_t type;
		std::memcpy(&type, dictionary_private(p_dictionary) + typed_key, sizeof(type));
		return type;
	};
	if (key_type_at(untyped) != Variant::NIL || key_type_at(typed_int) != Variant::INT || key_type_at(typed_name) != Variant::STRING_NAME) {
		dictionary_layout.map = -1;
		return;
	}
	dictionary_layout.typed_key = typed_key;
	dictionary_layout.native = true;
	bool matches = true;
	for (int64_t i = -2; i < 300; i++) {
		matches = matches && dictionary_read_matches(untyped, i);
	}
	for (int i = 0; i < 12; i++) {
		matches = matches && dictionary_read_matches(untyped, StringName(vformat("gdnc_probe_%d", i)));
	}
	// Equal to the String key, found by its text (text_key_is_name()).
	matches = matches && dictionary_read_matches(untyped, StringName("gdnc_probe_text"), true);
	// String keys: found, missing, empty, wider than Latin-1, and equal to a
	// StringName key; and typed keys looked up as the other type of text.
	if (string_size_native) {
		Dictionary texts;
		const String words[] = { String("gdnc_probe_text"), String(), String::utf8("gdnc ü probe"), String::utf8("€ ✓ 🙂") };
		for (int i = 0; i < 4; i++) {
			texts[words[i]] = i;
			untyped[words[i]] = i;
		}
		for (int i = 0; i < 30; i++) {
			texts[vformat("gdnc_probe_word_%d", i)] = i;
		}
		texts[StringName("gdnc_probe_name")] = 0;
		for (const String &word : words) {
			matches = matches && dictionary_read_matches(texts, word) && dictionary_read_matches(untyped, word);
		}
		for (int i = 0; i < 40; i++) {
			matches = matches && dictionary_read_matches(texts, String(vformat("gdnc_probe_word_%d", i)));
		}
		matches = matches && dictionary_read_matches(untyped, String("gdnc_probe_1"), true) && dictionary_read_matches(texts, String("gdnc_probe_name"), true);
		Dictionary typed_text;
		typed_text.set_typed(Variant::STRING, StringName(), Variant(), Variant::NIL, StringName(), Variant());
		typed_text[String("a")] = 1;
		matches = matches && dictionary_read_matches(typed_text, String("a")) && dictionary_read_matches(typed_text, String("b")) && dictionary_read_matches(typed_int, String("a"), true);
		typed_name[StringName("a")] = 1;
		for (const char *text : { "a", "b" }) {
			matches = matches && dictionary_read_matches(typed_text, StringName(text), true) && dictionary_read_matches(typed_name, String(text), true);
		}
	}
	// A long table, with collisions and long probes.
	Dictionary large;
	for (int64_t i = 0; i < 3000; i++) {
		large[i * 37] = i;
	}
	for (int64_t i = 0; i < 4000; i++) {
		matches = matches && dictionary_read_matches(large, i * 37) && dictionary_read_matches(large, i * 37 + 1);
	}
	for (int64_t i = 0; i < 20; i++) {
		typed_int[i] = i;
	}
	for (int64_t i = 0; i < 25; i++) {
		matches = matches && dictionary_read_matches(typed_int, i);
	}
	matches = matches && dictionary_read_matches(typed_int, StringName("gdnc_probe_a"), true);
	// Iteration from the first key, in insertion order.
	const Array keys = untyped.keys();
	Variant counter = keys[0];
	bool valid = false;
	const Variant held = untyped;
	for (int64_t i = 1; matches && i < keys.size(); i++) {
		matches = iter_next(held, counter, valid) && valid && counter == keys[i];
	}
	matches = matches && !iter_next(held, counter, valid) && valid;
	// Sizes (dictionary_size()): empty, emptied, small, typed and long.
	Dictionary emptied = untyped.duplicate();
	emptied.clear();
	for (const Dictionary &dictionary : { Dictionary(), emptied, untyped, typed_int, typed_name, large }) {
		matches = matches && dictionary_size(Variant(dictionary)) == dictionary.size();
	}
	dictionary_layout.native = matches;
}

// Turns on native Dictionary overwrites (dictionary_overwrite()) if
// DictionaryPrivate's read-only pointer (after the reference count) and
// typed value type (a ContainerTypeValidate after the key's) are found, and
// writes through set_keyed() leave the dictionaries built here as the
// engine's writes leave their copies: overwritten keys of every kind, new
// keys, a typed value of another type (converted), and an object. (Writes
// the engine refuses print an error, so none is made here; they never take
// the native path.)
void check_dictionary_writes() {
	dictionary_layout.read_only = -1;
	dictionary_layout.typed_value = -1;
	if (!dictionary_layout.native) {
		return;
	}
	constexpr int32_t P = int32_t(sizeof(void *));
	Dictionary untyped;
	Dictionary frozen;
	frozen[1] = 1;
	frozen.make_read_only();
	Dictionary typed_value;
	typed_value.set_typed(Variant::NIL, StringName(), Variant(), Variant::FLOAT, StringName(), Variant());
	Dictionary typed_both;
	typed_both.set_typed(Variant::STRING_NAME, StringName(), Variant(), Variant::VECTOR2I, StringName(), Variant());
	const auto int_at = [](const Dictionary &p_dictionary, int32_t p_offset) {
		int32_t value;
		std::memcpy(&value, dictionary_private(p_dictionary) + p_offset, sizeof(value));
		return value;
	};
	if (pointer_in(dictionary_private(untyped), P) != nullptr || pointer_in(dictionary_private(frozen), P) == nullptr) {
		return;
	}
	int32_t typed_at = -1;
	for (int32_t offset = dictionary_layout.typed_key + 4; offset <= dictionary_layout.typed_key + 16 * P && typed_at < 0; offset += 4) {
		if (int_at(untyped, offset) == Variant::NIL && int_at(typed_value, offset) == Variant::FLOAT && int_at(typed_both, offset) == Variant::VECTOR2I) {
			typed_at = offset;
		}
	}
	if (typed_at < 0) {
		return;
	}
	dictionary_layout.read_only = P;
	dictionary_layout.typed_value = typed_at;
	// Each write made through set_keyed() and through the engine on a copy.
	for (int64_t i = 0; i < 30; i++) {
		untyped[i] = i;
		untyped[vformat("gdnc_probe_%d", i)] = i;
		untyped[StringName(vformat("gdnc_probe_name_%d", i))] = i;
		typed_value[i] = double(i);
	}
	typed_both[StringName("a")] = Vector2i(1, 2);
	Dictionary reference = untyped.duplicate(true);
	Dictionary typed_reference = typed_value.duplicate(true);
	Dictionary both_reference = typed_both.duplicate(true);
	Variant targets[] = { untyped, typed_value, typed_both };
	Dictionary *references[] = { &reference, &typed_reference, &both_reference };
	const Ref<RefCounted> object = memnew(RefCounted);
	const Variant writes[][3] = {
		{ 0, int64_t(3), String("three") }, // An int key, a value of another type.
		{ 0, String("gdnc_probe_4"), Array() }, // A String key.
		{ 0, StringName("gdnc_probe_name_5"), 5.5 }, // A StringName key.
		{ 0, int64_t(100), 1 }, // A new key.
		{ 0, StringName("gdnc_probe_7"), 7 }, // A StringName equal to a String key.
		{ 0, int64_t(6), object }, // An object.
		{ 1, int64_t(2), 2.5 }, // A typed value of its type.
		{ 1, int64_t(3), int64_t(3) }, // A typed value of another type, converted.
		{ 2, StringName("a"), Vector2i(3, 4) },
		{ 2, String("a"), Vector2i(5, 6) }, // A key converted to the typed key type.
	};
	bool matches = true;
	for (const Variant *write : writes) {
		const int which = int(write[0]);
		bool engine_valid = false;
		Variant engine_target = *references[which];
		engine_target.set(write[1], write[2], &engine_valid);
		matches = matches && set_keyed(targets[which], write[1], write[2]) == engine_valid;
	}
	matches = matches && untyped.recursive_equal(reference, 2) && typed_value.recursive_equal(typed_reference, 2) && typed_both.recursive_equal(both_reference, 2);
	matches = matches && untyped.keys() == reference.keys() && typed_value[3].get_type() == Variant::FLOAT;
	if (!matches) {
		dictionary_layout.read_only = -1;
		dictionary_layout.typed_value = -1;
	}
}

} // namespace gdnc
