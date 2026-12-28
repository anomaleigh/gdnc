// Registry of compiled scripts, keyed by their original `res://` path.
// See class_info.h for the descriptor format.

#include "class_info.h"

#include "gdnc_runtime.h"
#include "gdnc_script.h"

#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/resource_uid.hpp>
#include <godot_cpp/classes/worker_thread_pool.hpp>
#include <godot_cpp/core/gdextension_interface_loader.hpp>
#include <godot_cpp/core/memory.hpp>

#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <thread>

using namespace godot;

namespace gdnc {

// Heap-allocated and freed explicitly in clear_registry(): a static HashMap
// would be destroyed at library unload, after the engine can no longer free
// the StringNames it holds.
static HashMap<String, CompiledClass> *registry = nullptr;
// has_builtin_scripts().
static bool builtin_scripts = false;

// Maps the script's UID to its path, so that references by UID resolve to
// the compiled script exactly as they did to the source file.
static void register_uid(const ClassInfo *p_info) {
	if (p_info->uid == nullptr) {
		return;
	}
	ResourceUID *uids = ResourceUID::get_singleton();
	const int64_t id = uids->text_to_id(p_info->uid);
	ERR_FAIL_COND_MSG(id == ResourceUID::INVALID_ID, "GDNC: invalid UID for " + String::utf8(p_info->path));
	if (uids->has_id(id)) {
		uids->set_id(id, String::utf8(p_info->path));
	} else {
		uids->add_id(id, String::utf8(p_info->path));
	}
}

void register_class(const ClassInfo *p_info) {
	if (registry == nullptr) {
		registry = memnew((HashMap<String, CompiledClass>));
	}

	CompiledClass compiled;
	compiled.info = p_info;
	// The list has the most derived definition of a method first, then the
	// ones it overrides; calls by name find the first.
	for (const MethodDesc &method : p_info->methods) {
		const StringName name = to_name(method.name);
		if (!compiled.methods.has(name)) {
			compiled.methods.insert(name, &method);
		}
	}
	for (const PropertyDesc &property : p_info->properties) {
		// Group entries share names with real properties (GH-78252), so they
		// stay out of the lookup table.
		if (property.is_property()) {
			compiled.properties.insert(to_name(property.name), &property);
		}
	}
	for (const PropertyDesc &property : p_info->static_properties) {
		compiled.static_properties.insert(to_name(property.name), &property);
	}
	for (const ConstantDesc &constant : p_info->constants) {
		compiled.constants.insert(to_name(constant.name), &constant);
	}
	const MethodDesc *const *to_string = compiled.methods.getptr(StringName("_to_string"));
	compiled.to_string = to_string ? *to_string : nullptr;
	for (const SignalDesc &signal : p_info->signals) {
		compiled.signals.insert(to_name(signal.name), &signal);
	}
	for (const KeyValue<StringName, const MethodDesc *> &method : compiled.methods) {
		compiled.methods_by_id.insert(name_id(&method.key), method.value);
	}
	for (const KeyValue<StringName, const PropertyDesc *> &property : compiled.properties) {
		compiled.properties_by_id.insert(name_id(&property.key), property.value);
	}
	compiled.has_get_hook = compiled.methods.has(StringName("_get"));
	compiled.has_set_hook = compiled.methods.has(StringName("_set"));
	compiled.ready_name = StringName("_ready");
	compiled.base_name = to_name(p_info->base_type);
	// The copy shares the names (the same interned data), so the identities hold.
	// Keyed as find_class() is asked: paths are UTF-8 (String(const char *) reads Latin-1).
	registry->insert(String::utf8(p_info->path), compiled);
	builtin_scripts = builtin_scripts || script_path_of(String::utf8(p_info->path)).contains("::");
	if (p_info->static_create != nullptr) {
		p_info->static_create();
	}
	if (p_info->init_folded != nullptr) {
		p_info->init_folded();
	}

	register_uid(p_info);
}

const CompiledClass *find_class(const String &p_path) {
	if (registry == nullptr) {
		return nullptr;
	}
	return registry->getptr(p_path);
}

String script_path_of(const String &p_class_path) {
	const String file = p_class_path.get_slice("::", 0);
	if (!p_class_path.contains("::") || file.get_extension().to_lower() == "gd") {
		return file;
	}
	if (file.begins_with("res://")) {
		return file + String("::") + p_class_path.get_slice("::", 1);
	}
	// An inner class of a class_name script ("Name::Inner", GDScript's fully
	// qualified name): the file of the script with that class_name.
	if (registry != nullptr) {
		for (const KeyValue<String, CompiledClass> &entry : *registry) {
			if (file == String::utf8(entry.value.info->global_name)) {
				return String::utf8(entry.value.info->path);
			}
		}
	}
	return file;
}

bool has_builtin_scripts() {
	return builtin_scripts;
}

// What the level `p_level` of a chain declares itself, and which entries of
// the chain's class `p_class` list its variables, from `p_begin` on. Each
// ClassInfo lists its own variables and methods first, then its base's list
// (compiler/modules/gdnc/gdnc_emitter.cpp, ScriptEmitter::emit()), so the
// level's own are those its base's list lacks; constants, static variables
// and signals are its own where its base has no such name.
static ScriptLevel describe_level(const CompiledClass *p_level, size_t p_begin) {
	const CompiledClass *base = base_of(p_level);
	ScriptLevel level;
	const auto add = [&](const StringName &p_name, ScriptLevel::Kind p_kind, const void *p_found) {
		if (!level.names.has(name_id(&p_name))) {
			level.names.insert(name_id(&p_name), { p_kind, p_found });
		}
	};
	for (const KeyValue<StringName, const ConstantDesc *> &constant : p_level->constants) {
		if (base == nullptr || !base->constants.has(constant.key)) {
			add(constant.key, ScriptLevel::CONSTANT, constant.value);
		}
	}
	for (const KeyValue<StringName, const PropertyDesc *> &variable : p_level->static_properties) {
		if (base == nullptr || !base->static_properties.has(variable.key)) {
			add(variable.key, ScriptLevel::STATIC, variable.value);
		}
	}
	for (const KeyValue<StringName, const SignalDesc *> &signal : p_level->signals) {
		if (base == nullptr || !base->signals.has(signal.key)) {
			add(signal.key, ScriptLevel::SIGNAL, signal.value);
		}
	}
	const std::vector<MethodDesc> &methods = p_level->info->methods;
	const size_t own_methods = methods.size() - (base != nullptr ? base->info->methods.size() : 0);
	for (size_t i = 0; i < own_methods; i++) {
		const MethodDesc &method = methods[i];
		add(to_name(method.name), ScriptLevel::METHOD, &method); // `methods` holds the name.
		const String text = String::utf8(method.name);
		if (text == "_get") {
			level.get = &method;
		} else if (text == "_set") {
			level.set = &method;
		} else if (text == "_get_property_list") {
			level.get_property_list = &method;
		} else if (text == "_property_can_revert") {
			level.property_can_revert = &method;
		} else if (text == "_property_get_revert") {
			level.property_get_revert = &method;
		} else if (text == "_validate_property") {
			level.validate_property = &method;
		}
	}
	for (const char *inner : p_level->info->inner_classes) {
		const String path = String::utf8(inner);
		if (const CompiledClass *inner_class = find_class(path)) {
			level.inner_names.push_back(StringName(path.get_slice("::", path.get_slice_count("::") - 1)));
			add(level.inner_names.back(), ScriptLevel::INNER, inner_class);
		}
	}
	level.properties_begin = p_begin;
	level.properties_end = p_begin + p_level->info->properties.size() - (base != nullptr ? base->info->properties.size() : 0);
	return level;
}

// CompiledClass::property_list, where no hook can change the list: each
// level's variables in turn, as listed_properties() (gdnc_instance.cpp)
// lists them for a chain with hooks.
static void fix_property_list(CompiledClass &r_compiled) {
	size_t count = 0;
	for (const ScriptLevel &level : r_compiled.levels) {
		if (level.get_property_list != nullptr) {
			return;
		}
		count += level.properties_end - level.properties_begin;
	}
	if (r_compiled.validate_hooks) {
		return;
	}
	// Reserved, so the entries' pointers into these stay valid.
	r_compiled.property_list_names.reserve(count);
	r_compiled.property_list_classes.reserve(count);
	r_compiled.property_list_hints.reserve(count);
	r_compiled.property_list.reserve(count);
	const std::vector<PropertyDesc> &properties = r_compiled.info->properties;
	for (const ScriptLevel &level : r_compiled.levels) {
		for (size_t i = level.properties_begin; i < level.properties_end; i++) {
			const PropertyDesc &property = properties[i];
			r_compiled.property_list_names.push_back(to_name(property.name));
			r_compiled.property_list_classes.push_back(to_name(property.class_name));
			r_compiled.property_list_hints.push_back(String::utf8(property.hint_string));
			r_compiled.property_list.push_back({ static_cast<GDExtensionVariantType>(property.type), r_compiled.property_list_names.back()._native_ptr(),
					r_compiled.property_list_classes.back()._native_ptr(), property.hint, r_compiled.property_list_hints.back()._native_ptr(), property.usage });
		}
	}
	r_compiled.fixed_property_list = true;
}

void link_classes() {
	if (registry == nullptr) {
		return;
	}
	for (KeyValue<String, CompiledClass> &entry : *registry) {
		const char *base = entry.value.info->base_script;
		entry.value.base = base != nullptr ? find_class(String::utf8(base)) : nullptr;
	}
	for (KeyValue<String, CompiledClass> &entry : *registry) {
		CompiledClass &compiled = entry.value;
		for (const KeyValue<uint64_t, const PropertyDesc *> &property : compiled.properties_by_id) {
			compiled.names.insert(property.key, { ScriptLevel::MEMBER, property.value });
		}
		size_t begin = 0;
		for (const CompiledClass *level = &compiled; level != nullptr; level = base_of(level)) {
			compiled.levels.push_back(describe_level(level, begin));
			const ScriptLevel &described = compiled.levels.back();
			begin = described.properties_end;
			compiled.get_hooks = compiled.get_hooks || described.get != nullptr;
			compiled.set_hooks = compiled.set_hooks || described.set != nullptr;
			compiled.validate_hooks = compiled.validate_hooks || described.validate_property != nullptr;
			for (const KeyValue<uint64_t, ScriptLevel::Name> &name : described.names) {
				if (!compiled.names.has(name.key)) {
					compiled.names.insert(name.key, name.value);
				}
			}
		}
		for (const KeyValue<uint64_t, ScriptLevel::Name> &name : compiled.names) {
			compiled.name_bits |= CompiledClass::name_bit(name.key);
		}
		fix_property_list(compiled);
	}
}

// Scripts may first load on any thread (ResourceLoader.load_threaded_request()).
// As the interpreter, which compiles and initialises a script holding
// GDScriptCache's one lock, one thread at a time runs static initialisation:
// another that needs it waits for that thread to finish all it started; the
// same thread meeting a class again (a cycle of dependencies) goes on, its
// initialisation being already under way.
static std::mutex static_init_mutex;
static std::condition_variable static_init_done;
static std::thread::id static_init_owner; // The thread initialising, if any.
static void run_static_init(const CompiledClass *p_compiled);

void ensure_static_init(const CompiledClass *p_compiled) {
	const std::thread::id self = std::this_thread::get_id();
	bool outermost;
	{
		std::unique_lock<std::mutex> lock(static_init_mutex);
		static_init_done.wait(lock, [&] { return p_compiled->static_init_state == 2 || static_init_owner == std::thread::id() || static_init_owner == self; });
		if (p_compiled->static_init_state != 0) {
			return; // Done, or under way on this thread.
		}
		outermost = static_init_owner != self;
		static_init_owner = self;
		p_compiled->static_init_state = 1;
	}
	run_static_init(p_compiled);
	{
		std::lock_guard<std::mutex> lock(static_init_mutex);
		p_compiled->static_init_state = 2;
		if (outermost) {
			static_init_owner = std::thread::id();
		}
	}
	static_init_done.notify_all();
}

// The scripts whose dependencies this thread is loading (load_dependencies()).
static thread_local std::vector<const CompiledClass *> loading_dependencies;

// The compiled class of the file `p_path` (a class's path, or an inner
// class's fully qualified name) is in.
static const CompiledClass *file_class(const char *p_path) {
	return find_class(script_path_of(String::utf8(p_path)));
}

// How many classes' static variables this thread is giving their types' empty
// values: a typed container's element script is then only made, not loaded
// (intern_compiled_script()).
static thread_local int making_defaults = 0;

static void make_defaults(const ClassInfo *p_info) {
	if (p_info->static_default != nullptr) {
		making_defaults++;
		p_info->static_default();
		making_defaults--;
	}
}

// GDScript::_static_default_init() for the class and its inner classes, once:
// a script's are all set before any static initialiser runs, so one that reads
// another class's typed variable finds its type's empty value, which compiled
// code counts on. Called by the thread initialising (static_init_owner).
static void default_statics(const CompiledClass *p_compiled) {
	if (p_compiled->statics_defaulted) {
		return;
	}
	p_compiled->statics_defaulted = true;
	make_defaults(p_compiled->info);
	for (const char *path : p_compiled->info->inner_classes) {
		if (const CompiledClass *inner = find_class(String::utf8(path))) {
			default_statics(inner);
		}
	}
}

static void run_static_init(const CompiledClass *p_compiled) {
	const CompiledClass *file = file_class(p_compiled->info->path);
	default_statics(file != nullptr ? file : p_compiled);
	for (const char *dependency : p_compiled->info->dependencies) {
		const CompiledClass *other = find_class(String::utf8(dependency));
		// A script loading its dependencies, one of which depends on it back,
		// initialises after them: GDScriptCache finds it loaded.
		// One that fails to load here never initialises (it never compiles).
		if (other != nullptr && std::find(loading_dependencies.begin(), loading_dependencies.end(), file_class(dependency)) == loading_dependencies.end() && !(file_class(dependency) != nullptr && fails_to_load_here(file_class(dependency), String(), PRINT_NOTHING))) {
			ensure_static_init(other);
		}
	}
	if (p_compiled->info->static_init != nullptr) {
		p_compiled->info->static_init();
	}
	for (const char *inner : p_compiled->info->inner_classes) {
		const CompiledClass *other = find_class(String::utf8(inner));
		if (other != nullptr) {
			ensure_static_init(other);
		}
	}
}

// The class's inner classes, compiled.
static std::vector<const CompiledClass *> inner_classes_of(const CompiledClass *p_compiled) {
	std::vector<const CompiledClass *> inner;
	for (const char *path : p_compiled->info->inner_classes) {
		if (const CompiledClass *found = find_class(String::utf8(path))) {
			inner.push_back(found);
		}
	}
	return inner;
}

// New static storage for the class with each type's default value, then the
// old one's values released.
static void replace_statics(const CompiledClass *p_compiled) {
	if (p_compiled->info->static_create != nullptr) {
		void *old = p_compiled->info->static_create();
		make_defaults(p_compiled->info);
		p_compiled->info->static_free(old);
	}
}

// GDScriptCompiler::_compile_class() (_static_default_init(), for the class
// and, recursively, its inner classes).
static void reset_statics(const CompiledClass *p_compiled) {
	replace_statics(p_compiled);
	for (const CompiledClass *inner : inner_classes_of(p_compiled)) {
		reset_statics(inner);
	}
}

// GDScript::_static_init(): the class's static initialiser, then its inner classes'.
static void rerun_static_init(const CompiledClass *p_compiled) {
	if (p_compiled->info->static_init != nullptr) {
		p_compiled->info->static_init();
	}
	for (const CompiledClass *inner : inner_classes_of(p_compiled)) {
		rerun_static_init(inner);
	}
}

static std::mutex loaded_mutex;

bool first_load(const CompiledClass *p_compiled) {
	std::lock_guard<std::mutex> lock(loaded_mutex);
	if (p_compiled->loaded != 0) {
		return false;
	}
	static uint32_t loads = 0;
	p_compiled->loaded = ++loads;
	return true;
}

static void add_class_and_inner(const CompiledClass *p_compiled, std::vector<const CompiledClass *> &r_classes) {
	r_classes.push_back(p_compiled);
	for (const CompiledClass *inner : inner_classes_of(p_compiled)) {
		add_class_and_inner(inner, r_classes);
	}
}

std::vector<const CompiledClass *> loaded_classes() {
	std::vector<const CompiledClass *> files;
	std::vector<const CompiledClass *> classes;
	if (registry == nullptr) {
		return classes;
	}
	{
		std::lock_guard<std::mutex> lock(loaded_mutex);
		for (const KeyValue<String, CompiledClass> &entry : *registry) {
			if (entry.value.loaded != 0) {
				files.push_back(&entry.value);
			}
		}
	}
	std::sort(files.begin(), files.end(), [](const CompiledClass *p_a, const CompiledClass *p_b) { return p_a->loaded < p_b->loaded; });
	for (const CompiledClass *file : files) {
		add_class_and_inner(file, classes);
	}
	return classes;
}

void release_statics() {
	for (const CompiledClass *compiled : loaded_classes()) {
		replace_statics(compiled);
	}
}

// default_statics() by a thread that may not be the one initialising.
static void default_statics_in_turn(const CompiledClass *p_compiled) {
	const std::thread::id self = std::this_thread::get_id();
	bool outermost;
	{
		std::unique_lock<std::mutex> lock(static_init_mutex);
		static_init_done.wait(lock, [&] { return p_compiled->static_init_state == 2 || static_init_owner == std::thread::id() || static_init_owner == self; });
		if (p_compiled->static_init_state != 0) {
			return; // Set already.
		}
		outermost = static_init_owner != self;
		static_init_owner = self;
	}
	default_statics(p_compiled);
	if (outermost) {
		{
			std::lock_guard<std::mutex> lock(static_init_mutex);
			static_init_owner = std::thread::id();
		}
		static_init_done.notify_all();
	}
}

bool load_dependencies(const CompiledClass *p_compiled) {
	// The script is compiled by now, its statics at their types' empty
	// values: a dependency that refers back to it finds those.
	default_statics_in_turn(p_compiled);
	bool failed = false;
	loading_dependencies.push_back(p_compiled);
	for (const char *dependency : p_compiled->info->dependencies) {
		const CompiledClass *other = file_class(dependency);
		if (other == nullptr || !first_load(other)) {
			continue;
		}
		const String path = String::utf8(other->info->path);
		if (fails_to_load_here(other, path, PRINT_RELOAD)) {
			failed = true;
			continue;
		}
		print_load_errors(other, true);
		if (load_dependencies(other)) {
			fail_dependent(other, path, false);
			failed = true;
			continue;
		}
		ensure_static_init(other);
		cache_script(other->info);
	}
	loading_dependencies.pop_back();
	return failed;
}

// The class's static variables at their types' empty values, and its inner
// classes', taken as initialised: ensure_static_init() then skips them.
static void skip_static_init(const CompiledClass *p_compiled) {
	{
		std::lock_guard<std::mutex> lock(static_init_mutex);
		if (p_compiled->static_init_state != 0) {
			return;
		}
		p_compiled->static_init_state = 2;
	}
	default_statics(p_compiled); // Not again: a dependency that loaded may have set some.
	static_init_done.notify_all();
	for (const CompiledClass *inner : inner_classes_of(p_compiled)) {
		skip_static_init(inner);
	}
}

void fail_dependent(const CompiledClass *p_compiled, const String &p_path, bool p_loader) {
	// GDScriptCompiler::compile() after GDScriptCache::finish_compiling()
	// fails, with no node: line 0.
	gdextension_interface::print_script_error("Compile Error: Failed to compile depended scripts.", "GDScript::reload", p_path.utf8().get_data(), 0, false);
	if (p_loader) {
		// ResourceFormatLoaderGDScript::load(), for ERR_COMPILATION_FAILED.
		const String failed = vformat("Failed to load script \"%s\" with error \"Compilation failed\".", p_path);
		gdextension_interface::print_error(failed.utf8().get_data(), "load", "modules/gdscript/gdscript_resource_format.cpp", 50, true);
	}
	skip_static_init(p_compiled);
}

// The "P" entry of the script whose names are the ones this engine lacks,
// or nullptr where it lacks none of them or its analysis passes without
// them.
static const char *failed_analysis(const CompiledClass *p_compiled) {
	std::vector<String> names;
	for (const char *entry : p_compiled->info->load_errors) {
		if (entry[0] == 'P') {
			for (const String &name : String::utf8(entry + 1).get_slice("\x1f", 0).split(",", false)) {
				if (std::find(names.begin(), names.end(), name) == names.end()) {
					names.push_back(name);
				}
			}
		}
	}
	if (names.empty()) {
		return nullptr;
	}
	PackedStringArray missing;
	for (const String &name : names) {
		if (!ClassDBSingleton::get_singleton()->class_exists(name) && !Engine::get_singleton()->has_singleton(name)) {
			missing.push_back(name);
		}
	}
	if (missing.is_empty()) {
		return nullptr;
	}
	missing.sort();
	const String wanted = String(",").join(missing);
	for (const char *entry : p_compiled->info->load_errors) {
		if (entry[0] == 'P' && String::utf8(entry + 1).get_slice("\x1f", 0) == wanted) {
			return entry;
		}
	}
	return nullptr;
}

bool fails_to_load_here(const CompiledClass *p_compiled, const String &p_path, LoadFailurePrint p_print) {
	const char *entry = failed_analysis(p_compiled);
	if (entry == nullptr) {
		return false;
	}
	if (p_print == PRINT_NOTHING) {
		return true;
	}
	// What the analyser preloads before it fails, held while the parser is.
	std::vector<Variant> preloaded;
	for (const String &resource : String::utf8(entry + 1).get_slice("\x1f", 2).split("\x1d", false)) {
		preloaded.push_back(load_quietly(resource));
	}
	// GDScript::reload(): each analysis error, as a script error.
	for (const String &error : String::utf8(entry + 1).get_slice("\x1f", 1).split("\x1d", false)) {
		const String message = "Parse Error: " + error.get_slice("\x1e", 1);
		gdextension_interface::print_script_error(message.utf8().get_data(), "GDScript::reload", p_path.utf8().get_data(), int32_t(error.get_slice("\x1e", 0).to_int()), false);
	}
	if (p_print == PRINT_RELOAD) {
		return true;
	}
	// ResourceFormatLoaderGDScript::load(), which still returns the script.
	const String failed = vformat("Failed to load script \"%s\" with error \"Parse error\".", p_path);
	gdextension_interface::print_error(failed.utf8().get_data(), "load", "modules/gdscript/gdscript_resource_format.cpp", 50, true);
	return true;
}

bool script_failed(const ClassInfo *p_class) {
	const CompiledClass *file = file_class(p_class->path);
	return file != nullptr && failed_analysis(file) != nullptr;
}

// ClassInfo::load_folded of the class and its inner classes.
static void load_folded(const CompiledClass *p_compiled) {
	if (p_compiled->info->load_folded != nullptr) {
		p_compiled->info->load_folded();
	}
	for (const CompiledClass *inner : inner_classes_of(p_compiled)) {
		load_folded(inner);
	}
}

static std::mutex script_loads_mutex;
static std::vector<const CompiledClass *> script_loads; // Under way, on any thread.

// A file load_circle() is loading, and the scripts waiting for it.
struct CircleLoad {
	String file; // As the resource loader passes it to its loaders.
	std::vector<const CompiledClass *> waiting; // loading_dependencies.
	std::vector<int64_t> tasks; // The engine's pool tasks loading it (loads_file()).
};
static std::vector<CircleLoad *> circle_loads; // On any thread.
static thread_local String *asked_file = nullptr; // file_as_loaded()'s.

// The file ResourceLoader::_load() asks its loaders for (_path_remap(), which
// extensions lack): ResourceLoader::exists() asks this library's, the first.
static String file_as_loaded(const String &p_path) {
	String file;
	asked_file = &file;
	ResourceLoader::get_singleton()->exists(p_path);
	asked_file = nullptr;
	return file;
}

void loads_file(const String &p_file) {
	if (asked_file != nullptr) {
		*asked_file = p_file;
		return;
	}
	std::lock_guard<std::mutex> lock(script_loads_mutex);
	for (CircleLoad *circle : circle_loads) {
		if (circle->file == p_file) {
			circle->tasks.push_back(WorkerThreadPool::get_singleton()->get_caller_task_id());
		}
	}
}

ScriptLoad::ScriptLoad(const CompiledClass *p_compiled) :
		compiled(p_compiled), own_waiting(loading_dependencies.size()) {
	std::lock_guard<std::mutex> lock(script_loads_mutex);
	script_loads.push_back(compiled);
	// ResourceLoader::load() on a thread of the engine's pool makes a task of
	// it, which may run on another: the scripts waiting for it there are not
	// this one's to initialise.
	if (circle_loads.empty()) {
		return;
	}
	const int64_t task = WorkerThreadPool::get_singleton()->get_caller_task_id();
	for (const CircleLoad *circle : circle_loads) {
		if (task < 0 || std::find(circle->tasks.begin(), circle->tasks.end(), task) == circle->tasks.end()) {
			continue;
		}
		for (const CompiledClass *waiting : circle->waiting) {
			if (!initialised_later(waiting)) {
				loading_dependencies.push_back(waiting);
			}
		}
	}
}

ScriptLoad::~ScriptLoad() {
	loading_dependencies.resize(own_waiting);
	std::lock_guard<std::mutex> lock(script_loads_mutex);
	script_loads.erase(std::find(script_loads.begin(), script_loads.end(), compiled));
}

bool initialised_later(const CompiledClass *p_compiled) {
	return std::find(loading_dependencies.begin(), loading_dependencies.end(), p_compiled) != loading_dependencies.end();
}

static std::vector<std::pair<const ClassInfo *, String>> unkept_circles; // Under script_loads_mutex.

void keep_circles(const ClassInfo *p_info) {
	std::vector<String> paths;
	{
		std::lock_guard<std::mutex> lock(script_loads_mutex);
		for (const auto &[info, path] : unkept_circles) {
			if (info == p_info) {
				paths.push_back(path);
			}
		}
	}
	bool all = true;
	for (const String &path : paths) {
		const Ref<Resource> resource = ResourceLoader::get_singleton()->get_cached_ref(path);
		if (resource.is_null()) {
			all = false;
			continue;
		}
		intern_value(resource);
		std::lock_guard<std::mutex> lock(script_loads_mutex);
		unkept_circles.erase(std::remove(unkept_circles.begin(), unkept_circles.end(), std::pair(p_info, path)), unkept_circles.end());
	}
	const uint8_t checks = p_info->circle_checks;
	p_info->circle_checks = all || checks == 0 ? 0 : checks - 1;
}

// Loads a resource the script preloads whose load may load the script: the
// last of `p_files`, after those it asks for that may be loading already (a
// "C" entry of ClassInfo::load_errors). A file that asks for one being loaded
// fails to load, or loads without its script, so none is loaded if the
// resource loader is loading a script of them, and the resource is not if one
// of the others is (load_quietly() gives null): then its constant loads it
// when first read, by when they are loaded.
static void load_circle(const CompiledClass *p_compiled, const char *p_files) {
	std::vector<String> resources;
	bool own = false; // Loading for the resource itself, or by its path.
	bool others = false;
	{
		std::lock_guard<std::mutex> lock(script_loads_mutex);
		for (const String &file : String::utf8(p_files).split("\x1f")) {
			const CompiledClass *script = find_class(file);
			if (script == nullptr) {
				resources.push_back(file);
			} else if (std::find(script_loads.begin(), script_loads.end(), script) != script_loads.end()) {
				(script == p_compiled ? own : others) = true;
			}
		}
		if (own && !others) {
			// ResourceLoader::ensure_resource_ref_override_for_outer_load():
			// further out, GDScript's constant holds an empty resource instead.
			// shortcut: looked for by the script's next 100 instances; raise it
			// if a file makes more of them as it loads.
			unkept_circles.emplace_back(p_compiled->info, resources.back());
			p_compiled->info->circle_checks = 100;
		}
	}
	if (own || others) {
		return;
	}
	// What loads may use the script, not initialised yet, as in GDScript.
	default_statics_in_turn(p_compiled);
	loading_dependencies.push_back(p_compiled);
	std::vector<Variant> loaded; // Kept, for the next to find.
	for (const String &file : resources) {
		CircleLoad circle{ file_as_loaded(file), loading_dependencies, {} };
		{
			std::lock_guard<std::mutex> lock(script_loads_mutex);
			circle_loads.push_back(&circle);
		}
		loaded.push_back(load_quietly(file));
		{
			std::lock_guard<std::mutex> lock(script_loads_mutex);
			circle_loads.erase(std::find(circle_loads.begin(), circle_loads.end(), &circle));
		}
		if (loaded.back().get_validated_object() == nullptr) {
			break;
		}
	}
	loading_dependencies.pop_back();
	if (loaded.back().get_validated_object() != nullptr) {
		intern_value(loaded.back()); // Kept, as the script's constant keeps it.
	}
}

void print_load_errors(const CompiledClass *p_compiled, bool p_preload) {
	for (const char *entry : p_compiled->info->load_errors) {
		if (entry[0] == 'P') {
			continue; // fails_to_load_here()'s.
		}
		if (entry[0] == 'R') {
			if (p_preload) {
				intern_resource(entry + 1); // Kept, as the script's constant keeps it.
			}
			continue;
		}
		if (entry[0] == 'C') {
			if (p_preload) {
				load_circle(p_compiled, entry + 1);
			}
			continue;
		}
#ifndef DEBUG_ENABLED
		if (entry[0] == 'e' || entry[0] == 'w') {
			continue; // A check only debug builds make.
		}
#endif
		const String text = String::utf8(entry + 1);
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, text.get_slice("\x1f", 0), text.get_slice("\x1f", 1), false, entry[0] == 'W' || entry[0] == 'w');
	}
	if (p_preload) {
		load_folded(p_compiled);
	}
}

