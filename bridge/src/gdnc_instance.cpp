// Script instance callbacks for compiled scripts. See gdnc_instance.h.
//
// The callback signatures come from gdextension_interface.h. Engine values
// arrive as opaque pointers (GDExtensionConstStringNamePtr and so on) that
// point at real godot-cpp StringName/Variant/String objects, so they are cast
// back to those types.

#include "gdnc_instance.h"

#include "class_info.h"
#include "gdnc_language.h"
#include "gdnc_runtime.h"
#include "gdnc_script.h"

#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/memory.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace godot;

namespace gdnc {

namespace {

// The data behind one script instance. Its InstanceHead (`self`) is what
// the engine holds as the instance's data, which compiled code reads
// natively (native_instance_head() in gdnc_runtime_values.h).
struct Instance : InstanceHead {
	// Every live instance, for detach_instances() (live_instances below).
	Instance *previous = nullptr;
	Instance *next = nullptr;
	// Not a Ref: for RefCounted owners the owner already references this
	// instance, and a Ref back would keep both alive forever.
	GDExtensionObjectPtr owner = nullptr;
	// Keeps the script alive while any instance of it exists, as GDScript
	// does: one reference, taken and released as a Ref<GDNCScript> would,
	// natively while the count allows (hold_script(), release_script()).
	GDNCScript *script = nullptr;
	const CompiledClass *compiled = nullptr;
};

// The instance's member storage (ClassInfo::create()) follows it in the
// same allocation, at this offset.
constexpr size_t STORAGE_OFFSET = (sizeof(Instance) + alignof(std::max_align_t) - 1) / alignof(std::max_align_t) * alignof(std::max_align_t);

void hold_script(GDNCScript *p_script) {
	if (!try_reference(p_script->_owner)) {
		p_script->reference();
	}
}

void release_script(GDNCScript *p_script) {
	if (!try_unreference(p_script->_owner) && p_script->unreference()) {
		memdelete(p_script);
	}
}

// The live instances, newest first, as GDScript keeps each script's
// (GDScript::instances, also under a lock).
std::mutex live_mutex;
Instance *live_instances = nullptr;

void link_instance(Instance *p_instance) {
	std::lock_guard<std::mutex> lock(live_mutex);
	p_instance->next = live_instances;
	if (live_instances != nullptr) {
		live_instances->previous = p_instance;
	}
	live_instances = p_instance;
}

} // namespace

std::atomic<uint64_t> instances_gone{ 1 };

namespace {

void unlink_instance(Instance *p_instance) {
	std::lock_guard<std::mutex> lock(live_mutex);
	if (p_instance->previous != nullptr) {
		p_instance->previous->next = p_instance->next;
	} else {
		live_instances = p_instance->next;
	}
	if (p_instance->next != nullptr) {
		p_instance->next->previous = p_instance->previous;
	}
}

Instance *as_instance(GDExtensionScriptInstanceDataPtr p_instance) {
	return static_cast<Instance *>(static_cast<InstanceHead *>(p_instance));
}

const StringName &as_name(GDExtensionConstStringNamePtr p_name) {
	return *static_cast<const StringName *>(p_name);
}

const PropertyDesc *find_property(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name) {
	const PropertyDesc *const *found = as_instance(p_instance)->compiled->properties_by_id.getptr(name_id(p_name));
	return found ? *found : nullptr;
}

// Calls one of the script's hooks (_get, _notification, ...) on `p_instance`.
Variant call_hook(const Instance *p_instance, const MethodDesc *p_hook, const Variant *const *p_args, int p_argc, GDExtensionCallError &r_error) {
	r_error = {};
	Variant ret;
	p_hook->fn(p_instance->self, p_args, p_argc, &ret, r_error);
	return ret;
}

const MethodDesc *find_method(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name) {
	const MethodDesc *const *found = as_instance(p_instance)->compiled->methods_by_id.getptr(name_id(p_name));
	return found ? *found : nullptr;
}

// --- Properties ---

// The level's own entry for the name with identity `p_id`, or null.
const ScriptLevel::Name *level_name(const ScriptLevel &p_level, uint64_t p_id) {
	return p_level.names.getptr(p_id);
}

// The value of a script's name, as GDScriptInstance::get() gives it: a
// variable's, a constant's or static variable's, a signal or method of the
// owner, or an inner class.
bool name_value(const Instance *p_instance, const ScriptLevel::Name &p_found, GDExtensionConstStringNamePtr p_name, Variant &r_ret) {
	switch (p_found.kind) {
		case ScriptLevel::MEMBER:
			static_cast<const PropertyDesc *>(p_found.found)->get(p_instance->self, &r_ret);
			return true;
		case ScriptLevel::CONSTANT:
			r_ret = static_cast<const ConstantDesc *>(p_found.found)->value();
			return true;
		case ScriptLevel::STATIC:
			static_cast<const PropertyDesc *>(p_found.found)->get(nullptr, &r_ret);
			return true;
		case ScriptLevel::SIGNAL:
			object_signal(static_cast<InstanceHeader *>(p_instance->self)->owner.object(), as_name(p_name), r_ret);
			return true;
		case ScriptLevel::METHOD:
			object_callable(static_cast<InstanceHeader *>(p_instance->self)->owner.object(), as_name(p_name), r_ret);
			return true;
		case ScriptLevel::INNER:
			r_ret = *intern_compiled_script(static_cast<const CompiledClass *>(p_found.found)->info);
			return true;
	}
	return false;
}

// As GDScriptInstance::set(): member variables, then each level of the
// chain, the script's own first: its static variables, then its _set(),
// which handles the name if it returns true.
GDExtensionBool instance_set(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name, GDExtensionConstVariantPtr p_value) {
	const Instance *instance = as_instance(p_instance);
	const Variant &value = *static_cast<const Variant *>(p_value);
	const uint64_t id = name_id(p_name);
	if (!instance->compiled->set_hooks) {
		// No _set() anywhere: the walk below in one lookup (CompiledClass::names).
		const ScriptLevel::Name *found = instance->compiled->lookup_name(id);
		if (found == nullptr || (found->kind != ScriptLevel::MEMBER && found->kind != ScriptLevel::STATIC)) {
			return false;
		}
		return static_cast<const PropertyDesc *>(found->found)->set(found->kind == ScriptLevel::MEMBER ? instance->self : nullptr, value);
	}
	if (const PropertyDesc *property = find_property(p_instance, p_name)) {
		return property->set(instance->self, value);
	}
	for (const ScriptLevel &level : instance->compiled->levels) {
		const ScriptLevel::Name *found = level_name(level, id);
		if (found != nullptr && found->kind == ScriptLevel::STATIC) {
			return static_cast<const PropertyDesc *>(found->found)->set(nullptr, value);
		}
		if (level.set != nullptr) {
			const Variant name = as_name(p_name);
			const Variant *args[] = { &name, &value };
			GDExtensionCallError error;
			const Variant ret = call_hook(instance, level.set, args, 2, error);
			if (error.error == GDEXTENSION_CALL_OK && ret.get_type() == Variant::BOOL && bool(ret)) {
				return true;
			}
		}
	}
	return false; // Not ours: the engine falls through to the owner's class.
}

// As GDScriptInstance::get(): member variables, then each level of the
// chain, the script's own first: its constants, static variables, signals
// (as Signals of the owner), methods (as Callables bound to the owner) and
// inner classes, then its _get(), whose non-null result wins.
GDExtensionBool instance_get(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name, GDExtensionVariantPtr r_ret) {
	const Instance *instance = as_instance(p_instance);
	Variant &ret = *static_cast<Variant *>(r_ret);
	const uint64_t id = name_id(p_name);
	if (!instance->compiled->get_hooks) {
		// No _get() anywhere: the walk below in one lookup (CompiledClass::names).
		const ScriptLevel::Name *found = instance->compiled->lookup_name(id);
		return found != nullptr && name_value(instance, *found, p_name, ret);
	}
	if (const PropertyDesc *property = find_property(p_instance, p_name)) {
		property->get(instance->self, &ret);
		return true;
	}
	for (const ScriptLevel &level : instance->compiled->levels) {
		if (const ScriptLevel::Name *found = level_name(level, id)) {
			return name_value(instance, *found, p_name, ret);
		}
		if (level.get != nullptr) {
			const Variant name = as_name(p_name);
			const Variant *args[] = { &name };
			GDExtensionCallError error;
			const Variant value = call_hook(instance, level.get, args, 1, error);
			if (error.error == GDEXTENSION_CALL_OK && value.get_type() != Variant::NIL) {
				ret = value;
				return true;
			}
		}
	}
	return false;
}

// One entry of the property list, before it is handed to the engine.
struct ListedProperty {
	int type = Variant::NIL; // An int: a hook may give a number that is no Variant::Type.
	StringName name;
	StringName class_name;
	uint32_t hint = PROPERTY_HINT_NONE;
	String hint_string;
	uint32_t usage = PROPERTY_USAGE_DEFAULT;
};

// As GDScriptInstance::validate_property(): the first level of the chain,
// the script's own first, whose own _validate_property() runs without a call
// error rewrites the property, given and taken back in its Dictionary form
// (PropertyInfo::operator Dictionary() and from_dict(), whose defaults
// fill keys the hook removed). False if none did.
bool validate_listed(const Instance *p_instance, ListedProperty &r_property) {
	for (const ScriptLevel &level : p_instance->compiled->levels) {
		if (level.validate_property == nullptr) {
			continue;
		}
		Dictionary dict;
		dict["name"] = String(r_property.name);
		dict["class_name"] = r_property.class_name;
		dict["type"] = r_property.type;
		dict["hint"] = r_property.hint;
		dict["hint_string"] = r_property.hint_string;
		dict["usage"] = r_property.usage;
		const Variant property = dict;
		const Variant *args[] = { &property };
		GDExtensionCallError error;
		call_hook(p_instance, level.validate_property, args, 1, error);
		if (error.error != GDEXTENSION_CALL_OK) {
			continue;
		}
		ListedProperty validated;
		if (dict.has("type")) {
			validated.type = int(dict["type"]);
		}
		if (dict.has("name")) {
			validated.name = dict["name"];
		}
		if (dict.has("class_name")) {
			validated.class_name = dict["class_name"];
		}
		if (dict.has("hint")) {
			validated.hint = int(dict["hint"]);
		}
		if (dict.has("hint_string")) {
			validated.hint_string = dict["hint_string"];
		}
		if (dict.has("usage")) {
			validated.usage = uint32_t(dict["usage"]);
		}
		r_property = validated;
		return true;
	}
	return false;
}

// What `p_hook`, a level's _get_property_list(), adds to `r_list`, checked
// as GDScriptInstance::get_property_list() checks it. False where the
// interpreter stops listing (a result that is not an Array).
bool add_hook_properties(const Instance *p_instance, const MethodDesc *p_hook, std::vector<ListedProperty> &r_list) {
	GDExtensionCallError error;
	const Variant ret = call_hook(p_instance, p_hook, nullptr, 0, error);
	if (error.error != GDEXTENSION_CALL_OK) {
		return true;
	}
	if (ret.get_type() != Variant::ARRAY) {
		// The interpreter's ERR_FAIL_COND_MSG: its function returns nothing.
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Condition \"ret.get_type() != Variant::ARRAY\" is true.", "Wrong type for \"_get_property_list()\", must be an array of dictionaries.");
		return false;
	}
	const Array array = ret;
#ifdef DEBUG_ENABLED
	if (array.get_typed_builtin() != Variant::DICTIONARY) {
		static std::atomic<bool> error_shown = false;
		if (!error_shown.exchange(true)) {
			ERR_PRINT(vformat(R"*("_get_property_list()" should return "Array[Dictionary]", not "%s".)*", debug_type_name(ret)) +
					" The old behavior is supported for compatibility and may be removed in the future." +
					" This message is printed once and will not be repeated for similar errors.");
		}
	}
#endif
	// Named as the interpreter's: an engine error's code is the condition's source.
	for (int64_t i = 0; i < array.size(); i++) {
		const Dictionary d = array[i];
		ERR_CONTINUE(!d.has("name"));
		ERR_CONTINUE(!d.has("type"));
		ListedProperty pinfo;
		pinfo.name = d["name"];
		pinfo.type = int(d["type"]);
		if (d.has("hint")) {
			pinfo.hint = int(d["hint"]);
		}
		if (d.has("hint_string")) {
			pinfo.hint_string = d["hint_string"];
		}
		if (d.has("usage")) {
			pinfo.usage = int(d["usage"]);
		}
		if (d.has("class_name")) {
			pinfo.class_name = d["class_name"];
		}
		ERR_CONTINUE(pinfo.name.is_empty() && (pinfo.usage & PROPERTY_USAGE_STORAGE));
		ERR_CONTINUE(pinfo.type < 0 || pinfo.type >= Variant::VARIANT_MAX);
		r_list.push_back(pinfo);
	}
	return true;
}

// As GDScriptInstance::get_property_list(): each level of the chain, the
// script's own first: its variables (and group entries), then what its
// _get_property_list() returns, each passed through validate_listed().
std::vector<ListedProperty> listed_properties(const Instance *p_instance) {
	std::vector<ListedProperty> list;
	const std::vector<PropertyDesc> &properties = p_instance->compiled->info->properties;
	for (const ScriptLevel &level : p_instance->compiled->levels) {
		// The hook runs first: a failure there ends the list before this level.
		std::vector<ListedProperty> added;
		if (level.get_property_list != nullptr && !add_hook_properties(p_instance, level.get_property_list, added)) {
			break;
		}
		for (size_t i = level.properties_begin; i < level.properties_end; i++) {
			const PropertyDesc &property = properties[i];
			list.push_back({ property.type, to_name(property.name), to_name(property.class_name), property.hint, String::utf8(property.hint_string), property.usage });
		}
		list.insert(list.end(), added.begin(), added.end());
	}
	if (p_instance->compiled->validate_hooks) {
		for (ListedProperty &property : list) {
			validate_listed(p_instance, property);
		}
	}
	return list;
}

// The engine copies the list and then hands it back to free_property_list,
// so the strings are heap-allocated here and released there.
const GDExtensionPropertyInfo *instance_get_property_list(GDExtensionScriptInstanceDataPtr p_instance, uint32_t *r_count) {
	const CompiledClass *compiled = as_instance(p_instance)->compiled;
	if (compiled->fixed_property_list) {
		// Built once; instance_free_property_list() leaves it.
		*r_count = compiled->property_list.size();
		return compiled->property_list.empty() ? nullptr : compiled->property_list.data();
	}
	const std::vector<ListedProperty> properties = listed_properties(as_instance(p_instance));
	*r_count = properties.size();
	if (properties.empty()) {
		return nullptr;
	}
	GDExtensionPropertyInfo *list = memnew_arr(GDExtensionPropertyInfo, properties.size());
	for (size_t i = 0; i < properties.size(); i++) {
		list[i].type = static_cast<GDExtensionVariantType>(properties[i].type);
		list[i].name = memnew(StringName(properties[i].name));
		list[i].class_name = memnew(StringName(properties[i].class_name));
		list[i].hint = properties[i].hint;
		list[i].hint_string = memnew(String(properties[i].hint_string));
		list[i].usage = properties[i].usage;
	}
	return list;
}

void instance_free_property_list(GDExtensionScriptInstanceDataPtr p_instance, const GDExtensionPropertyInfo *p_list, uint32_t p_count) {
	if (p_list == nullptr || p_list == as_instance(p_instance)->compiled->property_list.data()) {
		return;
	}
	for (uint32_t i = 0; i < p_count; i++) {
		memdelete(static_cast<StringName *>(p_list[i].name));
		memdelete(static_cast<StringName *>(p_list[i].class_name));
		memdelete(static_cast<String *>(p_list[i].hint_string));
	}
	memdelete_arr(const_cast<GDExtensionPropertyInfo *>(p_list));
}

// Object::validate_property() asks this last, for every property of the
// object (the engine class's too), as GDScriptInstance::validate_property().
GDExtensionBool instance_validate_property(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionPropertyInfo *p_property) {
	const Instance *instance = as_instance(p_instance);
	// The engine's own name, class name and hint string, written in place.
	StringName &name = *static_cast<StringName *>(p_property->name);
	StringName &class_name = *static_cast<StringName *>(p_property->class_name);
	String &hint_string = *static_cast<String *>(p_property->hint_string);
	ListedProperty property{ int(p_property->type), name, class_name, p_property->hint, hint_string, p_property->usage };
	if (!validate_listed(instance, property)) {
		return false;
	}
	p_property->type = static_cast<GDExtensionVariantType>(property.type);
	name = property.name;
	class_name = property.class_name;
	p_property->hint = property.hint;
	hint_string = property.hint_string;
	p_property->usage = property.usage;
	return true;
}

GDExtensionVariantType instance_get_property_type(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name, GDExtensionBool *r_is_valid) {
	const PropertyDesc *property = find_property(p_instance, p_name);
	*r_is_valid = property != nullptr;
	return property ? static_cast<GDExtensionVariantType>(property->type) : GDEXTENSION_VARIANT_TYPE_NIL;
}

// As GDScriptInstance::property_can_revert() and property_get_revert(): only
// the script's hooks answer, each level's own in turn, the script's first.
GDExtensionBool instance_property_can_revert(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name) {
	const Instance *instance = as_instance(p_instance);
	for (const ScriptLevel &level : instance->compiled->levels) {
		if (level.property_can_revert != nullptr) {
			const Variant name = as_name(p_name);
			const Variant *args[] = { &name };
			GDExtensionCallError error;
			const Variant ret = call_hook(instance, level.property_can_revert, args, 1, error);
			if (error.error == GDEXTENSION_CALL_OK && ret.get_type() == Variant::BOOL && bool(ret)) {
				return true;
			}
		}
	}
	return false;
}

GDExtensionBool instance_property_get_revert(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name, GDExtensionVariantPtr r_ret) {
	const Instance *instance = as_instance(p_instance);
	for (const ScriptLevel &level : instance->compiled->levels) {
		if (level.property_get_revert != nullptr) {
			const Variant name = as_name(p_name);
			const Variant *args[] = { &name };
			GDExtensionCallError error;
			const Variant ret = call_hook(instance, level.property_get_revert, args, 1, error);
			if (error.error == GDEXTENSION_CALL_OK && ret.get_type() != Variant::NIL) {
				*static_cast<Variant *>(r_ret) = ret;
				return true;
			}
		}
	}
	return false;
}

// --- Methods ---

const GDExtensionMethodInfo *instance_get_method_list(GDExtensionScriptInstanceDataPtr p_instance, uint32_t *r_count) {
	const std::vector<MethodDesc> &methods = as_instance(p_instance)->compiled->info->methods;
	*r_count = methods.size();
	if (methods.empty()) {
		return nullptr;
	}
	GDExtensionMethodInfo *list = memnew_arr(GDExtensionMethodInfo, methods.size());
	const auto fill = [](GDExtensionPropertyInfo &r_info, const ArgDesc &p_arg) {
		r_info.type = static_cast<GDExtensionVariantType>(p_arg.type);
		r_info.name = memnew(StringName(to_name(p_arg.name)));
		r_info.class_name = memnew(StringName(to_name(p_arg.class_name)));
		r_info.hint = p_arg.hint;
		r_info.hint_string = memnew(String(String::utf8(p_arg.hint_string)));
		r_info.usage = p_arg.usage;
	};
	for (size_t i = 0; i < methods.size(); i++) {
		const MethodDesc &method = methods[i];
		list[i] = {};
		list[i].name = memnew(StringName(to_name(method.name)));
		fill(list[i].return_value, method.return_value);
		list[i].flags = method.flags;
		list[i].argument_count = method.args.size();
		if (!method.args.empty()) {
			list[i].arguments = memnew_arr(GDExtensionPropertyInfo, method.args.size());
			for (size_t arg = 0; arg < method.args.size(); arg++) {
				fill(list[i].arguments[arg], method.args[arg]);
			}
		}
		// Declared as GDExtensionVariantPtr *, but the engine reads an array of
		// Variants (MethodInfo(const GDExtensionMethodInfo &) in
		// core/object/method_info.h).
		list[i].default_argument_count = method.default_args.size();
		if (!method.default_args.empty()) {
			Variant *values = memnew_arr(Variant, method.default_args.size());
			for (size_t arg = 0; arg < method.default_args.size(); arg++) {
				values[arg] = method.default_args[arg]();
			}
			list[i].default_arguments = reinterpret_cast<GDExtensionVariantPtr *>(values);
		}
	}
	return list;
}

void free_property_info_strings(const GDExtensionPropertyInfo &p_info) {
	memdelete(static_cast<StringName *>(p_info.name));
	memdelete(static_cast<StringName *>(p_info.class_name));
	memdelete(static_cast<String *>(p_info.hint_string));
}

void instance_free_method_list(GDExtensionScriptInstanceDataPtr p_instance, const GDExtensionMethodInfo *p_list, uint32_t p_count) {
	if (p_list == nullptr) {
		return;
	}
	for (uint32_t i = 0; i < p_count; i++) {
		memdelete(static_cast<StringName *>(p_list[i].name));
		free_property_info_strings(p_list[i].return_value);
		for (uint32_t arg = 0; arg < p_list[i].argument_count; arg++) {
			free_property_info_strings(p_list[i].arguments[arg]);
		}
		if (p_list[i].arguments != nullptr) {
			memdelete_arr(p_list[i].arguments);
		}
		if (p_list[i].default_arguments != nullptr) {
			memdelete_arr(reinterpret_cast<Variant *>(p_list[i].default_arguments));
		}
	}
	memdelete_arr(const_cast<GDExtensionMethodInfo *>(p_list));
}

GDExtensionBool instance_has_method(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name) {
	return find_method(p_instance, p_name) != nullptr;
}

GDExtensionInt instance_get_method_argument_count(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name, GDExtensionBool *r_is_valid) {
	const MethodDesc *method = find_method(p_instance, p_name);
	*r_is_valid = method != nullptr;
	return method ? method->argc : 0;
}

// @onready members are set before _ready runs, whether or not the script defines it.
void run_implicit_ready(Instance *p_instance, GDExtensionConstStringNamePtr p_method) {
	const ClassInfo *info = p_instance->compiled->info;
	if (info->implicit_ready != nullptr && name_id(p_method) == name_id(&p_instance->compiled->ready_name)) {
		GDExtensionCallError ready_error = {};
		LocalVariant ignored;
		info->implicit_ready(p_instance->self, nullptr, 0, &ignored.get(), ready_error);
	}
}

void instance_call(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_method, const GDExtensionConstVariantPtr *p_args, GDExtensionInt p_argument_count, GDExtensionVariantPtr r_return, GDExtensionCallError *r_error) {
	Instance *instance = as_instance(p_instance);
	run_implicit_ready(instance, p_method);
	const MethodDesc *method = find_method(p_instance, p_method);
	if (method == nullptr) {
		// The engine then tries the owner's class methods.
		r_error->error = GDEXTENSION_CALL_ERROR_INVALID_METHOD;
		return;
	}
	r_error->error = GDEXTENSION_CALL_OK;
	// The engine passes a constructed (nil) Variant to write the result into.
	method->fn(instance->self, reinterpret_cast<const Variant *const *>(p_args), p_argument_count, static_cast<Variant *>(r_return), *r_error);
	hand_out_state(*static_cast<Variant *>(r_return));
}

// Forwards every notification to each level's _notification(), base first,
// or derived first when the engine asks for reverse order.
void instance_notification(GDExtensionScriptInstanceDataPtr p_instance, int32_t p_what, GDExtensionBool p_reversed) {
	const Instance *instance = as_instance(p_instance);
	const std::vector<MethodFn> &levels = instance->compiled->info->notifications;
	if (levels.empty()) {
		return;
	}
	// Every notification of every frame reaches here: plain Variants built
	// in place, no engine calls.
	const LocalVariant what{ int64_t(p_what) };
	const Variant *args[] = { &what.get() };
	for (size_t i = 0; i < levels.size(); i++) {
		LocalVariant ret;
		GDExtensionCallError error = {};
		levels[p_reversed ? levels.size() - 1 - i : i](instance->self, args, 1, &ret.get(), error);
	}
}

// The script's _to_string(), as GDScriptInstance::to_string(): invalid (so
// the engine uses its default text) unless it returns a String.
void instance_to_string(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionBool *r_is_valid, GDExtensionStringPtr r_out) {
	*r_is_valid = false;
	const Instance *instance = as_instance(p_instance);
	if (instance->compiled->to_string == nullptr) {
		return;
	}
	GDExtensionCallError error;
	const Variant ret = call_hook(instance, instance->compiled->to_string, nullptr, 0, error);
	if (error.error != GDEXTENSION_CALL_OK) {
		return;
	}
	if (ret.get_type() != Variant::STRING) {
		// The interpreter's ERR_FAIL_V_MSG(String(), ...).
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed. Returning: String()", "Wrong type for _to_string, must be a String.");
		return;
	}
	*r_is_valid = true;
	*static_cast<String *>(r_out) = ret;
}

// Fallbacks for names neither the script nor the object has: none. They
// must exist: in editor (tools) builds Object::set() asks
// property_set_fallback() for its answer in an uninitialised bool, which
// ScriptInstanceExtension leaves unwritten when these callbacks are null, so
// a failed assignment could randomly count as done
// (core/object/script_language_extension.h).
GDExtensionBool instance_set_fallback(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name, GDExtensionConstVariantPtr p_value) {
	return false;
}

GDExtensionBool instance_get_fallback(GDExtensionScriptInstanceDataPtr p_instance, GDExtensionConstStringNamePtr p_name, GDExtensionVariantPtr r_ret) {
	return false;
}

// --- Identity and lifetime ---

GDExtensionObjectPtr instance_get_owner(GDExtensionScriptInstanceDataPtr p_instance) {
	return as_instance(p_instance)->owner;
}

GDExtensionObjectPtr instance_get_script(GDExtensionScriptInstanceDataPtr p_instance) {
	return as_instance(p_instance)->script->_owner;
}

GDExtensionScriptLanguagePtr instance_get_language(GDExtensionScriptInstanceDataPtr p_instance) {
	return GDNCLanguage::get_singleton()->_owner;
}

GDExtensionBool instance_is_placeholder(GDExtensionScriptInstanceDataPtr p_instance) {
	return false;
}

void instance_refcount_incremented(GDExtensionScriptInstanceDataPtr p_instance) {}

// Returning true lets the owner's reference count decide when it dies.
GDExtensionBool instance_refcount_decremented(GDExtensionScriptInstanceDataPtr p_instance) {
	return true;
}

// Called when the owner is freed or its script is replaced.
void instance_free(GDExtensionScriptInstanceDataPtr p_instance) {
	Instance *instance = as_instance(p_instance);
	unlink_instance(instance);
	clear_suspended(instance->self);
	instance->compiled->info->destroy(instance->self);
	// After it: until then a function of this object finds it as it was.
	instances_gone.fetch_add(1, std::memory_order_relaxed);
	release_script(instance->script);
	instance->~Instance();
	memfree(instance);
}

// Optional callbacks are left null: the engine then uses its default behaviour.
constexpr GDExtensionScriptInstanceInfo3 validating_instance_info = {
	/* set_func */ instance_set,
	/* get_func */ instance_get,
	/* get_property_list_func */ instance_get_property_list,
	/* free_property_list_func */ instance_free_property_list,
	/* get_class_category_func */ nullptr,
	/* property_can_revert_func */ instance_property_can_revert,
	/* property_get_revert_func */ instance_property_get_revert,
	/* get_owner_func */ instance_get_owner,
	// Left to the engine, which collects the stored properties of the list,
	// as from GDScriptInstance (ScriptInstance::get_property_state()).
	/* get_property_state_func */ nullptr,
	/* get_method_list_func */ instance_get_method_list,
	/* free_method_list_func */ instance_free_method_list,
	/* get_property_type_func */ instance_get_property_type,
	/* validate_property_func */ instance_validate_property,
	/* has_method_func */ instance_has_method,
	/* get_method_argument_count_func */ instance_get_method_argument_count,
	/* call_func */ instance_call,
	/* notification_func */ instance_notification,
	/* to_string_func */ instance_to_string,
	/* refcount_incremented_func */ instance_refcount_incremented,
	/* refcount_decremented_func */ instance_refcount_decremented,
	/* get_script_func */ instance_get_script,
	/* is_placeholder_func */ instance_is_placeholder,
	/* set_fallback_func */ instance_set_fallback,
	/* get_fallback_func */ instance_get_fallback,
	/* get_language_func */ instance_get_language,
	/* free_func */ instance_free,
};

constexpr GDExtensionScriptInstanceInfo3 without_validate(GDExtensionScriptInstanceInfo3 p_info) {
	p_info.validate_property_func = nullptr;
	return p_info;
}

// For classes with no _validate_property() at any level, so that
// Object::validate_property() makes no call (and no StringName from the
// property's name) per property of the object.
constexpr GDExtensionScriptInstanceInfo3 instance_info = without_validate(validating_instance_info);

const GDExtensionScriptInstanceInfo3 *instance_info_for(const CompiledClass *p_compiled) {
	return p_compiled->validate_hooks ? &validating_instance_info : &instance_info;
}

} // namespace

