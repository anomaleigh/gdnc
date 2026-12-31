// GDNCScript implementation. See gdnc_script.h.

#include "gdnc_script.h"

#include "gdnc_instance.h"
#include "gdnc_language.h"
#include "gdnc_runtime.h"

#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>

#include <unordered_set>

using namespace godot;

// A parameter or return value in the Dictionary format of PropertyInfo.
// Built here rather than with godot-cpp's PropertyInfo, which leaves out a
// `usage` of 0, which the engine's PropertyInfo::from_dict() then reads as
// PROPERTY_USAGE_DEFAULT.
static Dictionary arg_to_dict(const gdnc::ArgDesc &p_arg) {
	Dictionary dict;
	dict["name"] = gdnc::to_name(p_arg.name);
	dict["type"] = p_arg.type;
	dict["class_name"] = gdnc::to_name(p_arg.class_name);
	dict["hint"] = p_arg.hint;
	dict["hint_string"] = String::utf8(p_arg.hint_string);
	dict["usage"] = p_arg.usage;
	return dict;
}

// Describes a method in the Dictionary format used by Object::get_method_list(),
// with the signature GDScript reports (gdnc::MethodDesc).
static Dictionary method_to_dict(const gdnc::MethodDesc &p_method) {
	Array args;
	for (const gdnc::ArgDesc &arg : p_method.args) {
		args.push_back(arg_to_dict(arg));
	}
	Array default_args;
	for (Variant (*value)() : p_method.default_args) {
		default_args.push_back(value());
	}
	Dictionary dict;
	dict["name"] = gdnc::to_name(p_method.name);
	dict["args"] = args;
	dict["default_args"] = default_args;
	dict["flags"] = p_method.flags;
	dict["id"] = 0;
	dict["return"] = arg_to_dict(p_method.return_value);
	return dict;
}

// Describes a property in the Dictionary format used by Object::get_property_list().
static Dictionary property_to_dict(const gdnc::PropertyDesc &p_property) {
	Dictionary dict;
	dict["name"] = gdnc::to_name(p_property.name);
	dict["type"] = p_property.type;
	dict["usage"] = p_property.usage;
	dict["hint"] = p_property.hint;
	dict["hint_string"] = String::utf8(p_property.hint_string);
	dict["class_name"] = gdnc::to_name(p_property.class_name);
	return dict;
}

// "script/source", the property GDScript keeps its source in.
static const StringName &source_name() {
	static const StringName name("script/source");
	return name;
}

