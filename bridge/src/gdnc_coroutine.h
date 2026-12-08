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

	gdnc::CoroutineFrame *claim_frame();

protected:
	static void _bind_methods();

public:
	~GDNCFunctionState();

	void set_frame(gdnc::CoroutineFrame *p_frame) { frame = p_frame; }

	// As print() and str() write the interpreter's GDScriptFunctionState
	// (Object::to_string()), which an extension class cannot be named.
	godot::String _to_string() const { return "<GDScriptFunctionState#" + godot::String::num_int64(int64_t(get_instance_id())) + ">"; }

	// GDScriptFunctionState::clear(): the signals connected to this state
	// disconnected, and the frame (the function's locals) freed.
	void clear();

	// Connected to the awaited signal (with this state bound last): resumes
	// the coroutine with the signal's arguments as the await's result.
	godot::Variant _signal_callback(const godot::Variant **p_args, GDExtensionInt p_argc, GDExtensionCallError &r_error);
};
