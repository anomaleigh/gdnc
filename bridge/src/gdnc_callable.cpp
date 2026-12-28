// Compiled lambdas, static functions and engine utility functions as
// Callables. See make_lambda() in gdnc_runtime_calls.h.

#include "class_info.h"
#include "gdnc_coroutine.h"
#include "gdnc_instance.h"
#include "gdnc_runtime.h"

#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/callable_custom.hpp>

#include <memory>
#include <new>
#include <vector>

using namespace godot;

namespace gdnc {

namespace {

// A Callable running compiled function `fn`. A lambda passes its captured
// values first, then the call's arguments, and a lambda using `self` runs on
// its owner's script instance, as GDScriptLambdaSelfCallable does; a static
// function has neither.
class CompiledCallable : public CallableCustom {
	MethodFn fn;
	const ClassInfo *klass; // The class the function belongs to.
	const char *name; // UTF-8, a literal of the generated code: made a String only when shown.
	// Copied natively, so freeing them makes no engine call for most values.
	std::unique_ptr<LocalVariant[]> captures;
	int capture_count = 0;
	// The owner for a lambda using `self`; otherwise the script it belongs
	// to, as GDScriptLambdaCallable reports.
	ObjectID object;
	// The owner itself, read only by call(), which runs just after the
	// engine's is_valid() found it alive (Callable::callp()), as
	// GDScriptLambdaSelfCallable keeps its `object` pointer.
	GDExtensionObjectPtr owner = nullptr;
	// A reference-counted owner, held as GDScriptLambdaSelfCallable holds it
	// (`reference`): the lambda keeps it alive. Other owners may be freed
	// first, which the call then reports.
	LocalVariant reference; // Nil without an engine call, as most lambdas leave it.
	bool uses_self;
	int argc; // The call's own parameters, captures not counted.
	bool is_lambda;

	static bool compare_equal(const CallableCustom *p_a, const CallableCustom *p_b) {
		const CompiledCallable *a = static_cast<const CompiledCallable *>(p_a);
		const CompiledCallable *b = static_cast<const CompiledCallable *>(p_b);
		// Each evaluation of a lambda is a Callable of its own; a static
		// function is the same Callable however it was obtained.
		return a == b || (!a->is_lambda && !b->is_lambda && a->fn == b->fn);
	}

	static bool compare_less(const CallableCustom *p_a, const CallableCustom *p_b) {
		return p_a < p_b;
	}

public:
	CompiledCallable(MethodFn p_fn, const ClassInfo *p_class, const char *p_name, ObjectID p_object, bool p_uses_self, int p_argc, bool p_is_lambda) :
			fn(p_fn), klass(p_class), name(p_name), object(p_object), uses_self(p_uses_self), argc(p_argc), is_lambda(p_is_lambda) {}

	// As GDScriptLambdaCallable's `captures` (a Vector): the first released
	// first, where C++ destroys an array from its end.
	~CompiledCallable() override {
		for (int i = 0; i < capture_count; i++) {
			release_held(captures[i].get());
		}
	}

	void set_captures(const Variant *const *p_captures, int p_count) {
		if (p_count == 0) {
			return;
		}
		captures.reset(new LocalVariant[p_count]);
		capture_count = p_count;
		for (int i = 0; i < p_count; i++) {
			captures[i] = *p_captures[i];
		}
	}
	void set_owner(GDExtensionObjectPtr p_owner) {
		owner = p_owner;
		if (object.is_ref_counted()) {
			object_result(p_owner, false, reference.get());
		}
	}

	uint32_t hash() const override {
		return is_lambda ? uint32_t(uintptr_t(this)) : uint32_t(uintptr_t(fn));
	}
	// As the interpreter shows them: GDScriptLambdaCallable's "name(lambda)"
	// and GDScriptLambdaSelfCallable's "name(self lambda)" (anonymous lambdas
	// are named "<anonymous lambda>"), and for a static
	// function the standard Callable(script, name) GDScript::_get() returns.
	String get_as_text() const override { return is_lambda ? String::utf8(name) + String(uses_self ? "(self lambda)" : "(lambda)") : String("GDScript::") + String::utf8(name); }
	CompareEqualFunc get_compare_equal_func() const override { return &compare_equal; }
	CompareLessFunc get_compare_less_func() const override { return &compare_less; }
	ObjectID get_object() const override { return object; }
	// Without `self`, `object` is the script, held until shutdown
	// (intern_compiled_script()): as GDScriptLambdaCallable::is_valid(), no
	// lookup.
	bool is_valid() const override { return uses_self ? gdextension_interface::object_get_instance_from_id(uint64_t(object)) != nullptr : object.is_valid(); }
	// What Callable::get_method() reports for the interpreter's equivalent;
	// the engine cannot ask an extension's callable (see callable_method()).
	StringName get_method() const { return String::utf8(name); }
	static bool is_compiled(const CallableCustom *p_custom) { return p_custom->get_compare_equal_func() == &compare_equal; }
	int get_argument_count(bool &r_is_valid) const override {
		r_is_valid = true;
		return argc;
	}

