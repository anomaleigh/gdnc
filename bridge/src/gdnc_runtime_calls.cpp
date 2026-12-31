// Part of gdnc_runtime.h: calls of compiled, engine and utility functions.

#include "gdnc_runtime.h"

#include "class_info.h"
#include "gdnc_coroutine.h"
#include "gdnc_instance.h"
#include "gdnc_runtime_internal.h"
#include "gdnc_script.h"

#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/gd_extension_manager.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/core/gdextension_interface_loader.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <climits>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

using namespace godot;

namespace gdnc {

bool object_is_class(GDExtensionObjectPtr p_object, const StringName &p_class) {
	static MethodBindCache cache = { "Object", "is_class", INT64_C(2619796661), nullptr };
	const void *args[] = { &p_class };
	int8_t ret = 0;
	return ptrcall_method_bind(cache, p_object, args, &ret) && ret != 0;
}

// Whether `p_object` is of engine class `p_class`, for `is`, `as` and typed
// values. A compiled script counts as a GDScript: in a compiled build every
// project script is a GDNCScript, and code testing for GDScript means "a
// script of the project" (my call; reflect_call() answers get_class() and
// is_class() to match). It is a GDScript's classes, then: not a GDNCScript
// or a ScriptExtension, the two classes a GDScript lacks.
bool is_engine_class(GDExtensionObjectPtr p_object, const StringName &p_class) {
	static const StringName gdscript("GDScript");
	static const StringName gdnc_script("GDNCScript");
	static const StringName script_extension("ScriptExtension");
	if ((same_name(p_class, gdscript) || same_name(p_class, gdnc_script) || same_name(p_class, script_extension)) && object_is_class(p_object, gdnc_script)) {
		return same_name(p_class, gdscript);
	}
	return object_is_class(p_object, p_class);
}

Variant call_base(void *p_instance, const ClassInfo *p_class) {
	return p_instance != nullptr ? object_variant(static_cast<InstanceHeader *>(p_instance)->owner.object()) : *intern_compiled_script(p_class);
}

// Looks up the cache's method bind on first use.
static bool resolve_bind(MethodBindCache &p_cache, String &r_error) {
	if (p_cache.method_bind() == nullptr) {
		const StringName class_name(p_cache.class_name);
		const StringName method(p_cache.method);
		p_cache.bind.store(gdextension_interface::classdb_get_method_bind(class_name._native_ptr(), method._native_ptr(), p_cache.hash), std::memory_order_relaxed);
		if (p_cache.method_bind() == nullptr) {
			r_error = vformat("Engine method '%s.%s' not found (hash %d); was the code generated for this Godot version?", p_cache.class_name, p_cache.method, p_cache.hash);
			return false;
		}
	}
	return true;
}

// The entry named `p_name` of a list of methods or properties.
static Dictionary info_named(const TypedArray<Dictionary> &p_infos, const StringName &p_name) {
	for (int i = 0; i < p_infos.size(); i++) {
		const Dictionary info = p_infos[i];
		if (StringName(info["name"]) == p_name) {
			return info;
		}
	}
	return Dictionary();
}

// Whether a script of `p_object` has a function `p_method`, which a call by
// name reaches before the engine's.
static bool script_has_function(const Object *p_object, const StringName &p_method) {
	Script *script = Object::cast_to<Script>(p_object->get_script().get_validated_object());
	return script != nullptr && !info_named(script->get_script_method_list(), p_method).is_empty();
}

static Variant::Type type_named(const Dictionary &p_info) {
	return Variant::Type(int64_t(p_info.get("type", Variant::NIL)));
}

static bool is_object_property(const Object *p_object, const StringName &p_name) {
	return Variant::OBJECT == type_named(info_named(ClassDBSingleton::get_singleton()->class_get_property_list(p_object->get_class()), p_name));
}

// `p_args` with null for each freed object given to an Object parameter of
// engine method `p_class`.`p_method`, or to an object property by set(): the
// engine casts it to the parameter's class (VariantCaster), which reads the
// freed object's, and gives null where it survives that. For one given as a
// RID, which the engine asks it for, an empty one. Empty if there is none.
// `r_argument`: the first given as an object, as the called method counts them
// (call()'s error does), else -1. `p_object`, if any, is the one called.
[[gnu::cold]] static std::vector<const Variant *> without_freed(const Object *p_object, StringName p_class, StringName p_method, const Variant *const *p_args, int p_argc, int &r_argument) {
	static const Variant null;
	static const Variant no_rid = RID();
	r_argument = -1;
	int first = 0; // call()'s own arguments come after the name it calls.
	while (p_object != nullptr && p_method == StringName("call") && first < p_argc && (type_of(*p_args[first]) == Variant::STRING || type_of(*p_args[first]) == Variant::STRING_NAME)) {
		p_method = *p_args[first++];
		p_class = p_object->get_class();
		if (script_has_function(p_object, p_method)) {
			return {};
		}
	}
	std::vector<const Variant *> args(p_args, p_args + p_argc);
	if (p_object != nullptr && p_method == StringName("set") && p_argc == first + 2) {
		if (!is_freed(*p_args[first + 1]) || script_has_function(p_object, "_set") || !is_object_property(p_object, *p_args[first])) {
			return {};
		}
		args[first + 1] = &null;
		r_argument = 1;
		return args;
	}
	const Array parameters = info_named(ClassDBSingleton::get_singleton()->class_get_method_list(p_class), p_method).get("args", Array());
	bool found = false;
	for (int i = MIN(p_argc, first + int(parameters.size())) - 1; i >= first; i--) {
		const Variant::Type type = type_named(parameters[i - first]);
		if (type == Variant::OBJECT && is_freed(*p_args[i])) {
			args[i] = &null;
			r_argument = i - first;
			found = true;
		} else if (no_rid_of_freed(type, *p_args[i])) {
			args[i] = &no_rid;
			found = true;
		}
	}
	return found ? args : std::vector<const Variant *>();
}

void call_with_freed(Variant &p_base, const StringName &p_method, const Variant **p_args, int p_argc, Variant &r_ret, GDExtensionCallError &r_error) {
	const Object *object = p_base.get_validated_object();
	int argument = -1;
	std::vector<const Variant *> args;
	if (object != nullptr && !script_has_function(object, p_method)) {
		args = without_freed(object, object->get_class(), p_method, p_args, p_argc, argument);
	}
	p_base.callp(p_method, args.empty() ? p_args : args.data(), p_argc, r_ret, r_error);
	if (argument >= 0 && r_error.error == GDEXTENSION_CALL_OK) {
		r_error = { GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT, argument, Variant::OBJECT };
	}
}

void set_named_freed(Variant &p_base, const StringName &p_name, const Variant &p_value, bool &r_valid) {
	const Object *object = p_base.get_validated_object();
	const Variant name = p_name;
	const Variant *args[] = { &name, &p_value };
	int argument;
	const std::vector<const Variant *> found = object != nullptr ? without_freed(object, String(), "set", args, 2, argument) : std::vector<const Variant *>();
	p_base.set_named(p_name, found.empty() ? p_value : *found[1], r_valid);
	r_valid = r_valid && found.empty();
}

// Calls the method bind in `p_cache` on the engine object `p_object` (held
// by `p_base`), which is null for static methods.
// `p_base` is the receiver as the script held it, for the error message;
// null for the script's own object, of which one is built only then.
// `p_passes_any`: a method that hands its arguments on, freed objects too.
static bool call_bind(MethodBindCache &p_cache, GDExtensionObjectPtr p_object, const Variant *p_base, const Variant **p_args, int p_argc, Variant *r_ret, String &r_error, bool p_passes_any = false) {
	if (!resolve_bind(p_cache, r_error)) {
		return false;
	}
	// The call constructs its result in place, so give it a nil Variant (as
	// godot-cpp's own wrappers do) rather than r_ret, which may hold a value.
	GDExtensionCallError error;
	LocalVariant result;
	Variant &ret = result.get();
	int argument = -1;
	std::vector<const Variant *> args;
	if (!p_passes_any && has_freed(p_args, p_argc)) [[unlikely]] {
		args = without_freed(p_object != nullptr ? object_variant(p_object).get_validated_object() : nullptr, p_cache.class_name, p_cache.method, p_args, p_argc, argument);
	}
	gdextension_interface::object_method_bind_call(p_cache.method_bind(), p_object, reinterpret_cast<GDExtensionConstVariantPtr *>(args.empty() ? p_args : args.data()), p_argc, &ret, &error);
	if (argument >= 0 && error.error == GDEXTENSION_CALL_OK) {
		error = { GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT, argument, Variant::OBJECT };
		if (r_ret != nullptr) {
			assign(*r_ret, ret); // A release build goes on with it.
		}
	}
	if (error.error != GDEXTENSION_CALL_OK) {
		// OPCODE_CALL_METHOD_BIND and OPCODE_CALL_NATIVE_STATIC.
		r_error = p_object != nullptr ? call_failure(error, StringName(p_cache.method), p_base != nullptr ? *p_base : object_variant(p_object), p_args, p_argc, ret)
									  : call_error_text(vformat("static function '%s' in type '%s'", p_cache.method, p_cache.class_name), p_args, p_argc, ret, error);
		return false;
	}
	if (r_ret != nullptr) {
		assign(*r_ret, std::move(ret));
	}
	return true;
}

bool call_discarded(MethodBindCache &p_cache, GDExtensionObjectPtr p_self, const Variant **p_args, int p_argc, String &r_error) {
	return call_bind(p_cache, p_self, nullptr, p_args, p_argc, nullptr, r_error, true);
}

bool call_super_native(MethodBindCache &p_cache, GDExtensionObjectPtr p_self, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
	if (!resolve_bind(p_cache, r_error)) {
		return false;
	}
	GDExtensionCallError error;
	LocalVariant result;
	Variant &ret = result.get();
	gdextension_interface::object_method_bind_call(p_cache.method_bind(), p_self, reinterpret_cast<GDExtensionConstVariantPtr *>(p_args), p_argc, &ret, &error);
	if (error.error != GDEXTENSION_CALL_OK) {
		// OPCODE_CALL_SELF_BASE: `function 'name'`, no base.
		r_error = call_error_text(vformat("function '%s'", p_cache.method), p_args, p_argc, ret, error);
		return false;
	}
	assign(r_ret, std::move(ret));
	return true;
}

// As GDScript::callp() first: a function of the script or a base script,
// called if static, else refused. False if it has none.
static bool call_script_function(const CompiledClass *p_compiled, const StringName &p_method, const Variant **p_args, int p_argc, Variant &r_ret, GDExtensionCallError &r_error) {
	const MethodDesc *const *method = p_compiled->methods.getptr(p_method);
	if (method == nullptr) {
		return false;
	}
	r_error = {};
	if (((*method)->flags & METHOD_FLAG_STATIC) == 0) {
		r_error.error = GDEXTENSION_CALL_ERROR_INVALID_METHOD;
		r_ret = "Can't call non-static function '" + String(p_method) + "' in script.";
		return true;
	}
	(*method)->fn(nullptr, p_args, p_argc, &r_ret, r_error);
	return true;
}

bool call_held_script_function(const Variant &p_base, const StringName &p_method, const Variant **p_args, int p_argc, Variant &r_ret, GDExtensionCallError &r_error) {
	const CompiledClass *compiled = GDNCScript::compiled_class_of(held_object(p_base));
	return compiled != nullptr && call_script_function(compiled, p_method, p_args, p_argc, r_ret, r_error);
}

bool call_script_static(const Variant &p_base, const StringName &p_method, const Variant **p_args, int p_argc, Variant &r_ret, GDExtensionCallError &r_error) {
	const GDExtensionObjectPtr object = held_object(p_base);
	const CompiledClass *compiled = object != nullptr ? GDNCScript::compiled_class_of(object) : nullptr;
	if (compiled == nullptr) {
		return false;
	}
	// new() is the script's own (GDNCScript::_new()); a failure there, such
	// as an abstract class, is final, as GDScript::callp() decides it
	// before trying the native base.
	if (p_method == StringName("new")) {
		return false;
	}
	// As GDScript::callp(), after the engine found no method of the script
	// object itself: a function of the script or a base script, then the
	// engine class at the root of the hierarchy (its static methods).
	if (call_script_function(compiled, p_method, p_args, p_argc, r_ret, r_error)) {
		return true;
	}
	r_error = {};
	Variant native = *intern_native_class(compiled->info->base_type);
	native.callp(p_method, p_args, p_argc, r_ret, r_error);
	return true;
}

// `script.call(&"name", ...)` and `script.callv(&"name", [...])` on a compiled
// script: its static function, as GDScript::callp() checks those before the
// engine's methods. Returns false if `p_method` is neither, or the script has
// no such static function.
static bool call_script_static_by_name(const char *p_method, const Variant &p_base, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
	const bool callv = strcmp(p_method, "callv") == 0;
	if ((!callv && strcmp(p_method, "call") != 0) || p_argc < 1 || p_argc > (callv ? 2 : INT_MAX)) {
		return false;
	}
	// A compiled script always has its wrapper; any other object gets none.
	const GDNCScript *script = Object::cast_to<GDNCScript>(existing_wrapper(held_object(p_base)));
	if (script == nullptr) {
		return false;
	}
	const Variant &name = *p_args[0];
	if (name.get_type() != Variant::STRING_NAME && name.get_type() != Variant::STRING) {
		return false;
	}
	// The script object's own methods (get_path(), can_instantiate()...)
	// are the engine's, as GDScript::callp() asks Script::callp() before
	// the native base.
	if (script->get_compiled_class() != nullptr && !script->get_compiled_class()->methods.has(name) && ClassDBSingleton::get_singleton()->class_has_method(script->get_class(), name)) {
		return false;
	}
	std::vector<const Variant *> arguments;
	Array array;
	if (callv) {
		if (p_argc < 2 || p_args[1]->get_type() != Variant::ARRAY) {
			return false;
		}
		array = *p_args[1];
		for (int i = 0; i < array.size(); i++) {
			arguments.push_back(&array[i]);
		}
	} else {
		arguments.assign(p_args + 1, p_args + p_argc);
	}
	GDExtensionCallError error;
	if (!call_script_static(p_base, name, arguments.data(), arguments.size(), r_ret, error)) {
		return false;
	}
	if (error.error != GDEXTENSION_CALL_OK) {
		r_error = call_failure(error, StringName(p_method), p_base, p_args, p_argc, r_ret);
	}
	return true;
}

bool call_method_bind(MethodBindCache &p_cache, const Variant &p_base, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
#ifdef DEBUG_ENABLED
	GDExtensionObjectPtr object = call_receiver(p_base);
#else
	GDExtensionObjectPtr object = wrong_class_kept.load(std::memory_order_relaxed) ? checked_receiver(p_cache, p_base) : call_receiver(p_base);
#endif
	if (object == nullptr) {
		r_error = method_bind_error(p_cache, p_base);
		return false;
	}
	int8_t script_call = p_cache.script_call.load(std::memory_order_relaxed);
	if (script_call < 0) {
		script_call = strcmp(p_cache.method, "call") == 0 || strcmp(p_cache.method, "callv") == 0;
		p_cache.script_call.store(script_call, std::memory_order_relaxed);
	}
	if (script_call && call_script_static_by_name(p_cache.method, p_base, p_args, p_argc, r_ret, r_error)) {
		return r_error.is_empty();
	}
	return call_bind(p_cache, object, &p_base, p_args, p_argc, &r_ret, r_error);
}

bool call_method_bind(MethodBindCache &p_cache, GDExtensionObjectPtr p_self, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
	return call_bind(p_cache, p_self, nullptr, p_args, p_argc, &r_ret, r_error);
}

// Calls the cache's method bind on an engine object with native arguments.
static bool ptrcall_bind(MethodBindCache &p_cache, GDExtensionObjectPtr p_object, const void **p_args, void *r_ret) {
	if (p_object == nullptr) {
		return false;
	}
	GDExtensionMethodBindPtr bind = p_cache.method_bind();
	if (bind == nullptr) {
		String error;
		if (!resolve_bind(p_cache, error)) {
			return false;
		}
		bind = p_cache.method_bind();
	}
	gdextension_interface::object_method_bind_ptrcall(bind, p_object, p_args, r_ret);
	return true;
}

bool ptrcall_method_bind(MethodBindCache &p_cache, GDExtensionObjectPtr p_base, const void **p_args, void *r_ret) {
	return ptrcall_bind(p_cache, p_base, p_args, r_ret);
}

Variant object_variant(GDExtensionObjectPtr p_object) {
	static const GDExtensionVariantFromTypeConstructorFunc construct = gdextension_interface::get_variant_from_type_constructor(GDEXTENSION_VARIANT_TYPE_OBJECT);
	LocalVariant value;
	construct(value.get()._native_ptr(), &p_object);
	return std::move(value.get()); // godot-cpp's move leaves `value` nil (its zeroed bytes).
}

// Whether no extension class other than GDNC's own is `p_class` or extends
// it. Object::get()/set() ask an extension instance's own _get/_set before
// the engine class's getters and setters, so where such a class could be
// the object's class, only the lookup by name is exact. GDNC's classes
// (named GDNC*) define no _get/_set.
static bool find_no_extension_accessors(const char *p_class) {
	ClassDBSingleton *class_db = ClassDBSingleton::get_singleton();
	const StringName class_name(p_class);
	PackedStringArray classes = class_db->get_inheriters_from_class(class_name);
	classes.push_back(class_name);
	for (const String &name : classes) {
		const ClassDBSingleton::APIType api = class_db->class_get_api_type(name);
		if ((api == ClassDBSingleton::API_EXTENSION || api == ClassDBSingleton::API_EDITOR_EXTENSION) && !name.begins_with("GDNC")) {
			return false;
		}
	}
	return true;
}

// Whether every extension the engine loads at its start has registered its
// classes: the main loop is made after the last initialisation level.
static bool start_classes_registered() {
	static MethodBindCache get_main_loop = { "Engine", "get_main_loop", INT64_C(1016888095), nullptr };
	static std::atomic<bool> registered{ false };
	if (!registered.load(std::memory_order_relaxed)) {
		GDExtensionObjectPtr main_loop = nullptr;
		ptrcall_method_bind(get_main_loop, Engine::get_singleton()->_owner, nullptr, &main_loop);
		if (main_loop == nullptr) {
			return false;
		}
		registered.store(true, std::memory_order_relaxed);
	}
	return true;
}

// Standard containers, as in is_void_method(). Each name is a literal of this
// library.
static std::mutex known_mutex;
static std::string known_extensions;
static std::unordered_map<std::string_view, bool> known_accessors;

void forget_extension_accessors() {
	std::lock_guard<std::mutex> lock(known_mutex);
	known_accessors.clear();
}

// find_no_extension_accessors(), which walks every engine class, once per
// class instead of once per call site: a frame that runs much code for the
// first time paid for tens of walks. The answers hold for the extensions
// that were listed when they were found. The engine lists an extension that
// the running game loads only after its classes are registered and code has
// run that may use them: see no_extension_accessors().
static bool known_no_extension_accessors(const char *p_class) {
	std::string extensions;
	for (const String &path : GDExtensionManager::get_singleton()->get_loaded_extensions()) {
		extensions += path.utf8().get_data();
		extensions += '\n';
	}
	{
		std::lock_guard<std::mutex> lock(known_mutex);
		if (known_extensions != extensions) {
			known_extensions = extensions;
			known_accessors.clear();
		}
		if (const auto found = known_accessors.find(p_class); found != known_accessors.end()) {
			return found->second;
		}
	}
	// Outside the lock: the engine takes its own.
	const bool none = find_no_extension_accessors(p_class);
	std::lock_guard<std::mutex> lock(known_mutex);
	if (known_extensions == extensions) {
		known_accessors.emplace(p_class, none);
	}
	return none;
}

// Whether `p_object` may be of an extension's class: not if its
// Object::_extension is null, once that is found (InstanceLookup).
static bool may_be_of_extension(GDExtensionObjectPtr p_object) {
	if (!instance_lookup.callbacks_native.load(std::memory_order_acquire)) {
		return true;
	}
	const void *extension;
	std::memcpy(&extension, static_cast<const uint8_t *>(p_object) + instance_lookup.extension_offset, sizeof(extension));
	return extension != nullptr;
}

// find_no_extension_accessors() for a call site's first object. The kept
// answer is not taken before start_classes_registered(), nor for an object
// it cannot be right for: one of an extension that is still being loaded.
static bool no_extension_accessors(const char *p_class, GDExtensionObjectPtr p_object) {
	if (start_classes_registered()) {
		if (!known_no_extension_accessors(p_class)) {
			return false;
		}
		if (!may_be_of_extension(p_object)) {
			return true;
		}
	}
	return find_no_extension_accessors(p_class);
}

bool test_class(ObjectClass &p_cache, const char *p_class, GDExtensionObjectPtr p_object) {
	void *tag = p_cache.tag.load(std::memory_order_relaxed);
	if (tag == nullptr) {
		const StringName name(p_class);
		tag = gdextension_interface::classdb_get_class_tag(name._native_ptr());
		p_cache.tag.store(tag, std::memory_order_relaxed);
	}
	if (tag == nullptr || gdextension_interface::object_cast_to(p_object, tag) == nullptr) {
		return false;
	}
	const void *vtable;
	std::memcpy(&vtable, p_object, sizeof(vtable));
	p_cache.passed.store(vtable, std::memory_order_relaxed);
	return true;
}

std::atomic<bool> wrong_class_kept{ false };

GDExtensionObjectPtr checked_receiver(MethodBindCache &p_cache, const Variant &p_base) {
	const GDExtensionObjectPtr object = held_object(p_base);
	if (object == nullptr) {
		return nullptr;
	}
	const void *vtable;
	std::memcpy(&vtable, object, sizeof(vtable));
	if (vtable == p_cache.receiver.passed.load(std::memory_order_relaxed)) {
		return object;
	}
	const StringName name(p_cache.class_name);
	if (!is_engine_class(object, name)) {
		return nullptr;
	}
	// An extension's class has its engine base's vtable, so it is tested every time.
	const ClassDBSingleton::APIType api = ClassDBSingleton::get_singleton()->class_get_api_type(name);
	if (api == ClassDBSingleton::API_CORE || api == ClassDBSingleton::API_EDITOR) {
		p_cache.receiver.passed.store(vtable, std::memory_order_relaxed);
	}
	return object;
}

bool ptrcall_checked(MethodBindCache &p_cache, const Variant &p_base, const void **p_args, void *r_ret) {
	return ptrcall_method_bind(p_cache, checked_receiver(p_cache, p_base), p_args, r_ret);
}

// Whether a property access on `p_base` may skip Object::get()/set(): the
// call site's class allows it (no_extension_accessors()), the object is of
// that class, and its script, if any, has no corresponding hook (_get or
// _set). Script members cannot share an engine property's name (the analyser
// rejects that), so the script instance answers such a name only through
// that hook.
bool resolve_property_access(PropertyCache &p_cache, GDExtensionObjectPtr p_base, bool p_set) {
	if (p_base == nullptr) {
		return false;
	}
	int8_t direct = p_cache.direct.load(std::memory_order_acquire);
	if (direct < 0) {
		String error;
		direct = resolve_bind(p_cache.accessor, error) && no_extension_accessors(p_cache.accessor.class_name, p_base) ? 1 : 0;
		p_cache.direct.store(direct, std::memory_order_release);
	}
	if (direct != 1 || !is_of_class(p_cache.accessor.receiver, p_cache.accessor.class_name, p_base)) {
		return false;
	}
	// object_has_script_method() is false without a script instance, which
	// is read natively where its offset is known (InstanceLookup), and for
	// a GDNC one is its class's answer (instance_has_method()), found here
	// without the trip through the engine.
	const int32_t offset = instance_lookup.script_instance_offset.load(std::memory_order_acquire);
	if (offset >= 0) {
		const void *script_instance;
		std::memcpy(&script_instance, static_cast<const uint8_t *>(p_base) + offset, sizeof(script_instance));
		if (script_instance == nullptr) {
			return true;
		}
	}
	if (const CompiledClass *compiled = instance_class(p_base)) {
		return !(p_set ? compiled->has_set_hook : compiled->has_get_hook);
	}
	static const StringName get_hook("_get");
	static const StringName set_hook("_set");
	return !gdextension_interface::object_has_script_method(p_base, (p_set ? set_hook : get_hook)._native_ptr());
}

String method_bind_error(const MethodBindCache &p_cache, const Variant &p_base) {
	if (p_cache.method_bind() == nullptr) {
		String error;
		MethodBindCache lookup = { p_cache.class_name, p_cache.method, p_cache.hash, nullptr };
		if (!resolve_bind(lookup, error)) {
			return error;
		}
	}
	if (held_object(p_base) != nullptr) { // Of another class (wrong_class_kept).
		return vformat("Cannot call method '%s' of '%s' on a value of type '%s'.", p_cache.method, p_cache.class_name, debug_type_name(p_base));
	}
	// METHOD_CALL_ON_FREED_INSTANCE_ERROR and METHOD_CALL_ON_NULL_VALUE_ERROR.
	return vformat(is_freed(p_base) ? "Cannot call method '%s' on a previously freed instance." : "Cannot call method '%s' on a null value.", p_cache.method);
}

void call_utility(UtilityCache &p_cache, const void *const *p_args, int p_argc, void *r_ret) {
	GDExtensionPtrUtilityFunction function = p_cache.function.load(std::memory_order_relaxed);
	if (function == nullptr) {
		const StringName name(p_cache.name);
		function = gdextension_interface::variant_get_ptr_utility_function(name._native_ptr(), p_cache.hash);
		p_cache.function.store(function, std::memory_order_relaxed);
		ERR_FAIL_NULL_MSG(function, vformat("Utility function '%s' not found (hash %d); was the code generated for this Godot version?", p_cache.name, p_cache.hash));
	}
	function(r_ret, p_args, p_argc);
}

bool call_static_method_bind(MethodBindCache &p_cache, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
	return call_bind(p_cache, nullptr, nullptr, p_args, p_argc, &r_ret, r_error);
}

bool is_void_method(const Variant &p_base, const char *p_method) {
	const GDExtensionObjectPtr object = held_object(p_base);
	if (object == nullptr) {
		return false;
	}
	// Object::get_class() through its method bind: no godot-cpp wrapper.
	static MethodBindCache get_class = { "Object", "get_class", INT64_C(201670096), nullptr };
	String class_name;
	ptrcall_method_bind(get_class, object, nullptr, &class_name);
	// Asked after every nil result of a call by name of such a method (debug
	// builds), so each class's answer is looked up once.
	// Standard containers: a static of godot-cpp values would be destroyed
	// after the engine at exit.
	static std::mutex known_mutex;
	static std::unordered_map<std::string, bool> known;
	const std::string key = std::string(class_name.utf8().get_data()) + "." + p_method;
	{
		std::lock_guard<std::mutex> lock(known_mutex);
		if (const auto found = known.find(key); found != known.end()) {
			return found->second;
		}
	}
	const StringName method = StringName(String::utf8(p_method));
	bool is_void = false;
	const TypedArray<Dictionary> methods = ClassDBSingleton::get_singleton()->class_get_method_list(class_name, false);
	for (int i = 0; i < methods.size(); i++) {
		const Dictionary info = methods[i];
		if (StringName(info["name"]) == method) {
			// A method bind, as ClassDB::get_method() finds: the list also
			// holds the class's virtual methods (`_ready`), which have none.
			const Dictionary ret = info["return"];
			is_void = !(int(info["flags"]) & METHOD_FLAG_VIRTUAL) && int(ret["type"]) == Variant::NIL && !(int(ret["usage"]) & PROPERTY_USAGE_NIL_IS_VARIANT);
			break;
		}
	}
	std::lock_guard<std::mutex> lock(known_mutex);
	known.emplace(key, is_void);
	return is_void;
}

bool call_builtin_static(Variant::Type p_type, const StringName &p_method, const Variant **p_args, int p_argc, Variant &r_ret, String &r_error) {
	GDExtensionCallError error;
	LocalVariant result;
	Variant &ret = result.get();
	Variant::callp_static(p_type, p_method, p_args, p_argc, ret, error);
	if (error.error != GDEXTENSION_CALL_OK) {
		r_error = call_error_text(vformat("static function '%s' in type '%s'", p_method, Variant::get_type_name(p_type)), p_args, p_argc, ret, error);
		return false;
	}
	assign(r_ret, std::move(ret));
	return true;
}

GDNCScript *compiled_script(const Variant &p_script) {
	// A Variant holding a script holds a reference: its object is live, and,
	// for a compiled one, has its wrapper (existing_wrapper(), no new one).
	return Object::cast_to<GDNCScript>(existing_wrapper(held_object(p_script)));
}

bool script_new(const Variant &p_script, const Variant *const *p_args, int p_argc, Variant &r_ret, String &r_error) {
	return script_new(p_script, compiled_script(p_script), p_args, p_argc, r_ret, r_error);
}

bool script_new(const Variant &p_script, GDNCScript *p_compiled, const Variant *const *p_args, int p_argc, Variant &r_ret, String &r_error) {
	GDExtensionCallError error = {};
	const Variant **args = const_cast<const Variant **>(p_args);
	if (p_compiled == nullptr) {
		// Not a compiled script: a GDScript made at runtime from source
		// (GDScript.new() + reload()), which keeps its own new().
		Variant script = p_script;
		Variant ret;
		script.callp("new", args, p_argc, ret, error);
		r_ret = ret;
		if (error.error != GDEXTENSION_CALL_OK) {
			r_error = call_failure(error, StringName("new"), p_script, args, p_argc, ret);
			return false;
		}
		return true;
	}
	// Empty unless it fails, so no engine call to make or destroy it.
	LocalString message_storage;
	String &message = message_storage.get();
	if (!call_new(p_compiled, p_args, p_argc, r_ret, error, message)) {
		// As GDScript::_new() fails: the message as the call's return value.
		if (!message.is_empty()) {
			r_ret = message;
		}
		r_error = call_failure(message.is_empty() ? error : GDExtensionCallError{ GDEXTENSION_CALL_ERROR_INVALID_METHOD, 0, 0 }, StringName("new"), p_script, args, p_argc, message);
		return false;
	}
	return true;
}

void object_script(GDExtensionObjectPtr p_object, Variant &r_script) {
	static MethodBindCache cache = { "Object", "get_script", INT64_C(1214101251), nullptr };
	ptrcall_method_bind(cache, p_object, nullptr, &r_script);
}

bool reflect_call(const char *p_method, const Variant &p_base, const Variant *p_arg, Variant &r_ret) {
	if (std::strcmp(p_method, "get_method") == 0) {
		const StringName method = type_of(p_base) == Variant::CALLABLE ? callable_method(p_base) : StringName();
		if (method == StringName()) {
			return false;
		}
		r_ret = method;
		return true;
	}
	// A compiled script, or a compiled coroutine's state, always has its
	// wrapper; any other object gets none. Both are reference-counted: any
	// other value is neither, without the lookups.
	if (!is_ref_counted(p_base)) {
		return false;
	}
	// is_class() differs for them only with the classes the interpreter's
	// GDScript and GDScriptFunctionState have and theirs lack, or the
	// reverse: any other StringName's answer is the engine's, without the
	// lookups.
	if (std::strcmp(p_method, "is_class") == 0 && p_arg != nullptr && type_of(*p_arg) == Variant::STRING_NAME) {
		static const StringName names[] = { StringName("GDScript"), StringName("GDNCScript"), StringName("ScriptExtension"), StringName("GDScriptFunctionState"), StringName("GDNCFunctionState") };
		const StringName &name = *internal_pointer<StringName>(*p_arg);
		if (std::none_of(std::begin(names), std::end(names), [&](const StringName &p_name) { return same_name(name, p_name); })) {
			return false;
		}
	}
	Object *object = existing_wrapper(held_object(p_base));
	if (Object::cast_to<GDNCFunctionState>(object) != nullptr) {
		// The interpreter's GDScriptFunctionState, as which it shows (_to_string()).
		static const StringName interpreted("GDScriptFunctionState");
		static const StringName compiled("GDNCFunctionState");
		if (std::strcmp(p_method, "get_class") == 0) {
			r_ret = String(interpreted);
			return true;
		}
		if (std::strcmp(p_method, "is_class") == 0 && p_arg != nullptr && (p_arg->get_type() == Variant::STRING || p_arg->get_type() == Variant::STRING_NAME)) {
			const StringName name = *p_arg;
			r_ret = name == interpreted || (name != compiled && object_is_class(object->_owner, name));
			return true;
		}
		return false;
	}
	if (Object::cast_to<GDNCScript>(object) == nullptr) {
		return false;
	}
	if (std::strcmp(p_method, "get_class") == 0) {
		r_ret = String("GDScript");
		return true;
	}
	if (std::strcmp(p_method, "is_class") == 0 && p_arg != nullptr && (p_arg->get_type() == Variant::STRING || p_arg->get_type() == Variant::STRING_NAME)) {
		r_ret = is_engine_class(object->_owner, StringName(*p_arg));
		return true;
	}
	// The interpreter's script objects have no script instance: their script
	// is null (not a null object, as Object::get_script() makes it of one),
	// and setting null changes nothing (Object::set_script() would take away
	// the instance that answers calls of its static functions).
	return std::strcmp(p_method, "get_script") == 0 || (std::strcmp(p_method, "set_script") == 0 && p_arg != nullptr && is_null(*p_arg));
}

// The checks of VariantUtilityFunctions (core/variant/variant_utility.cpp)
// for the functions taking Variant parameters, as a GDExtensionCallError
// (`r_message` set instead where the function returns its own message).
// Of the variadic functions only max() and min() have checks; the emitter
// emits none for the others (emit_utility_argument_check()).
static void variant_utility_checks(const char *p_function, const Variant **p_args, int p_argc, GDExtensionCallError &r_error, String &r_message) {
	const auto is = [p_function](const char *p_name) { return std::strcmp(p_function, p_name) == 0; };
	const auto invalid = [&](int p_argument, Variant::Type p_expected) {
		r_error.error = GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT;
		r_error.argument = p_argument;
		r_error.expected = p_expected;
	};
	const auto is_number = [](const Variant &p_value) {
		return type_of(p_value) == Variant::INT || type_of(p_value) == Variant::FLOAT;
	};
	const auto is_numeric = [](const Variant &p_value) {
		switch (type_of(p_value)) {
			case Variant::INT:
			case Variant::FLOAT:
			case Variant::VECTOR2:
			case Variant::VECTOR2I:
			case Variant::VECTOR3:
			case Variant::VECTOR3I:
			case Variant::VECTOR4:
			case Variant::VECTOR4I:
				return true;
			default:
				return false;
		}
	};
	static const char *const NUMERIC = R"(Argument "x" must be "int", "float", "Vector2", "Vector2i", "Vector3", "Vector3i", "Vector4", or "Vector4i".)";
	if (is("floor") || is("ceil") || is("round") || is("abs") || is("sign")) {
		if (!is_numeric(*p_args[0])) {
			r_message = NUMERIC;
		}
	} else if (is("snapped")) {
		const Variant &x = *p_args[0];
		const Variant &step = *p_args[1];
		if (!is_numeric(x)) {
			r_message = NUMERIC;
		} else if (x.get_type() != step.get_type()) {
			if (is_number(x)) {
				if (!is_number(step)) {
					r_message = R"(Argument "step" must be "int" or "float".)";
				}
			} else {
				invalid(1, x.get_type());
			}
		}
	} else if (is("lerp")) {
		const Variant &from = *p_args[0];
		switch (from.get_type()) {
			case Variant::INT:
			case Variant::FLOAT:
			case Variant::VECTOR2:
			case Variant::VECTOR3:
			case Variant::VECTOR4:
			case Variant::QUATERNION:
			case Variant::BASIS:
			case Variant::COLOR:
			case Variant::TRANSFORM2D:
			case Variant::TRANSFORM3D:
				if (from.get_type() != p_args[1]->get_type()) {
					invalid(1, from.get_type());
				}
				break;
			default:
				r_message = R"(Argument "from" must be "int", "float", "Vector2", "Vector3", "Vector4", "Color", "Quaternion", "Basis", "Transform2D", or "Transform3D".)";
		}
	} else if (is("wrap")) {
		const Variant::Type x_type = p_args[0]->get_type();
		if (!is_number(*p_args[0])) {
			invalid(0, Variant::FLOAT);
		} else if (!is_number(*p_args[1])) {
			invalid(1, x_type);
		} else if (!is_number(*p_args[2])) {
			invalid(2, x_type);
		}
	} else if (is("str") && p_argc < 1) {
		r_error = { GDEXTENSION_CALL_ERROR_TOO_FEW_ARGUMENTS, 0, 1 };
	} else if ((is("max") || is("min")) && p_argc < 2) {
		r_error = { GDEXTENSION_CALL_ERROR_TOO_FEW_ARGUMENTS, 0, 2 };
	} else if (is("max") || is("min")) {
		for (int i = 0; i < p_argc && r_error.error == GDEXTENSION_CALL_OK; i++) {
			if (!is_number(*p_args[i])) {
				invalid(i, Variant::FLOAT);
			}
		}
	} else if (is("clamp")) {
		Variant value = *p_args[0];
		Variant ret;
		bool valid = false;
		Variant::evaluate(Variant::OP_LESS, value, *p_args[1], ret, valid);
		if (!valid) {
			invalid(1, value.get_type());
			return;
		}
		if (ret.booleanize()) {
			value = *p_args[1];
		}
		Variant::evaluate(Variant::OP_GREATER, value, *p_args[2], ret, valid);
		if (!valid) {
			invalid(2, value.get_type());
		}
	} else if (is("weakref")) {
		if (p_args[0]->get_type() != Variant::OBJECT && p_args[0]->get_type() != Variant::NIL) {
			invalid(0, Variant::OBJECT);
		}
	}
}

bool check_utility_call(const char *p_function, const Variant **p_args, int p_argc, const Variant::Type *p_types, int p_count, Variant &r_ret, GDExtensionCallError &r_error) {
	r_error = {};
	if (p_types != nullptr && p_argc != p_count) {
		r_error.error = p_argc < p_count ? GDEXTENSION_CALL_ERROR_TOO_FEW_ARGUMENTS : GDEXTENSION_CALL_ERROR_TOO_MANY_ARGUMENTS;
		r_error.expected = p_count;
		return false;
	}
	// Typed parameters: VariantCasterAndValidate's strict check.
	for (int i = 0; p_types != nullptr && i < p_argc; i++) {
		if (p_types[i] != Variant::NIL && !Variant::can_convert_strict(p_args[i]->get_type(), p_types[i])) {
			r_error = { GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT, i, p_types[i] };
			return false;
		}
	}
	String message;
	variant_utility_checks(p_function, p_args, p_argc, r_error, message);
	if (!message.is_empty()) {
		r_error = { GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT, 0, Variant::NIL };
		r_ret = message;
	} else if (r_error.error != GDEXTENSION_CALL_OK && std::strcmp(p_function, "str") == 0) {
		r_ret = String(); // What str() returns with its error, the others null.
	}
	return r_error.error == GDEXTENSION_CALL_OK;
}

String utility_argument_error(const char *p_function, const Variant **p_args, int p_argc, const Variant::Type *p_types) {
	Variant ret;
	GDExtensionCallError error;
	if (check_utility_call(p_function, p_args, p_argc, p_types, p_argc, ret, error)) {
		return String();
	}
	// As OPCODE_CALL_UTILITY words them (gdscript_vm.cpp).
	const String function = String::utf8(p_function);
	if (ret.get_type() == Variant::STRING && !String(ret).is_empty()) {
		return vformat(R"*(Error calling utility function "%s()": %s)*", function, String(ret));
	}
	return call_error_text(vformat(R"*(utility function "%s()")*", function), p_args, p_argc, ret, error);
}

void construct_object(const StringName &p_class, Variant &r_object) {
	// ClassDB::instantiate_no_placeholders(), what GDScriptNativeClass::instantiate()
	// calls for `Base.new()` and a script's base (GDScript::_new()); the bound
	// ClassDB.instantiate() would add a method call and a Variant round trip.
	// The deprecated classdb_construct_object, as its replacement
	// classdb_construct_object3 skips NOTIFICATION_POSTINITIALIZE
	// (ClassDB::instantiate_without_postinitialization_with_refcount()); an
	// export template built with deprecated=no lacks it.
	const GDExtensionObjectPtr object = gdextension_interface::classdb_construct_object(p_class._native_ptr());
	// Variant(Object *): a RefCounted's first reference (init_ref()), as Ref<RefCounted>(r) takes it.
	if (object != nullptr) {
		object_result(object, false, r_object);
	}
}

GodotObject *construct_with_signal_lock(const StringName &p_base) {
	return static_cast<GodotObject *>(gdextension_interface::classdb_construct_object(p_base._native_ptr()));
}

void native_new(const StringName &p_class, Variant &r_target) {
	// Made in a LocalVariant, and the target's old value released after, as
	// the interpreter's assignment does: no godot-cpp Variant, whose
	// get_type() and destruction are engine calls.
	LocalVariant instance;
	construct_object(p_class, instance.get());
	if (type_of(instance.get()) == Variant::NIL) {
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Parameter \"o\" is null.", vformat("Class type: '%s' is not instantiable.", p_class));
	}
	assign(r_target, std::move(instance.get()));
}

