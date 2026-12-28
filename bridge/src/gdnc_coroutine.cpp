// Compiled coroutines: gdnc::run_coroutine(), gdnc::await_begin() and
// GDNCFunctionState. See gdnc_coroutine.h and ScriptEmitter::emit_coroutine().

#include "gdnc_coroutine.h"

#include "gdnc_debugger.h"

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

// As godot-cpp's Wrapped constructor and _postinitialize(), but for its
// signals' lock (construct_with_signal_lock()): threads may await one state.
GDNCFunctionState *GDNCFunctionState::make() {
	GodotObject *object = gdnc::construct_with_signal_lock(RefCounted::get_class_static());
	GDNCFunctionState *state = new (DefaultAllocator{}) GDNCFunctionState(object);
	state->init_ref();
	gdextension_interface::object_set_instance(object, get_class_static()._native_ptr(), state);
	gdextension_interface::object_set_instance_binding(object, gdextension_interface::token, state, &_gde_binding_callbacks);
	return state;
}

GDNCFunctionState::~GDNCFunctionState() {
	// A coroutine whose signal never came: its frame goes with its state.
	if (frame != nullptr) {
		delete frame;
	}
}

Variant GDNCFunctionState::_signal_callback(const Variant **p_args, GDExtensionInt p_argc, GDExtensionCallError &r_error) {
	r_error.error = GDEXTENSION_CALL_OK;
	if (p_argc == 0) {
		r_error.error = GDEXTENSION_CALL_ERROR_TOO_FEW_ARGUMENTS;
		r_error.expected = 1;
		return Variant();
	}
	// Ref<GDScriptFunctionState>(last): a function state, compiled or interpreted.
	const Variant &last = *p_args[p_argc - 1];
	if (!gdnc::is_function_state(last)) {
		r_error.error = GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT;
		r_error.argument = int32_t(p_argc - 1);
		r_error.expected = Variant::OBJECT;
		return Variant();
	}
	Variant result;
	resume(p_args, p_argc - 1, suspension, result);
	return result;
}

void GDNCFunctionState::resume(const Variant **p_args, GDExtensionInt p_count, uint32_t p_suspension, Variant &r_ret) {
	// Whatever the caller's Variant held goes, as when the result is
	// assigned: every path below leaves its result there, nil on failure.
	gdnc::clear(r_ret);
	gdnc::CoroutineFrame *running = nullptr;
	const char *function = "";
	const char *path = "";
	int line = 0;
	switch (claim_frame(p_suspension, running, function, path, line)) {
		case Claim::RESUME:
			break;
		case Claim::FINISHED:
			// That await's state has resumed, its `function` cleared (ERR_FAIL_NULL_V()).
			_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Parameter \"function\" is null.");
			return;
		case Claim::GONE:
			// Cleared, or running: off the script's list.
#ifdef DEBUG_ENABLED
			_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed. Returning: Variant()",
					vformat("Resumed function '%s()' after await, but script is gone. At script: %s:%d", String::utf8(function), String::utf8(path), line));
#endif
			return;
	}
	if (p_count == 1) {
		gdnc::assign(running->await_result.get(), *p_args[0]);
	} else if (p_count > 1) {
		Array values;
		for (GDExtensionInt i = 0; i < p_count; i++) {
			values.push_back(*p_args[i]);
		}
		gdnc::assign(running->await_result.get(), Variant(values));
	} else {
		gdnc::clear(running->await_result.get());
	}
	// The instance may be gone (freeing it normally clears this state
	// first: gdnc::clear_suspended()).
	// The engine object, not ObjectDB::get_instance(): a godot-cpp wrapper
	// would slow the object's reference counting from then on.
	if (running->owner_id != 0 && gdextension_interface::object_get_instance_from_id(running->owner_id) == nullptr) {
#ifdef DEBUG_ENABLED
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed. Returning: Variant()",
				vformat("Resumed function '%s()' after await, but class instance is gone. At script: %s:%d", String::utf8(running->function_name), String::utf8(running->script_path), running->await_line));
#endif
		drop_frame();
		delete running;
		return;
	}
	gdnc::CoroutineRun run{ this, running, r_ret };
	running->run = &run;
	running->resume(running);
	if (run.stopped == gdnc::CoroutineStop::WAITING) {
		// Connected to the next signal: the frame is not this run's any
		// more. The interpreter's resume() returns the new await's state.
		gdnc::object_result(_owner, false, r_ret);
	} else if (run.stopped == gdnc::CoroutineStop::RETURNED) {
		// Freed after `completed` (finish()), as the interpreter destroys
		// its stack after emitting it: its callers resume while the
		// variables hold.
		delete running;
	}
}

