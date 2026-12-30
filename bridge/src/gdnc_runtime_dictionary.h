// Part of gdnc_runtime.h: Dictionaries read in the engine's memory, and properties by name.

#pragma once

#include "gdnc_runtime_values.h"

namespace gdnc {

inline int64_t to_int(const godot::Variant &p_value);

// Dictionary reads with int, StringName and String keys, in the engine's
// memory as the engine makes them: a Dictionary points to a DictionaryPrivate whose
// HashMap (core/templates/hash_map.h) holds elements {next, prev, key,
// value} in a robin-hood table of hashes; Dictionary::getptr() validates
// the key against the typed key type, then HashMap::_lookup_idx() hashes it
// (Variant::hash(): hash_one_uint64() of an int, a StringName's stored
// hash, String::hash() of a String) and probes, comparing keys with StringLikeVariantComparator.
// check_dictionary_layout() finds the offsets at initialisation and checks
// native lookups against the engine's; any difference leaves `native`
// false and every read to the engine. Writes go to the engine, except an
// existing key's new value where Dictionary::set() would only store it
// (set_keyed(), dictionary_overwrite() in gdnc_runtime_dictionary.cpp): `read_only` and
// `typed_value`, -1 unless check_dictionary_writes() found them and its
// native writes matched the engine's.
struct DictionaryLayout {
	bool native = false;
	int32_t map = -1; // DictionaryPrivate::variant_map.
	int32_t typed_key = -1; // DictionaryPrivate::typed_key.variant_type.
	int32_t name_hash = -1; // StringName::_Data::hash.
	int32_t read_only = -1; // DictionaryPrivate::read_only.
	int32_t typed_value = -1; // DictionaryPrivate::typed_value.variant_type.
};
extern DictionaryLayout dictionary_layout;

// Where an element of the HashMap keeps its key and value, after its
// `next` and `prev` pointers.
constexpr int32_t DICTIONARY_KEY = 2 * int32_t(sizeof(void *));
constexpr int32_t DICTIONARY_VALUE = DICTIONARY_KEY + int32_t(sizeof(godot::Variant));

inline const uint8_t *pointer_in(const uint8_t *p_base, int32_t p_offset) {
	const uint8_t *value;
	std::memcpy(&value, p_base + p_offset, sizeof(value));
	return value;
}

[[gnu::visibility("hidden")]] extern bool string_size_native; // See gdnc_runtime_arrays.h.
// String keys' parts of dictionary_element(), out of line (gdnc_runtime_dictionary.cpp):
// inline, they made the int paths sharing it slower (get_indexed()).
// String::hash() (core/string/ustring.cpp) of the String whose characters
// (CowData::_ptr) are `p_chars`, null for an empty String; and whether the
// String key `p_key` has those characters.
uint32_t string_hash(const uint8_t *p_chars);
bool string_key_is(const godot::Variant &p_key, const uint8_t *p_chars);

// What a native lookup found.
enum class DictionaryFind {
	ABSENT, // The engine would not find the key either.
	FOUND,
	ENGINE, // Only the engine can tell: not natively readable, or a key of another type that may compare equal.
};
// Whether the String key `p_key` has the text of the StringName whose data is
// `p_name` (StringLikeVariantComparator): `{"a": 1}.a`. Out of line, as string_hash().
DictionaryFind text_key_is_name(const godot::Variant &p_key, const uint8_t *p_name);

// HashMap::_probe_length_cmp().
constexpr bool probe_length_less(uint32_t p_a, uint32_t p_b, uint32_t p_idx) {
	if (p_idx < p_b) {
		return p_idx >= p_a || p_b < p_a;
	}
	return p_b < p_a && p_idx >= p_a;
}

// Dictionary::getptr() of a key of type `p_key_type` (an int, a StringName
// or a String) on the Dictionary `p_dictionary` holds: the element holding
// it in `r_element`. ENGINE for anything else: other key types, a typed
// Dictionary whose key type is another (validate() converts or rejects), a
// key of the other string type with the same hash (equal to it if its text
// is), an empty StringName, or the layout not found.
// The key is `p_int` for an int, or the data of a StringName or String,
// `p_name` (a String's characters; null for an empty String). With
// `TEXT_KEYS`, a StringName finds a String key by its text, in a Dictionary
// typed with String keys too (validate() keeps the text, and so the hash).
// That is for other_text_element() alone: here it made the lookups of other
// keys slower (grit_count_keys +5 %).
template <bool TEXT_KEYS = false>
inline DictionaryFind dictionary_element(const godot::Variant &p_dictionary, godot::Variant::Type p_key_type, int64_t p_int, const uint8_t *p_name, const uint8_t *&r_element) {
	if (!dictionary_layout.native) {
		return DictionaryFind::ENGINE;
	}
	const uint8_t *dictionary = pointer_in(reinterpret_cast<const uint8_t *>(internal_pointer<godot::Dictionary>(p_dictionary)), 0);
	int32_t typed_key;
	std::memcpy(&typed_key, dictionary + dictionary_layout.typed_key, sizeof(typed_key));
	if (typed_key != godot::Variant::NIL && typed_key != p_key_type && !(TEXT_KEYS && typed_key == godot::Variant::STRING)) {
		return DictionaryFind::ENGINE;
	}
	uint32_t hash;
	if (p_key_type == godot::Variant::INT) {
		hash = godot::hash_one_uint64(uint64_t(p_int));
	} else if (p_key_type == godot::Variant::STRING) {
		if (!string_size_native) {
			return DictionaryFind::ENGINE;
		}
		hash = string_hash(p_name);
	} else {
		if (p_name == nullptr) {
			return DictionaryFind::ENGINE;
		}
		std::memcpy(&hash, p_name + dictionary_layout.name_hash, sizeof(hash));
	}
	if (hash == 0) {
		hash = 1; // HashMap::_hash(): EMPTY_HASH is reserved.
	}
	const uint8_t *map = dictionary + dictionary_layout.map;
	const uint8_t *const *elements = reinterpret_cast<const uint8_t *const *>(pointer_in(map, 0));
	const uint32_t *hashes = reinterpret_cast<const uint32_t *>(pointer_in(map, sizeof(void *)));
	uint32_t capacity_index;
	uint32_t size;
	std::memcpy(&capacity_index, map + 4 * sizeof(void *), sizeof(capacity_index));
	std::memcpy(&size, map + 4 * sizeof(void *) + sizeof(uint32_t), sizeof(size));
	if (elements == nullptr || size == 0) {
		return DictionaryFind::ABSENT;
	}
	if (capacity_index >= godot::HASH_TABLE_SIZE_MAX) {
		return DictionaryFind::ENGINE;
	}
	// HashMap::_lookup_idx_unchecked(); fastmod() is the remainder.
	const uint32_t capacity = godot::hash_table_size_primes[capacity_index];
	const uint32_t start = hash % capacity;
	uint32_t index = start;
	bool first = true;
	while (true) {
		if (!first) {
			index = index + 1 == capacity ? 0 : index + 1;
		}
		if (hashes[index] == 0) {
			return DictionaryFind::ABSENT;
		}
		if (hashes[index] != hash) {
			if (!first && probe_length_less(hashes[index] % capacity, start, index)) {
				return DictionaryFind::ABSENT;
			}
		} else {
			const uint8_t *element = elements[index];
			const godot::Variant &key = *reinterpret_cast<const godot::Variant *>(element + DICTIONARY_KEY);
			const godot::Variant::Type type = type_of(key);
			if (type == p_key_type) {
				// Variant::hash_compare(): equal ints, the same StringName
				// data, or Strings of the same text.
				bool same;
				if (p_key_type == godot::Variant::INT) {
					same = to_int(key) == p_int;
				} else if (p_key_type == godot::Variant::STRING_NAME) {
					same = pointer_in(reinterpret_cast<const uint8_t *>(internal_pointer<godot::StringName>(key)), 0) == p_name;
				} else {
					same = string_key_is(key, p_name);
				}
				if (same) {
					r_element = element;
					return DictionaryFind::FOUND;
				}
			} else if ((p_key_type == godot::Variant::STRING_NAME && type == godot::Variant::STRING) || (p_key_type == godot::Variant::STRING && type == godot::Variant::STRING_NAME)) {
				// StringLikeVariantComparator: equal if the text is.
				const DictionaryFind find = TEXT_KEYS ? text_key_is_name(key, p_name) : DictionaryFind::ENGINE;
				if (find != DictionaryFind::ABSENT) {
					r_element = element;
					return find;
				}
			}
		}
		first = false;
	}
}
inline const uint8_t *name_data(const godot::StringName &p_name) {
	return pointer_in(reinterpret_cast<const uint8_t *>(p_name._native_ptr()), 0);
}
// dictionary_element() for a String key, out of line for the same reason
// as string_hash(): a third inline copy at every lookup slowed the others.
DictionaryFind dictionary_string_element(const godot::Variant &p_dictionary, const godot::Variant &p_key, const uint8_t *&r_element);
// The size of the Dictionary `p_dictionary` holds: its HashMap's count of
// elements, as Dictionary::size() returns it.
inline int64_t dictionary_size(const godot::Variant &p_dictionary) {
	if (!dictionary_layout.native) {
		return internal_pointer<godot::Dictionary>(p_dictionary)->size();
	}
	const uint8_t *dictionary = pointer_in(reinterpret_cast<const uint8_t *>(internal_pointer<godot::Dictionary>(p_dictionary)), 0);
	uint32_t size;
	std::memcpy(&size, dictionary + dictionary_layout.map + 4 * sizeof(void *) + sizeof(uint32_t), sizeof(size));
	return size;
}

// Forced inline: clang's own choice sat at its limit (cost 320 of 325), and
// the next build flag or edit to tip it made get_keyed() and iter_next() 20-30 % slower.
[[gnu::always_inline]] inline DictionaryFind dictionary_element(const godot::Variant &p_dictionary, const godot::Variant &p_key, const uint8_t *&r_element) {
	switch (type_of(p_key)) {
		case godot::Variant::INT:
			[[clang::always_inline]] return dictionary_element(p_dictionary, godot::Variant::INT, to_int(p_key), nullptr, r_element);
		case godot::Variant::STRING_NAME:
			[[clang::always_inline]] return dictionary_element(p_dictionary, godot::Variant::STRING_NAME, 0, name_data(*internal_pointer<godot::StringName>(p_key)), r_element);
		case godot::Variant::STRING:
			return dictionary_string_element(p_dictionary, p_key, r_element);
		default:
			return DictionaryFind::ENGINE;
	}
}
inline const godot::Variant &dictionary_value(const uint8_t *p_element) {
	return *reinterpret_cast<const godot::Variant *>(p_element + DICTIONARY_VALUE);
}

inline void assign(godot::Variant &r_target, const godot::Variant &p_value);

// dictionary_element<true>() for the StringName `p_name`, out of line: for a
// name dictionary_element() leaves to the engine (`d.a` with a String key).
DictionaryFind other_text_element(const godot::Variant &p_dictionary, const godot::StringName &p_name, const uint8_t *&r_element);
// `d.name`, in a Dictionary with a StringName key or a String one.
inline DictionaryFind dictionary_named_element(const godot::Variant &p_dictionary, const godot::StringName &p_name, const uint8_t *&r_element) {
	const DictionaryFind find = dictionary_element(p_dictionary, godot::Variant::STRING_NAME, 0, name_data(p_name), r_element);
	return find == DictionaryFind::ENGINE ? other_text_element(p_dictionary, p_name, r_element) : find;
}

// Variant::get_named() (see get_named_engine()), reading a compiled
// script's variable, or a Dictionary's value (dictionary_named_element()),
// directly. The emitter uses get_named_not_member() for a name no compiled
// script has a variable of: that variable lookup could only miss.
inline bool get_named_not_member(const godot::Variant &p_base, const godot::StringName &p_name, godot::Variant &r_value) {
	if (type_of(p_base) == godot::Variant::DICTIONARY) {
		const uint8_t *element;
		switch (dictionary_named_element(p_base, p_name, element)) {
			case DictionaryFind::FOUND:
				assign(r_value, dictionary_value(element));
				return true;
			case DictionaryFind::ABSENT:
				return false;
			case DictionaryFind::ENGINE:
				break;
		}
	}
	return get_named_engine(p_base, p_name, r_value);
}
inline bool get_named(const godot::Variant &p_base, const godot::StringName &p_name, godot::Variant &r_value) {
	if (InstanceHead *head = compiled_head(p_base)) {
		return get_member_named(head, p_name, r_value) || get_named_engine(p_base, p_name, r_value);
	}
	return get_named_not_member(p_base, p_name, r_value);
}

// set_named() of a name no compiled script has a variable of. Out of line, so
// that set_named() stays small enough to be inlined.
void set_named_not_member(godot::Variant &p_base, const godot::StringName &p_name, const godot::Variant &p_value, bool &r_valid);
// Variant::set_named(), writing a compiled script's variable directly.
inline void set_named(godot::Variant &p_base, const godot::StringName &p_name, const godot::Variant &p_value, bool &r_valid) {
	if (InstanceHead *head = compiled_head(p_base)) {
		if (set_member_named(head, p_name, p_value)) {
			r_valid = true;
			return;
		}
	}
	set_named_not_member(p_base, p_name, p_value, r_valid);
}

} // namespace gdnc