namespace {

// The script instance of a compiled script object (set_compiled_class()):
// its data is the CompiledClass. Calls of anything but a static function
// fall through to the script object's own methods. Looked up
// by the name's identity: every call on the script object comes here
// first, `new()` included.
void static_call(GDExtensionScriptInstanceDataPtr p_data, GDExtensionConstStringNamePtr p_method, const GDExtensionConstVariantPtr *p_args, GDExtensionInt p_argc, GDExtensionVariantPtr r_ret, GDExtensionCallError *r_error) {
	const gdnc::CompiledClass *compiled = static_cast<const gdnc::CompiledClass *>(p_data);
	const gdnc::MethodDesc *const *method = compiled->methods_by_id.getptr(gdnc::name_id(p_method));
	if (method == nullptr || ((*method)->flags & METHOD_FLAG_STATIC) == 0) {
		// A script object has no script (gdnc::reflect_call()).
		static const StringName get_script("get_script");
		static const StringName set_script("set_script");
		const uint64_t name = gdnc::name_id(p_method);
		const bool asks = name == gdnc::name_id(&get_script) && p_argc == 0;
		const bool clears = name == gdnc::name_id(&set_script) && p_argc == 1 && gdnc::is_null(*static_cast<const Variant *>(p_args[0]));
		r_error->error = asks || clears ? GDEXTENSION_CALL_OK : GDEXTENSION_CALL_ERROR_INVALID_METHOD;
		return;
	}
	r_error->error = GDEXTENSION_CALL_OK;
	(*method)->fn(nullptr, reinterpret_cast<const Variant *const *>(p_args), p_argc, static_cast<Variant *>(r_ret), *r_error);
	gdnc::hand_out_state(*static_cast<Variant *>(r_ret));
}

// Without it the engine never frees the script object (ScriptInstanceExtension::refcount_decremented()).
GDExtensionBool static_refcount_decremented(GDExtensionScriptInstanceDataPtr p_data) {
	return true;
}

// Its property `script`, before Object::get() and set() reach get_script()
// and set_script(): null, and setting null does nothing.
GDExtensionBool static_get(GDExtensionScriptInstanceDataPtr p_data, GDExtensionConstStringNamePtr p_name, GDExtensionVariantPtr r_ret) {
	static const StringName script("script");
	return gdnc::name_id(p_name) == gdnc::name_id(&script); // `r_ret` is null already.
}
GDExtensionBool static_set(GDExtensionScriptInstanceDataPtr p_data, GDExtensionConstStringNamePtr p_name, GDExtensionConstVariantPtr p_value) {
	static const StringName script("script");
	return gdnc::name_id(p_name) == gdnc::name_id(&script) && gdnc::is_null(*static_cast<const Variant *>(p_value));
}

// The engine's answer for a callback left out must be the right one: these
// it reads from an uninitialised bool (Object::to_string(), and in editor
// builds Object::set() and get()), so a missing one answers at random.
void static_to_string(GDExtensionScriptInstanceDataPtr p_data, GDExtensionBool *r_is_valid, GDExtensionStringPtr r_out) {
	*r_is_valid = false; // GDNCScript::_to_string()'s, then.
}
GDExtensionBool static_set_fallback(GDExtensionScriptInstanceDataPtr p_data, GDExtensionConstStringNamePtr p_name, GDExtensionConstVariantPtr p_value) {
	return false;
}
GDExtensionBool static_get_fallback(GDExtensionScriptInstanceDataPtr p_data, GDExtensionConstStringNamePtr p_name, GDExtensionVariantPtr r_ret) {
	return false;
}

// Asked for a signal, the engine calls the instance's script with no null
// check (Object::has_signal(), get_signal_list(), connect()...), but a script
// object has no script: script.get_script() is null. This one answers both:
// it has no signals, and its reference count is 0, so the Ref that
// Object::get_script() and set_script() make of it is null
// (RefCounted::init_ref() refuses an object without references).
GDNCScript *no_script = nullptr;
GDExtensionObjectPtr static_get_script(GDExtensionScriptInstanceDataPtr p_data) {
	return no_script->_owner;
}

} // namespace

void GDNCScript::make_no_script() {
	Ref<GDNCScript> made = memnew(GDNCScript);
	no_script = made.ptr();
	no_script->reference(); // Kept when `made` goes,
	made.unref();
	no_script->unreference(); // and then without references, not freed.
}

void GDNCScript::free_no_script() {
	memdelete(no_script);
	no_script = nullptr;
}

const GDExtensionScriptInstanceInfo3 gdnc::held_script_info = {
	/* set_func */ static_set,
	/* get_func */ static_get,
	/* get_property_list_func */ nullptr,
	/* free_property_list_func */ nullptr,
	/* get_class_category_func */ nullptr,
	/* property_can_revert_func */ nullptr,
	/* property_get_revert_func */ nullptr,
	/* get_owner_func */ nullptr,
	/* get_property_state_func */ nullptr,
	/* get_method_list_func */ nullptr,
	/* free_method_list_func */ nullptr,
	/* get_property_type_func */ nullptr,
	/* validate_property_func */ nullptr,
	/* has_method_func */ nullptr,
	/* get_method_argument_count_func */ nullptr,
	/* call_func */ static_call,
	/* notification_func */ nullptr,
	/* to_string_func */ static_to_string,
	/* refcount_incremented_func */ nullptr,
	/* refcount_decremented_func */ static_refcount_decremented,
	/* get_script_func */ static_get_script,
	/* is_placeholder_func */ nullptr,
	/* set_fallback_func */ static_set_fallback,
	/* get_fallback_func */ static_get_fallback,
	/* get_language_func */ nullptr,
	/* free_func */ nullptr,
};

