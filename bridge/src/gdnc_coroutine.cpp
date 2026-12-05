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

#include <atomic>
#include <mutex>
#include <unordered_map>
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
	if (frame == nullptr) {
		return Variant();
	}
	// The last argument is this state, bound by await_begin(); the others are
	// the signal's: none gives null, one its value, more an Array.
	const GDExtensionInt count = p_argc - 1;
	if (count == 1) {
		gdnc::assign(frame->await_result.get(), *p_args[0]);
	} else if (count > 1) {
		Array values;
		for (GDExtensionInt i = 0; i < count; i++) {
			values.push_back(*p_args[i]);
		}
		gdnc::assign(frame->await_result.get(), Variant(values));
	} else {
		gdnc::clear(frame->await_result.get());
	}
	// As GDScriptFunctionState::resume(): the instance may be gone (freeing
	// it normally clears this state first: gdnc::clear_suspended()).
	// The engine object, not ObjectDB::get_instance(): a godot-cpp wrapper
	// would slow the object's reference counting from then on.
	if (frame->owner_id != 0 && gdextension_interface::object_get_instance_from_id(frame->owner_id) == nullptr) {
#ifdef DEBUG_ENABLED
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed. Returning: Variant()",
				vformat("Resumed function '%s()' after await, but class instance is gone. At script: %s:%d", String::utf8(frame->function_name), String::utf8(frame->script_path), frame->await_line));
#endif
		memdelete(frame);
		frame = nullptr;
		return Variant();
	}
	gdnc::CoroutineFrame *running = frame;
	// Running, not waiting: freeing the instance from inside the function
	// leaves its frame alone (resume() takes the state off instances_list).
	gdnc::forget_suspended(running);
	running->suspended = false;
	running->resume(running);
	if (running->suspended) {
		return Variant(); // Waiting again; await_begin() connected the next signal.
	}
	const Variant result = std::move(running->result.get());
	memdelete(running);
	frame = nullptr;
	static const StringName completed("completed");
	emit_signal(completed, result);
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
// Each instance's coroutines suspended at an await (GDScriptInstance's
// pending_func_states), for clear_suspended(); `suspended_count` lets
// freeing an instance skip the lock while none waits.
std::mutex suspended_mutex;
std::unordered_multimap<void *, CoroutineFrame *> suspended;
std::atomic<size_t> suspended_count{ 0 };

void remember_suspended(CoroutineFrame *p_frame) {
	if (p_frame->instance == nullptr || p_frame->waiting) {
		return;
	}
	std::lock_guard<std::mutex> lock(suspended_mutex);
	suspended.emplace(p_frame->instance, p_frame);
	suspended_count.fetch_add(1, std::memory_order_relaxed);
	p_frame->waiting = true;
}
} // namespace

void forget_suspended(CoroutineFrame *p_frame) {
	if (!p_frame->waiting) {
		return;
	}
	std::lock_guard<std::mutex> lock(suspended_mutex);
	auto [first, last] = suspended.equal_range(p_frame->instance);
	for (auto it = first; it != last; ++it) {
		if (it->second == p_frame) {
			suspended.erase(it);
			suspended_count.fetch_sub(1, std::memory_order_relaxed);
			break;
		}
	}
	p_frame->waiting = false;
}

CoroutineFrame::~CoroutineFrame() {
	forget_suspended(this);
}

void clear_suspended(void *p_instance) {
	if (suspended_count.load(std::memory_order_relaxed) == 0) {
		return;
	}
	std::vector<CoroutineFrame *> frames;
	{
		std::lock_guard<std::mutex> lock(suspended_mutex);
		auto [first, last] = suspended.equal_range(p_instance);
		for (auto it = first; it != last; ++it) {
			it->second->waiting = false;
			frames.push_back(it->second);
		}
		suspended.erase(first, last);
		suspended_count.fetch_sub(frames.size(), std::memory_order_relaxed);
	}
	for (CoroutineFrame *frame : frames) {
		// Held while it clears: disconnecting may drop its last reference.
		const Ref<GDNCFunctionState> state(frame->state);
		state->clear();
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
	*r_ret = Ref<GDNCFunctionState>(p_frame->state);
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
	Signal awaited;
	bool is_signal = false; // Any Signal, even an empty one (Signal()): its connect fails.
	if (type_of(p_operand) == Variant::SIGNAL) {
		awaited = p_operand;
		is_signal = true;
	} else if (type_of(p_operand) == Variant::OBJECT) {
		const GDExtensionObjectPtr object = held_object(p_operand);
		if (object == nullptr && is_freed(p_operand)) {
			r_error = "Trying to await on a freed object.";
			return false;
		}
		static const StringName interpreted_state("GDScriptFunctionState");
		if (object != nullptr && (Object::cast_to<GDNCFunctionState>(existing_wrapper(object)) != nullptr || object_is_class(object, interpreted_state))) {
			static const StringName completed("completed");
			awaited = Signal(internal::get_object_instance_binding(object), completed);
			is_signal = true;
		}
	}
	if (!is_signal) {
		assign(p_frame->await_result.get(), p_operand);
		return false;
	}
	Ref<GDNCFunctionState> state;
	const bool created = p_frame->state == nullptr;
	if (created) {
		state.instantiate();
		state->set_frame(p_frame);
		p_frame->state = state.ptr();
	} else {
		state = Ref<GDNCFunctionState>(p_frame->state);
	}
	// The binding keeps the state, and so the frame, alive while waiting; the
	// one-shot connection drops it once the signal has fired. If the connect
	// fails (a freed object, an empty Signal, no such signal), the function
	// stops with the error, as the interpreter's does in a debug build: it
	// returns its type's empty value (construct_empty_value_for_data_type()),
	// or, resumed, completes with it. A state made for this await goes.
	static const StringName callback("_signal_callback");
	const Callable resume = Callable(state.ptr(), callback).bind(state);
	if (awaited.connect(resume, Object::CONNECT_ONE_SHOT) != OK) {
		r_error = "Error connecting to signal: " + String(awaited.get_name()) + " during await.";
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
