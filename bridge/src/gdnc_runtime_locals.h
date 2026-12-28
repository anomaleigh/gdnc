// Part of gdnc_runtime.h: native reference counting, and what compiled code keeps its variables in
// (LocalVariant, LocalString, a coroutine's frame).

#pragma once

#include "gdnc_runtime_dictionary.h"

namespace gdnc {

// The godot-cpp wrapper `p_object` already has, or null: never makes one
// (for Object::cast_to() to this library's own classes, which always have
// theirs). A new wrapper is an allocation and an instance binding the
// engine then calls on reference count changes.
inline godot::Object *existing_wrapper(GDExtensionObjectPtr p_object) {
	return p_object != nullptr ? static_cast<godot::Object *>(godot::gdextension_interface::object_get_instance_binding(p_object, godot::gdextension_interface::token, nullptr)) : nullptr;
}

// Native reference counting. A Variant copy or destruction is an engine
// call from a GDExtension; for a reference-counted object, the engine's
// work is mostly one atomic operation on RefCounted::refcount, which
// compiled code does itself where the engine would do nothing else:
// RefCounted::reference() runs callbacks (script instance, extension,
// instance bindings) only when the count becomes 2 or less, and
// unreference() when it becomes 1 or less (or the object dies). Anything
// else goes to the engine. The count's offset in the engine object is
// found at initialisation (find_refcount_offset()); -1 leaves this off.
[[gnu::visibility("hidden")]] extern int32_t refcount_offset;

inline std::atomic<uint32_t> *refcount_of(GDExtensionObjectPtr p_object) {
	return reinterpret_cast<std::atomic<uint32_t> *>(static_cast<uint8_t *>(p_object) + refcount_offset);
}

// Object::_instance_id, found at initialisation (find_object_id_offset());
// -1 leaves get_instance_id() to the engine.
[[gnu::visibility("hidden")]] extern int32_t object_id_offset;

// Adds `p_delta` to `r_count` if it is at least `p_minimum`, atomically.
template <typename T>
inline bool add_if_at_least(std::atomic<T> &r_count, T p_minimum, int32_t p_delta) {
	T value = r_count.load(std::memory_order_acquire);
	while (value >= p_minimum) {
		if (r_count.compare_exchange_weak(value, value + p_delta, std::memory_order_acq_rel)) {
			return true;
		}
	}
	return false;
}

// Whether the engine would run nothing when `p_object`'s count passes 1 or
// 2: it has no extension instance and no instance bindings, and no script
// instance or a GDNC one (whose refcount callbacks do nothing). The engine
// reads the same fields, without a lock, before calling anything
// (RefCounted::reference(), unreference()). Inline: every copy of an object
// held once comes here. The offsets are found in gdnc_instance.cpp
// (find_callback_layout()); until then, or if not found, false.
inline bool no_refcount_callbacks(GDExtensionObjectPtr p_object) {
	if (!instance_lookup.callbacks_native.load(std::memory_order_acquire)) {
		return false;
	}
	const uint8_t *object = static_cast<const uint8_t *>(p_object);
	const void *extension;
	const void *bindings;
	const uint8_t *script_instance;
	std::memcpy(&extension, object + instance_lookup.extension_offset, sizeof(extension));
	std::memcpy(&bindings, object + instance_lookup.bindings_offset, sizeof(bindings));
	if (extension != nullptr || bindings != nullptr) {
		return false;
	}
	std::memcpy(&script_instance, object + instance_lookup.script_instance_offset.load(std::memory_order_relaxed), sizeof(script_instance));
	if (script_instance == nullptr) {
		return true;
	}
	const void *info;
	std::memcpy(&info, script_instance + instance_lookup.native_info_offset, sizeof(info));
	return info == instance_lookup.info;
}

// SafeRefCount::refval() (conditional_increment()), for a count of 2 or
// more, or 1 when no callbacks would run.
inline bool try_reference(GDExtensionObjectPtr p_object) {
	if (refcount_offset < 0) {
		return false;
	}
	std::atomic<uint32_t> &count = *refcount_of(p_object);
	return add_if_at_least(count, 2u, 1) || (no_refcount_callbacks(p_object) && add_if_at_least(count, 1u, 1));
}

// SafeRefCount::unrefval() (decrement()), for a count of 3 or more, or 2
// when no callbacks would run (never to 0: the engine frees the object).
inline bool try_unreference(GDExtensionObjectPtr p_object) {
	if (refcount_offset < 0) {
		return false;
	}
	std::atomic<uint32_t> &count = *refcount_of(p_object);
	return add_if_at_least(count, 3u, -1) || (no_refcount_callbacks(p_object) && add_if_at_least(count, 2u, -1));
}

// Arrays and Dictionaries: the Variant holds a pointer to the engine's
// ArrayPrivate or DictionaryPrivate (core/variant/array.cpp,
// dictionary.cpp), whose first member is its SafeRefCount. A copy takes a
// reference and a destruction releases one, freeing the container at zero;
// nothing else runs, so compiled code counts itself while the count stays at
// 1 or more. check_container_refcounts() verifies this at initialisation;
// false leaves it to the engine.
[[gnu::visibility("hidden")]] extern bool container_refcount_native;

inline bool is_container(godot::Variant::Type p_type) {
	return p_type == godot::Variant::ARRAY || p_type == godot::Variant::DICTIONARY;
}

inline std::atomic<uint32_t> &container_refcount(const godot::Variant &p_value) {
	void *data;
	std::memcpy(&data, reinterpret_cast<const uint8_t *>(p_value._native_ptr()) + 8, sizeof(data));
	return *static_cast<std::atomic<uint32_t> *>(data);
}

// StringNames, NodePaths and packed arrays count the same way: the Variant
// holds a pointer to the engine's data, which holds its SafeRefCount (first
// in StringName::_Data and NodePath::Data; after the vtable pointer in
// Variant::PackedArrayRef, `packed_refcount_offset`); a copy takes a
// reference unless the count is 0, a destruction releases one and frees the
// data at 0 (a StringName also leaves the engine's table then). An empty
// StringName or NodePath holds no pointer, and no reference. A String holds
// a pointer to its characters, after CowData's header with a 64-bit count,
// `string_refcount_offset` bytes before them (negative); an empty String
// holds none. check_shared_refcounts() finds and verifies these at
// initialisation; false, or an offset of -1 (packed) or 0 (String), leaves
// them to the engine.
[[gnu::visibility("hidden")]] extern bool name_refcount_native;
[[gnu::visibility("hidden")]] extern int32_t packed_refcount_offset;
[[gnu::visibility("hidden")]] extern int32_t string_refcount_offset;

// The types above, as a bit per Variant::Type: a test on every copy.
constexpr uint64_t SHARED_COUNTED_TYPES = (uint64_t(1) << godot::Variant::STRING) | (uint64_t(1) << godot::Variant::STRING_NAME) | (uint64_t(1) << godot::Variant::NODE_PATH) |
		(uint64_t(1) << godot::Variant::PACKED_BYTE_ARRAY) | (uint64_t(1) << godot::Variant::PACKED_INT32_ARRAY) | (uint64_t(1) << godot::Variant::PACKED_INT64_ARRAY) |
		(uint64_t(1) << godot::Variant::PACKED_FLOAT32_ARRAY) | (uint64_t(1) << godot::Variant::PACKED_FLOAT64_ARRAY) | (uint64_t(1) << godot::Variant::PACKED_STRING_ARRAY) |
		(uint64_t(1) << godot::Variant::PACKED_VECTOR2_ARRAY) | (uint64_t(1) << godot::Variant::PACKED_VECTOR3_ARRAY) | (uint64_t(1) << godot::Variant::PACKED_COLOR_ARRAY) |
		(uint64_t(1) << godot::Variant::PACKED_VECTOR4_ARRAY);

inline bool is_shared_counted(godot::Variant::Type p_type) {
	return (SHARED_COUNTED_TYPES >> p_type) & 1;
}

inline uint8_t *held_pointer(const godot::Variant &p_value) {
	uint8_t *data;
	std::memcpy(&data, reinterpret_cast<const uint8_t *>(p_value._native_ptr()) + 8, sizeof(data));
	return data;
}

// Where StringName::_Data keeps its text (`name`, the String that
// StringName::string() returns), or -1 where find_name_string() did not
// find it; the text is then read through the engine.
[[gnu::visibility("hidden")]] extern int32_t name_string_offset;
// The characters (CowData::_ptr, null for an empty String) of the text of
// the StringName `p_name` holds, as StringName::string() reads it (an empty
// StringName, no data, is the empty String); only with name_string_offset.
inline const uint8_t *name_characters(const godot::Variant &p_name) {
	const uint8_t *data = held_pointer(p_name);
	return data == nullptr ? nullptr : pointer_in(data, name_string_offset);
}

// Adds `p_delta` to the reference count of the String, StringName, NodePath
// or packed array `p_value` (of type `p_type`, is_shared_counted()) holds if
// the count is at least `p_minimum`, as add_if_at_least(); true for one that
// holds no reference (empty). False if only the engine can count it.
bool add_shared_reference(const godot::Variant &p_value, godot::Variant::Type p_type, uint32_t p_minimum, int32_t p_delta);

// The engine's variant_destroy() for each type, except a String,
// StringName, NodePath or packed array, which is released natively where it
// can be (add_shared_reference()). For release() below, as a function
// pointer like the engine's: a direct call there changes how the compiler
// inlines release() into every copy (measured: objects and containers
// copied in a loop up to 9% slower). check_shared_refcounts() fills it.
[[gnu::visibility("hidden")]] extern GDExtensionInterfaceVariantDestroy destroy_variant[godot::Variant::VARIANT_MAX];
// The end of assign() (gdnc_runtime_assign.h) for every type it does not count inline:
// Strings, StringNames, NodePaths and packed arrays natively, anything else
// through the engine.
void assign_other(godot::Variant &r_target, const godot::Variant &p_value);

inline uint64_t object_id_of(const godot::Variant &p_value) {
	uint64_t id;
	std::memcpy(&id, reinterpret_cast<const uint8_t *>(p_value._native_ptr()) + 8, sizeof(id));
	return id;
}

inline bool is_freed(const godot::Variant &p_value) {
	return type_of(p_value) == godot::Variant::OBJECT && held_object(p_value) == nullptr && object_id_of(p_value) != 0;
}

// An Object argument of a pointer call, as the engine's call with Variants
// takes it: the object, or null for null. False for a freed object, whose
// error that call reports (the caller makes it instead: call_bind()).
inline bool object_argument(const godot::Variant &p_value, GDExtensionObjectPtr &r_object) {
	r_object = validated_object(p_value);
	return r_object != nullptr || type_of(p_value) != godot::Variant::OBJECT || object_id_of(p_value) == 0;
}

// The same for the value of a property, whose setter by name takes only an
// object of its class `p_class`, and for a method's argument, which the call
// with Variants casts to it; false too for one of another class.
inline bool object_argument(const godot::Variant &p_value, GDExtensionObjectPtr &r_object, ObjectClass &p_cache, const char *p_class) {
	return object_argument(p_value, r_object) && (r_object == nullptr || is_of_class(p_cache, p_class, r_object));
}

// is_native_argument() for a class of the engine's own (not an extension's,
// whose tag in ClassDB is its base's), remembering the class that passed.
inline bool is_native_argument(const godot::Variant &p_value, ObjectClass &p_cache, const char *p_class) {
	if (type_of(p_value) != godot::Variant::OBJECT) {
		return type_of(p_value) == godot::Variant::NIL;
	}
	const GDExtensionObjectPtr object = held_object(p_value);
	return object != nullptr ? is_of_class(p_cache, p_class, object) : object_id_of(p_value) == 0;
}

inline GDExtensionObjectPtr object_pointer_of(const godot::Variant &p_value) {
	GDExtensionObjectPtr object;
	std::memcpy(&object, reinterpret_cast<const uint8_t *>(p_value._native_ptr()) + 16, sizeof(object));
	return object;
}

inline void write_nil(godot::Variant &r_target) {
	const int32_t type = godot::Variant::NIL;
	std::memcpy(r_target._native_ptr(), &type, sizeof(type));
}

// Destroys the value `r_target` holds and leaves it nil, as Variant::clear()
// without its engine calls where none is needed: trivial values, objects
// that are not reference-counted (the Variant holds no reference), and
// reference-counted objects and containers whose count stays above the
// engine's thresholds.
inline void release(godot::Variant &r_target) {
	const godot::Variant::Type type = type_of(r_target);
	if (type == godot::Variant::OBJECT) {
		if ((object_id_of(r_target) >> 63) == 0 || try_unreference(object_pointer_of(r_target))) {
			write_nil(r_target);
			return;
		}
	} else if (is_container(type)) {
		if (container_refcount_native && add_if_at_least(container_refcount(r_target), 2u, -1)) {
			write_nil(r_target);
			return;
		}
	} else if (is_trivial(type)) {
		write_nil(r_target);
		return;
	}
	destroy_variant[type](r_target._native_ptr());
	write_nil(r_target);
}
// release() where it runs no code, then true; else false, with `r_target`
// untouched: an object or container whose last reference it holds (its
// release may free it, running its predelete, or free what it holds), or a
// Callable (which may hold the last reference to an object). For a lent
// member or element (ScriptEmitter::lends_member()).
inline bool release_quietly(godot::Variant &r_target) {
	const godot::Variant::Type type = type_of(r_target);
	if (type == godot::Variant::OBJECT) {
		if ((object_id_of(r_target) >> 63) != 0 && !try_unreference(object_pointer_of(r_target))) {
			return false;
		}
	} else if (is_container(type)) {
		if (!container_refcount_native || !add_if_at_least(container_refcount(r_target), 2u, -1)) {
			return false;
		}
	} else if (type == godot::Variant::CALLABLE) {
		return false;
	} else if (!is_trivial(type)) {
		destroy_variant[type](r_target._native_ptr()); // A String, a packed array...: no code.
	}
	write_nil(r_target);
	return true;
}

// release() out of line (gdnc_runtime_assign.cpp), for a value other than nil or
// a number: inline, its 90 instructions made LocalVariant's destructor a
// function every temporary called, even one holding an int.
void release_counted(godot::Variant &r_target);

// release(), out of line for all but nil and the numbers.
inline void release_held(godot::Variant &r_target) {
	if (uint32_t(type_of(r_target)) > godot::Variant::FLOAT) {
		release_counted(r_target);
	}
}

// Releases a parameter the function writes over before its variables,
// declared before this (ScriptEmitter::declare_variables()).
class ReleasedFirst {
	godot::Variant &parameter;

public:
	explicit ReleasedFirst(godot::Variant &r_parameter) :
			parameter(r_parameter) {}
	ReleasedFirst(const ReleasedFirst &) = delete;
	ReleasedFirst &operator=(const ReleasedFirst &) = delete;
	~ReleasedFirst() { release_held(parameter); }
};

// A Variant held by compiled code (a local, a result, an instance member),
// constructed nil and destroyed without an engine call unless it ends up
// holding a type that needs one; godot-cpp's Variant makes one for each.
// Assignment is assign()'s.
class LocalVariant {
	alignas(godot::Variant) uint8_t raw[sizeof(godot::Variant)] = {}; // Type 0: nil.

public:
	LocalVariant() = default;
	explicit LocalVariant(int64_t p_value) { write_trivial(get(), godot::Variant::INT, p_value); }
	explicit LocalVariant(double p_value) { write_trivial(get(), godot::Variant::FLOAT, p_value); }
	explicit LocalVariant(bool p_value) { write_trivial(get(), godot::Variant::BOOL, p_value); }
	// A value of a type without heap storage (`p_type` is trivial: Vector2, Color...).
	template <typename T>
	LocalVariant(godot::Variant::Type p_type, const T &p_value) { write_trivial(get(), p_type, p_value); }
	LocalVariant(const LocalVariant &) = delete;
	LocalVariant &operator=(const LocalVariant &p_value) { return *this = p_value.get(); }
	LocalVariant &operator=(const godot::Variant &p_value);
	LocalVariant &operator=(godot::Variant &&p_value);
	~LocalVariant() {
		// Nil, bool, int or float (types 0 to 3) need nothing; the rest go out
		// of line. A compare: the trivial types' mask, kept in a register in
		// loops, pushed instance_lookup out of one (game_loops +7 %).
		if (uint32_t(type_of(get())) > godot::Variant::FLOAT) {
			release_counted(get());
		}
	}
	godot::Variant &get() { return *reinterpret_cast<godot::Variant *>(raw); }
	const godot::Variant &get() const { return *reinterpret_cast<const godot::Variant *>(raw); }
	operator godot::Variant &() { return get(); }
	operator const godot::Variant &() const { return get(); }
};

// A typed assignment of a value of another type, as
// OPCODE_ASSIGN_TYPED_BUILTIN converts it: Variant::construct(), and where
// no constructor takes it (only after a release build's failed check) the
// variable keeps `p_old`. Out of line and cold: loops that convert keep
// only the type test inline.
template <typename T>
[[gnu::cold, gnu::noinline]] T converted_or(godot::Variant::Type p_type, const godot::Variant &p_value, T p_old) {
	LocalVariant converted;
	if (!construct(p_type, p_value, converted.get())) {
		return p_old;
	}
	return static_cast<T>(converted.get());
}
inline const godot::Variant &as_variant(const LocalVariant &p_value) {
	return p_value.get();
}

// Nil, for an operand that must be a Variant but holds nothing.
inline const LocalVariant nil_variant;

// A String held by compiled code (an error message, mostly never set),
// constructed and destroyed without an engine call while empty: an empty
// String is a null pointer (CowData::_ptr), and so is an empty StringName
// (StringName::_data), which check_variant_layout() verifies; godot-cpp's
// String and StringName make one call for each. LocalStringName holds a
// method's StringName result the same way.
[[gnu::visibility("hidden")]] extern bool empty_string_is_zero;

template <typename T>
class LocalText {
	alignas(T) uint8_t raw[sizeof(T)] = {};