void GDNCFunctionState::finish(gdnc::CoroutineRun &p_run) {
	if (p_run.stopped == gdnc::CoroutineStop::HANDED_ON) {
		// An await that could not connect, in a release build: the function
		// completes with the state that took its frame (await_object()).
		p_run.result = successor;
		successor.unref();
	} else {
		gdnc::assign(p_run.result, std::move(p_run.frame->result.get()));
		drop_frame();
	}
#ifdef DEBUG_ENABLED
	// The interpreter's profiler takes the function's time before this.
	if (unlikely(gdnc::profiling)) {
		static_cast<gdnc::DebugFrame *>(gdnc::stack_top)->count_call();
	}
#endif
	// emit_signal("completed", result) through its method bind, the name a
	// prebuilt Variant and the result passed as it is.
	static const GDExtensionMethodBindPtr emit = internal::get_method_bind(StringName("Object"), "emit_signal", 4047867050);
	static const gdnc::NameConstant *completed = gdnc::intern_name("completed");
	const Variant *args[] = { &completed->variant, &p_run.result };
	gdnc::LocalVariant emitted;
	GDExtensionCallError error;
	gdextension_interface::object_method_bind_call(emit, _owner, reinterpret_cast<GDExtensionConstVariantPtr *>(args), 2, &emitted.get(), &error);
}

void GDNCFunctionState::set_cleared(const gdnc::CoroutineFrame *p_frame) {
	frame = nullptr;
	cleared = true;
	cleared_function = p_frame->function_name;
	cleared_path = p_frame->script_path;
	cleared_line = p_frame->await_line;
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
		delete cleared;
	}
}

namespace gdnc {

namespace {

// The method an await connects its signal to, in place of the interpreter's
// Callable(state, "_signal_callback") and bound with the state as that is:
// it shows as that Callable does (in the engine's message when the connect
// fails, and in the signal's connections), where a Callable of
// GDNCFunctionState's method would show that class's name.
// Made through the extension interface, not as a godot-cpp CallableCustom,
// for which the engine calls back to learn what its defaults already say:
//   - valid: the state lives as long as the callable, held by the Variant
//     bound with it;
//   - equal only to itself, and hashed so: each await's is its own, as the
//     interpreter's state for each await is, so one whose signal never came
//     (resumed by hand) does not stop the function connecting to that
//     signal again.
struct ResumeCallable {
	GDNCFunctionState *state;
	uint32_t suspension; // The frame's await this connection resumes (CoroutineFrame::suspensions).

	// The bound Variant keeps the state alive. Its first suspension has
	// a constant generation, even if the callable is saved and used later.
	static void first(void *p_self, const GDExtensionConstVariantPtr *p_args, GDExtensionInt p_argc, GDExtensionVariantPtr r_return, GDExtensionCallError *r_error) {
		r_error->error = GDEXTENSION_CALL_OK;
		static_cast<GDNCFunctionState *>(p_self)->resume((const Variant **)p_args, p_argc - 1, 1, *static_cast<Variant *>(r_return));
	}

	static void call(void *p_self, const GDExtensionConstVariantPtr *p_args, GDExtensionInt p_argc, GDExtensionVariantPtr r_return, GDExtensionCallError *r_error) {
		const ResumeCallable *self = static_cast<const ResumeCallable *>(p_self);
		r_error->error = GDEXTENSION_CALL_OK;
		self->state->resume((const Variant **)p_args, p_argc - 1, self->suspension, *static_cast<Variant *>(r_return));
	}

	static void destroy(void *p_self) { delete static_cast<ResumeCallable *>(p_self); }

	static void to_string(void *, GDExtensionBool *r_is_valid, GDExtensionStringPtr r_out) {
		*static_cast<String *>(r_out) = "GDScriptFunctionState::_signal_callback";
		*r_is_valid = true;
	}

