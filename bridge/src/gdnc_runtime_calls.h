// Part of gdnc_runtime.h: calling compiled and engine functions, runtime errors, and compiled
// scripts' constructors.

#pragma once

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/core/gdextension_interface_loader.hpp>
#include <godot_cpp/templates/hashfuncs.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/variant.hpp>
#include <godot_cpp/variant/variant_internal.hpp>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <type_traits>
#include <new>
#include <utility>

#if defined(__aarch64__)
#include <arm_neon.h> // float_to_int()
#elif defined(__x86_64__)
#include <emmintrin.h> // float_to_int()
#endif

class GDNCFunctionState; // gdnc_coroutine.h
class GDNCScript; // gdnc_script.h

namespace gdnc {

struct ClassInfo; // class_info.h

struct CoroutineFrame; // Below, after LocalVariant.

// Runs a new coroutine on `p_frame`, on the caller's stack, until it
// returns, storing its result in `r_ret`, or until it suspends, storing the
// GDNCFunctionState callers await instead (GDScript's
// GDScriptFunctionState), which owns the frame's copy that resumes.
void run_coroutine(CoroutineFrame *p_frame, godot::Variant *r_ret);

// What an await in a coroutine does (await_begin(), below CoroutineFrame).
enum class Await {
	READY, // The operand is the result at once (CoroutineFrame::await_result).
	SUSPENDED, // The frame resumes when the signal fires or the coroutine completes.
	FAILED, // The function stops with the error.
};
// How a resumed coroutine's run stopped (CoroutineRun::stopped).
enum class CoroutineStop : uint8_t {
	RETURNED, // It returned: the frame's `result`.
	WAITING, // It waits at another await, connected.
	// In a release build, at an await that could not connect: it ends
	// with the new state that took its frame (await_object()).
	HANDED_ON,
};
// An immediately awaited signal declared by the receiver's script.
Await await_signal(CoroutineFrame *p_frame, GDExtensionObjectPtr p_owner, const godot::StringName &p_name, godot::String &r_error);
// await_begin() for a Signal or an object operand.
Await await_object(CoroutineFrame *p_frame, const godot::Variant &p_operand, godot::String &r_error);

// The arguments after the first `p_fixed`, as the Array a rest parameter
// (`...args`) receives.
godot::Variant rest_arguments(const godot::Variant *const *p_args, GDExtensionInt p_argc, int p_fixed);

// An instance being freed: its coroutines waiting at an await are cleared,
// their signals disconnected and their frames freed, so they never resume
// (GDScriptInstance::~GDScriptInstance(): GDScriptFunctionState::clear()).
void clear_suspended(void *p_instance);
// A suspended coroutine resuming or finishing: off its instance's waiting list.
void forget_suspended(CoroutineFrame *p_frame);
// A script of class `p_class` recompiled (GDScriptCompiler::
// _prepare_compilation(): GDScript::cancel_pending_functions()): the
// coroutines of its functions waiting at an await are cleared, newest
// first, with a warning each in debug builds, and never resume.
void cancel_suspended(const ClassInfo *p_class);

// Whether `p_value` is a coroutine's state, compiled (GDNCFunctionState) or
// interpreted (GDScriptFunctionState).
bool is_function_state(const godot::Variant &p_value);
// The result of a call from outside compiled code: a compiled coroutine's
// state becomes an interpreted one that waits for it, the only kind an
// interpreted script (a mod) can await (OPCODE_AWAIT).
void hand_out_state(godot::Variant &r_value);
void hand_out_object(godot::Variant &r_value); // Of an object.
// A compiled method (class_info.h).
using MethodFn = void (*)(void *p_self, const godot::Variant *const *p_args, GDExtensionInt p_argc, godot::Variant *r_ret, GDExtensionCallError &r_error);

// A compiled lambda as a Callable (gdnc_callable.cpp): `p_fn` takes the
// `p_capture_count` captured values (copied now, as GDScript does), then
// the call's `p_argc` arguments. A lambda using `self` gets its owner
// (`p_self_owner`) and runs on its script instance, failing if the owner
// was freed; otherwise it belongs to `p_class`'s script. Written into
// `r_ret`, which must be nil.
void make_lambda(MethodFn p_fn, const ClassInfo *p_class, const char *p_name, GDExtensionObjectPtr p_self_owner, const godot::Variant *const *p_captures, int p_capture_count, int p_argc, godot::Variant &r_ret);
// A static function of a compiled script as a Callable (`var f = Helper.twice`),
// as GDScript::_get() returns it; equal to any other Callable of the same function.
godot::Variant make_static_callable(MethodFn p_fn, const ClassInfo *p_class, const char *p_name, int p_argc);
// `Callable(p_object, p_method)`, as construct_call() builds it: a static
// function of a compiled script gets its own Callable (above).
godot::Variant method_callable(const godot::Variant &p_object, const godot::StringName &p_method);

// Reports a script runtime error at `p_path:p_line`. The generated function
// then returns the empty value of its return type (nil, 0, "" ...), which is
// how the interpreter aborts a function on error (requirements.md §5.1): the
// caller and the game carry on.
// Errors are rare: [[gnu::cold]] keeps their calls, and the release
// continuation after them, out of hot loops' registers and layout.
[[gnu::cold]] void runtime_error(const char *p_path, int p_line, const godot::String &p_message);

// Whether an object is of an engine class, which its variable's type does not
// show: a release build goes on after a failed check with the wrong object in
// the variable, as the interpreter's (which has no check there), and a getter
// or setter called on it, or given it, would use memory that is not its.
// Kept: the vtable pointer, an object's first field, of the last object that
// passed. Each engine class has a vtable of its own (its is_class_ptr()), so
// another object with it passes with no engine call.
struct ObjectClass {
	std::atomic<const void *> passed{ nullptr };
	std::atomic<void *> tag{ nullptr }; // The class's tag in ClassDB, looked up once.
};

bool test_class(ObjectClass &p_cache, const char *p_class, GDExtensionObjectPtr p_object);

inline bool is_of_class(ObjectClass &p_cache, const char *p_class, GDExtensionObjectPtr p_object) {
	const void *vtable;
	std::memcpy(&vtable, p_object, sizeof(vtable));
	return vtable == p_cache.passed.load(std::memory_order_relaxed) || test_class(p_cache, p_class, p_object);
}

// One engine method, looked up once by class, name and hash (the hash pins
// the exact signature the code was compiled against). Generated code keeps
// one zero-initialised static cache per call site. Scripts may run on
// several threads, so the lazily filled fields are atomic: relaxed, plain
// loads and stores on every target, as threads racing on the first call
// all store the same value, and the engine data it points to exists before
// any script runs.
struct MethodBindCache {
	const char *class_name;
	const char *method;
	int64_t hash;
	std::atomic<GDExtensionMethodBindPtr> bind;
	// Whether `method` is call() or callv() (a script's static function may
	// answer it, call_method_bind()); decided on first use (-1: not yet), as
	// `bind` is, rather than compared on every call.
	std::atomic<int8_t> script_call{ -1 };
	ObjectClass receiver; // `class_name`, tested once `wrong_class_kept`, and by a PropertyCache on every access.