	bool is_zero() const {
		for (uint8_t byte : raw) {
			if (byte != 0) {
				return false;
			}
		}
		return true;
	}

public:
	LocalText() {
		if (!empty_string_is_zero) {
			new (raw) T();
		}
	}
	LocalText(const LocalText &) = delete;
	LocalText &operator=(const LocalText &) = delete;
	~LocalText() {
		if (!empty_string_is_zero || !is_zero()) {
			get().~T();
		}
	}
	T &get() { return *reinterpret_cast<T *>(raw); }
	const T &get() const { return *reinterpret_cast<const T *>(raw); }
};
using LocalString = LocalText<godot::String>;
using LocalStringName = LocalText<godot::StringName>;

// The state of a running compiled coroutine (a function that awaits); the
// emitter derives one frame type per coroutine, holding its variables
// (ScriptEmitter::emit_coroutine()). See gdnc_coroutine.cpp. A call runs
// on a frame on its stack, as the interpreter runs on its own; the first
// await that suspends copies it to the heap (clone()), as OPCODE_AWAIT
// copies the interpreter's stack into its GDScriptFunctionState, and the
// copy runs from then on. Copies are made with new and freed with delete,
// not memnew()/memdelete(), which are engine calls: the engine's memory
// figures count neither the interpreter's states' stacks nor these.
struct CoroutineFrame;

// One run of a resumed coroutine, on its resumer's stack
// (GDNCFunctionState::resume()).
struct CoroutineRun {
	::GDNCFunctionState *state;
	CoroutineFrame *frame;
	godot::Variant &result; // The resumer's: the function's result, once it finished.
	CoroutineStop stopped = CoroutineStop::RETURNED;
};
// The function finished: its state emits `completed`
// (GDNCFunctionState::finish()).
void finish_coroutine(CoroutineRun &p_run);

// At the top of a coroutine's body, destroyed as it returns: a finished
// run's `completed` is emitted while the function is still on the call
// stack and holds its instance, as GDScriptFunction::call() emits it before
// exit_function(). Reads only the run: a frame that waits again may
// already run on another thread. Null in a first run, whose caller has the
// result.
class CoroutineFinish {
	CoroutineRun *run;

public:
	explicit CoroutineFinish(CoroutineRun *p_run) :
			run(p_run) {}
	~CoroutineFinish() {
		if (run != nullptr && run->stopped != CoroutineStop::WAITING) {
			finish_coroutine(*run);
		}
	}
	CoroutineFinish(const CoroutineFinish &) = delete;
	CoroutineFinish &operator=(const CoroutineFinish &) = delete;
};

struct CoroutineFrame {
	virtual ~CoroutineFrame(); // Leaves the instance's waiting list (forget_suspended()).
	// A copy of this frame on the heap, not waiting, with no state yet.
	virtual CoroutineFrame *clone() const = 0;
	void (*resume)(CoroutineFrame *p_frame) = nullptr; // The body: runs from resume_point.
	int resume_point = 0; // 0: the start; n: after the n-th await.
	// How many times it has suspended: the await an await's connection
	// resumes (GDNCFunctionState::resume()).
	uint32_t suspensions = 0;
	// The run of a resumed frame, for the resumer that set this
	// (GDNCFunctionState::resume()): await_object() writes how it stopped
	// before it connects the signal, as the signal may then resume the
	// frame on another thread at once, so nothing reads the frame after.
	// Null in a first run, whose stack frame suspends into a copy.
	CoroutineRun *run = nullptr;
	// The value the last await produced, and the return value once the body
	// returns: LocalVariants, so a frame costs no engine call for them while
	// they are empty (godot-cpp's Variant makes one to build and one to
	// destroy each).
	LocalVariant await_result;
	LocalVariant result;
	GDExtensionInt argc = 0;
	uint64_t owner_id = 0; // The instance's owner, from the first suspension; 0 in a static function.
	void *instance = nullptr; // The compiled instance (Instance::self), or null in a static function.
	// In the waiting lists (suspended at an await). Written under
	// suspended_mutex; atomic, as the frame's own thread reads it without.
	std::atomic<bool> waiting{ false };
	// The instance's waiting list (its slot: InstanceHeader::waiting), linked through
	// the frames themselves as GDScriptInstance's pending_func_states is.
	CoroutineFrame *waiting_previous = nullptr;
	CoroutineFrame *waiting_next = nullptr;
	// Every waiting frame, static functions' too, newest first, as each
	// GDScript's pending_func_states lists its functions' states: a
	// script's reload cancels those of the classes it compiles
	// (cancel_suspended()).
	CoroutineFrame *listed_previous = nullptr;
	CoroutineFrame *listed_next = nullptr;
	// The class that declares the function (its generated `class_info`),
	// set by clone(): a waiting frame is always a copy.
	const ClassInfo *declared_by = nullptr;
	const char *function_name = "";
	const char *script_path = ""; // For the error when it resumes on a freed instance.
	int await_line = 0; // The line of the await it is suspended at.
	::GDNCFunctionState *state = nullptr; // Created at the first suspension.

protected:
	// The fields above into `r_copy`, for clone(): those a frame has before
	// its first suspension.
	void copy_into(CoroutineFrame &r_copy) const;
};

// At an await in coroutine `p_frame` (OPCODE_AWAIT): when `p_operand` is a
// signal, or the state of a coroutine, arranges for the frame to resume
// when it fires or completes (SUSPENDED: the body then returns). Anything
// else is the await's result at once (READY), without a call for a value
// that is not an object. FAILED, with `r_error`, where the interpreter
// stops the function with an error: a freed object, or, in a debug build,
// a signal it cannot connect to.
inline Await await_begin(CoroutineFrame *p_frame, const godot::Variant &p_operand, godot::String &r_error) {
	const godot::Variant::Type type = type_of(p_operand);
	if (type != godot::Variant::SIGNAL && type != godot::Variant::OBJECT) {
		assign(p_frame->await_result.get(), p_operand);
		return Await::READY;
	}
	return await_object(p_frame, p_operand, r_error);
}

} // namespace gdnc
