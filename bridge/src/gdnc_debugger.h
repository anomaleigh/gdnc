// Godot's script debugger and profiler for compiled debug builds
// (requirements.md §8.7, level 2).
//
// In a debug build (DEBUG_ENABLED: template_debug, and runs with `-- --gdnc`)
// every compiled function keeps a DebugFrame on a per-thread stack while it
// runs: its function, its instance, the current line and a way to list its
// locals. GDNCLanguage answers the engine's debugger from that stack (stack
// levels, locals, members), and get_stack()/print_stack() read it.
//
// Generated code calls GDNC_LINE(n) where GDScript's bytecode has
// OPCODE_LINE. While a debugger is attached, that checks breakpoints and
// stepping exactly as GDScriptFunction::call() does
// (modules/gdscript/gdscript_vm.cpp) and stops through
// EngineDebugger::script_debug(). While the script profiler runs, frames
// also time themselves, per function, as GDScript's profiler does.
//
// Release builds compile none of this: GDNC_LINE is empty and generated
// code declares no frames (`#ifdef DEBUG_ENABLED` around them), unless the
// project tracks call stacks in release (StackFrame below).

#pragma once

#include "class_info.h"
#include "gdnc_runtime.h"

#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <functional>
#include <type_traits>
#include <vector>

namespace gdnc {

// One compiled function, as the debugger and profiler name it. Generated
// code defines one per function (debug builds only); each registers itself
// so the profiler can report it.
struct DebugFunction {
	const char *name; // UTF-8.
	const char *source; // The script path, e.g. "res://item.gd".
	int line; // Where the function starts.

	// The profiler's counters, in microseconds, atomic as GDScript's
	// (GDScriptFunction::Profile): functions run on any thread.
	std::atomic<uint64_t> call_count{ 0 };
	std::atomic<uint64_t> total_time{ 0 };
	std::atomic<uint64_t> self_time{ 0 };
	std::atomic<uint64_t> frame_call_count{ 0 };
	std::atomic<uint64_t> frame_total_time{ 0 };
	std::atomic<uint64_t> frame_self_time{ 0 };
	// The previous frame's, which the profiler reads (GDNCLanguage::_frame()).
	uint64_t last_frame_call_count = 0;
	uint64_t last_frame_total_time = 0;
	uint64_t last_frame_self_time = 0;

	DebugFunction *next_registered = nullptr;

	// Whether lines are breakpoints, as the engine last answered, so that a
	// line asks it again only after something may have changed them
	// (debug_line_due()): per slot, the debug_epoch it was asked in (high
	// half), the line (bits 1-31) and whether it is one (bit 0). Slot
	// `line & 15`; two lines sharing one only ask more often.
	std::atomic<uint64_t> breakpoint_lines[16] = {};

	DebugFunction(const char *p_name, const char *p_source, int p_line);

	// The source path, built once (breakpoints are looked up by it).
	const godot::StringName &source_name();
	// "res://item.gd::14::_init", the signature GDScript's profiler uses.
	godot::String signature() const;

private:
	// Created on first use, not here: DebugFunctions are static objects,
	// constructed before the GDExtension interface exists, and a StringName
	// cannot be made before then. Freed by release_debug_names().
	std::atomic<godot::StringName *> source_name_cache{ nullptr };
	friend void release_debug_names();
};

// A local the snapshot shows as null until written (debug_written()).
template <typename T>
struct Written {
	bool written;
	T value;
};

// The value the debugger shows for a snapshot's entry, from its bytes.
template <typename T>
struct DebugEntry {
	static godot::Variant make(const void *p_entry) { return *static_cast<const T *>(p_entry); }
};
// A local no code uses, so compiled code has none: null, as the interpreter's is.
template <>
struct DebugEntry<std::nullptr_t> {
	static godot::Variant make(const void *) { return godot::Variant(); }
};
template <typename T>
struct DebugEntry<std::reference_wrapper<const T>> {
	static godot::Variant make(const void *p_entry) {
		static_assert(std::is_same_v<T, LocalVariant> || std::is_same_v<T, godot::Variant>, "debug_value() passes only Variants by reference");
		return as_variant(static_cast<const std::reference_wrapper<const T> *>(p_entry)->get());
	}
};
template <typename T>
struct DebugEntry<std::reference_wrapper<const NativeArray<T>>> {
	static godot::Variant make(const void *p_entry) { return static_cast<const std::reference_wrapper<const NativeArray<T>> *>(p_entry)->get().variant(); }
};
template <typename T>
struct DebugEntry<Written<T>> {
	static godot::Variant make(const void *p_entry) {
		const Written<T> &entry = *static_cast<const Written<T> *>(p_entry);
		return entry.written ? godot::Variant(entry.value) : godot::Variant();
	}
};
template <typename T>
struct DebugEntry<Written<const NativeArray<T> *>> {
	static godot::Variant make(const void *p_entry) {
		const Written<const NativeArray<T> *> &entry = *static_cast<const Written<const NativeArray<T> *> *>(p_entry);
		return entry.written ? entry.value->variant() : godot::Variant();
	}
};

// The locals of a frame: a snapshot generated code takes where a debugger
// may read it (GDNC_LINE), of the locals GDScript lists at that line. A
// Variant local is in memory already, so the snapshot keeps where it is; a
// plain value (int, float, Vector2...), which may be in a register, is
// copied. Taking one only stores them one after the other: no engine call,
// and no allocation once `bytes` has grown. The debugger makes the names and
// Variants when it lists them (list_locals()). Compile time depends on it: a
// long function takes hundreds of snapshots, each of dozens of locals.
struct DebugLocals {
	static constexpr size_t ALIGNMENT = 8;
	// What a snapshot of these types holds, in order.
	struct Layout {
		size_t count;
		godot::Variant (*const *makers)(const void *);
		const size_t *sizes; // In bytes, each rounded up to ALIGNMENT.
	};