bool get_member_named(InstanceHead *p_head, const StringName &p_name, Variant &r_value) {
	const PropertyDesc *property = find_property(p_head, &p_name);
	if (property == nullptr) {
		return false;
	}
	property->get(p_head->self, &r_value);
	return true;
}

bool set_member_named(InstanceHead *p_head, const StringName &p_name, const Variant &p_value) {
	const PropertyDesc *property = find_property(p_head, &p_name);
	return property != nullptr && property->set(p_head->self, p_value);
}

bool call_member_named(InstanceHead *p_head, const StringName &p_name, const Variant **p_args, int p_argument_count, Variant &r_return, GDExtensionCallError &r_error) {
	const MethodDesc *method = find_method(p_head, &p_name);
	if (method == nullptr) {
		return false;
	}
	Instance *instance = as_instance(p_head);
	run_implicit_ready(instance, &p_name);
	r_error.error = GDEXTENSION_CALL_OK;
	method->fn(instance->self, p_args, p_argument_count, &r_return, r_error);
	return true;
}

namespace {

// The instantiate_script() call in progress on this thread: its _init()
// arguments, and where create_script_instance() reports an _init() error.
struct InitCall {
	const Variant *const *args = nullptr;
	GDExtensionInt argc = 0;
	GDExtensionCallError error = {};
	bool failed = false;
};
thread_local InitCall *pending_init = nullptr;

} // namespace