void cancel_coroutines(const CompiledClass *p_compiled) {
	cancel_suspended(p_compiled->info);
	for (const CompiledClass *inner : inner_classes_of(p_compiled)) {
		cancel_coroutines(inner);
	}
}

bool initialising_here(const CompiledClass *p_compiled) {
	std::lock_guard<std::mutex> lock(static_init_mutex);
	return p_compiled->static_init_state == 1 && static_init_owner == std::this_thread::get_id();
}

void reload_class(const CompiledClass *p_compiled) {
	const std::thread::id self = std::this_thread::get_id();
	bool outermost;
	int state;
	{
		std::unique_lock<std::mutex> lock(static_init_mutex);
		static_init_done.wait(lock, [&] { return static_init_owner == std::thread::id() || static_init_owner == self; });
		outermost = static_init_owner != self;
		static_init_owner = self;
		state = p_compiled->static_init_state;
		p_compiled->static_init_state = 1;
	}
	print_load_errors(p_compiled);
	cancel_coroutines(p_compiled);
	reset_statics(p_compiled);
	rerun_static_init(p_compiled);
	{
		std::lock_guard<std::mutex> lock(static_init_mutex);
		p_compiled->static_init_state = state;
		if (outermost) {
			static_init_owner = std::thread::id();
		}
	}
	static_init_done.notify_all();
}