const gdnc::CompiledClass *GDNCScript::compiled_class_of(GDExtensionObjectPtr p_object) {
	const int32_t offset = gdnc::instance_lookup.script_instance_offset.load(std::memory_order_acquire);
	if (offset < 0) {
		// The native lookup not known (yet): the wrapper a compiled script always has.
		const GDNCScript *script = Object::cast_to<GDNCScript>(gdnc::existing_wrapper(p_object));
		return script != nullptr ? script->compiled : nullptr;
	}
	return static_cast<const gdnc::CompiledClass *>(gdnc::script_instance_data(p_object, offset, &gdnc::held_script_info));
}

void GDNCScript::set_compiled_class(const gdnc::CompiledClass *p_compiled) {
	compiled = p_compiled;
	if (compiled != nullptr) {
		// The engine frees it with this object.
		gdextension_interface::object_set_script_instance(_owner, gdextension_interface::script_instance_create3(&gdnc::held_script_info, const_cast<gdnc::CompiledClass *>(compiled)));
	}
}

// For no_script too: in editor builds an object with an invalid script may
// connect to a signal it does not have (Object::connect()).
bool GDNCScript::_is_valid() const {
	return compiled != nullptr || this == no_script;
}

bool GDNCScript::_can_instantiate() const {
	return compiled != nullptr && !compiled->info->is_abstract;
}

StringName GDNCScript::_get_instance_base_type() const {
	return compiled ? compiled->base_name : original.is_valid() ? original->get_instance_base_type()
																: StringName();
}

void GDNCScript::make_stand_in(const String &p_path, const Ref<Script> &p_original) {
	stand_in_path = p_path;
	original = p_original;
	set_scene_unique_id(p_original->get_scene_unique_id());
	// What else the file stores of it: its resource_name, metadata...
	for (const Variant &property : TypedArray<Dictionary>(p_original->get_property_list())) {
		const Dictionary info = property;
		const StringName name = info["name"];
		if ((int64_t(info["usage"]) & PROPERTY_USAGE_STORAGE) != 0 && name != source_name() && name != StringName("script")) {
			set(name, p_original->get(name));
		}
	}
}

// A stand-in's language, as the GDScript it replaces has: GDScript's, which
// Godot registers first (the extension API gives no script's language).
// Nothing an export does asks a placeholder for it.
static ScriptLanguage *stand_in_language() {
	return Engine::get_singleton()->get_script_language(0);
}

void *GDNCScript::_placeholder_instance_create(Object *p_for_object) const {
	if (original.is_null()) {
		return nullptr;
	}
	void *placeholder = gdextension_interface::placeholder_script_instance_create(stand_in_language()->_owner, _owner, p_for_object->_owner);
	const Array properties = original->get_script_property_list();
	const Dictionary values;
	gdextension_interface::placeholder_script_instance_update(placeholder, &properties, &values);
	return placeholder;
}

void *GDNCScript::instance_create(GDExtensionObjectPtr p_for_object) const {
	ERR_FAIL_NULL_V(compiled, nullptr);
	// As GDScript::instance_create(): an object of another engine class is refused.
	if (!gdnc::object_is_class(p_for_object, compiled->base_name)) {
		const String native = compiled->base_name;
		const String type = internal::get_object_instance_binding(p_for_object)->get_class();
		GDNCLanguage::get_singleton()->debug_break_parse(gdnc::script_path_of(String::utf8(compiled->info->path)), 1, "Script inherits from native type '" + native + "', so it can't be assigned to an object of type: '" + type + "'");
		ERR_FAIL_V_MSG(nullptr, "Script inherits from native type '" + native + "', so it can't be assigned to an object of type '" + type + "'.");
	}
	return gdnc::create_script_instance(const_cast<GDNCScript *>(this), p_for_object);
}

bool GDNCScript::_instance_has(Object *p_object) const {
	return p_object != nullptr && p_object->get_script() == Variant(this);
}

Variant GDNCScript::_get_rpc_config() const {
	if (compiled != nullptr && compiled->info->rpc_config != nullptr) {
		return compiled->info->rpc_config();
	}
	return Dictionary();
}