InstanceLookup instance_lookup;

// Native lookup of an object's GDNC script instance (InstanceLookup in
// gdnc_runtime.h; the fields are ScriptInstanceExtension's, in
// core/object/script_language_extension.h). The three offsets are found on
// the first instance created, where the pointers they hold are known, and
// checked against the engine's own answers.
namespace {

enum LookupLayout {
	LAYOUT_UNKNOWN,
	LAYOUT_SEARCHING,
	LAYOUT_NATIVE,
	LAYOUT_ENGINE,
};
std::atomic<int> lookup_layout = LAYOUT_UNKNOWN;

const void *pointer_at(const void *p_base, int32_t p_offset) {
	const void *value;
	std::memcpy(&value, static_cast<const uint8_t *>(p_base) + p_offset, sizeof(value));
	return value;
}

constexpr int32_t POINTER_SIZE = int32_t(sizeof(void *));

// The first offset after the vtable pointer and below `p_end` at which
// `p_base` holds `p_value`, or -1. Stops there: past it may lie beyond the
// allocation.
int32_t find_pointer(const void *p_base, int32_t p_end, const void *p_value) {
	for (int32_t offset = POINTER_SIZE; offset + POINTER_SIZE <= p_end; offset += POINTER_SIZE) {
		if (pointer_at(p_base, offset) == p_value) {
			return offset;
		}
	}
	return -1;
}

// native_instance_head(), or the data of an instance made with
// validating_instance_info, which that does not take.
InstanceHead *instance_head_at(GDExtensionObjectPtr p_object, int32_t p_script_instance_offset) {
	if (InstanceHead *head = native_instance_head(p_object, p_script_instance_offset)) {
		return head;
	}
	const void *script_instance = pointer_at(p_object, p_script_instance_offset);
	if (script_instance == nullptr || pointer_at(script_instance, instance_lookup.native_info_offset) != &validating_instance_info) {
		return nullptr;
	}
	return static_cast<InstanceHead *>(const_cast<void *>(pointer_at(script_instance, instance_lookup.instance_data_offset)));
}

GDExtensionScriptInstanceDataPtr native_instance_data(GDExtensionObjectPtr p_object) {
	return instance_head_at(p_object, instance_lookup.script_instance_offset.load(std::memory_order_relaxed));
}

GDExtensionScriptInstanceDataPtr engine_instance_data(GDExtensionObjectPtr p_object) {
	return GDNCLanguage::get_singleton() != nullptr ? gdextension_interface::object_get_script_instance(p_object, GDNCLanguage::get_singleton()->_owner) : nullptr;
}

// The first `p_size` bytes of `p_object`.
std::vector<uint8_t> bytes_of(GDExtensionObjectPtr p_object, int32_t p_size) {
	std::vector<uint8_t> bytes(p_size);
	std::memcpy(bytes.data(), p_object, bytes.size());
	return bytes;
}

// Finds Object::_extension, from the language singleton (an extension class,
// whose _extension_instance, the field after, is its godot-cpp wrapper), and
// Object::_instance_bindings, the one pointer that appears, followed by a
// count of 1, when a plain object gets its first binding; that pointer's
// first entry must then be the binding (the wrapper). Either not found
// leaves 1-2 reference transitions to the engine.
void find_callback_layout(int32_t p_object_size) {
	GDNCLanguage *language = GDNCLanguage::get_singleton();
	if (language == nullptr) {
		return;
	}
	const int32_t wrapper_at = find_pointer(language->_owner, p_object_size, language);
	const Variant plain = ClassDBSingleton::get_singleton()->instantiate("RefCounted");
	const GDExtensionObjectPtr object = held_object(plain);
	const int32_t extension_at = wrapper_at - POINTER_SIZE;
	if (wrapper_at < 2 * POINTER_SIZE || object == nullptr || pointer_at(language->_owner, extension_at) == nullptr || pointer_at(object, extension_at) != nullptr) {
		return;
	}
	const std::vector<uint8_t> before = bytes_of(object, p_object_size);
	const Object *wrapper = internal::get_object_instance_binding(object);
	const std::vector<uint8_t> after = bytes_of(object, p_object_size);
	const auto count_at = [](const std::vector<uint8_t> &p_bytes, int32_t p_offset) {
		uint32_t count;
		std::memcpy(&count, p_bytes.data() + p_offset, sizeof(count));
		return count;
	};
	int32_t found = -1;
	for (int32_t at = POINTER_SIZE; at + 2 * POINTER_SIZE <= p_object_size; at += POINTER_SIZE) {
		if (pointer_at(before.data(), at) == nullptr && pointer_at(after.data(), at) != nullptr && count_at(before, at + POINTER_SIZE) == 0 && count_at(after, at + POINTER_SIZE) == 1) {
			if (found >= 0) {
				return;
			}
			found = at;
		}
	}
	if (found < 0 || pointer_at(pointer_at(after.data(), found), 0) != wrapper) {
		return;
	}
	instance_lookup.extension_offset = extension_at;
	instance_lookup.bindings_offset = found;
}

// Called with the first instance created, just attached to `p_object`.
void find_lookup_layout(GDExtensionObjectPtr p_object, const void *p_script_instance, const void *p_info, const InstanceHead *p_instance) {
	int expected = LAYOUT_UNKNOWN;
	if (!lookup_layout.compare_exchange_strong(expected, LAYOUT_SEARCHING)) {
		return;
	}
	// Object's own fields end where RefCounted's count starts; with that
	// not found, their size is unknown and the lookup stays the engine's.
	const int32_t script_instance_offset = find_pointer(p_object, refcount_offset, p_script_instance);
	instance_lookup.native_info_offset = find_pointer(p_script_instance, 64, p_info);
	instance_lookup.instance_data_offset = find_pointer(p_script_instance, 256, p_instance);
	instance_lookup.info = &instance_info;
	bool found = script_instance_offset > 0 && instance_lookup.native_info_offset > 0 && instance_lookup.instance_data_offset > instance_lookup.native_info_offset;
	if (found) {
		Ref<RefCounted> plain;
		plain.instantiate();
		found = instance_head_at(p_object, script_instance_offset) == engine_instance_data(p_object) && pointer_at(plain->_owner, script_instance_offset) == nullptr && engine_instance_data(plain->_owner) == nullptr;
	}
	if (found) {
		instance_lookup.script_instance_offset.store(script_instance_offset, std::memory_order_release);
	}
	if (found) {
		find_callback_layout(refcount_offset);
	}
	lookup_layout.store(found ? LAYOUT_NATIVE : LAYOUT_ENGINE, std::memory_order_release);
	instance_lookup.callbacks_native.store(found && instance_lookup.bindings_offset >= 0, std::memory_order_release);
	UtilityFunctions::print_verbose(found ? vformat("GDNC: native script instance lookup (Object::script_instance at %d)", script_instance_offset) : String("GDNC: native script instance lookup off (layout not as expected)"));
	UtilityFunctions::print_verbose(instance_lookup.bindings_offset >= 0 ? vformat("GDNC: native reference counting from 1 (Object::_extension at %d, _instance_bindings at %d)", instance_lookup.extension_offset, instance_lookup.bindings_offset) : String("GDNC: native reference counting from 1 off (layout not as expected)"));
}

GDExtensionScriptInstanceDataPtr instance_data(GDExtensionObjectPtr p_object) {
	return lookup_layout.load(std::memory_order_acquire) == LAYOUT_NATIVE ? native_instance_data(p_object) : engine_instance_data(p_object);
}

} // namespace