// Heap-allocated for the same reason as the registry; see release_scripts().
// Locked while read or written, not while a script loads (a load on another
// thread may need this table too): two threads may load the same script at
// once, and the second to finish keeps the first's entry.
static HashMap<const ClassInfo *, Variant *> *compiled_scripts = nullptr;
static std::mutex compiled_scripts_mutex;

// Inner classes and built-in scripts (paths with "::") have no file of their
// own to load.
static bool has_file(const ClassInfo *p_info) {
	return !String::utf8(p_info->path).contains("::");
}

const Variant *make_script(const ClassInfo *p_info) {
	if (const Variant *made = p_info->interned_script.load(std::memory_order_acquire)) {
		return made;
	}
	Ref<GDNCScript> script;
	script.instantiate();
	if (!script_failed(p_info)) { // Else a script without members, as GDScript leaves it.
		script->set_compiled_class(find_class(String::utf8(p_info->path)));
	}
	if (has_file(p_info)) {
		script->set_path_cache(String::utf8(p_info->path));
	}
	std::lock_guard<std::mutex> lock(compiled_scripts_mutex);
	if (compiled_scripts == nullptr) {
		compiled_scripts = memnew((HashMap<const ClassInfo *, Variant *>));
	}
	if (Variant *const *found = compiled_scripts->getptr(p_info)) {
		return *found; // Another thread's.
	}
	Variant *made = memnew(Variant(script));
	compiled_scripts->insert(p_info, made);
	p_info->interned_script.store(made, std::memory_order_release);
	return made;
}