	const char *names = ""; // Separated by commas.
	const Layout *layout = nullptr; // nullptr: no snapshot yet.
	std::vector<uint8_t> bytes; // Plain values and addresses only: no reference to keep anything alive.

	template <typename... T>
	[[gnu::always_inline]] void take(const char *p_names, T... p_values) {
		static_assert((true && ... && (std::is_trivially_copyable_v<T> && alignof(T) <= ALIGNMENT)));
		static constexpr godot::Variant (*makers[])(const void *) = { &DebugEntry<T>::make..., nullptr };
		static constexpr size_t sizes[] = { padded(sizeof(T))..., 0 };
		static constexpr Layout type_layout = { sizeof...(T), makers, sizes };
		constexpr size_t size = (size_t(0) + ... + padded(sizeof(T)));
		if (unlikely(bytes.size() < size)) {
			grow(size);
		}
		names = p_names;
		layout = &type_layout;
		[[maybe_unused]] uint8_t *entry = bytes.data();
		((std::memcpy(entry, &p_values, sizeof(T)), entry += padded(sizeof(T))), ...);
	}

private:
	static constexpr size_t padded(size_t p_size) { return (p_size + ALIGNMENT - 1) & ~(ALIGNMENT - 1); }
	[[gnu::noinline, gnu::cold]] void grow(size_t p_size) { bytes.resize(p_size); }
};

// A local as the snapshot takes it (DebugLocals::take()): a plain value
// (int, float, Vector2...) copied, which leaves it in a register; a Variant
// by reference, as copying one is an engine call.
template <typename T>
[[gnu::always_inline]] inline auto debug_value(const T &p_value) {
	if constexpr (std::is_trivially_copyable_v<T>) {
		return p_value;
	} else {
		return std::cref(p_value);
	}
}

// A local held natively that GDScript's slot holds null until written: an
// untyped local the compiler typed (null again where GDScript clears it),
// or a typed one before its declaration runs (GDScript lists a block's
// locals from the block's start).
template <typename T>
[[gnu::always_inline]] inline Written<T> debug_written(bool p_written, T p_value) {
	return { p_written, p_value };
}
template <typename T>
[[gnu::always_inline]] inline Written<const NativeArray<T> *> debug_written(bool p_written, const NativeArray<T> &p_value) {
	return { p_written, &p_value };
}

// A running compiled function on its thread's call stack: what get_stack(),
// print_stack(), backtraces and the debugger's stack read. Constructed at
// the top of the function (after its arguments are checked) and destroyed
// when it returns or suspends. Debug builds use DebugFrame (below); release
// builds of a project that tracks call stacks
// (debug/settings/gdscript/always_track_call_stacks) this alone, which
// costs a link and an unlink per call, and a store of the line before a
// call out (GDNC_TRACKED_CALL_LINE).
struct StackFrame;
// Variables of a thread used from other files say that they start as
// constants: the compiler otherwise calls a function that sets them up, if
// there is one, and lld's x86 code calls it even when there is none.
[[clang::require_constant_initialization]] extern thread_local StackFrame *stack_top;

// GDScriptFunction::MAX_CALL_DEPTH: a script function called deeper within
// others ends at once, with an empty value (ScriptEmitter::depth_check()).
constexpr int MAX_CALL_DEPTH = 2048;
// Reports it, at the function's line `p_line`.
[[gnu::cold]] void stack_overflow(const char *p_path, int p_line);

// The calls within each other on this thread of the functions that may call
// themselves, in release builds, which keep no StackFrame.
class CallDepth {
	[[gnu::visibility("hidden"), clang::require_constant_initialization]] static thread_local int calls;
	int &depth = calls; // Found once: a thread's own variable takes a call to find.

public:
	CallDepth() { depth++; }
	~CallDepth() { depth--; }
	CallDepth(const CallDepth &) = delete;
	CallDepth &operator=(const CallDepth &) = delete;
	bool too_deep() const { return depth > MAX_CALL_DEPTH; }
};

struct StackFrame {
	DebugFunction &function;
	int line = 0;
	const int depth; // How many frames there are, with this one.