	// As Callable(state, "_signal_callback")'s: the method takes any number.
	static GDExtensionInt argument_count(void *, GDExtensionBool *r_is_valid) {
		*r_is_valid = true;
		return 0;
	}
};

// The callable of `p_state`'s await `p_suspension`, into `r_callable` (uninitialised).
void make_resume_callable(GDNCFunctionState *p_state, uint32_t p_suspension, GDExtensionUninitializedTypePtr r_callable) {
	static const char token = 0; // Not godot-cpp's own, by which its get_custom() would take this for a CallableCustom.
	GDExtensionCallableCustomInfo2 info = {};
	if (p_suspension == 1) {
		info.callable_userdata = p_state;
		info.call_func = &ResumeCallable::first;
	} else {
		info.callable_userdata = new ResumeCallable{ p_state, p_suspension };
		info.call_func = &ResumeCallable::call;
		info.free_func = &ResumeCallable::destroy;
	}
	info.token = const_cast<char *>(&token);
	info.object_id = p_state->get_instance_id();
	info.to_string_func = &ResumeCallable::to_string;
	info.get_argument_count_func = &ResumeCallable::argument_count;
	gdextension_interface::callable_custom_create2(r_callable, &info);
}

// Each instance's coroutines suspended at an await, for clear_suspended():
// a list through the frames (CoroutineFrame::waiting_previous and
// waiting_next), as GDScriptInstance's pending_func_states lists its
// states. Its head is in a slot of `heads`, numbered in the instance
// (InstanceHeader::waiting) so the instance stays the size it was; a slot
// is taken by the first waiting coroutine and given back by the last, so
// waiting and resuming allocate nothing once the table has grown. One lock
// for every list, as the interpreter takes its language's lock for its own.
// Every waiting frame is also on one list of all (`listed_head`), as each
// GDScript's pending_func_states lists its functions' states, for a
// script's reload (cancel_suspended()).
std::mutex suspended_mutex;
std::vector<CoroutineFrame *> heads{ nullptr }; // Slot 0: none.
std::vector<uint32_t> free_slots;

InstanceHeader &header_of(CoroutineFrame *p_frame) {
	return *static_cast<InstanceHeader *>(p_frame->instance);
}

CoroutineFrame *listed_head = nullptr; // Every waiting frame, newest first (CoroutineFrame::listed_next).

void remember_suspended(CoroutineFrame *p_frame) {
	if (p_frame->waiting.load(std::memory_order_relaxed)) {
		return;
	}
	std::lock_guard<std::mutex> lock(suspended_mutex);
	p_frame->listed_previous = nullptr;
	p_frame->listed_next = listed_head;
	if (listed_head != nullptr) {
		listed_head->listed_previous = p_frame;
	}
	listed_head = p_frame;
	if (p_frame->instance != nullptr) {
		InstanceHeader &header = header_of(p_frame);
		uint32_t slot = header.waiting.load(std::memory_order_relaxed);
		if (slot == 0) {
			if (free_slots.empty()) {
				slot = uint32_t(heads.size());
				heads.push_back(nullptr);
			} else {
				slot = free_slots.back();
				free_slots.pop_back();
			}
			header.waiting.store(slot, std::memory_order_relaxed);
		}
		CoroutineFrame *&head = heads[slot];
		p_frame->waiting_previous = nullptr;
		p_frame->waiting_next = head;
		if (head != nullptr) {
			head->waiting_previous = p_frame;
		}
		head = p_frame;
	}
	p_frame->waiting.store(true, std::memory_order_relaxed);
}

// Takes `p_frame` off the waiting lists, if on them. Called with
// suspended_mutex held.
void unlink_suspended(CoroutineFrame *p_frame) {
	if (!p_frame->waiting.load(std::memory_order_relaxed)) {
		return;
	}
	if (p_frame->listed_previous != nullptr) {
		p_frame->listed_previous->listed_next = p_frame->listed_next;
	} else {
		listed_head = p_frame->listed_next;
	}
	if (p_frame->listed_next != nullptr) {
		p_frame->listed_next->listed_previous = p_frame->listed_previous;
	}
	p_frame->listed_previous = nullptr;
	p_frame->listed_next = nullptr;
	if (p_frame->instance != nullptr) {
		InstanceHeader &header = header_of(p_frame);
		const uint32_t slot = header.waiting.load(std::memory_order_relaxed);
		if (p_frame->waiting_previous != nullptr) {
			p_frame->waiting_previous->waiting_next = p_frame->waiting_next;
		} else {
			heads[slot] = p_frame->waiting_next;
		}
		if (p_frame->waiting_next != nullptr) {
			p_frame->waiting_next->waiting_previous = p_frame->waiting_previous;
		}
		if (heads[slot] == nullptr) {
			free_slots.push_back(slot);
			header.waiting.store(0, std::memory_order_relaxed);
		}
		p_frame->waiting_previous = nullptr;
		p_frame->waiting_next = nullptr;
	}
	p_frame->waiting.store(false, std::memory_order_relaxed);
}

// Takes waiting `p_frame` off the lists and from its state, into
// `r_frames` and `r_states` (which hold the states while they clear:
// disconnecting may drop the last reference). Called with suspended_mutex
// held, the lock a resume claims its frame under
// (GDNCFunctionState::claim_frame()), as GDScript clears its states under
// the language's lock, which GDScriptFunctionState::resume() checks them
// under. A state whose last reference has gone on another thread, its
// destructor waiting for this lock, cannot be held: it is only unlinked,
// and its destructor frees the frame. (GDScriptInstance's destructor takes
// a Ref of such a state too, and would call clear() on null.)
void take_suspended(CoroutineFrame *p_frame, std::vector<CoroutineFrame *> &r_frames, std::vector<Ref<GDNCFunctionState>> &r_states) {
	unlink_suspended(p_frame);
	Ref<GDNCFunctionState> state(p_frame->state);
	if (state.is_null()) {
		return;
	}
	r_frames.push_back(p_frame);
	r_states.push_back(state);
	state->set_cleared(p_frame);
}

} // namespace

void forget_suspended(CoroutineFrame *p_frame) {
	if (!p_frame->waiting.load(std::memory_order_relaxed)) {
		return; // Only this frame's own thread puts it on a list.
	}
	std::lock_guard<std::mutex> lock(suspended_mutex);
	unlink_suspended(p_frame);
}

CoroutineFrame::~CoroutineFrame() {
	forget_suspended(this);
}

void CoroutineFrame::copy_into(CoroutineFrame &r_copy) const {
	r_copy.resume = resume;
	r_copy.resume_point = resume_point;
	assign(r_copy.await_result.get(), await_result.get());
	assign(r_copy.result.get(), result.get());
	r_copy.argc = argc;
	r_copy.instance = instance;
	r_copy.function_name = function_name;
	r_copy.script_path = script_path;
	r_copy.await_line = await_line;
}

void clear_suspended(void *p_instance) {
	InstanceHeader &header = *static_cast<InstanceHeader *>(p_instance);
	// Without the lock first: only this instance's own coroutines add to its
	// list, and none waits; one resuming on another thread only empties it.
	if (header.waiting.load(std::memory_order_relaxed) == 0) {
		return;
	}
	std::vector<CoroutineFrame *> frames;
	std::vector<Ref<GDNCFunctionState>> states;
	{
		std::lock_guard<std::mutex> lock(suspended_mutex);
		// Until the last is taken, which gives the list's slot back (0: none;
		// it may be 0 already if they resumed on another thread since).
		while (const uint32_t slot = header.waiting.load(std::memory_order_relaxed)) {
			take_suspended(heads[slot], frames, states);
		}
	}
	for (size_t i = 0; i < frames.size(); i++) {
		// As GDScriptFunctionState::clear(): the connections, then the frame.
		states[i]->clear();
		delete frames[i];
	}
}

void cancel_suspended(const ClassInfo *p_class) {
	std::vector<CoroutineFrame *> frames;
	std::vector<Ref<GDNCFunctionState>> states;
	{
		std::lock_guard<std::mutex> lock(suspended_mutex);
		for (CoroutineFrame *frame = listed_head; frame != nullptr;) {
			CoroutineFrame *next = frame->listed_next;
			if (frame->declared_by == p_class) {
				take_suspended(frame, frames, states);
			}
			frame = next;
		}
	}
	for (size_t i = 0; i < frames.size(); i++) {
		states[i]->clear();
#ifdef DEBUG_ENABLED
		WARN_PRINT(vformat("Canceling suspended execution of \"%s\" due to a script reload.", String::utf8(frames[i]->function_name)));
#endif
		delete frames[i];
	}
}

void finish_coroutine(CoroutineRun &p_run) {
	p_run.state->finish(p_run);
}

void run_coroutine(CoroutineFrame *p_frame, Variant *r_ret) {
	p_frame->resume(p_frame);
	// The function's result, or, suspended, its state (await_object() put
	// it there), which owns the frame's copy that resumes.
	assign(*r_ret, std::move(p_frame->result.get()));
}

bool is_function_state(const Variant &p_value) {
	const GDExtensionObjectPtr object = held_object(p_value);
	static const StringName interpreted_state("GDScriptFunctionState");
	return object != nullptr && (Object::cast_to<GDNCFunctionState>(existing_wrapper(object)) != nullptr || object_is_class(object, interpreted_state));
}

void hand_out_object(Variant &r_value) {
	const GDExtensionObjectPtr object = held_object(r_value);
	if (object == nullptr || Object::cast_to<GDNCFunctionState>(existing_wrapper(object)) == nullptr) {
		return;
	}
	if (const Variant *waiter = interpreted_waiter()) {
		static const StringName wait("wait");
		static const StringName completed("completed");
		assign(r_value, Variant(*waiter).call(wait, Signal(internal::get_object_instance_binding(object), completed)));
	}
}

static Await suspend_signal(CoroutineFrame *p_frame, Signal *awaited, GDExtensionObjectPtr p_owner, const StringName *p_name, String &r_error);

Await await_signal(CoroutineFrame *p_frame, GDExtensionObjectPtr p_owner, const StringName &p_name, String &r_error) {
	return suspend_signal(p_frame, nullptr, p_owner, &p_name, r_error);
}

Await await_object(CoroutineFrame *p_frame, const Variant &p_operand, String &r_error) {
	// As OPCODE_AWAIT: a signal, or the `completed` signal of a coroutine's
	// state (compiled, or an interpreted script's), is awaited; a freed
	// object is an error; any other object is the result at once. The objects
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
			return Await::FAILED;
		}
		if (is_function_state(p_operand)) {
			static const StringName completed("completed");
			awaited = &made.emplace(internal::get_object_instance_binding(object), completed);
		}
	}
	if (awaited == nullptr) {
		assign(p_frame->await_result.get(), p_operand);
		return Await::READY;
	}
	return suspend_signal(p_frame, awaited, nullptr, nullptr, r_error);
}