	void call(const Variant **p_arguments, int p_argcount, Variant &r_return_value, GDExtensionCallError &r_call_error) const override {
		void *self = nullptr;
		if (uses_self) {
			// As GDScriptLambdaSelfCallable::call(): the object must still have
			// a script instance this lambda can run on (one of its class, or
			// the lambda would read another class's storage).
			const CompiledClass *instance;
			void *storage = instance_storage(owner, instance);
			while (instance != nullptr && instance->info != klass) {
				instance = base_of(instance);
			}
			if (instance == nullptr) {
#ifdef DEBUG_ENABLED
				ERR_PRINT("Trying to call a lambda with an invalid instance.");
#endif
				r_call_error.error = GDEXTENSION_CALL_ERROR_INSTANCE_IS_NULL;
				return;
			}
			self = storage;
		}
		r_call_error = {};
		if (capture_count == 0) {
			fn(self, p_arguments, p_argcount, &r_return_value, r_call_error);
		} else {
			// Captured values first, then the call's: on the stack for a few.
			const size_t count = size_t(capture_count) + size_t(p_argcount);
			const Variant *few[8];
			std::vector<const Variant *> many;
			const Variant **arguments = few;
			if (count > 8) {
				many.resize(count);
				arguments = many.data();
			}
			for (int i = 0; i < capture_count; i++) {
				arguments[i] = &captures[i].get();
				// As GDScriptLambdaCallable::call(): a captured object freed since is passed as null.
				if (type_of(captures[i].get()) == Variant::OBJECT && is_freed(captures[i].get())) {
					ERR_PRINT(vformat(R"(Lambda capture at index %d was freed. Passed "null" instead.)", int64_t(i)));
					arguments[i] = &nil_variant.get();
				}
			}
			for (int i = 0; i < p_argcount; i++) {
				arguments[capture_count + i] = p_arguments[i];
			}
			fn(self, arguments, count, &r_return_value, r_call_error);
		}
		hand_out_state(r_return_value);
		// Count errors in the caller's arguments, as GDScriptLambdaCallable does.
		if (r_call_error.error == GDEXTENSION_CALL_ERROR_TOO_MANY_ARGUMENTS || r_call_error.error == GDEXTENSION_CALL_ERROR_TOO_FEW_ARGUMENTS) {
			r_call_error.expected -= capture_count;
		} else if (r_call_error.error == GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT) {
			r_call_error.argument -= capture_count;
		}
	}
};

// A utility function held as a value, as GDScriptUtilityCallable is for the
// interpreter: bound to no object, equal to any other Callable of the same
// function (UtilityCallableInfo in gdnc_runtime_calls.h).
class UtilityCallable : public CallableCustom {
	const UtilityCallableInfo *info;
	uint32_t name_hash;

	static bool compare_equal(const CallableCustom *p_a, const CallableCustom *p_b) {
		return p_a->hash() == p_b->hash();
	}

	static bool compare_less(const CallableCustom *p_a, const CallableCustom *p_b) {
		return p_a->hash() < p_b->hash();
	}

public:
	explicit UtilityCallable(const UtilityCallableInfo *p_info) :
			info(p_info), name_hash(String::utf8(p_info->name).hash()) {}

	uint32_t hash() const override { return name_hash; }
	StringName get_method() const { return StringName(info->name); }
	static bool is_utility(const CallableCustom *p_custom) { return p_custom->get_compare_equal_func() == &compare_equal; }
	String get_as_text() const override { return String(info->gdscript ? "@GDScript::" : "@GlobalScope::") + String::utf8(info->name); }
	CompareEqualFunc get_compare_equal_func() const override { return &compare_equal; }
	CompareLessFunc get_compare_less_func() const override { return &compare_less; }
	ObjectID get_object() const override { return ObjectID(); }
	bool is_valid() const override { return true; }
	int get_argument_count(bool &r_is_valid) const override {
		r_is_valid = true;
		return info->argc;
	}