Variant rest_arguments(const Variant *const *p_args, GDExtensionInt p_argc, int p_fixed) {
	Array rest;
	for (GDExtensionInt i = p_fixed; i < p_argc; i++) {
		rest.push_back(*p_args[i]);
	}
	return rest;
}

// A Signal or Callable made by its builtin constructor from an object and a
// name (constructor 2 of both, as godot-cpp's Signal(Object *, StringName)
// calls it), built in `r_target`'s value, where a Variant holds either
// (Variant(const Callable &)): no copy, no temporary to destroy.
static void object_and_name(GDExtensionPtrConstructor p_construct, Variant::Type p_type, GDExtensionObjectPtr p_object, const StringName &p_name, Variant &r_target) {
	release(r_target);
	const GDExtensionConstTypePtr args[] = { &p_object, p_name._native_ptr() };
	p_construct(reinterpret_cast<uint8_t *>(r_target._native_ptr()) + 8, args);
	const int32_t type = p_type;
	std::memcpy(r_target._native_ptr(), &type, sizeof(type));
}

void object_signal(GDExtensionObjectPtr p_object, const StringName &p_name, Variant &r_target) {
	static const GDExtensionPtrConstructor construct = gdextension_interface::variant_get_ptr_constructor(GDEXTENSION_VARIANT_TYPE_SIGNAL, 2);
	object_and_name(construct, Variant::SIGNAL, p_object, p_name, r_target);
}