// ScriptExtension::_inherits_script(), as the engine calls it: a typed Array
// of script objects validates every object written to it with it
// (ContainerTypeValidate::validate_object()). godot-cpp's own binding would
// find the argument's wrapper (an engine call under a lock) and hold it in a
// Ref; this reads the argument's GDNCScript straight from the engine object
// when its Object::_extension is this script's (GDNCScript has no subclasses),
// with godot-cpp's lookup for anything else or before the layout is known.
static const void *pointer_in_object(const void *p_object, int32_t p_offset) {
	const void *value;
	std::memcpy(&value, static_cast<const uint8_t *>(p_object) + p_offset, sizeof(value));
	return value;
}

static void inherits_script_virtual(GDExtensionClassInstancePtr p_instance, const GDExtensionConstTypePtr *p_args, GDExtensionTypePtr r_ret) {
	const GDNCScript *self = static_cast<const GDNCScript *>(p_instance);
	const GDExtensionObjectPtr object = p_args[0] != nullptr ? gdextension_interface::ref_get_object(const_cast<GDExtensionRefPtr>(p_args[0])) : nullptr;
	const GDNCScript *other = nullptr;
	if (object != nullptr) {
		const int32_t extension_at = gdnc::instance_lookup.extension_offset;
		if (gdnc::instance_lookup.callbacks_native.load(std::memory_order_acquire) && pointer_in_object(object, extension_at) == pointer_in_object(self->_owner, extension_at)) {
			other = static_cast<const GDNCScript *>(pointer_in_object(object, extension_at + int32_t(sizeof(void *))));
		} else {
			other = Object::cast_to<GDNCScript>(internal::get_object_instance_binding(object));
		}
	}
	*static_cast<GDExtensionBool *>(r_ret) = other != nullptr && self->inherits_compiled(other->get_compiled_class());
}

// ScriptExtension::_instance_create, bound raw as _inherits_script is:
// godot-cpp's binding passes the object as its wrapper (PtrToArg<Object *>),
// which it would make for every object a compiled script is attached to
// (scenes instantiated, set_script(), resources loaded), and a
// reference-counted object with a wrapper sends every later count change
// from 1 to 2 through the engine. GDScript::instance_create() makes none.
static void instance_create_virtual(GDExtensionClassInstancePtr p_instance, const GDExtensionConstTypePtr *p_args, GDExtensionTypePtr r_ret) {
	const GDNCScript *self = static_cast<const GDNCScript *>(p_instance);
	*static_cast<void **>(r_ret) = self->instance_create(*static_cast<const GDExtensionObjectPtr *>(p_args[0]));
}

GDNCScript::GDNCScript() :
		ScriptExtension(gdnc::construct_with_signal_lock(ScriptExtension::get_class_static())) {
	init_ref();
	gdextension_interface::object_set_instance(_owner, get_class_static()._native_ptr(), this);
	gdextension_interface::object_set_instance_binding(_owner, gdextension_interface::token, this, &_gde_binding_callbacks);
}

void GDNCScript::_bind_methods() {
	ClassDB::bind_vararg_method(METHOD_FLAGS_DEFAULT, "new", &GDNCScript::_new, MethodInfo(Variant::OBJECT, "new"));
	// The hash is godot-cpp's for ScriptExtension::_inherits_script
	// (gen/include/godot_cpp/classes/script_extension.hpp); a mismatch would
	// leave typed Arrays of compiled objects refusing them, which the
	// conformance suite would show.
	ClassDB::bind_virtual_method(get_class_static(), "_inherits_script", &inherits_script_virtual, 3669307804);
	// godot-cpp's hash for ScriptExtension::_instance_create, as above.
	ClassDB::bind_virtual_method(get_class_static(), "_instance_create", &instance_create_virtual, 1107568780);
}

