// Compiled coroutines: gdnc::run_coroutine(), gdnc::await_begin() and
// GDNCFunctionState. See gdnc_coroutine.h and ScriptEmitter::emit_coroutine().

#include "gdnc_coroutine.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/signal.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <mutex>
#include <optional>
#include <vector>

using namespace godot;

void GDNCFunctionState::_bind_methods() {
	ClassDB::bind_vararg_method(METHOD_FLAGS_DEFAULT, "_signal_callback", &GDNCFunctionState::_signal_callback, MethodInfo("_signal_callback"));
	ADD_SIGNAL(MethodInfo("completed", PropertyInfo(Variant::NIL, "result", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT)));
}

GDNCFunctionState::~GDNCFunctionState() {
	// A coroutine whose signal never came: its frame goes with its state.
	if (frame != nullptr) {
		memdelete(frame);
	}
}

Variant GDNCFunctionState::_signal_callback(const Variant **p_args, GDExtensionInt p_argc, GDExtensionCallError &r_error) {
	r_error.error = GDEXTENSION_CALL_OK;
	gdnc::CoroutineFrame *running = claim_frame();
	if (running == nullptr) {
		return Variant();
	}
	// The last argument is this state, bound by await_begin(); the others are
	// the signal's: none gives null, one its value, more an Array.
	const GDExtensionInt count = p_argc - 1;
	if (count == 1) {
		gdnc::assign(running->await_result.get(), *p_args[0]);
	} else if (count > 1) {
		Array values;
		for (GDExtensionInt i = 0; i < count; i++) {
			values.push_back(*p_args[i]);
		}
		gdnc::assign(running->await_result.get(), Variant(values));
	} else {
		gdnc::clear(running->await_result.get());
	}
	// As GDScriptFunctionState::resume(): the instance may be gone (freeing
	// it normally clears this state first: gdnc::clear_suspended()).
	// The engine object, not ObjectDB::get_instance(): a godot-cpp wrapper
	// would slow the object's reference counting from then on.
	if (running->owner_id != 0 && gdextension_interface::object_get_instance_from_id(running->owner_id) == nullptr) {
#ifdef DEBUG_ENABLED
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed. Returning: Variant()",
				vformat("Resumed function '%s()' after await, but class instance is gone. At script: %s:%d", String::utf8(running->function_name), String::utf8(running->script_path), running->await_line));
#endif
		memdelete(running);
		frame = nullptr;
		return Variant();
	}
	running->suspended = false;
	running->resume(running);
	if (running->suspended) {
		return Variant(); // Waiting again; await_begin() connected the next signal.
	}
	const Variant result = std::move(running->result.get());
	memdelete(running);
	frame = nullptr;
	// emit_signal("completed", result) through its method bind, the name a
	// prebuilt Variant and the result passed as it is.
	static const GDExtensionMethodBindPtr emit = internal::get_method_bind(StringName("Object"), "emit_signal", 4047867050);
	static const gdnc::NameConstant *completed = gdnc::intern_name("completed");
	const Variant *args[] = { &completed->variant, &result };
	gdnc::LocalVariant emitted;
	GDExtensionCallError error;
	gdextension_interface::object_method_bind_call(emit, _owner, reinterpret_cast<GDExtensionConstVariantPtr *>(args), 2, &emitted.get(), &error);
	return Variant();
}

void GDNCFunctionState::clear() {
	const TypedArray<Dictionary> connections = get_incoming_connections();
	for (int64_t i = 0; i < connections.size(); i++) {
		const Dictionary connection = connections[i];
		Signal(connection["signal"]).disconnect(connection["callable"]);
	}
	if (frame != nullptr) {
		gdnc::CoroutineFrame *cleared = frame;
		frame = nullptr;
		memdelete(cleared);
	}
}

