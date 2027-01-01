// Part of gdnc_runtime.h: Variants read and made in place, and the compiled script instance an
// object has.

#pragma once

#include "gdnc_runtime_types.h"

namespace gdnc {

// Where the engine keeps the value of each type a Variant holds on the
// heap, so compiled code reaches it without godot-cpp's getter (an engine
// call per use): in the Variant itself, at its data (8 bytes in), for
// String, StringName, NodePath, RID, Callable, Signal, Dictionary and
// Array; for a packed array, `packed_array_offset` bytes into the
// Variant::PackedArrayRef the Variant points to (after its vtable pointer
// and count). check_internal_layout() compares both with the engine's
// getters at initialisation; false or -1 leaves them to the getters.
// The runtime's globals are declared hidden, so that inline code reads
// them directly: otherwise each read goes through the GOT, a dependent
// load more, which zig's linker leaves in (tests/hotpaths/hotpaths.s).
[[gnu::visibility("hidden")]] extern bool internal_inline_native;
[[gnu::visibility("hidden")]] extern int32_t packed_array_offset;
// A Transform2D, AABB, Basis, Transform3D or Projection is held through a
// pointer at the same place (check_internal_layout() compares it with the
// engine's getters too; false leaves them to the getters).
[[gnu::visibility("hidden")]] extern bool internal_heap_native;

constexpr bool is_packed_array(godot::Variant::Type p_type) {
	return p_type >= godot::Variant::PACKED_BYTE_ARRAY && p_type <= godot::Variant::PACKED_VECTOR4_ARRAY;
}

constexpr bool is_held_inline(godot::Variant::Type p_type) {
	switch (p_type) {
		case godot::Variant::STRING:
		case godot::Variant::STRING_NAME:
		case godot::Variant::NODE_PATH:
		case godot::Variant::RID:
		case godot::Variant::CALLABLE:
		case godot::Variant::SIGNAL:
		case godot::Variant::DICTIONARY:
		case godot::Variant::ARRAY:
			return true;
		default:
			return false;
	}
}

constexpr bool is_held_on_heap(godot::Variant::Type p_type) {
	switch (p_type) {
		case godot::Variant::TRANSFORM2D:
		case godot::Variant::AABB:
		case godot::Variant::BASIS:
		case godot::Variant::TRANSFORM3D:
		case godot::Variant::PROJECTION:
			return true;
		default:
			return false;
	}
}

// GDNC_PROVED(`p_holds`, `p_what`): what the compiler proved, or a caller
// tested, before leaving out a check. A wrong proof reads or writes memory
// that is not the value's, which need not show. A library built with
// `verify=1` (bridge/SConstruct: fuzz.py, conformance.py --verify) makes the
// check here and stops the game; any other compiles nothing.
#ifdef GDNC_VERIFY
[[noreturn, gnu::cold]] void proof_failed(const char *p_what);
#define GDNC_PROVED(p_holds, p_what) \
	do { \
		if (!(p_holds)) [[unlikely]] { \
			gdnc::proof_failed(p_what); \
		} \
	} while (false)
#else
#define GDNC_PROVED(p_holds, p_what)
#endif

inline godot::Variant::Type type_of(const godot::Variant &p_value);

// The value of type T inside `p_variant`, which holds a T.
template <typename T>
inline T *internal_pointer(const godot::Variant &p_variant) {
	constexpr godot::Variant::Type type = godot::internal::VariantInternalType<T>::type;
	GDNC_PROVED(type_of(p_variant) == type, "a value's type");
	uint8_t *data = reinterpret_cast<uint8_t *>(p_variant._native_ptr()) + 8;
	if constexpr (is_packed_array(type)) {
		if (packed_array_offset >= 0) [[likely]] {
			uint8_t *ref;
			std::memcpy(&ref, data, sizeof(ref));
			return reinterpret_cast<T *>(ref + packed_array_offset);
		}
	} else if constexpr (is_held_inline(type)) {
		if (internal_inline_native) [[likely]] {
			return reinterpret_cast<T *>(data);
		}
	} else if constexpr (is_held_on_heap(type)) {
		if (internal_heap_native) [[likely]] {
			T *held;
			std::memcpy(&held, data, sizeof(held));
			return held;
		}
	}
	return godot::VariantInternal::get_internal_value<T>(const_cast<godot::Variant *>(&p_variant));
}

// How the interpreter names things in runtime errors (gdscript_vm.cpp):
// a script (GDScript::debug_get_script_name()), and a value's type
// (_get_var_type(): "RefCounted (Player)", "Array[int]", "previously freed").
godot::String script_debug_name(const godot::Object *p_script);
godot::String debug_type_name(const godot::Variant &p_value);
// The interpreter's message for a failed call (_get_call_error()): `p_where`
// is e.g. "function 'f' in base 'Node'"; `p_args` are the call's arguments.
[[gnu::cold]] godot::String call_error_text(const godot::String &p_where, const godot::Variant **p_args, int p_argc, const godot::Variant &p_ret, const GDExtensionCallError &p_error);
// The engine's text for a failed call (Variant::get_call_error_text()):
// `'<class>(<script file>)::<method>': <what failed>`, with the engine
// object `p_base` and the path of its script, `p_script_path` (a
// resource file's name is shown).
[[gnu::cold]] godot::String engine_call_error_text(GDExtensionObjectPtr p_base, const godot::String &p_script_path, const godot::StringName &p_method, const godot::Variant *const *p_args, int p_argc, const GDExtensionCallError &p_error);
// The message for a failed call of `p_method` on `p_base` (OPCODE_CALL),
// with its cases for call(), free() and Callables.
[[gnu::cold]] godot::String call_failure(GDExtensionCallError p_error, const godot::StringName &p_method, const godot::Variant &p_base, const godot::Variant **p_args, int p_argc, const godot::Variant &p_ret);

// Variant::get_named() into `r_value`, which must be nil and not
// constructed by the engine (a LocalVariant's): the engine constructs the
// value over it without destroying it. Returns whether the base had it.
// get_named() (gdnc_runtime_dictionary.h) takes a compiled script's variables directly first.
inline bool get_named_engine(const godot::Variant &p_base, const godot::StringName &p_name, godot::Variant &r_value) {
	GDExtensionBool valid = false;
	godot::gdextension_interface::variant_get_named(p_base._native_ptr(), p_name._native_ptr(), r_value._native_ptr(), &valid);
	return valid;
}

// The interpreter's messages for a failed get_named()/set_named() of
// property `p_name` on `p_base` (OPCODE_GET_NAMED, OPCODE_SET_NAMED).
[[gnu::cold]] godot::String get_named_error(const godot::Variant &p_base, const godot::String &p_name);
[[gnu::cold]] godot::String set_named_error(const godot::Variant &p_base, const godot::String &p_name, const godot::Variant &p_value);

// A value as a Variant for reading: a Variant is passed through by
// reference (no copy, so no reference-count traffic for arrays,
// dictionaries and objects); anything else is converted.
inline const godot::Variant &as_variant(const godot::Variant &p_value) {
	return p_value;
}
// A temporary (`self`, a nil constant) is moved out, so that a reference
// bound to the result (`const Variant &value = as_variant(...)`) keeps it
// alive; godot-cpp's move only swaps bytes.
inline godot::Variant as_variant(godot::Variant &&p_value) {
	return std::move(p_value);
}
template <typename T>
inline const godot::Variant &as_variant(const Constant<T> &p_value) {
	return p_value.variant;
}
// A constant as the argument of a compiled function that never writes that
// parameter (ScriptEmitter::lends_argument()), which takes a Variant &.
template <typename T>
inline godot::Variant &lent_constant(const Constant<T> &p_value) {
	return const_cast<godot::Variant &>(p_value.variant);
}

// A Variant holding a value of a type the Variant stores inline (int,
// float, bool, Vector2, Color...: is_trivial() below), built in place (see
// type_of()) instead of through godot-cpp's constructor, an engine call.
template <typename T>
inline godot::Variant scalar_variant(godot::Variant::Type p_type, T p_value) {
	alignas(godot::Variant) uint8_t raw[sizeof(godot::Variant)] = {};
	const int32_t type = p_type;
	std::memcpy(raw, &type, sizeof(type));
	std::memcpy(raw + 8, &p_value, sizeof(T));
	// The move constructor only swaps bytes: `raw` holds a trivial value, so
	// what it receives in exchange needs no destruction.
	return godot::Variant(std::move(*reinterpret_cast<godot::Variant *>(raw)));
}
inline godot::Variant as_variant(int64_t p_value) {
	return scalar_variant(godot::Variant::INT, p_value);
}
inline godot::Variant as_variant(double p_value) {
	return scalar_variant(godot::Variant::FLOAT, p_value);
}
inline godot::Variant as_variant(bool p_value) {
	return scalar_variant(godot::Variant::BOOL, p_value);
}

// The Variant type of the godot-cpp value types a Variant stores inline,
// with the engine's layout (the same fields, in the same order), or NIL.
template <typename T>
inline constexpr godot::Variant::Type inline_value_type = godot::Variant::NIL;
template <>
inline constexpr godot::Variant::Type inline_value_type<godot::Vector2> = godot::Variant::VECTOR2;
template <>
inline constexpr godot::Variant::Type inline_value_type<godot::Vector2i> = godot::Variant::VECTOR2I;
template <>
inline constexpr godot::Variant::Type inline_value_type<godot::Rect2> = godot::Variant::RECT2;
template <>
inline constexpr godot::Variant::Type inline_value_type<godot::Rect2i> = godot::Variant::RECT2I;
template <>
inline constexpr godot::Variant::Type inline_value_type<godot::Vector3> = godot::Variant::VECTOR3;
template <>
inline constexpr godot::Variant::Type inline_value_type<godot::Vector3i> = godot::Variant::VECTOR3I;
template <>
inline constexpr godot::Variant::Type inline_value_type<godot::Vector4> = godot::Variant::VECTOR4;
template <>
inline constexpr godot::Variant::Type inline_value_type<godot::Vector4i> = godot::Variant::VECTOR4I;
template <>
inline constexpr godot::Variant::Type inline_value_type<godot::Plane> = godot::Variant::PLANE;
template <>
inline constexpr godot::Variant::Type inline_value_type<godot::Quaternion> = godot::Variant::QUATERNION;
template <>
inline constexpr godot::Variant::Type inline_value_type<godot::Color> = godot::Variant::COLOR;

// Anything else as a Variant: in place for the value types above, through
// godot-cpp's constructor otherwise.
template <typename T>
inline godot::Variant as_variant(const T &p_value) {
	if constexpr (inline_value_type<T> != godot::Variant::NIL) {
		static_assert(sizeof(T) <= sizeof(godot::Variant) - 8);
		return scalar_variant(inline_value_type<T>, p_value);
	} else {
		return godot::Variant(p_value);
	}
}

// In-place access to untyped (Variant) values. godot-cpp constructs, copies
// and destroys every Variant through a GDExtension interface call, even an
// int; the engine does it inline, and skips all work for types without heap
// storage (Variant::needs_deinit). These helpers do the same for those
// types, relying on the engine's layout (core/variant/variant.h: the type
// first, the value at offset 8), which check_variant_layout() verifies at
// initialisation; anything else goes through godot-cpp as before.
inline godot::Variant::Type type_of(const godot::Variant &p_value) {
	int32_t type;
	std::memcpy(&type, p_value._native_ptr(), sizeof(type));
	return godot::Variant::Type(type);
}

inline void hand_out_state(godot::Variant &r_value) {
	if (unlikely(type_of(r_value) == godot::Variant::OBJECT)) {
		hand_out_object(r_value);
	}
}

// The types for which Variant::needs_deinit is false: nil, bool, int, float,
// Vector2/2i/3/3i/4/4i, Rect2/2i, Plane, Quaternion, Color and RID.
inline bool is_trivial(godot::Variant::Type p_type) {
	using V = godot::Variant;
	constexpr uint64_t TRIVIAL = 1ull << V::NIL | 1ull << V::BOOL | 1ull << V::INT | 1ull << V::FLOAT | 1ull << V::VECTOR2 | 1ull << V::VECTOR2I | 1ull << V::RECT2 | 1ull << V::RECT2I | 1ull << V::VECTOR3 | 1ull << V::VECTOR3I | 1ull << V::VECTOR4 | 1ull << V::VECTOR4I | 1ull << V::PLANE | 1ull << V::QUATERNION | 1ull << V::COLOR | 1ull << V::RID;
	return (TRIVIAL >> p_type) & 1;
}

// Writes a trivial value over a Variant that holds a trivial value.
template <typename T>
inline void write_trivial(godot::Variant &r_target, godot::Variant::Type p_type, const T &p_value) {
	const int32_t type = p_type;
	std::memcpy(r_target._native_ptr(), &type, sizeof(type));
	std::memcpy(reinterpret_cast<uint8_t *>(r_target._native_ptr()) + 8, &p_value, sizeof(T));
}

// The engine object `p_value` holds, or null if it holds none or a freed
// one: Variant::get_validated_object() without godot-cpp's wrapper lookup.
// The object's ID is the first field of the value (Variant::ObjData).
inline GDExtensionObjectPtr validated_object(const godot::Variant &p_value) {
	if (type_of(p_value) != godot::Variant::OBJECT) {
		return nullptr;
	}
	uint64_t id;
	std::memcpy(&id, reinterpret_cast<const uint8_t *>(p_value._native_ptr()) + 8, sizeof(id));
	return godot::gdextension_interface::object_get_instance_from_id(id);
}

inline bool is_instance_valid(const godot::Variant &p_value) {
	return validated_object(p_value) != nullptr;
}

// Whether `p_value` holds a reference-counted object (the top bit of the
// object's ID in Variant::ObjData, ObjectID::is_ref_counted()).
inline bool is_ref_counted(const godot::Variant &p_value) {
	uint64_t id;
	std::memcpy(&id, reinterpret_cast<const uint8_t *>(p_value._native_ptr()) + 8, sizeof(id));
	return type_of(p_value) == godot::Variant::OBJECT && (id >> 63) != 0;
}

// validated_object(), without the engine call for a reference-counted object:
// a Variant holding one holds a reference, so it cannot have been freed, and
// its pointer, after the ID in Variant::ObjData, is the object (the ID's top
// bit marks reference-counted objects, ObjectID::is_ref_counted()).
inline GDExtensionObjectPtr held_object(const godot::Variant &p_value) {
	if (type_of(p_value) != godot::Variant::OBJECT) {
		return nullptr;
	}
	uint64_t id;
	std::memcpy(&id, reinterpret_cast<const uint8_t *>(p_value._native_ptr()) + 8, sizeof(id));
	if (id >> 63) {
		GDExtensionObjectPtr object;
		std::memcpy(&object, reinterpret_cast<const uint8_t *>(p_value._native_ptr()) + 16, sizeof(object));
		return object;
	}
	return godot::gdextension_interface::object_get_instance_from_id(id);
}

// The receiver of an engine method call: validated in debug builds; read
// straight from the Variant in release builds, as the interpreter does
// (OPCODE_CALL_METHOD_BIND and OPCODE_CALL_METHOD_BIND_VALIDATED_RETURN in
// gdscript_vm.cpp), so calling a method on a freed object is undefined
// behaviour there in both. Null for null, which is reported.
// Once `wrong_class_kept`, checked_receiver() instead.
inline GDExtensionObjectPtr call_receiver(const godot::Variant &p_base) {
#ifdef DEBUG_ENABLED
	return held_object(p_base);
#else
	if (type_of(p_base) != godot::Variant::OBJECT) {
		return nullptr;
	}
	GDExtensionObjectPtr object; // Variant::ObjData: the ObjectID, then the Object pointer.
	std::memcpy(&object, reinterpret_cast<const uint8_t *>(p_base._native_ptr()) + 16, sizeof(object));
	return object;
#endif
}

// Keep resolution and all failure handling on the ordinary pointer
// path. On a hit generated code can pass native arguments directly.
inline bool ptrcall_cached(MethodBindCache &p_cache, GDExtensionObjectPtr p_object, const void **p_args, void *r_ret) {
	const GDExtensionMethodBindPtr bind = p_cache.method_bind();
	if (p_object && bind) [[likely]] {
		godot::gdextension_interface::object_method_bind_ptrcall(bind, p_object, p_args, r_ret);
		return true;
	}
	return ptrcall_method_bind(p_cache, p_object, p_args, r_ret);
}

// Self properties already have a raw owner. Other receivers must pass
// the normal lifetime check before taking the same cached path.
inline bool ptrcall_method_bind(MethodBindCache &p_cache, const godot::Variant &p_base, const void **p_args, void *r_ret) {
#ifndef DEBUG_ENABLED
	if (wrong_class_kept.load(std::memory_order_relaxed)) [[unlikely]] {
		return ptrcall_checked(p_cache, p_base, p_args, r_ret); // A tail call, so the usual path saves no registers for it.
	}
#endif
	return ptrcall_cached(p_cache, call_receiver(p_base), p_args, r_ret);
}

// Native lookup of an object's compiled script instance. The engine's
// object_get_script_instance() reads Object::script_instance, asks it for
// its language (a virtual call) and returns its data; compiled code needs
// that at every member access and call through a script-typed value. This
// reads the same fields: Object::script_instance, recognised as GDNC's by
// the info table it was created with (ScriptInstanceExtension::native_info,
// which is exact), then its data (::instance), which starts with the member
// storage compiled functions get as `self`. find_lookup_layout() in
// gdnc_instance.cpp finds the offsets on the first instance created and
// checks them against the engine's answers; until then, or for good if
// anything disagrees, `script_instance_offset` is -1 and lookups go to the
// engine (instance_storage() in gdnc_instance.h).
struct InstanceHead {
	void *self = nullptr; // Member storage from ClassInfo::create.
};
struct InstanceLookup {
	std::atomic<int32_t> script_instance_offset{ -1 }; // Object::script_instance; set after all but callbacks_native.
	int32_t native_info_offset = -1; // ScriptInstanceExtension::native_info.
	int32_t instance_data_offset = -1; // ScriptInstanceExtension::instance.
	const void *info = nullptr; // GDNC's GDExtensionScriptInstanceInfo3 (instance_info).
	int32_t extension_offset = -1; // Object::_extension; set before script_instance_offset.
	int32_t bindings_offset = -1; // Object::_instance_bindings.
	// Set last, once the lookup and both offsets above are known (no_refcount_callbacks()).
	std::atomic<bool> callbacks_native{ false };
};
extern InstanceLookup instance_lookup;

// Whether `p_object` is of an engine class, not an extension's, whose own
// _get/_set Object::get()/set() ask before the engine class's getters and
// setters. Read from the object: a game can load an extension at any time.
// False where the field is not known. Call only once script_instance_offset is
// known: extension_offset is set before it.
inline bool engine_made(GDExtensionObjectPtr p_object) {
	if (instance_lookup.extension_offset < 0) {
		return false;
	}
	const void *extension;
	std::memcpy(&extension, static_cast<const uint8_t *>(p_object) + instance_lookup.extension_offset, sizeof(extension));
	return extension == nullptr;
}

// Only the accessor is cached. Check the current receiver on every access
// because scripts can be attached or replaced between calls.
inline bool direct_property(PropertyCache &p_cache, GDExtensionObjectPtr p_base, bool p_set) {
	if (p_base && p_cache.direct.load(std::memory_order_acquire) == 1) {
		const int32_t offset = instance_lookup.script_instance_offset.load(std::memory_order_acquire);
		if (offset >= 0) {
			const void *script;
			std::memcpy(&script, static_cast<const uint8_t *>(p_base) + offset, sizeof(script));
			if (script == nullptr && engine_made(p_base) && is_of_class(p_cache.accessor.receiver, p_cache.accessor.class_name, p_base)) {
				return true;
			}
		}
	}
	return resolve_property_access(p_cache, p_base, p_set);
}

inline bool get_native_property(PropertyCache &p_cache, GDExtensionObjectPtr p_base, void *r_value) {
	if (!direct_property(p_cache, p_base, false)) {
		return false;
	}
	godot::gdextension_interface::object_method_bind_ptrcall(p_cache.accessor.method_bind(), p_base, nullptr, r_value);
	return true;
}

inline bool get_indexed_property(PropertyCache &p_cache, GDExtensionObjectPtr p_base, int64_t p_index, void *r_value) {
	if (!direct_property(p_cache, p_base, false)) {
		return false;
	}
	const void *args[] = { &p_index };
	godot::gdextension_interface::object_method_bind_ptrcall(p_cache.accessor.method_bind(), p_base, args, r_value);
	return true;
}

inline bool set_native_property(PropertyCache &p_cache, GDExtensionObjectPtr p_base, const void *p_value) {
	if (!direct_property(p_cache, p_base, true)) {
		return false;
	}
	const void *args[] = { p_value };
	godot::gdextension_interface::object_method_bind_ptrcall(p_cache.accessor.method_bind(), p_base, args, nullptr);
	return true;
}

inline bool set_indexed_property(PropertyCache &p_cache, GDExtensionObjectPtr p_base, int64_t p_index, const void *p_value) {
	if (!direct_property(p_cache, p_base, true)) {
		return false;
	}
	const void *args[] = { &p_index, p_value };
	godot::gdextension_interface::object_method_bind_ptrcall(p_cache.accessor.method_bind(), p_base, args, nullptr);
	return true;
}

// The same for the object of the running function, whose class and script the
// caller knows (is_running_self()), with no _get or _set: `p_owner` is null
// where it is no longer that.
inline bool own_property(PropertyCache &p_cache, GDExtensionObjectPtr p_owner, bool p_set) {
	return p_owner != nullptr && ((p_cache.direct.load(std::memory_order_acquire) == 1 && engine_made(p_owner)) || resolve_property_access(p_cache, p_owner, p_set));
}
inline bool get_own_native_property(PropertyCache &p_cache, GDExtensionObjectPtr p_owner, void *r_value) {
	if (!own_property(p_cache, p_owner, false)) {
		return false;
	}
	godot::gdextension_interface::object_method_bind_ptrcall(p_cache.accessor.method_bind(), p_owner, nullptr, r_value);
	return true;
}
inline bool get_own_indexed_property(PropertyCache &p_cache, GDExtensionObjectPtr p_owner, int64_t p_index, void *r_value) {
	if (!own_property(p_cache, p_owner, false)) {
		return false;
	}
	const void *args[] = { &p_index };
	godot::gdextension_interface::object_method_bind_ptrcall(p_cache.accessor.method_bind(), p_owner, args, r_value);
	return true;
}
inline bool set_own_native_property(PropertyCache &p_cache, GDExtensionObjectPtr p_owner, const void *p_value) {
	if (!own_property(p_cache, p_owner, true)) {
		return false;
	}
	const void *args[] = { p_value };
	godot::gdextension_interface::object_method_bind_ptrcall(p_cache.accessor.method_bind(), p_owner, args, nullptr);
	return true;
}
inline bool set_own_indexed_property(PropertyCache &p_cache, GDExtensionObjectPtr p_owner, int64_t p_index, const void *p_value) {
	if (!own_property(p_cache, p_owner, true)) {
		return false;
	}
	const void *args[] = { &p_index, p_value };
	godot::gdextension_interface::object_method_bind_ptrcall(p_cache.accessor.method_bind(), p_owner, args, nullptr);
	return true;
}

// The info table of the instance a compiled script itself carries (GDNCScript::set_compiled_class()).
[[gnu::visibility("hidden")]] extern const GDExtensionScriptInstanceInfo3 held_script_info;

// The data of `p_object`'s script instance, with Object::script_instance at
// `p_script_instance_offset`, or null if it has none made with `p_info`.
inline void *script_instance_data(GDExtensionObjectPtr p_object, int32_t p_script_instance_offset, const void *p_info) {
	const uint8_t *script_instance;
	std::memcpy(&script_instance, static_cast<const uint8_t *>(p_object) + p_script_instance_offset, sizeof(script_instance));
	if (script_instance == nullptr) {
		return nullptr;
	}
	const void *info;
	std::memcpy(&info, script_instance + instance_lookup.native_info_offset, sizeof(info));
	if (info != p_info) {
		return nullptr;
	}
	void *data;
	std::memcpy(&data, script_instance + instance_lookup.instance_data_offset, sizeof(data));
	return data;
}

// `p_object`'s GDNC instance data, or null if it has none. Null too for the
// instances of classes with _validate_property(), rare, made with another
// info table so that the common case stays one comparison: compiled code
// then takes the engine's way, and native_instance_data() in
// gdnc_instance.cpp finds them.
inline InstanceHead *native_instance_head(GDExtensionObjectPtr p_object, int32_t p_script_instance_offset) {
	return static_cast<InstanceHead *>(script_instance_data(p_object, p_script_instance_offset, instance_lookup.info));
}

void *instance_storage(GDExtensionObjectPtr p_object); // gdnc_instance.h

// The member storage of the compiled script instance of the object
// `p_value` holds, or nullptr (not an object, freed, or no compiled
// script). Compiled code reads members and calls methods of a script-typed
// value directly through it.
inline void *compiled_self(const godot::Variant &p_value) {
	const GDExtensionObjectPtr object = held_object(p_value);
	if (object == nullptr) {
		return nullptr;
	}
	const int32_t offset = instance_lookup.script_instance_offset.load(std::memory_order_acquire);
	if (offset < 0) {
		return instance_storage(object);
	}
	const InstanceHead *head = native_instance_head(object, offset);
	return head != nullptr ? head->self : nullptr;
}

// Whether the object `p_value` holds, one of a compiled script, has no script
// instance yet: its variables are being initialised, or its _init() runs.
// Not compiled_self(), which is null too for a class with _validate_property().
inline bool being_made(const godot::Variant &p_value) {
	const GDExtensionObjectPtr object = held_object(p_value);
	const int32_t offset = instance_lookup.script_instance_offset.load(std::memory_order_acquire);
	if (object == nullptr || offset < 0) {
		return object != nullptr && instance_storage(object) == nullptr;
	}
	const void *script_instance;
	std::memcpy(&script_instance, static_cast<const uint8_t *>(object) + offset, sizeof(script_instance));
	return script_instance == nullptr;
}

// A variable of a compiled script instance, by name: what Object::get() and
// Object::set() reach first, the script instance (instance_get() and
// instance_set() in gdnc_instance.cpp, which these share), without the trip
// through the engine. They return false, having done nothing, where the
// instance has no variable `p_name`, or (set) the value cannot be converted
// to its type; the engine then takes the access its own way.
bool get_member_named(InstanceHead *p_head, const godot::StringName &p_name, godot::Variant &r_value);
bool set_member_named(InstanceHead *p_head, const godot::StringName &p_name, const godot::Variant &p_value);
// A method of a compiled script instance, by name: what Object::callp()
// reaches first in release builds, where it takes no lock, the script
// instance (instance_call(), which this shares), without the trip through
// the engine. `r_return` is nil, as the engine's. Returns false, having
// done nothing, where the instance has no method `p_name`; the engine then
// takes the call its own way.
bool call_member_named(InstanceHead *p_head, const godot::StringName &p_name, const godot::Variant **p_args, int p_argument_count, godot::Variant &r_return, GDExtensionCallError &r_error);

// The compiled script instance of the object `p_value` holds, read natively,
// or nullptr (not an object, freed, no compiled script, or the native lookup
// is not known yet).
inline InstanceHead *compiled_head(const godot::Variant &p_value) {
	const int32_t offset = instance_lookup.script_instance_offset.load(std::memory_order_acquire);
	if (offset < 0) {
		return nullptr;
	}
	const GDExtensionObjectPtr object = held_object(p_value);
	return object != nullptr ? native_instance_head(object, offset) : nullptr;
}

// Before a call the engine makes on `p_base`: true, with the error, where it
// holds null or a freed object. Variant::callp() looks for a freed one only
// with a debugger attached, and otherwise calls into its freed memory.
inline bool refuse_freed(const godot::Variant &p_base, GDExtensionCallError &r_error) {
	if (type_of(p_base) != godot::Variant::OBJECT || held_object(p_base) != nullptr) [[likely]] {
		return false;
	}
	r_error.error = GDEXTENSION_CALL_ERROR_INSTANCE_IS_NULL;
	return true;
}

// The same before free(), which a RefCounted refuses: Object::callp() tests
// for one in debug builds only (and says so itself), and else deletes it
// while others hold it.
inline bool refuse_free(const godot::Variant &p_base, GDExtensionCallError &r_error) {
	if (refuse_freed(p_base, r_error)) {
		return true;
	}
#ifndef DEBUG_ENABLED
	if (is_ref_counted(p_base)) {
		r_error.error = GDEXTENSION_CALL_ERROR_INVALID_METHOD; // As Object::callp().
		return true;
	}
#endif
	return false;
}

// call_member_named() on `p_head`, compiled_head() of `p_base`; false where
// there is none and the engine can make the call (refuse_freed()).
inline bool call_named(InstanceHead *p_head, const godot::Variant &p_base, const godot::StringName &p_name, const godot::Variant **p_args, int p_argument_count, godot::Variant &r_return, GDExtensionCallError &r_error) {
	return p_head != nullptr ? call_member_named(p_head, p_name, p_args, p_argument_count, r_return, r_error) : refuse_freed(p_base, r_error);
}
// The same, looking the object up once for both.
inline bool call_named(const godot::Variant &p_base, const godot::StringName &p_name, const godot::Variant **p_args, int p_argument_count, godot::Variant &r_return, GDExtensionCallError &r_error) {
	if (type_of(p_base) != godot::Variant::OBJECT) {
		return false;
	}
	const GDExtensionObjectPtr object = held_object(p_base);
	if (object == nullptr) [[unlikely]] {
		r_error.error = GDEXTENSION_CALL_ERROR_INSTANCE_IS_NULL;
		return true;
	}
	const int32_t offset = instance_lookup.script_instance_offset.load(std::memory_order_acquire);
	InstanceHead *head = offset < 0 ? nullptr : native_instance_head(object, offset);
	return head != nullptr && call_member_named(head, p_name, p_args, p_argument_count, r_return, r_error);
}

inline bool has_freed(const godot::Variant *const *p_args, int p_argc) {
	for (int i = 0; i < p_argc; i++) {
		if (is_freed(*p_args[i])) [[unlikely]] {
			return true;
		}
	}
	return false;
}

inline void call_engine(godot::Variant &p_base, const godot::StringName &p_method, const godot::Variant **p_args, int p_argc, godot::Variant &r_ret, GDExtensionCallError &r_error) {
	if (type_of(p_base) == godot::Variant::OBJECT && has_freed(p_args, p_argc)) [[unlikely]] {
		call_with_freed(p_base, p_method, p_args, p_argc, r_ret, r_error);
		return;
	}
	p_base.callp(p_method, p_args, p_argc, r_ret, r_error);
}

// call_held_script_function(), with every value that holds no compiled
// script ruled out with no call, as these names are common on objects
// (`get`, `call`): a script is reference-counted (a node is not), and
// carries an instance of its own.
inline bool call_script_function(const godot::Variant &p_base, const godot::StringName &p_method, const godot::Variant **p_args, int p_argc, godot::Variant &r_ret, GDExtensionCallError &r_error) {
	if (!is_ref_counted(p_base)) {
		return false;
	}
	const int32_t offset = instance_lookup.script_instance_offset.load(std::memory_order_acquire);
	if (offset >= 0 && script_instance_data(held_object(p_base), offset, &held_script_info) == nullptr) {
		return false;
	}
	return call_held_script_function(p_base, p_method, p_args, p_argc, r_ret, r_error);
}

} // namespace gdnc
