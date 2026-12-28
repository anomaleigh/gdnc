// Part of gdnc_runtime.h: compiled scripts' instances, and calls between compiled functions.

#pragma once

#include "gdnc_runtime_assign.h"

namespace gdnc {

// The reference GDScriptFunction::call() holds on a RefCounted instance's
// object while one of its functions runs (stack[ADDR_STACK_SELF], a
// Variant of the owner): the object outlives a call that drops its last
// other reference, and get_reference_count() counts it. Taken natively
// while the count allows (try_reference()); otherwise, and released where
// the engine must free the object, as that Variant. None for a lambda
// called without an object (null).
class SelfReference {
	GDExtensionObjectPtr object; // Referenced natively, or null: `held` holds it, if anything.
	LocalVariant held;

public:
	explicit SelfReference(GDExtensionObjectPtr p_object) :
			object(p_object) {
		if (p_object != nullptr && !try_reference(p_object)) {
			object = nullptr;
			object_result(p_object, false, held.get());
		}
	}
	SelfReference(const SelfReference &) = delete;
	SelfReference &operator=(const SelfReference &) = delete;
	~SelfReference() {
		if (object != nullptr && !try_unreference(object)) {
			object_result(object, true, held.get()); // Released by `held`.
		}
	}
};

// Signal(object, name), Callable(object, name), and ClassDB's
// class_get_property() and class_set_property(), for an engine object given
// as its pointer. godot-cpp's take an Object *, the object's wrapper, which
// Owner::get() would make for a script's own object: an instance binding,
// with which every later reference count change of a reference-counted
// object from 1 to 2 goes through the engine. The Signal and Callable
// replace `r_target`'s value.
void object_signal(GDExtensionObjectPtr p_object, const godot::StringName &p_name, godot::Variant &r_target);
void object_callable(GDExtensionObjectPtr p_object, const godot::StringName &p_name, godot::Variant &r_target);
godot::Variant class_get_property(GDExtensionObjectPtr p_object, const godot::StringName &p_name);
godot::Error class_set_property(GDExtensionObjectPtr p_object, const godot::StringName &p_name, const godot::Variant &p_value);
// A new engine object of `p_class` into `r_object` (nil), as GDScript makes
// `Base.new()` and a script's base; left nil if it cannot be made.
void construct_object(const godot::StringName &p_class, godot::Variant &r_object);
// The engine's half of an object of one of GDNC's own classes, of engine
// class `p_base`: with the lock threads take to connect its signals or
// connect to it (Object::_postinitialize()), which the constructor godot-cpp
// calls leaves out. Counted once init_ref() is called, as Ref does.
godot::GodotObject *construct_with_signal_lock(const godot::StringName &p_base);

// The first members of every compiled script's Instance struct (the
// generated header's `struct Instance` derives from it).
struct InstanceHeader {
	Owner owner;
	int32_t gdnc_class = -1; // The project index of the instance's own class, for calls that dispatch to overrides.
	// Its coroutines suspended at an await: the slot of their list in
	// gdnc_coroutine.cpp, 0 for none (32 bits, in the padding after gdnc_class).
	// Written under that file's lock, perhaps on another thread (a coroutine
	// resumed there); atomic, as freeing the instance reads it first without
	// the lock. Relaxed loads and stores are plain ones on every target.
	std::atomic<uint32_t> waiting{ 0 };
};

// The project index of the class of the compiled script instance of the
// object `p_value` holds, or -1 (compiled_self()).
inline int32_t compiled_class(const godot::Variant &p_value) {
	const void *self = compiled_self(p_value);
	return self != nullptr ? static_cast<const InstanceHeader *>(self)->gdnc_class : -1;
}

// Whether class index `p_class` is one of `p_classes`: a script-typed
// argument that passes is_script_argument() without the call.
template <typename... Classes>
inline bool is_class_in(int32_t p_class, Classes... p_classes) {
	return ((p_class == p_classes) || ...);
}

// Whether `r_object`, the object a function runs on, is still there with the
// instance `p_self` it runs on: not freed, nor given another script, whose
// instance can be where the old one was: its class must be one of
// `p_classes`, the function's own and those extending it. Looked up again
// only once an instance, any, was destroyed since the last time.
template <typename... Classes>
[[gnu::noinline]] bool find_running_self(SelfVariant &r_object, const void *p_self, Classes... p_classes) {
	const uint64_t gone = instances_gone.load(std::memory_order_relaxed);
	if (p_self == nullptr || compiled_self(r_object.get()) != p_self || !is_class_in(static_cast<const InstanceHeader *>(p_self)->gdnc_class, p_classes...)) {
		return false;
	}
	r_object.seen = gone;
	return true;
}
template <typename... Classes>
inline bool is_running_self(SelfVariant &r_object, const void *p_self, Classes... p_classes) {
	// Both expected, for what to do otherwise to be placed out of the way.
	return __builtin_expect(r_object.seen == instances_gone.load(std::memory_order_relaxed), true) ||
			__builtin_expect(find_running_self(r_object, p_self, p_classes...), true);
}

// The base a direct call between compiled functions names in its error
// messages: the instance's object, or for a static function its script.
godot::Variant call_base(void *p_instance, const ClassInfo *p_class);

// The result of a function's native entry point (`fn<k>_<name>_native`,
// which compiled callers use when the types allow): a plain value, never a
// Variant. The function's body writes it with the same assign() and clear()
// calls as a MethodFn's `*r_ret`, so it is generated once for both.
template <typename T>
struct NativeResult {
	T value{};

	// A math type without a trivial Variant (Transform3D...): `*r_ret = value`.
	NativeResult &operator=(const T &p_value) {
		value = p_value;
		return *this;
	}
};
template <typename T, typename V>
inline void assign(NativeResult<T> &r_target, const V &p_value) {
	r_target.value = static_cast<T>(p_value);
}
template <typename T>
inline void clear(NativeResult<T> &r_target) {
	r_target.value = T();
}
// A math type with a trivial Variant (Vector2, Color...), as assign_trivial()
// below writes it to a Variant result.
template <typename T>
inline void assign_trivial(NativeResult<T> &r_target, godot::Variant::Type, const T &p_value) {
	r_target.value = p_value;
}
template <typename T>
inline void assign_trivial(NativeResult<T> &r_target, godot::Variant::Type, const godot::Variant &p_value) {
	r_target.value = p_value;
}
// `r_target = p_value` for a value type without heap storage (`p_type`
// is trivial: Vector2, Color...), in place.
template <typename T>
inline void assign_trivial(godot::Variant &r_target, godot::Variant::Type p_type, const T &p_value) {
	if (is_trivial(type_of(r_target))) {
		write_trivial(r_target, p_type, p_value);
	} else {
		r_target = p_value;
	}
}
// The value is already a Variant (a value-type constant): an ordinary assign.
inline void assign_trivial(godot::Variant &r_target, godot::Variant::Type, const godot::Variant &p_value) {
	assign(r_target, p_value);
}

} // namespace gdnc