	void call(const Variant **p_arguments, int p_argcount, Variant &r_return_value, GDExtensionCallError &r_call_error) const override {
		r_call_error = {};
		info->call(p_arguments, p_argcount, r_return_value, r_call_error);
	}
};

// The ObjectID of the script of compiled class `p_class`.
ObjectID script_id(const ClassInfo *p_class) {
	// Read from the Variant (Variant::ObjData's id), not through a wrapper of the script.
	const Variant &script = *intern_compiled_script(p_class);
	return type_of(script) == Variant::OBJECT ? ObjectID(object_id_of(script)) : ObjectID();
}

// A compiled script's new() as a Callable, standing in for the
// interpreter's standard Callable(script, "new"): that Callable shows its
// object's class, which for a compiled script would be GDNCScript.
class ScriptNewCallable : public CallableCustom {
	Variant script;

	static bool compare_equal(const CallableCustom *p_a, const CallableCustom *p_b) {
		return p_a->get_object() == p_b->get_object();
	}

	static bool compare_less(const CallableCustom *p_a, const CallableCustom *p_b) {
		return uint64_t(p_a->get_object()) < uint64_t(p_b->get_object());
	}

public:
	explicit ScriptNewCallable(const Variant &p_script) :
			script(p_script) {}

	uint32_t hash() const override { return uint32_t(uint64_t(get_object())); }
	String get_as_text() const override { return "GDScript::new"; }
	CompareEqualFunc get_compare_equal_func() const override { return &compare_equal; }
	CompareLessFunc get_compare_less_func() const override { return &compare_less; }
	ObjectID get_object() const override {
		const Object *object = script.get_validated_object();
		return object != nullptr ? ObjectID(object->get_instance_id()) : ObjectID();
	}
	StringName get_method() const { return "new"; }
	static bool is_script_new(const CallableCustom *p_custom) { return p_custom->get_compare_equal_func() == &compare_equal; }

	void call(const Variant **p_arguments, int p_argcount, Variant &r_return_value, GDExtensionCallError &r_call_error) const override {
		r_call_error = {};
		String error;
		if (!script_new(script, p_arguments, p_argcount, r_return_value, error)) {
			r_call_error.error = GDEXTENSION_CALL_ERROR_INVALID_METHOD;
			r_return_value = error;
		}
	}
};

} // namespace

Variant make_script_new_callable(const Variant &p_script) {
	return Callable(memnew(ScriptNewCallable(p_script)));
}

void make_lambda(MethodFn p_fn, const ClassInfo *p_class, const char *p_name, GDExtensionObjectPtr p_self_owner, const Variant *const *p_captures, int p_capture_count, int p_argc, Variant &r_ret) {
	const ObjectID object = p_self_owner != nullptr ? ObjectID(gdextension_interface::object_get_instance_id(p_self_owner)) : script_id(p_class);
	CompiledCallable *callable = memnew(CompiledCallable(p_fn, p_class, p_name, object, p_self_owner != nullptr, p_argc, true));
	if (p_self_owner != nullptr) {
		callable->set_owner(p_self_owner);
	}
	callable->set_captures(p_captures, p_capture_count);
	const Callable result(callable);
	new (&r_ret) Variant(result); // r_ret is nil, which needs no destructor.
}

Variant make_static_callable(MethodFn p_fn, const ClassInfo *p_class, const char *p_name, int p_argc) {
	return Callable(memnew(CompiledCallable(p_fn, p_class, p_name, script_id(p_class), false, p_argc, false)));
}

Variant make_utility_callable(const UtilityCallableInfo *p_info) {
	return Callable(memnew(UtilityCallable(p_info)));
}

StringName callable_method(const Callable &p_callable) {
	if (!p_callable.is_custom()) {
		return StringName();
	}
	// An await's connection, bound or not (the engine's bind, which
	// get_custom() does not give): the only custom callable whose object is
	// a compiled coroutine's state (gdnc_coroutine.cpp, ResumeCallable).
	// existing_wrapper(): a state always has its wrapper; no other object gets one.
	if (Object::cast_to<GDNCFunctionState>(existing_wrapper(gdextension_interface::object_get_instance_from_id(uint64_t(p_callable.get_object_id())))) != nullptr) {
		static const StringName signal_callback("_signal_callback");
		return signal_callback;
	}
	const CallableCustom *custom = p_callable.get_custom();
	if (custom == nullptr) {
		return StringName();
	}
	if (CompiledCallable::is_compiled(custom)) {
		return static_cast<const CompiledCallable *>(custom)->get_method();
	}
	if (UtilityCallable::is_utility(custom)) {
		return static_cast<const UtilityCallable *>(custom)->get_method();
	}
	if (ScriptNewCallable::is_script_new(custom)) {
		return static_cast<const ScriptNewCallable *>(custom)->get_method();
	}
	return StringName();
}

} // namespace gdnc