	explicit StackFrame(DebugFunction &p_function) :
			function(p_function), depth(stack_top != nullptr ? stack_top->depth + 1 : 1), prev(stack_top) {
		stack_top = this;
	}
	bool too_deep() const { return depth > MAX_CALL_DEPTH; }
	~StackFrame() { stack_top = prev; }

	StackFrame(const StackFrame &) = delete;
	StackFrame &operator=(const StackFrame &) = delete;

	StackFrame *caller() const { return prev; }

private:
	StackFrame *prev;
};

// A running compiled function in a debug build: a StackFrame with what the
// debugger and profiler need.
//
// Its locals reach the debugger as a snapshot that generated code refreshes
// at every line while a debugger is attached (GDNC_LINE). A frame never
// refers to the function's variables: one that did would force them out of
// registers, and tight loops would run several times slower even with no
// debugger attached.
class DebugFrame : public StackFrame {
public:
	const ClassInfo *class_info;
	void *self; // The instance's member storage, or nullptr (static function, lambda without self).
	GDExtensionObjectPtr owner; // The instance's object, or nullptr (no wrapper: see object_signal()).
	// While a debugger is attached: the lines left before the engine is
	// asked again (debug_line_due()); 0 asks at the next line, as while
	// stepping. `after_call`: the line before called out, where a stop or a
	// poll may have changed the breakpoints and the stepping.
	int32_t countdown = 0;
	bool after_call = false;

	DebugFrame(DebugFunction &p_function, const ClassInfo *p_class_info, void *p_self, GDExtensionObjectPtr p_owner) :
			StackFrame(p_function), class_info(p_class_info), self(p_self), owner(p_owner) {
		enter();
	}
	~DebugFrame() { exit(); }
	// Counts this call for the profiler, now rather than when it leaves
	// the stack: a finished coroutine stays on it while those awaiting it
	// run (GDNCFunctionState::finish()).
	void count_call();

	DebugFrame(const DebugFrame &) = delete;
	DebugFrame &operator=(const DebugFrame &) = delete;

	// Takes the locals snapshot: the names, separated by commas, and the
	// locals (debug_value(), debug_written()), in the order GDScript lists them.
	template <typename... T>
	[[gnu::always_inline]] void snapshot(const char *p_names, T... p_values) {
		if (unlikely(locals == nullptr)) {
			locals = new_locals();
		}
		locals->take(p_names, p_values...);
	}
	// The locals as of the last snapshot (none if no debugger is attached).
	void list_locals(godot::PackedStringArray &r_names, godot::Array &r_values) const;

private:
	DebugLocals *locals = nullptr; // Allocated on first use.
	uint64_t start_time = 0;
	uint64_t callee_time = 0;