	GDExtensionMethodBindPtr method_bind() const { return bind.load(std::memory_order_relaxed); }
};

// An engine property read or written through its getter or setter method
// bind, skipping the lookup by name (Object::get()/set()). `accessor` is the
// getter or setter; `direct` is decided on first use (-1: not yet).
struct PropertyCache {
	MethodBindCache accessor;
	std::atomic<int8_t> direct;
};

// One engine utility function (print, max, ...), looked up once by name and
// hash, for the calls of functions whose parameters are all Variants
// (variadic ones too, with any number of arguments): godot-cpp's typed
// wrappers make each argument and the result a godot-cpp Variant, an
// engine call to build and another to destroy each, which made `max(a, b)`
// slower compiled than interpreted.
struct UtilityCache {
	const char *name;
	int64_t hash;
	std::atomic<GDExtensionPtrUtilityFunction> function; // Atomic as MethodBindCache::bind.
};

// Calls the function with `p_args`, as its pointer call takes them (a
// Variant for a Variant parameter, else a value of the parameter's type),
// its result written to `r_ret`: a Variant for a function returning one
// (nil for one returning nothing), else a value of its return type.
void call_utility(UtilityCache &p_cache, const void *const *p_args, int p_argc, void *r_ret);

// A utility function held as a value (`print.bind(...)`, `len`), as the
// interpreter's GDScriptUtilityCallable: an engine function (@GlobalScope)
// or one of GDScript's own (@GDScript). `call` makes the call and reports
// failure as Variant::call_utility_function() does; generated code defines
// it per function. The info must outlive the Callable (a function-local
// static in generated code).
struct UtilityCallableInfo {
	const char *name;
	bool gdscript; // One of GDScript's utility functions.
	int argc; // What get_argument_count() reports (0 for a variadic function).
	void (*call)(const godot::Variant **p_args, int p_argc, godot::Variant &r_ret, GDExtensionCallError &r_error);
};
godot::Variant make_utility_callable(const UtilityCallableInfo *p_info);

// A compiled script's constructor as a Callable (`Inner.new`): the
// interpreter's Callable(script, "new"), which shows as "GDScript::new".
godot::Variant make_script_new_callable(const godot::Variant &p_script);

// The checks Variant::call_utility_function() makes before calling an engine
// utility function: the argument count and the strict types of typed
// parameters (`p_types`, NIL for a Variant parameter; null for a variadic
// function), then the function's own checks of Variant parameters. Returns
// false with the call error, and the function's message in `r_ret` where it
// gives one.
bool check_utility_call(const char *p_function, const godot::Variant **p_args, int p_argc, const godot::Variant::Type *p_types, int p_count, godot::Variant &r_ret, GDExtensionCallError &r_error);

// The method name Callable::get_method() reports for the interpreter's
// equivalent of a callable GDNC made (a lambda, a static function, a utility
// function, an await's connection), or an empty name for any other callable.
godot::StringName callable_method(const godot::Callable &p_callable);

// Compiled code's answer to a reflection call the engine answers
// differently for GDNC's objects than for the interpreter's: get_class() and
// is_class() on a compiled script (a GDNCScript, which compiled code treats
// as a GDScript, as is_engine_class() does), get_script() and set_script()
// on one (it has no script), and get_method() on a callable GDNC made (the
// engine cannot ask an extension's callable for its method). Returns false
// where the engine's own answer is right; the caller then makes the call as
// usual. `p_arg` is is_class()'s or set_script()'s argument, else null.
bool reflect_call(const char *p_method, const godot::Variant &p_base, const godot::Variant *p_arg, godot::Variant &r_ret);

// The error the interpreter reports, in debug builds, for an engine utility
// function called with arguments whose types were not known when compiling
// (OPCODE_CALL_UTILITY, through Variant::call_utility_function()), or an
// empty string. `p_types` are the declared parameter types (NIL for a
// Variant parameter), or null for a variadic function. Compiled code calls
// the function through GDExtension, which reports no errors.
[[gnu::cold]] godot::String utility_argument_error(const char *p_function, const godot::Variant **p_args, int p_argc, const godot::Variant::Type *p_types);

// Calls an engine method on the object held by `p_base`. On failure (a null
// or freed object, an unknown method, a bad call) sets `r_error` and returns
// false.
bool call_method_bind(MethodBindCache &p_cache, const godot::Variant &p_base, const godot::Variant **p_args, int p_argc, godot::Variant &r_ret, godot::String &r_error);
// The same on the calling script's own object (`self`), which is never a
// script object (call_script_static()), so no Variant of it is built.
bool call_method_bind(MethodBindCache &p_cache, GDExtensionObjectPtr p_self, const godot::Variant **p_args, int p_argc, godot::Variant &r_ret, godot::String &r_error);
// For calls whose result the script does not observe (signal emission).
bool call_discarded(MethodBindCache &p_cache, GDExtensionObjectPtr p_self, const godot::Variant **p_args, int p_argc, godot::String &r_error);
// `super.f()` where no script up the chain defines f: the engine class's
// method bind on the instance's owner, past any script override
// (OPCODE_CALL_SELF_BASE), its error worded as that opcode words it.
bool call_super_native(MethodBindCache &p_cache, GDExtensionObjectPtr p_self, const godot::Variant **p_args, int p_argc, godot::Variant &r_ret, godot::String &r_error);

// A static function of a compiled script, called through the script as a
// value (`var s = Helper; s.twice(1)`), as GDScript::callp() allows. The
// engine cannot route such a call to an extension class, but compiled code
// makes it through the runtime, which tries this when the engine finds no
// such method (and for `s.call(&"twice", 1)`, before the engine). Returns
// false, changing nothing, if `p_base` is not a compiled script or has no
// such static function; otherwise calls it, setting `r_error`.
bool call_script_static(const godot::Variant &p_base, const godot::StringName &p_method, const godot::Variant **p_args, int p_argc, godot::Variant &r_ret, GDExtensionCallError &r_error);
// A function of the compiled script `p_base` holds, as GDScript::callp()
// tries it before the script object's own methods: called if static,
// refused as GDScript refuses it if not. Compiled code tries it first on
// any value that may hold a script: without it the engine would ask the
// script instance a compiled script carries (GDNCScript::set_compiled_class()),
// a trip into the engine and back, which answers only static functions;
// its "no such method" lets the engine's own method of that name run
// (`s.get_path()`), where GDScript refuses a non-static function.
// Returns false, changing nothing, if `p_base` is not a compiled script
// or has no function `p_method`.
bool call_held_script_function(const godot::Variant &p_base, const godot::StringName &p_method, const godot::Variant **p_args, int p_argc, godot::Variant &r_ret, GDExtensionCallError &r_error);

// The same call with native arguments and result (int64_t, double, bool,
// Vector2...), for a method whose argument and return types are all of
// those, as the interpreter's validated calls make it: no conversions, no
// checks beyond the null or freed instance. `r_ret` may be null for no
// result. On failure, method_bind_error() describes it.
inline bool ptrcall_method_bind(MethodBindCache &p_cache, const godot::Variant &p_base, const void **p_args, void *r_ret);
// Whether a typed variable has kept an object of another class: a release
// build goes on after the failed check (check_native(), check_script()), as
// the interpreter's, which then calls an engine method on it as if it were of
// the variable's class, and crashes. From then on the receiver of each such
// call is tested; until then a call costs one load more.
[[gnu::visibility("hidden")]] extern std::atomic<bool> wrong_class_kept;
// The object `p_base` holds if it is alive and of the method's class, else null.
GDExtensionObjectPtr checked_receiver(MethodBindCache &p_cache, const godot::Variant &p_base);
// ptrcall_method_bind() on checked_receiver().
[[gnu::cold]] bool ptrcall_checked(MethodBindCache &p_cache, const godot::Variant &p_base, const void **p_args, void *r_ret);
bool ptrcall_method_bind(MethodBindCache &p_cache, GDExtensionObjectPtr p_base, const void **p_args, void *r_ret);
bool resolve_property_access(PropertyCache &p_cache, GDExtensionObjectPtr p_base, bool p_set);
// Reads (`r_value`) or writes (`p_value`) the property of `p_cache` on
// `p_base` by ptrcall, where that is exactly what Object::get()/set() would
// do. Returns false, having done nothing, where it is not (or the base is
// not a valid object): the caller then takes the lookup by name.
inline bool get_native_property(PropertyCache &p_cache, GDExtensionObjectPtr p_base, void *r_value);
inline bool set_native_property(PropertyCache &p_cache, GDExtensionObjectPtr p_base, const void *p_value);
// The same for an indexed property (Light3D's light_energy is
// get_param(PARAM_ENERGY)): the getter or setter takes `p_index` first, as
// Object::get_native()/set_native() pass it.
inline bool get_indexed_property(PropertyCache &p_cache, GDExtensionObjectPtr p_base, int64_t p_index, void *r_value);
inline bool set_indexed_property(PropertyCache &p_cache, GDExtensionObjectPtr p_base, int64_t p_index, const void *p_value);
[[gnu::cold]] godot::String method_bind_error(const MethodBindCache &p_cache, const godot::Variant &p_base);

// Variant::callp() on a value that may hold an object, with null for each
// freed object given to an engine method's Object parameter, and then the
// error: the engine casts the argument to the parameter's class
// (VariantCaster), which reads the freed object's. An empty RID for one given
// as a RID (no_rid_of_freed()).
void call_with_freed(godot::Variant &p_base, const godot::StringName &p_method, const godot::Variant **p_args, int p_argc, godot::Variant &r_ret, GDExtensionCallError &r_error);
inline void call_engine(godot::Variant &p_base, const godot::StringName &p_method, const godot::Variant **p_args, int p_argc, godot::Variant &r_ret, GDExtensionCallError &r_error);
// Variant::set_named() of a freed object, the same way.
void set_named_freed(godot::Variant &p_base, const godot::StringName &p_name, const godot::Variant &p_value, bool &r_valid);

// Calls a static engine method (e.g. FileAccess.file_exists) through its
// method bind, with no instance.
bool call_static_method_bind(MethodBindCache &p_cache, const godot::Variant **p_args, int p_argc, godot::Variant &r_ret, godot::String &r_error);

// Whether the object in `p_base` has an engine method `p_method` that
// returns void (ClassDB::get_method(...)->has_return() in the interpreter).
bool is_void_method(const godot::Variant &p_base, const char *p_method);

// `Type.method(args)` for a static method of a builtin type (e.g. Vector2.from_angle).
bool call_builtin_static(godot::Variant::Type p_type, const godot::StringName &p_method, const godot::Variant **p_args, int p_argc, godot::Variant &r_ret, godot::String &r_error);

// `Script.new(args)` for a script resource (a compiled script, which loads
// as GDNCScript, so GDScript's own `new` method bind cannot be used); see
// gdnc::instantiate_script().
bool script_new(const godot::Variant &p_script, const godot::Variant *const *p_args, int p_argc, godot::Variant &r_ret, godot::String &r_error);
// script_new() of a script constant, whose compiled script (compiled_script())
// the call site keeps: finding it takes a lock in the engine on every
// call (the script's instance binding).
bool script_new(const godot::Variant &p_script, GDNCScript *p_compiled, const godot::Variant *const *p_args, int p_argc, godot::Variant &r_ret, godot::String &r_error);
// The compiled script `p_script` holds, or null for anything else.
GDNCScript *compiled_script(const godot::Variant &p_script);

} // namespace gdnc
