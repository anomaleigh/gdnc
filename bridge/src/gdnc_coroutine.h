// GDNCFunctionState: a suspended compiled coroutine, as GDScriptFunctionState
// is for the interpreter.
//
// A compiled function that awaits a signal (or a coroutine) returns one of
// these to its caller, who may await it in turn: it emits `completed` with the
// function's return value when the function finishes. It owns the
// coroutine's frame (gdnc::CoroutineFrame) until then, and resumes it when
// the awaited signal arrives.

#pragma once

#include "gdnc_runtime.h"

#include <godot_cpp/classes/ref_counted.hpp>

class GDNCFunctionState : public godot::RefCounted {
	GDCLASS(GDNCFunctionState, godot::RefCounted)

	gdnc::CoroutineFrame *frame = nullptr;
	// In a release build, the state an await that could not connect gave the
	// frame to, which this one completes with (gdnc::await_object()).
	godot::Ref<GDNCFunctionState> successor;
	// The interpreter makes a state at every await; this one stands for the
	// frame's `suspension`-th (CoroutineFrame::suspensions): 1 for a call's
	// state, the one it took the frame at for a successor. A call of
	// _signal_callback resumes the frame only there.
	uint32_t suspension = 1;
	// Cleared while waiting (its instance freed, its script reloaded): the
	// function, script and line, for the error a later resume reports, as
	// GDScriptFunctionState keeps its own.
	bool cleared = false;
	const char *cleared_function = "";
	const char *cleared_path = "";
	int cleared_line = 0;

	enum class Claim {
		RESUME, // `r_frame` waits there: taken off the waiting lists.
		FINISHED, // That state's function went on past it, or returned.
		GONE, // Cleared, or running.
	};
	explicit GDNCFunctionState(godot::GodotObject *p_object) :
			godot::RefCounted(p_object) {}
	Claim claim_frame(uint32_t p_suspension, gdnc::CoroutineFrame *&r_frame, const char *&r_function, const char *&r_path, int &r_line);
	// The frame finished with: `frame` cleared, before it is freed.
	void drop_frame();

protected:
	static void _bind_methods();

public:
	GDNCFunctionState() = default;
	// As memnew(GDNCFunctionState), without the class name godot-cpp makes
	// and the cast it checks for each: every await that waits makes one.
	// It has one reference, the caller's: a Ref made of it adds another.
	static GDNCFunctionState *make();
	~GDNCFunctionState();

	void set_frame(gdnc::CoroutineFrame *p_frame) { frame = p_frame; }
	void set_suspension(uint32_t p_suspension) { suspension = p_suspension; }
	void set_successor(const godot::Ref<GDNCFunctionState> &p_state) { successor = p_state; }
	// The function finished, called as its body returns
	// (gdnc::CoroutineFinish): its result into the resumer's, then
	// `completed` emitted with it.
	void finish(gdnc::CoroutineRun &p_run);
	// Its waiting frame `p_frame` taken by a clear (gdnc::clear_suspended(),
	// cancel_suspended()), under the lock a resume claims it under.
	void set_cleared(const gdnc::CoroutineFrame *p_frame);

	// As print() and str() write the interpreter's GDScriptFunctionState
	// (Object::to_string()), which an extension class cannot be named.
	godot::String _to_string() const { return "<GDScriptFunctionState#" + godot::String::num_int64(int64_t(get_instance_id())) + ">"; }

	// GDScriptFunctionState::clear(): the signals connected to this state
	// disconnected, and the frame (the function's locals) freed.
	void clear();

	// GDScriptFunctionState::_signal_callback(), called by hand: the last
	// argument must be a function state, the others are the await's
	// result; resumes the coroutine at this state's await (resume()).
	godot::Variant _signal_callback(const godot::Variant **p_args, GDExtensionInt p_argc, GDExtensionCallError &r_error);

	// GDScriptFunctionState::resume(): the coroutine resumed at its
	// `p_suspension`-th await with the `p_count` values of `p_args` as the
	// await's result (none gives null, one its value, more an Array), if it
	// still waits there. Writes the function's result, or, if it waits
	// again, the state, into `r_ret` (nil on failure). Called by the
	// awaited signal's connection (ResumeCallable in gdnc_coroutine.cpp,
	// with this state bound last), into the engine's return value.
	void resume(const godot::Variant **p_args, GDExtensionInt p_count, uint32_t p_suspension, godot::Variant &r_ret);
};