	static DebugLocals *new_locals();
	static void release_locals(DebugLocals *p_locals);
	void enter();
	void exit();
};

// Whether a debugger was attached when the bridge started (it is set up
// before extensions initialise, main/main.cpp). Hidden, as the runtime's
// globals are (gdnc_runtime.h): every compiled function reads it.
[[gnu::visibility("hidden")]] extern bool debugger_active;
// Whether the script profiler runs (GDNCLanguage::_profiling_start()).
[[gnu::visibility("hidden")]] extern bool profiling;

// Bumped wherever the engine's breakpoints or stepping may have changed: a
// poll of the debugger, a stop of compiled code, a compiled function called
// by the engine (after its idle poll), and a call out where another script
// language may have stopped or polled. So after a call out, an unchanged
// epoch means no stop or poll happened in it: the next line's cached
// answer stands, and only a changed one makes it ask the engine again.
// Starts at 1, so no zeroed cache slot matches it.
[[gnu::visibility("hidden")]] extern std::atomic<uint32_t> debug_epoch;
// Whether a script language other than GDScript and GDNC is loaded (C#...),
// whose stops compiled code cannot see: a call out then makes the next line
// ask the engine again. Set when compiled code is first called by the engine.
[[gnu::visibility("hidden")]] extern bool debug_other_languages;
// Called by GDNCLanguage::debug_break() after any stop of compiled code: the
// breakpoints and the stepping may have changed.
void debug_stopped();

// Whether line `p_line` must ask the engine (debug_line()): every
// DEBUG_LINE_INTERVAL lines, which polls the debugger and reads the stepping
// state; at every line while stepping or after a call out; and at a line
// that is a breakpoint or not known to be none since the breakpoints last
// may have changed. Otherwise the line costs a decrement and a compare, as
// OPCODE_LINE's inline checks cost the interpreter little: asking the engine
// at every line made a debugged run up to 2.6 times slower than it.
[[gnu::always_inline]] inline bool debug_line_due(DebugFrame &p_frame, int p_line) {
	if (--p_frame.countdown <= 0) {
		return true;
	}
	const uint64_t known = (uint64_t(debug_epoch.load(std::memory_order_relaxed)) << 32) | (uint64_t(uint32_t(p_line)) << 1);
	return p_frame.function.breakpoint_lines[p_line & 15].load(std::memory_order_relaxed) != known; // Bit 0 set: a breakpoint.
}

// GDNC_LINE's check where debug_line_due(): as OPCODE_LINE, whether to stop
// at the frame's line (a breakpoint, a step); when not, it has polled the
// debugger if due. A stop takes the locals snapshot, then debug_line_stop().
bool debug_line(DebugFrame &p_frame);
void debug_line_stop(DebugFrame &p_frame);
// The `breakpoint` statement while a debugger is attached (GDNC_BREAKPOINT).
void breakpoint_statement();

// Whether get_stack(), print_stack(), print_debug() and backtraces report
// the call stack: always in debug builds; in release builds as
// always_track_call_stacks says, as Godot's release interpreter does
// (read at start-up, register_types.cpp).
[[gnu::visibility("hidden")]] extern bool reports_call_stack;
// How many frames of it: debug/settings/gdscript/max_call_stack.
[[gnu::visibility("hidden")]] extern int max_call_stack;

// The calling thread's stack: level 0 is the innermost frame. nullptr past
// the end, and empty when it is not reported (above).
int stack_size();
StackFrame *stack_level(int p_level);
// The stack as {<p_source_key>, <p_function_key>, line} per level:
// get_stack() names them "source" and "function", the engine's stack info
// "file" and "func".
godot::TypedArray<godot::Dictionary> stack_info(const char *p_source_key, const char *p_function_key);

// Frees the names DebugFunctions built. Call during deinitialisation.
void release_debug_names();

// The profiler's data (GDNCLanguage::_profiling_*).
void reset_profile();
void advance_profile_frame();
DebugFunction *first_debug_function();

} // namespace gdnc