// Signal::connect() looks up the object by ID, then calls Object::connect().
// A signal declared on self already has its receiver and interned name.
static Error connect_self(GDExtensionObjectPtr p_owner, const StringName &p_name, const Callable &p_resume) {
	static const GDExtensionMethodBindPtr connect = internal::get_method_bind(StringName("Object"), "connect", 1518946055);
	if (!connect || !p_owner) {
		return ERR_UNCONFIGURED;
	}
	const int64_t flags = Object::CONNECT_ONE_SHOT;
	const void *args[] = { &p_name, &p_resume, &flags };
	int64_t result = FAILED;
	gdextension_interface::object_method_bind_ptrcall(connect, p_owner, args, &result);
	return Error(result);
}

static Await suspend_signal(CoroutineFrame *p_frame, Signal *awaited, GDExtensionObjectPtr p_owner, const StringName *p_name, String &r_error) {
	// The state's Variant, bound below, holds it. A new state's reference,
	// the one make() gives it with, passes to that Variant; one awaiting
	// again is held by the connection being emitted, which resumed it.
	const bool created = p_frame->state == nullptr;
	// The frame that waits: at the first suspension, a copy of the caller's
	// stack frame (CoroutineFrame::clone()); after, the copy itself.
	CoroutineFrame *waiting = created ? p_frame->clone() : p_frame;
	// A new state is held by the stack frame's result, which run_coroutine()
	// gives the caller (the function has not returned, so it is empty).
	LocalVariant held;
	Variant &state_variant = created ? p_frame->result.get() : held.get();
	if (created) {
		p_frame->state = GDNCFunctionState::make(); // For run_coroutine(), which returns it.
		waiting->state = p_frame->state;
		waiting->state->set_frame(waiting);
		// Read at the first suspension, before a signal can resume the frame,
		// not by every call: only a suspended frame needs it.
		waiting->owner_id = waiting->instance != nullptr ? uint64_t(gdextension_interface::object_get_instance_id(header_of(waiting).owner.object())) : 0;
		object_result(p_frame->state->_owner, true, state_variant);
	} else {
		object_result(p_frame->state->_owner, false, state_variant);
	}
	GDNCFunctionState *state = p_frame->state;
	waiting->suspensions++;
	// The binding keeps the state, and so the frame, alive while waiting; the
	// one-shot connection drops it once the signal has fired. If the connect
	// fails (a freed object, an empty Signal, no such signal), the function
	// stops with the error, as the interpreter's does in a debug build: it
	// returns its type's empty value (construct_empty_value_for_data_type()),
	// or, resumed, completes with it. A state made for this await goes.
	// Callable.bind() through its builtin method, the state's Variant passed
	// as it is.
	static const GDExtensionPtrBuiltInMethod bind = internal::get_builtin_method(GDEXTENSION_VARIANT_TYPE_CALLABLE, "bind", 3224143119);
	union Made {
		Callable callable;
		Made() {}
		~Made() { callable.~Callable(); }
	} method;
	make_resume_callable(state, waiting->suspensions, &method.callable);
	Callable resume;
	const Variant *bound[] = { &state_variant };
	bind(method.callable._native_ptr(), reinterpret_cast<GDExtensionConstTypePtr *>(bound), resume._native_ptr(), 1);
	// Everything the frame needs to wait is done before the connect, as
	// OPCODE_AWAIT lists its state before it connects: once connected, a
	// signal emitted on another thread may resume the frame at once.
	if (p_frame->run != nullptr) {
		p_frame->run->stopped = CoroutineStop::WAITING;
	}
	remember_suspended(waiting);
	if ((awaited ? awaited->connect(resume, Object::CONNECT_ONE_SHOT) : connect_self(p_owner, *p_name, resume)) != OK) {
#ifdef DEBUG_ENABLED
		r_error = "Error connecting to signal: " + String(awaited ? awaited->get_name() : *p_name) + " during await.";
		forget_suspended(waiting);
		if (p_frame->run != nullptr) {
			p_frame->run->stopped = CoroutineStop::RETURNED; // With the error's empty value.
		}
		if (created) {
			state->set_frame(nullptr);
			p_frame->state = nullptr;
			delete waiting;
			clear(state_variant);
		}
		return Await::FAILED;
#else
		// As Godot's release interpreter, whose OPCODE_AWAIT makes its state
		// before the connect and reports nothing: the function ends with that
		// state as its result, and nothing resumes it. A first call returns
		// it (run_coroutine()); a resumed one completes with a new state,
		// which takes the frame (GDNCFunctionState::_signal_callback()).
		if (!created) {
			Ref<GDNCFunctionState> fresh;
			fresh.instantiate();
			state->set_frame(nullptr);
			fresh->set_frame(p_frame);
			fresh->set_suspension(p_frame->suspensions);
			p_frame->state = fresh.ptr();
			state->set_successor(fresh);
			p_frame->run->stopped = CoroutineStop::HANDED_ON;
		}
#endif
	}
	return Await::SUSPENDED;
}

} // namespace gdnc