Variant GDNCScript::_new(const Variant **p_args, GDExtensionInt p_argc, GDExtensionCallError &r_error) {
	Variant ret;
	String message;
	if (!gdnc::call_new(this, p_args, p_argc, ret, r_error, message) && !message.is_empty()) {
		// As GDScript::_new() fails: the message as the return value of a
		// call that found no method, which the caller reports.
		r_error.error = GDEXTENSION_CALL_ERROR_INVALID_METHOD;
		return message;
	}
	return ret;
}

// Whether Script itself has a member of that name, "free" included. For those
// Object::get() and set() ask the engine (get_native(), set_native()) before
// GDScript::_get() and _set(), but an extension's _get() and _set() first. The
// engine keeps these names as long as the game runs, so their identity will do.
static bool is_engine_member(const StringName &p_name) {
	static const std::unordered_set<uint64_t> members = [] {
		std::unordered_set<uint64_t> found;
		const auto add = [&found](const StringName &p_member) { found.insert(gdnc::name_id(&p_member)); };
		ClassDBSingleton *classes = ClassDBSingleton::get_singleton();
		const StringName script("Script");
		for (const TypedArray<Dictionary> &list : { classes->class_get_property_list(script), classes->class_get_signal_list(script), classes->class_get_method_list(script) }) {
			for (int i = 0; i < list.size(); i++) {
				const Dictionary member = list[i];
				if ((int64_t(member.get("flags", 0)) & METHOD_FLAG_VIRTUAL) == 0) { // Listed in debug builds, but no member.
					add(member["name"]);
				}
			}
		}
		for (const PackedStringArray &list : { classes->class_get_integer_constant_list(script), classes->class_get_enum_list(script) }) {
			for (const String &member : list) {
				add(member);
			}
		}
		add("free");
		return found;
	}();
	return members.count(gdnc::name_id(&p_name)) != 0;
}

bool GDNCScript::_get(const StringName &p_name, Variant &r_ret) const {
	if (compiled == nullptr) {
		if (stand_in_path.is_empty() || p_name != StringName("script/compiled")) {
			return false;
		}
		r_ret = stand_in_path;
		return true;
	}
	if (p_name == source_name()) {
		r_ret = _get_source_code();
		return true;
	}
	if (is_engine_member(p_name)) {
		return false;
	}
	if (const gdnc::ConstantDesc *const *constant = compiled->constants.getptr(p_name)) {
		r_ret = (*constant)->value();
		return true;
	}
	if (const gdnc::PropertyDesc *const *variable = compiled->static_properties.getptr(p_name)) {
		(*variable)->get(nullptr, &r_ret);
		return true;
	}
	// A static function, as a Callable of the class declaring it.
	for (const gdnc::CompiledClass *level = compiled; level != nullptr && !level->levels.empty(); level = gdnc::base_of(level)) {
		const gdnc::ScriptLevel::Name *found = level->levels[0].names.getptr(gdnc::name_id(&p_name));
		const gdnc::MethodDesc *method = found != nullptr && found->kind == gdnc::ScriptLevel::METHOD ? static_cast<const gdnc::MethodDesc *>(found->found) : nullptr;
		if (method != nullptr && (method->flags & METHOD_FLAG_STATIC) != 0) {
			r_ret = gdnc::make_static_callable(method->fn, level->info, method->name, method->argc);
			return true;
		}
	}
	return false;
}

bool GDNCScript::_set(const StringName &p_name, const Variant &p_value) {
	if (compiled == nullptr) {
		// A built-in script, rewritten from its GDScript (gdnc_loader.h).
		if (p_name != StringName("script/compiled")) {
			return false;
		}
		const String path = p_value;
		set_compiled_class(gdnc::find_class(path));
		if (compiled != nullptr) {
			gdnc::ensure_static_init(compiled);
		} else {
			ERR_PRINT("GDNC: no compiled script for " + path);
		}
		return true;
	}
	if (p_name == source_name()) {
		// As GDScript in an export: the text kept, the script reloaded from its
		// tokens, so its code is unchanged and its static variables start again.
		_set_source_code(p_value);
		_reload(true);
		return true;
	}
	if (is_engine_member(p_name)) {
		return false;
	}
	if (const gdnc::PropertyDesc *const *variable = compiled->static_properties.getptr(p_name)) {
		return (*variable)->set(nullptr, p_value);
	}
	return false;
}