void *create_script_instance(GDNCScript *p_script, GDExtensionObjectPtr p_owner) {
	// Taken at once, so instances created inside _init() get no arguments.
	InitCall *call = pending_init;
	pending_init = nullptr;

	const CompiledClass *compiled = p_script->get_compiled_class();
	if (compiled->info->circle_checks.load(std::memory_order_relaxed) != 0) [[unlikely]] {
		keep_circles(compiled->info);
	}
	Instance *instance = new (memalloc(STORAGE_OFFSET + compiled->info->size)) Instance;
	instance->owner = p_owner;
	hold_script(p_script);
	instance->script = p_script;
	instance->compiled = compiled;
	instance->self = reinterpret_cast<uint8_t *>(instance) + STORAGE_OFFSET;
	compiled->info->create(instance->self, p_owner);
	link_instance(instance);
	const GDExtensionScriptInstanceInfo3 *info = instance_info_for(compiled);
	void *script_instance = gdextension_interface::script_instance_create3(info, static_cast<InstanceHead *>(instance));
	// Attached before any GDScript runs, as GDScript::_create_instance()
	// does, so that member initialisers and _init() reach this script
	// through `self` (the engine then sets the same instance again when this
	// returns).
	gdextension_interface::object_set_script_instance(p_owner, script_instance);
	if (lookup_layout.load(std::memory_order_relaxed) == LAYOUT_UNKNOWN) {
		find_lookup_layout(p_owner, script_instance, info, instance);
	}
	const auto fail = [&](const GDExtensionCallError &p_error, const char *p_function, const Variant *const *p_args, GDExtensionInt p_argc) -> void * {
		// The object gets no script instance; detaching frees this one.
		if (call != nullptr) {
			call->error = p_error;
			call->failed = true;
		}
		// GDScript::_create_instance()'s message, while the instance is still attached.
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed. Returning: nullptr", "Error constructing a GDScriptInstance: " + engine_call_error_text(p_owner, p_script->get_path(), StringName(p_function), p_args, int(p_argc), p_error));
		gdextension_interface::object_set_script_instance(p_owner, nullptr);
		return nullptr;
	};
	if (compiled->info->construct != nullptr) {
		GDExtensionCallError error = {};
		LocalVariant ignored;
		compiled->info->construct(instance->self, nullptr, 0, &ignored.get(), error);
		if (error.error != GDEXTENSION_CALL_OK) {
			return fail(error, "@implicit_new", nullptr, 0);
		}
	}
	// As GDScript::_create_instance(): without _init(), arguments are
	// ignored; an argument count of -1 skips _init() (dict_to_inst()).
	if (compiled->info->initializer == nullptr || (call != nullptr && call->argc < 0)) {
		return script_instance;
	}
	GDExtensionCallError error = {};
	LocalVariant ret;
	compiled->info->initializer(instance->self, call ? call->args : nullptr, call ? call->argc : 0, &ret.get(), error);
	if (error.error != GDEXTENSION_CALL_OK) {
		return fail(error, "_init", call ? call->args : nullptr, call ? call->argc : 0);
	}
	return script_instance;
}