namespace gdnc {

namespace {

// Each instance's coroutines suspended at an await, for clear_suspended():
// a list through the frames (CoroutineFrame::waiting_previous and
// waiting_next), as GDScriptInstance's pending_func_states lists its
// states. Its head is in a slot of `heads`, numbered in the instance
// (InstanceHeader::waiting) so the instance stays the size it was; a slot
// is taken by the first waiting coroutine and given back by the last, so
// waiting and resuming allocate nothing once the table has grown. One lock
// for every list, as the interpreter takes its language's lock for its own.
std::mutex suspended_mutex;
std::vector<CoroutineFrame *> heads{ nullptr }; // Slot 0: none.
std::vector<uint32_t> free_slots;

InstanceHeader &header_of(CoroutineFrame *p_frame) {
	return *static_cast<InstanceHeader *>(p_frame->instance);
}

void remember_suspended(CoroutineFrame *p_frame) {
	if (p_frame->instance == nullptr || p_frame->waiting) {
		return;
	}
	std::lock_guard<std::mutex> lock(suspended_mutex);
	InstanceHeader &header = header_of(p_frame);
	if (header.waiting == 0) {
		if (free_slots.empty()) {
			header.waiting = uint32_t(heads.size());
			heads.push_back(nullptr);
		} else {
			header.waiting = free_slots.back();
			free_slots.pop_back();
		}
	}
	CoroutineFrame *&head = heads[header.waiting];
	p_frame->waiting_previous = nullptr;
	p_frame->waiting_next = head;
	if (head != nullptr) {
		head->waiting_previous = p_frame;
	}
	head = p_frame;
	p_frame->waiting = true;
}

// Takes `p_frame` off its instance's waiting list, if on it. Called with
// suspended_mutex held.
void unlink_suspended(CoroutineFrame *p_frame) {
	if (!p_frame->waiting) {
		return;
	}
	InstanceHeader &header = header_of(p_frame);
	if (p_frame->waiting_previous != nullptr) {
		p_frame->waiting_previous->waiting_next = p_frame->waiting_next;
	} else {
		heads[header.waiting] = p_frame->waiting_next;
	}
	if (p_frame->waiting_next != nullptr) {
		p_frame->waiting_next->waiting_previous = p_frame->waiting_previous;
	}
	if (heads[header.waiting] == nullptr) {
		free_slots.push_back(header.waiting);
		header.waiting = 0;
	}
	p_frame->waiting_previous = nullptr;
	p_frame->waiting_next = nullptr;
	p_frame->waiting = false;
}

} // namespace

void forget_suspended(CoroutineFrame *p_frame) {
	if (!p_frame->waiting) {
		return; // Only this frame's own thread puts it on a list.
	}
	std::lock_guard<std::mutex> lock(suspended_mutex);
	unlink_suspended(p_frame);
}

CoroutineFrame::~CoroutineFrame() {
	forget_suspended(this);
}

void clear_suspended(void *p_instance) {
	InstanceHeader &header = *static_cast<InstanceHeader *>(p_instance);
	if (header.waiting == 0) {
		return; // Only this instance's own coroutines add to its list, and none waits.
	}
	std::vector<CoroutineFrame *> frames;
	std::vector<Ref<GDNCFunctionState>> states; // Held while they clear: disconnecting may drop the last reference.
	{
		std::lock_guard<std::mutex> lock(suspended_mutex);
		if (header.waiting == 0) {
			return; // Its last waiting coroutine was resumed on another thread since.
		}
		for (CoroutineFrame *frame = heads[header.waiting]; frame != nullptr; frame = frame->waiting_next) {
			frames.push_back(frame);
		}
		for (CoroutineFrame *frame : frames) {
			frame->waiting = false;
			frame->waiting_previous = nullptr;
			frame->waiting_next = nullptr;
			// Taken from its state under the lock a resume takes it under
			// (GDNCFunctionState::claim_frame()), as GDScriptInstance's
			// destructor clears its states under the language's lock, which
			// GDScriptFunctionState::resume() checks them under.
			states.emplace_back(frame->state);
			frame->state->set_frame(nullptr);
		}
		heads[header.waiting] = nullptr;
		free_slots.push_back(header.waiting);
		header.waiting = 0;
	}
	for (size_t i = 0; i < frames.size(); i++) {
		// As GDScriptFunctionState::clear(): the connections, then the frame.
		states[i]->clear();
		memdelete(frames[i]);
	}
}

void run_coroutine(CoroutineFrame *p_frame, Variant *r_ret) {
	p_frame->resume(p_frame);
	if (!p_frame->suspended) {
		assign(*r_ret, std::move(p_frame->result.get()));
		memdelete(p_frame);
		return;
	}
	// Suspended: the caller gets the state (created by await_begin()), which
	// now owns the frame.
	assign(*r_ret, object_variant(p_frame->state->_owner));
}

bool is_function_state(const Variant &p_value) {
	return Object::cast_to<GDNCFunctionState>(existing_wrapper(held_object(p_value))) != nullptr;
}

bool await_begin(CoroutineFrame *p_frame, const Variant &p_operand, String &r_error) {
	// As OPCODE_AWAIT: a signal, or the `completed` signal of a coroutine's
	// state (compiled, or an interpreted script's), is awaited; a freed
	// object is an error; anything else is the result at once. The objects
	// are reached through the Signal, or the wrapper a state already has:
	// a new godot-cpp wrapper would slow an object's reference counting.
	std::optional<Signal> made; // For a state's `completed`; a Signal operand is read in place.
	Signal *awaited = nullptr; // Any Signal, even an empty one (Signal()): its connect fails.
	if (type_of(p_operand) == Variant::SIGNAL) {
		awaited = internal_pointer<Signal>(p_operand);
	} else if (type_of(p_operand) == Variant::OBJECT) {
		const GDExtensionObjectPtr object = held_object(p_operand);
		if (object == nullptr && is_freed(p_operand)) {
			r_error = "Trying to await on a freed object.";
			return false;
		}
		static const StringName interpreted_state("GDScriptFunctionState");
		if (object != nullptr && (Object::cast_to<GDNCFunctionState>(existing_wrapper(object)) != nullptr || object_is_class(object, interpreted_state))) {
			static const StringName completed("completed");
			awaited = &made.emplace(internal::get_object_instance_binding(object), completed);
		}
	}
	if (awaited == nullptr) {
		assign(p_frame->await_result.get(), p_operand);
		return false;
	}
	// The state's Variant, bound below, holds it. A new state's reference,
	// from the Ref memnew() gives, passes to that Variant (the Ref is never
	// destroyed); one awaiting again is held by the connection being
	// emitted, which resumed it.
	const bool created = p_frame->state == nullptr;
	LocalVariant held;
	if (created) {
		union Taken {
			Ref<GDNCFunctionState> ref;
			Taken() {}
			~Taken() {}
		} taken;
		new (&taken.ref) Ref<GDNCFunctionState>(memnew(GDNCFunctionState));
		p_frame->state = taken.ref.ptr();
		p_frame->state->set_frame(p_frame);
		object_result(p_frame->state->_owner, true, held.get());
	} else {
		object_result(p_frame->state->_owner, false, held.get());
	}
	GDNCFunctionState *state = p_frame->state;
	// The binding keeps the state, and so the frame, alive while waiting; the
	// one-shot connection drops it once the signal has fired. If the connect
	// fails (a freed object, an empty Signal, no such signal), the function
	// stops with the error, as the interpreter's does in a debug build: it
	// returns its type's empty value (construct_empty_value_for_data_type()),
	// or, resumed, completes with it. A state made for this await goes.
	// Callable.bind() through its builtin method, the state's Variant passed
	// as it is.
	static const GDExtensionPtrBuiltInMethod bind = internal::get_builtin_method(GDEXTENSION_VARIANT_TYPE_CALLABLE, "bind", 3224143119);
	static const StringName callback("_signal_callback");
	const Callable method(state, callback);
	Callable resume;
	const Variant *bound[] = { &held.get() };
	bind(method._native_ptr(), reinterpret_cast<GDExtensionConstTypePtr *>(bound), resume._native_ptr(), 1);
	if (awaited->connect(resume, Object::CONNECT_ONE_SHOT) != OK) {
		r_error = "Error connecting to signal: " + String(awaited->get_name()) + " during await.";
		if (created) {
			state->set_frame(nullptr);
			p_frame->state = nullptr;
		}
		return false;
	}
	remember_suspended(p_frame);
	return true;
}

} // namespace gdnc

// The frame to resume, taken off its instance's waiting list, or null if
// it is gone: freed with its instance (gdnc::clear_suspended(), perhaps on
// another thread) or never there.
gdnc::CoroutineFrame *GDNCFunctionState::claim_frame() {
	std::lock_guard<std::mutex> lock(gdnc::suspended_mutex);
	if (frame != nullptr) {
		// Running, not waiting: freeing the instance from inside the function
		// leaves its frame alone (resume() takes the state off instances_list).
		gdnc::unlink_suspended(frame);
	}
	return frame;
}
