// Helpers several of the gdnc_runtime_*.cpp files share, and generated code
// does not call.

#pragma once

#include "gdnc_runtime.h"

namespace gdnc {

// The engine's variant_destroy() for a type counted natively (gdnc_runtime_assign.cpp).
void destroy_variant_native(GDExtensionVariantPtr p_self);

// Parts of check_variant_layout() (gdnc_runtime_dictionary.cpp).
void check_dictionary_layout();
void check_dictionary_writes();

// Drops what is kept about the classes of extensions, for a property access's
// first run (gdnc_runtime_calls.cpp).
void forget_extension_accessors();

// The DictionaryPrivate of the Dictionary `p_dictionary` holds.
inline const uint8_t *dictionary_private(const godot::Variant &p_dictionary) {
	return pointer_in(reinterpret_cast<const uint8_t *>(internal_pointer<godot::Dictionary>(p_dictionary)), 0);
}

// add_shared_reference(), inline: an element or a character read counts with it.
inline bool add_shared_count(const godot::Variant &p_value, godot::Variant::Type p_type, uint32_t p_minimum, int32_t p_delta) {
	uint8_t *data = held_pointer(p_value);
	if (p_type == godot::Variant::STRING) {
		return string_refcount_offset != 0 && (data == nullptr || add_if_at_least(*reinterpret_cast<std::atomic<uint64_t> *>(data + string_refcount_offset), uint64_t(p_minimum), p_delta));
	}
	const int32_t offset = p_type == godot::Variant::STRING_NAME || p_type == godot::Variant::NODE_PATH ? (name_refcount_native ? 0 : -1) : packed_refcount_offset;
	return offset >= 0 && (data == nullptr || add_if_at_least(*reinterpret_cast<std::atomic<uint32_t> *>(data + offset), p_minimum, p_delta));
}

} // namespace gdnc
