// Debug frames, breakpoints and the profiler's counters. See gdnc_debugger.h.

#include "gdnc_debugger.h"

#include "gdnc_language.h"

#include <godot_cpp/classes/engine_debugger.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <chrono>

using namespace godot;

namespace gdnc {

bool debugger_active = false;
bool profiling = false;

// The innermost frame of each thread. Its depth is counted when asked
// (stack_size()), so a call costs no more than linking its frame.
thread_local StackFrame *stack_top = nullptr;

#ifdef DEBUG_ENABLED
bool reports_call_stack = true;
#else
bool reports_call_stack = false;
#endif

// Every DebugFunction, linked through next_registered. Built during static
// initialisation of the library, before any frame runs.
static DebugFunction *registered = nullptr;

// A monotonic clock, as the engine's OS::get_ticks_usec(), which the
// GDScript profiler reads; Time.get_ticks_usec() would be an engine call on
// every function entry and exit.
static uint64_t now_usec() {
	return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

DebugFunction::DebugFunction(const char *p_name, const char *p_source, int p_line) :
		name(p_name), source(p_source), line(p_line), next_registered(registered) {
	registered = this;
}

const StringName &DebugFunction::source_name() {
	StringName *name = source_name_cache.load(std::memory_order_acquire);
	if (name == nullptr) {
		// Threads may build it at once: the first stored is kept.
		StringName *built = memnew(StringName(String::utf8(source)));
		if (source_name_cache.compare_exchange_strong(name, built, std::memory_order_acq_rel)) {
			name = built;
		} else {
			memdelete(built);
		}
	}
	return *name;
}

void release_debug_names() {
	for (DebugFunction *function = registered; function != nullptr; function = function->next_registered) {
		if (StringName *name = function->source_name_cache.exchange(nullptr)) {
			memdelete(name);
		}
	}
}

String DebugFunction::signature() const {
	return String::utf8(source) + "::" + String::num_int64(line) + "::" + String::utf8(name);
}

DebugLocals &DebugFrame::refresh_locals() {
	if (locals == nullptr) {
		locals = memnew(DebugLocals);
	}
	locals->names.clear();
	locals->values.clear();
	return *locals;
}

void DebugFrame::list_locals(DebugLocals &r_locals) const {
	if (locals != nullptr) {
		r_locals.names = locals->names;
		r_locals.values = locals->values;
	}
}

void DebugFrame::enter() {
	if (unlikely(debugger_active)) {
		// Stepping over a call: the callee's lines do not count
		// (GDScriptLanguage::enter_function(), modules/gdscript/gdscript.h).
		EngineDebugger *debugger = EngineDebugger::get_singleton();
		if (debugger->get_lines_left() > 0 && debugger->get_depth() >= 0) {
			debugger->set_depth(debugger->get_depth() + 1);
		}
	}
	if (unlikely(profiling)) {
		start_time = now_usec();
	}
}

void DebugFrame::exit() {
	if (unlikely(debugger_active)) {
		EngineDebugger *debugger = EngineDebugger::get_singleton();
		if (debugger->get_lines_left() > 0 && debugger->get_depth() >= 0) {
			debugger->set_depth(debugger->get_depth() - 1);
		}
	}
	// start_time is 0 if profiling started while this frame ran.
	if (unlikely(profiling) && start_time != 0) {
		const uint64_t total = now_usec() - start_time;
		const uint64_t self_time = total > callee_time ? total - callee_time : 0;
		function.call_count++;
		function.total_time += total;
		function.self_time += self_time;
		function.frame_call_count++;
		function.frame_total_time += total;
		function.frame_self_time += self_time;
		// Every frame of a debug build is a DebugFrame.
		if (caller() != nullptr) {
			static_cast<DebugFrame *>(caller())->callee_time += total;
		}
	}
	if (locals != nullptr) {
		memdelete(locals);
	}
}

void debug_line(DebugFrame &p_frame) {
	// As OPCODE_LINE in GDScriptFunction::call() (modules/gdscript/gdscript_vm.cpp).
	EngineDebugger *debugger = EngineDebugger::get_singleton();
	bool stop = false;
	if (unlikely(debugger->get_lines_left() > 0)) {
		if (debugger->get_depth() <= 0) {
			debugger->set_lines_left(debugger->get_lines_left() - 1);
		}
		if (debugger->get_lines_left() <= 0) {
			stop = true;
		}
	}
	if (debugger->is_breakpoint(p_frame.line, p_frame.function.source_name())) {
		stop = true;
	}
	if (unlikely(stop)) {
		GDNCLanguage::get_singleton()->debug_break("Breakpoint");
	}
	debugger->line_poll();
}

void breakpoint_statement() {
	// As OPCODE_BREAKPOINT (gdscript_vm.cpp): an error stop that can continue.
	GDNCLanguage::get_singleton()->debug_break("Breakpoint Statement", true);
}

int stack_size() {
	int size = 0;
	for (StackFrame *frame = reports_call_stack ? stack_top : nullptr; frame != nullptr; frame = frame->caller()) {
		size++;
	}
	return size;
}

StackFrame *stack_level(int p_level) {
	StackFrame *frame = reports_call_stack ? stack_top : nullptr;
	for (int i = 0; i < p_level && frame != nullptr; i++) {
		frame = frame->caller();
	}
	return frame;
}

TypedArray<Dictionary> stack_info(const char *p_source_key, const char *p_function_key) {
	TypedArray<Dictionary> stack;
	for (StackFrame *frame = reports_call_stack ? stack_top : nullptr; frame != nullptr; frame = frame->caller()) {
		Dictionary level;
		level[p_source_key] = String::utf8(frame->function.source);
		level[p_function_key] = String::utf8(frame->function.name);
		level["line"] = frame->line;
		stack.push_back(level);
	}
	return stack;
}

void reset_profile() {
	for (DebugFunction *function = registered; function != nullptr; function = function->next_registered) {
		function->call_count = function->total_time = function->self_time = 0;
		function->frame_call_count = function->frame_total_time = function->frame_self_time = 0;
		function->last_frame_call_count = function->last_frame_total_time = function->last_frame_self_time = 0;
	}
}

void advance_profile_frame() {
	for (DebugFunction *function = registered; function != nullptr; function = function->next_registered) {
		function->last_frame_call_count = function->frame_call_count;
		function->last_frame_total_time = function->frame_total_time;
		function->last_frame_self_time = function->frame_self_time;
		function->frame_call_count = function->frame_total_time = function->frame_self_time = 0;
	}
}

DebugFunction *first_debug_function() {
	return registered;
}

} // namespace gdnc