void *instance_storage(Object *p_owner) {
	return instance_storage(p_owner->_owner);
}

void *instance_storage(GDExtensionObjectPtr p_object) {
	GDExtensionScriptInstanceDataPtr data = instance_data(p_object);
	return data != nullptr ? as_instance(data)->self : nullptr;
}

const CompiledClass *instance_class(GDExtensionObjectPtr p_object) {
	GDExtensionScriptInstanceDataPtr data = instance_data(p_object);
	return data != nullptr ? as_instance(data)->compiled : nullptr;
}

void *instance_storage(GDExtensionObjectPtr p_object, const CompiledClass *&r_class) {
	GDExtensionScriptInstanceDataPtr data = instance_data(p_object);
	if (data == nullptr) {
		r_class = nullptr;
		return nullptr;
	}
	r_class = as_instance(data)->compiled;
	return as_instance(data)->self;
}

bool has_instances(const GDNCScript *p_script) {
	std::lock_guard<std::mutex> lock(live_mutex);
	for (const Instance *instance = live_instances; instance != nullptr; instance = instance->next) {
		if (instance->script == p_script) {
			return true;
		}
	}
	return false;
}

void detach_instances() {
	static MethodBindCache set_script = { "Object", "set_script", INT64_C(1114965689), nullptr };
	const Variant no_script;
	const Variant *args[] = { &no_script };
	// Each script's in turn, from the last script made to the first, and
	// each one's newest first (GDScriptLanguage::script_list and
	// GDScript::instances, which add at the front): detaching one may free
	// others, whose scripts are told only while they have one.
	std::unordered_map<const CompiledClass *, size_t> places;
	for (const CompiledClass *compiled : loaded_classes()) {
		places.emplace(compiled, places.size());
	}
	std::vector<std::pair<size_t, uint64_t>> order; // The script's place, the owner's ID.
	{
		std::lock_guard<std::mutex> lock(live_mutex);
		for (const Instance *instance = live_instances; instance != nullptr; instance = instance->next) {
			const auto place = places.find(instance->compiled);
			order.emplace_back(place != places.end() ? place->second : 0, gdextension_interface::object_get_instance_id(instance->owner));
		}
	}
	std::stable_sort(order.begin(), order.end(), [](const auto &p_a, const auto &p_b) { return p_a.first > p_b.first; });
	for (size_t next = 0;; next++) {
		GDExtensionObjectPtr owner = nullptr;
		if (next < order.size()) {
			owner = gdextension_interface::object_get_instance_from_id(order[next].second);
			if (owner == nullptr || instance_class(owner) == nullptr) {
				continue; // Went with another.
			}
		} else { // Any made meanwhile.
			std::lock_guard<std::mutex> lock(live_mutex);
			if (live_instances == nullptr) {
				return;
			}
			owner = live_instances->owner;
		}
		// The instance may hold the owner's last reference: kept until
		// set_script() is done, as GDScriptLanguage::finish() keeps it.
		const Variant held = object_variant(owner);
		LocalVariant ignored;
		String error;
		call_method_bind(set_script, owner, args, 1, ignored.get(), error);
		std::lock_guard<std::mutex> lock(live_mutex);
		ERR_FAIL_COND_MSG(live_instances != nullptr && live_instances->owner == owner, "GDNC: detaching a script did not free its instance; this is a GDNC bug, please report it.");
	}
}