#ifdef DEBUG_ENABLED
// Where GDScript has OPCODE_LINE: lets an attached debugger stop there.
// m_snapshot is the generated statement that copies the function's locals
// (gdnc_frame.snapshot()); it runs only while a debugger is attached. gdnc_debugging is the function's own copy of debugger_active,
// so the compiler sees it cannot change inside a loop.
//
// The interpreter's debugger reads a frame's locals only when it stops;
// compiled locals live in registers, so the snapshot is taken where a stop
// may read them: when this line stops, before a runtime error
// (GDNC_SNAPSHOT) or the `breakpoint` statement, and at every line that may
// leave the function (GDNC_CALL_LINE), where code it runs may stop with
// this frame below. A snapshot at every line made a debugged run up to 30
// times slower than the interpreter's.
//
// The line itself is stored only while a debugger is attached, or
// (GDNC_CALL_LINE) on lines that may leave the function: a callee,
// get_stack() or an error then sees where the call came from; or
// (GDNC_ENGINE_LINE) on lines whose engine code may print an error. Lines
// of plain arithmetic and assignments store nothing: a runtime error stores
// its own line (gdnc::runtime_error()).
//
// The engine is asked only where debug_line_due() says: a poll there may
// stop (a pause from the editor), so the snapshot comes first.
#define GDNC_LINE(m_line, m_snapshot) \
	do { \
		if (unlikely(gdnc_debugging)) { \
			gdnc_frame.line = (m_line); \
			if (unlikely(gdnc::debug_line_due(gdnc_frame, (m_line)))) { \
				m_snapshot; \
				if (unlikely(gdnc::debug_line(gdnc_frame))) { \
					gdnc::debug_line_stop(gdnc_frame); \
				} \
			} \
		} \
	} while (false)
#define GDNC_CALL_LINE(m_line, m_snapshot) \
	do { \
		gdnc_frame.line = (m_line); \
		if (unlikely(gdnc_debugging)) { \
			m_snapshot; \
			if (unlikely(gdnc::debug_line_due(gdnc_frame, (m_line))) && unlikely(gdnc::debug_line(gdnc_frame))) { \
				gdnc::debug_line_stop(gdnc_frame); \
			} \
			gdnc_frame.after_call = true; \
			if (unlikely(gdnc::debug_other_languages)) { \
				gdnc::debug_epoch.fetch_add(1, std::memory_order_relaxed); \
			} \
		} \
	} while (false)
// GDNC_LINE on a line that runs engine code but no script
// (ScriptEmitter::line_runs_engine_code()): the line is stored, so that an
// error the engine prints there (a typed Array refusing a value) names it
// in its backtrace, as the interpreter's OPCODE_LINE stores every line.
#define GDNC_ENGINE_LINE(m_line, m_snapshot) \
	do { \
		gdnc_frame.line = (m_line); \
		GDNC_LINE(m_line, m_snapshot); \
	} while (false)
// Before a runtime error, which stops an attached debugger here.
#define GDNC_SNAPSHOT(m_snapshot) \
	do { \
		if (unlikely(gdnc_debugging)) { \
			m_snapshot; \
		} \
	} while (false)
// A local's flag for the debugger's view (gdnc::debug_written()): whether
// it has been written. Nothing in a release build, which shows no locals.
#define GDNC_WRITTEN(m_flag, m_value) ((m_flag) = (m_value))
#else
#define GDNC_LINE(m_line, m_snapshot) ((void)0)
#define GDNC_CALL_LINE(m_line, m_snapshot) ((void)0)
#define GDNC_ENGINE_LINE(m_line, m_snapshot) ((void)0)
#define GDNC_SNAPSHOT(m_snapshot) ((void)0)
#define GDNC_WRITTEN(m_flag, m_value) ((void)0)
#endif

// The `breakpoint` statement, as OPCODE_BREAKPOINT: a stop in an attached
// debugger, in debug builds only.
#ifdef DEBUG_ENABLED
#define GDNC_BREAKPOINT(m_snapshot) \
	do { \
		if (unlikely(gdnc_debugging)) { \
			m_snapshot; \
			gdnc::breakpoint_statement(); \
		} \
	} while (false)
#else
#define GDNC_BREAKPOINT(m_snapshot) ((void)0)
#endif

// GDNC_CALL_LINE and GDNC_ENGINE_LINE in a project whose release builds
// keep the call stack (always_track_call_stacks): a release build stores
// the line too, in its StackFrame. A macro of its own rather than a define in the generated file,
// which would come too late: builds include these headers precompiled.
#ifdef DEBUG_ENABLED
#define GDNC_TRACKED_CALL_LINE(m_line, m_snapshot) GDNC_CALL_LINE(m_line, m_snapshot)
#define GDNC_TRACKED_ENGINE_LINE(m_line, m_snapshot) GDNC_ENGINE_LINE(m_line, m_snapshot)
#else
#define GDNC_TRACKED_CALL_LINE(m_line, m_snapshot) (gdnc_frame.line = (m_line))
#define GDNC_TRACKED_ENGINE_LINE(m_line, m_snapshot) (gdnc_frame.line = (m_line))
#endif