void object_callable(GDExtensionObjectPtr p_object, const StringName &p_name, Variant &r_target) {
	static const GDExtensionPtrConstructor construct = gdextension_interface::variant_get_ptr_constructor(GDEXTENSION_VARIANT_TYPE_CALLABLE, 2);
	object_and_name(construct, Variant::CALLABLE, p_object, p_name, r_target);
}

Variant class_get_property(GDExtensionObjectPtr p_object, const StringName &p_name) {
	static MethodBindCache cache = { "ClassDB", "class_get_property", INT64_C(2498641674), nullptr };
	const void *args[] = { &p_object, &p_name };
	LocalVariant ret;
	ptrcall_method_bind(cache, ClassDBSingleton::get_singleton()->_owner, args, &ret.get());
	return std::move(ret.get());
}

Error class_set_property(GDExtensionObjectPtr p_object, const StringName &p_name, const Variant &p_value) {
	static MethodBindCache cache = { "ClassDB", "class_set_property", INT64_C(1690314931), nullptr };
	if (is_freed(p_value) && is_object_property(object_variant(p_object).get_validated_object(), p_name)) [[unlikely]] {
		class_set_property(p_object, p_name, Variant()); // As without_freed().
		return ERR_INVALID_DATA;
	}
	const void *args[] = { &p_object, &p_name, &p_value };
	int64_t ret = ERR_UNAVAILABLE;
	ptrcall_method_bind(cache, ClassDBSingleton::get_singleton()->_owner, args, &ret);
	return Error(ret);
}

} // namespace gdnc