bool GDNCScript::_has_script_signal(const StringName &p_signal) const {
	return compiled && compiled->signals.has(p_signal);
}

// In the Dictionary format of Object::get_signal_list() (MethodInfo).
TypedArray<Dictionary> GDNCScript::_get_script_signal_list() const {
	TypedArray<Dictionary> list;
	if (compiled == nullptr) {
		return list;
	}
	for (const gdnc::SignalDesc &signal : compiled->info->signals) {
		Array args;
		for (const gdnc::SignalArgDesc &arg : signal.args) {
			Dictionary dict;
			dict["name"] = gdnc::to_name(arg.name);
			dict["type"] = arg.type;
			dict["class_name"] = gdnc::to_name(arg.class_name);
			dict["hint"] = arg.hint;
			dict["hint_string"] = String::utf8(arg.hint_string);
			dict["usage"] = arg.usage;
			args.push_back(dict);
		}
		Dictionary return_value;
		return_value["type"] = Variant::NIL;
		Dictionary dict;
		dict["name"] = gdnc::to_name(signal.name);
		dict["args"] = args;
		dict["default_args"] = Array();
		dict["flags"] = METHOD_FLAG_NORMAL;
		dict["id"] = 0;
		dict["return"] = return_value;
		list.push_back(dict);
	}
	return list;
}

void GDNCScript::_get_property_list(List<PropertyInfo> *p_list) const {
	if (compiled == nullptr) {
		if (!stand_in_path.is_empty()) {
			p_list->push_back(PropertyInfo(Variant::STRING, "script/compiled", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE));
		}
		return;
	}
	p_list->push_back(PropertyInfo(Variant::STRING, source_name(), PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL));
	for (const gdnc::PropertyDesc &variable : compiled->info->static_properties) {
		p_list->push_back(PropertyInfo(variable.type, gdnc::to_name(variable.name), PropertyHint(variable.hint), String::utf8(variable.hint_string), variable.usage, gdnc::to_name(variable.class_name)));
	}
}

String GDNCScript::_to_string() const {
	const String name = get_name();
	return vformat("%s(%s):<GDScript#%d>", name.is_empty() ? name : name + String(" "), get_path(), int64_t(get_instance_id()));
}

String GDNCScript::_get_source_code() const {
	if (source_was_set) {
		return set_source;
	}
	if (compiled == nullptr) {
		return String();
	}
	const String path = String::utf8(compiled->info->path);
	if (gdnc::script_path_of(path) != path || !FileAccess::file_exists(path)) {
		return String();
	}
	return FileAccess::get_file_as_string(path);
}

StringName GDNCScript::_get_global_name() const {
	return compiled ? gdnc::to_name(compiled->info->global_name) : StringName();
}

// GDScript::get_constants(): the script's own constants (its inner classes
// among them), not its bases'.
Dictionary GDNCScript::_get_constants() const {
	Dictionary constants;
	if (compiled) {
		const gdnc::CompiledClass *base = gdnc::base_of(compiled);
		for (const gdnc::ConstantDesc &constant : compiled->info->constants) {
			const StringName name = gdnc::to_name(constant.name);
			if (base == nullptr || !base->constants.has(name)) {
				constants[name] = constant.value();
			}
		}
	}
	return constants;
}

ScriptLanguage *GDNCScript::_get_language() const {
	return original.is_valid() ? stand_in_language() : GDNCLanguage::get_singleton();
}

// GDScript::member_functions: a function the script itself declares (its own
// level of the chain), or nullptr. Its base scripts' are not among them.
const gdnc::MethodDesc *GDNCScript::own_method(const StringName &p_method) const {
	if (compiled == nullptr || compiled->levels.empty()) {
		return nullptr;
	}
	const gdnc::ScriptLevel::Name *found = compiled->levels[0].names.getptr(gdnc::name_id(&p_method));
	return found != nullptr && found->kind == gdnc::ScriptLevel::METHOD ? static_cast<const gdnc::MethodDesc *>(found->found) : nullptr;
}