bool instantiate_script(GDNCScript *p_script, const Variant *const *p_args, GDExtensionInt p_argc, Variant &r_ret, GDExtensionCallError &r_error, String &r_message) {
	r_error = {};
	if (p_script == nullptr || p_script->get_compiled_class() == nullptr) {
		// GDScript::_new() of an invalid script: no method, no message.
		r_error.error = GDEXTENSION_CALL_ERROR_INVALID_METHOD;
		return false;
	}
	if (p_script->get_compiled_class()->info->is_abstract) {
		r_error.error = GDEXTENSION_CALL_ERROR_INVALID_METHOD;
		r_message = "Can't instantiate an abstract class.";
		return false;
	}
	const StringName &base = p_script->get_compiled_class()->base_name;
	LocalVariant instance; // Released without an engine call if nil, unlike a godot-cpp Variant.
	construct_object(base, instance.get());
	// The engine object itself: a godot-cpp wrapper for it (what
	// get_validated_object() returns) would cost an allocation per object,
	// and nothing here needs one.
	const GDExtensionObjectPtr object = held_object(instance.get());
	if (object == nullptr) {
		r_error.error = GDEXTENSION_CALL_ERROR_INVALID_METHOD;
		r_message = "Can't inherit from a virtual class.";
		return false;
	}
	InitCall call;
	call.args = p_args;
	call.argc = p_argc;
	pending_init = &call;
	// The instance is created and attached directly, as GDScript::_new()
	// does (GDScript::_create_instance()): Object::set_script() would come
	// back here through the engine (Script::instance_create()), and also
	// announce a script change no one can have connected to yet.
	create_script_instance(p_script, object);
	pending_init = nullptr;
	if (call.failed) {
		r_error = call.error;
		if (!is_ref_counted(instance.get())) {
			gdextension_interface::object_destroy(object);
		}
		return false;
	}
	assign(r_ret, std::move(instance.get()));
	return true;
}

bool call_new(GDNCScript *p_script, const Variant *const *p_args, GDExtensionInt p_argc, Variant &r_ret, GDExtensionCallError &r_error, String &r_message) {
	if (instantiate_script(p_script, p_args, p_argc, r_ret, r_error, r_message) || r_error.error != GDEXTENSION_CALL_ERROR_INVALID_METHOD) {
		return r_error.error == GDEXTENSION_CALL_OK;
	}
	const CompiledClass *compiled = p_script != nullptr ? p_script->get_compiled_class() : nullptr;
	if (compiled == nullptr || compiled->info->is_abstract) {
		return false;
	}
	// GDScript::callp() then hands `new` to the native class, whose new()
	// (GDScriptNativeClass::_new()) makes a plain engine object, or reports
	// it cannot and gives null, the call succeeding either way.
	r_error = {};
	r_message = String();
	native_new(compiled->base_name, r_ret);
	return true;
}

} // namespace gdnc