void cache_script(const ClassInfo *p_info) {
	const Variant *made = p_info->interned_script.load(std::memory_order_acquire);
	const String path = String::utf8(p_info->path);
	if (made == nullptr || !has_file(p_info) || ResourceLoader::get_singleton()->has_cached(path)) {
		return;
	}
	const Ref<GDNCScript> script = *made;
	script->set_path_cache(String()); // Else the engine takes the script as cached.
	script->take_over_path(path);
}

const Variant *intern_compiled_script(const ClassInfo *p_info) {
	if (const Variant *cached = p_info->interned_script.load(std::memory_order_acquire)) {
		return cached;
	}
	const Variant *script = make_script(p_info);
	if (making_defaults > 0 || !has_file(p_info)) {
		return script;
	}
	// Not by the resource loader, as GDScriptCache: its load would be under way
	// while the script's dependencies initialise, and a resource with this
	// script that one of them loads would fail (ERR_BUSY).
	const CompiledClass *compiled = find_class(String::utf8(p_info->path));
	if (compiled != nullptr && first_load(compiled)) {
		const String path = String::utf8(p_info->path);
		if (!fails_to_load_here(compiled, path, PRINT_RELOAD_AND_LOADER)) {
			const ScriptLoad load(compiled);
			print_load_errors(compiled, true);
			if (load_dependencies(compiled)) {
				fail_dependent(compiled, path, true);
			}
			if (!initialised_later(compiled)) {
				ensure_static_init(compiled);
			}
		}
		cache_script(p_info);
	}
	return script;
}

void release_scripts() {
	if (compiled_scripts != nullptr) {
		for (const KeyValue<const ClassInfo *, Variant *> &entry : *compiled_scripts) {
			entry.key->interned_script.store(nullptr, std::memory_order_release);
			memdelete(entry.value);
		}
		memdelete(compiled_scripts);
		compiled_scripts = nullptr;
	}
}

void clear_registry() {
	if (registry != nullptr) {
		for (const KeyValue<String, CompiledClass> &entry : *registry) {
			if (entry.value.info->static_free != nullptr) {
				entry.value.info->static_free(nullptr);
			}
		}
		memdelete(registry);
		registry = nullptr;
	}
}

} // namespace gdnc