// Whether the frame waits at its `p_suspension`-th await, as
// GDScriptFunctionState::resume() checks its state under the language's
// lock: if so it is taken off the waiting lists (RESUME). FINISHED: the
// interpreter's state for that await has resumed, or the function
// returned. GONE: cleared (gdnc::clear_suspended(), cancel_suspended(),
// perhaps on another thread) or running, with the function, script and
// line for the error.
GDNCFunctionState::Claim GDNCFunctionState::claim_frame(uint32_t p_suspension, gdnc::CoroutineFrame *&r_frame, const char *&r_function, const char *&r_path, int &r_line) {
	std::lock_guard<std::mutex> lock(gdnc::suspended_mutex);
	if (frame == nullptr) {
		r_function = cleared_function;
		r_path = cleared_path;
		r_line = cleared_line;
		return cleared ? Claim::GONE : Claim::FINISHED;
	}
	if (frame->suspensions != p_suspension) {
		return Claim::FINISHED;
	}
	if (!frame->waiting.load(std::memory_order_relaxed)) {
		r_function = frame->function_name;
		r_path = frame->script_path;
		r_line = frame->await_line;
		return Claim::GONE;
	}
	gdnc::unlink_suspended(frame);
	r_frame = frame;
	return Claim::RESUME;
}

// Under the lock claim_frame() reads `frame` under: a resume of this state
// on another thread (_signal_callback called by hand) finds no frame, not
// one being freed.
void GDNCFunctionState::drop_frame() {
	std::lock_guard<std::mutex> lock(gdnc::suspended_mutex);
	frame = nullptr;
}