bool GDNCScript::_has_method(const StringName &p_method) const {
	return own_method(p_method) != nullptr;
}

bool GDNCScript::_has_static_method(const StringName &p_method) const {
	const gdnc::MethodDesc *method = own_method(p_method);
	return method != nullptr && (method->flags & METHOD_FLAG_STATIC) != 0;
}

// GDScript::reload() in an exported game: refused while the script has
// instances and their state is not kept; otherwise the script is compiled
// again, which prints what compiling it printed at load, cancels its
// waiting coroutines (its inner classes' too), leaves its code as it was
// and its static variables initialised afresh, kept state or not (only the
// editor keeps them).
Error GDNCScript::_reload(bool p_keep_state) {
	if (compiled != nullptr && gdnc::initialising_here(compiled)) {
		return OK; // Its own static initialiser reloads it (GDScript's `reloading`).
	}
	if (!p_keep_state && gdnc::has_instances(this)) {
		ERR_FAIL_V_MSG(ERR_ALREADY_IN_USE, "Cannot reload script while instances exist.");
	}
	if (compiled != nullptr) {
		gdnc::reload_class(compiled);
	}
	return OK;
}

Variant GDNCScript::_get_script_method_argument_count(const StringName &p_method) const {
	const gdnc::MethodDesc *method = own_method(p_method);
	return method != nullptr ? Variant(method->argc) : Variant();
}

Dictionary GDNCScript::_get_method_info(const StringName &p_method) const {
	const gdnc::MethodDesc *method = own_method(p_method);
	return method != nullptr ? method_to_dict(*method) : Dictionary();
}

TypedArray<Dictionary> GDNCScript::_get_script_method_list() const {
	TypedArray<Dictionary> list;
	if (compiled) {
		for (const gdnc::MethodDesc &method : compiled->info->methods) {
			list.push_back(method_to_dict(method));
		}
	}
	return list;
}

TypedArray<Dictionary> GDNCScript::_get_script_property_list() const {
	if (original.is_valid()) {
		return original->get_script_property_list();
	}
	TypedArray<Dictionary> list;
	if (compiled) {
		for (const gdnc::PropertyDesc &property : compiled->info->properties) {
			list.push_back(property_to_dict(property));
		}
	}
	return list;
}

bool GDNCScript::_has_property_default_value(const StringName &p_property) const {
	if (original.is_valid()) {
		// The original's variables all have defaults (GDScript::get_property_default_value()).
		for (const Variant &property : original->get_script_property_list()) {
			if (StringName(Dictionary(property)["name"]) == p_property) {
				return true;
			}
		}
		return false;
	}
	// As an exported game's GDScript, which keeps no defaults (they are
	// editor-only): PackedScene.pack() and ResourceSaver then store every
	// variable, even one at its default.
	return false;
}

Variant GDNCScript::_get_property_default_value(const StringName &p_property) const {
	return original.is_valid() ? original->get_property_default_value(p_property) : Variant();
}

// GDScript::get_members(): the script's own variables, not its bases', with
// its group entries under GDScript's names for them.
TypedArray<StringName> GDNCScript::_get_members() const {
	TypedArray<StringName> members;
	if (compiled && !compiled->levels.empty()) {
		const gdnc::ScriptLevel &own = compiled->levels[0];
		for (size_t i = own.properties_begin; i < own.properties_end; i++) {
			members.push_back(gdnc::member_name(compiled->info->properties[i], i - own.properties_begin));
		}
	}
	return members;
}

Ref<Script> GDNCScript::_get_base_script() const {
	const gdnc::CompiledClass *base = compiled != nullptr ? gdnc::base_of(compiled) : nullptr;
	return base != nullptr ? Ref<Script>(*gdnc::intern_compiled_script(base->info)) : Ref<Script>();
}

bool GDNCScript::inherits_compiled(const gdnc::CompiledClass *p_class) const {
	for (const gdnc::CompiledClass *level = compiled; p_class != nullptr && level != nullptr; level = gdnc::base_of(level)) {
		if (level == p_class) {
			return true;
		}
	}
	return false;
}
