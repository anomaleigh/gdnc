// Debug frames, breakpoints and the profiler's counters. See gdnc_debugger.h.

#include "gdnc_debugger.h"

#include "gdnc_language.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/engine_debugger.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <chrono>

using namespace godot;

namespace gdnc {

bool debugger_active = false;
bool profiling = false;
std::atomic<uint32_t> debug_epoch{ 1 };
bool debug_other_languages = false;

namespace {
// How many lines run between asks of the engine, when no breakpoint or step
// asks sooner. Each ask polls (EngineDebugger::line_poll()), which reads the
// editor's messages every 2048 polls: every 131,072 compiled lines, well
// under a millisecond in a tight loop.
constexpr int32_t DEBUG_LINE_INTERVAL = 64;
// A frame's countdown when it starts, carried over from the frame that
// ended last on the thread, so that short functions called in a loop still
// count towards the next poll.
thread_local int32_t next_countdown = 0;
// Whether the thread is stepping (ScriptDebugger's lines_left > 0, which the
// engine keeps per thread), as last read: at a stop, a poll, a call by the
// engine, or a line after a call out that changed debug_epoch. Nothing
// else changes it.
thread_local bool stepping = false;
// The engine's frame count when compiled code was last called by the
// engine on this thread (DebugFrame::enter()); UINT64_MAX: never.
thread_local uint64_t seen_frames = UINT64_MAX;

bool read_stepping() {
	stepping = EngineDebugger::get_singleton()->get_lines_left() > 0;
	return stepping;
}
} // namespace

void debug_stopped() {
	debug_epoch.fetch_add(1, std::memory_order_relaxed);
	read_stepping();
}

// The innermost frame of each thread. Its depth is counted when asked
// (stack_size()), so a call costs no more than linking its frame.
thread_local StackFrame *stack_top = nullptr;
thread_local int CallDepth::calls = 0;

int max_call_stack = 1024;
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

namespace {
// Locals lists a thread's ended frames left, for its next frames: a frame
// called in a loop (a coroutine resumed by a signal) would otherwise
// allocate one, and grow it, every time. Plain memory, not Godot's: a
// thread's list outlives the engine at exit, holding plain values only.
constexpr int SPARE_LOCALS = 16;
thread_local DebugLocals *spare_locals[SPARE_LOCALS];
thread_local int spare_count = 0;
} // namespace

DebugLocals *DebugFrame::new_locals() {
	DebugLocals *locals = spare_count > 0 ? spare_locals[--spare_count] : new DebugLocals;
	locals->layout = nullptr;
	return locals;
}

void DebugFrame::release_locals(DebugLocals *p_locals) {
	if (spare_count == SPARE_LOCALS) {
		delete p_locals;
		return;
	}
	spare_locals[spare_count++] = p_locals;
}

void DebugFrame::list_locals(PackedStringArray &r_names, Array &r_values) const {
	if (locals == nullptr || locals->layout == nullptr || locals->layout->count == 0) {
		return;
	}
	r_names = String::utf8(locals->names).split(",");
	const uint8_t *entry = locals->bytes.data();
	for (size_t i = 0; i < locals->layout->count; i++) {
		r_values.push_back(locals->layout->makers[i](entry));
		entry += locals->layout->sizes[i];
	}
}

void DebugFrame::enter() {
	if (unlikely(debugger_active)) {
		// Stepping over a call: the callee's lines do not count
		// (GDScriptLanguage::enter_function(), modules/gdscript/gdscript.h).
		// Called by the engine with no compiled code below: its idle poll
		// may have changed the breakpoints and the stepping since (a pause,
		// a breakpoint set, continue). Main::iteration() polls
		// (EngineDebugger::iteration()) just before counting the frame, so a
		// new frame count says it has. Another language's code calling this
		// may have stopped unseen.
		bool changed = debug_other_languages;
		if (caller() == nullptr) {
			static const bool other = [] {
				const int32_t count = Engine::get_singleton()->get_script_language_count();
				UtilityFunctions::print_verbose(vformat("GDNC: %d script languages; breakpoints asked again after every call out: %s", count, count > 2 ? "yes" : "no"));
				return count > 2;
			}();
			debug_other_languages = other;
			const uint64_t frames = Engine::get_singleton()->get_process_frames();
			changed = changed || other || frames != seen_frames;
			seen_frames = frames;
		}
		if (changed) {
			debug_epoch.fetch_add(1, std::memory_order_relaxed);
			read_stepping();
		}
		if (stepping) {
			EngineDebugger *debugger = EngineDebugger::get_singleton();
			if (debugger->get_lines_left() > 0 && debugger->get_depth() >= 0) {
				debugger->set_depth(debugger->get_depth() + 1);
			}
		}
		// Stepping into this function: its first line asks.
		countdown = stepping ? 0 : next_countdown;
	}
	if (unlikely(profiling)) {
		start_time = now_usec();
	}
}

void DebugFrame::exit() {
	if (unlikely(debugger_active)) {
		next_countdown = countdown;
		if (stepping) {
			EngineDebugger *debugger = EngineDebugger::get_singleton();
			if (debugger->get_lines_left() > 0 && debugger->get_depth() >= 0) {
				debugger->set_depth(debugger->get_depth() - 1);
			}
		}
	}
	if (unlikely(profiling)) {
		count_call();
	}
	if (locals != nullptr) {
		release_locals(locals);
	}
}

void DebugFrame::count_call() {
	uint64_t spent = callee_time; // Counted before, or profiling started while this frame ran: its callees' alone.
	if (start_time != 0) {
		spent = now_usec() - start_time;
		const uint64_t self_time = spent > callee_time ? spent - callee_time : 0;
		function.call_count++;
		function.total_time += spent;
		function.self_time += self_time;
		function.frame_call_count++;
		function.frame_total_time += spent;
		function.frame_self_time += self_time;
	}
	// Every frame of a debug build is a DebugFrame.
	if (caller() != nullptr) {
		static_cast<DebugFrame *>(caller())->callee_time += spent;
	}
	start_time = 0;
	callee_time = 0;
}

bool debug_line(DebugFrame &p_frame) {
	// As OPCODE_LINE in GDScriptFunction::call() (modules/gdscript/gdscript_vm.cpp),
	// which asks all of this at every line; here the stepping state and the
	// poll come every DEBUG_LINE_INTERVAL lines, or at every line while
	// stepping, and whether a line is a breakpoint once per debug_epoch.
	EngineDebugger *debugger = EngineDebugger::get_singleton();
	const bool due = p_frame.countdown <= 0;
	// After a call out: a stop in the callee may have left stepping set
	// (stepping out to this line), and, in another script language than
	// compiled code, changed the breakpoints unseen.
	// (Here only if debug_epoch changed during the call: see debug_epoch.)
	const bool after_call = p_frame.after_call;
	p_frame.after_call = false;
	bool stop = false;
	if (due || after_call || stepping) {
		if (unlikely(read_stepping())) {
			if (debugger->get_depth() <= 0) {
				debugger->set_lines_left(debugger->get_lines_left() - 1);
			}
			if (debugger->get_lines_left() <= 0) {
				stop = true;
			}
		}
	}
	std::atomic<uint64_t> &slot = p_frame.function.breakpoint_lines[p_frame.line & 15];
	const uint64_t known = (uint64_t(debug_epoch.load(std::memory_order_relaxed)) << 32) | (uint64_t(uint32_t(p_frame.line)) << 1);
	const uint64_t entry = slot.load(std::memory_order_relaxed);
	bool breakpoint;
	if ((entry & ~uint64_t(1)) == known) {
		breakpoint = entry & 1;
	} else {
		breakpoint = debugger->is_breakpoint(p_frame.line, p_frame.function.source_name());
		slot.store(known | uint64_t(breakpoint), std::memory_order_relaxed);
	}
	if (breakpoint) {
		stop = true;
	}
	if (unlikely(stop)) {
		return true; // The caller takes the locals snapshot, then debug_line_stop().
	}
	if (due) {
		debugger->line_poll();
		// The poll may have read new breakpoints, or stopped for a pause
		// and left stepping set.
		debug_epoch.fetch_add(1, std::memory_order_relaxed);
		p_frame.countdown = read_stepping() ? 0 : DEBUG_LINE_INTERVAL;
	} else if (stepping) {
		p_frame.countdown = 0;
	}
	return false;
}

void debug_line_stop(DebugFrame &p_frame) {
	GDNCLanguage::get_singleton()->debug_break("Breakpoint"); // debug_stopped().
	EngineDebugger::get_singleton()->line_poll();
	p_frame.countdown = 0;
}

void breakpoint_statement() {
	// As OPCODE_BREAKPOINT (gdscript_vm.cpp): an error stop that can continue.
	GDNCLanguage::get_singleton()->debug_break("Breakpoint Statement", true);
}

// The deepest frame shown: GDScriptLanguage::enter_function() keeps none past
// its limit, a project setting.
static StackFrame *listed_top() {
	StackFrame *frame = reports_call_stack ? stack_top : nullptr;
	while (frame != nullptr && frame->depth > max_call_stack) {
		frame = frame->caller();
	}
	return frame;
}

int stack_size() {
	int size = 0;
	for (StackFrame *frame = listed_top(); frame != nullptr; frame = frame->caller()) {
		size++;
	}
	return size;
}

StackFrame *stack_level(int p_level) {
	StackFrame *frame = listed_top();
	for (int i = 0; i < p_level && frame != nullptr; i++) {
		frame = frame->caller();
	}
	return frame;
}

TypedArray<Dictionary> stack_info(const char *p_source_key, const char *p_function_key) {
	TypedArray<Dictionary> stack;
	for (StackFrame *frame = listed_top(); frame != nullptr; frame = frame->caller()) {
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
