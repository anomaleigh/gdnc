// Part of gdnc_runtime.h: constants, decoded or made once.

#include "gdnc_runtime.h"

#include "gdnc_instance.h"
#include "gdnc_language.h"

#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/core/gdextension_interface_loader.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/templates/vector.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cstring>
#include <mutex>
#include <string>
#include <vector>

using namespace godot;

namespace gdnc {

// Guards the interned constants below (generated code may first use one on
// any thread).
static std::mutex intern_mutex;
// Held while making a small GDScript: GDScript's parser fills its annotation
// table on first use without a lock (GDScriptParser::GDScriptParser()), which
// the interpreter only reaches holding GDScriptCache's.
static std::mutex making_mutex;
static const Variant *quiet_loader = nullptr; // load_quietly()'s script.
static const Variant *waiter = nullptr; // interpreted_waiter()'s.
// The class names of the GDScriptNativeClass objects intern_native_class()
// made, by object ID: debug_type_name() names such a value by its class,
// as _get_var_type() does, which the object itself cannot tell an extension.
static HashMap<uint64_t, String> *native_class_names = nullptr;
// The values intern_native_class() made, by class name.
static HashMap<String, const Variant *> *native_classes = nullptr;

// Makes `p_value` and every container nested in it read-only, as the
// analyzer does for constants (GDScriptAnalyzer::make_array_reduced_value).
static void make_read_only(const Variant &p_value) {
	if (type_of(p_value) == Variant::ARRAY) {
		Array array = p_value;
		for (int i = 0; i < array.size(); i++) {
			make_read_only(array[i]);
		}
		array.make_read_only();
	} else if (type_of(p_value) == Variant::DICTIONARY) {
		Dictionary dictionary = p_value;
		const Array keys = dictionary.keys();
		for (int i = 0; i < keys.size(); i++) {
			make_read_only(keys[i]);
			make_read_only(dictionary[keys[i]]);
		}
		dictionary.make_read_only();
	}
}

// Decoded constants, keyed by the address of their data in the generated code.
static HashMap<const uint8_t *, Variant> *decoded_constants = nullptr;

const Variant &constant(const uint8_t *p_data, int p_size, bool p_read_only) {
	// Accessors of different call sites may decode on different threads.
	std::lock_guard<std::mutex> lock(intern_mutex);
	if (decoded_constants == nullptr) {
		decoded_constants = memnew((HashMap<const uint8_t *, Variant>));
	}
	Variant *value = decoded_constants->getptr(p_data);
	if (value != nullptr) {
		return *value;
	}
	PackedByteArray bytes;
	bytes.resize(p_size);
	memcpy(bytes.ptrw(), p_data, p_size);
	Variant decoded = UtilityFunctions::bytes_to_var(bytes);
	if (p_read_only) {
		make_read_only(decoded);
	}
	return decoded_constants->insert(p_data, decoded)->value;
}

// Interned names, strings and values (intern_value(): resources, singletons,
// built constants). Lists of pointers, so that addresses handed out stay
// valid as more are added.
static Vector<NameConstant *> *interned_names = nullptr;
static Vector<Variant *> *interned_values = nullptr;
static Vector<StringConstant *> *interned_strings = nullptr;
// Accessors of different call sites may intern on different threads.

const NameConstant *intern_name(const char *p_utf8) {
	std::lock_guard<std::mutex> lock(intern_mutex);
	if (interned_names == nullptr) {
		interned_names = memnew(Vector<NameConstant *>);
	}
	NameConstant *name = memnew(NameConstant(StringName(String::utf8(p_utf8))));
	interned_names->push_back(name);
	return name;
}

// How many reads on this thread found a constant's resource being loaded and
// out of reach. A constant made meanwhile holds that null: it is not kept.
static thread_local uint64_t unfinished_reads = 0;

const Variant &FirstUse::make(const Variant *(*p_make)()) {
	const uint64_t before = unfinished_reads;
	const Variant *made = p_make();
	const Variant *first = nullptr;
	if (unfinished_reads != before || held.compare_exchange_strong(first, made, std::memory_order_acq_rel)) {
		return *made;
	}
	return *first;
}

// The innermost file this thread is loading for a constant or a script's load().
[[clang::require_constant_initialization]] static thread_local const ResourceLoad *innermost = nullptr;

ResourceLoad::ResourceLoad(const String &p_path) :
		path(p_path), outer(innermost) {
	for (const ResourceLoad *load = outer; load != nullptr && !again; load = load->outer) {
		again = load->path == path;
	}
	innermost = this;
}

ResourceLoad::~ResourceLoad() {
	innermost = outer;
}

// The interpreted script of the functions `p_functions`, made at its first use
// and kept in `r_script`; null, with an error, without the GDScript module.
static const Variant *interpreted_helper(const Variant *&r_script, const char *p_functions) {
	std::lock_guard<std::mutex> making(making_mutex);
	if (r_script == nullptr) {
		Ref<Script> script = ClassDBSingleton::get_singleton()->instantiate("GDScript");
		ERR_FAIL_COND_V_MSG(script.is_null(), nullptr, "The GDScript module is needed.");
		script->set_source_code(String("extends RefCounted\n") + p_functions);
		ERR_FAIL_COND_V(script->reload() != OK, nullptr);
		r_script = intern_value(script);
	}
	return r_script;
}

// GDScript's load(), which returns null without an error for a resource this
// thread is loading; the ResourceLoader class extensions have prints one.
// On a thread of the engine's pool it finds only those its innermost load
// asks for, and starts others again, inside themselves, without end
// (ResourceLoader::_load_complete_inner()): never asked for here.
Variant load_quietly(const String &p_path) {
	const ResourceLoad load(p_path);
	if (load.again) {
		return Variant();
	}
	const Variant *loader = interpreted_helper(quiet_loader, "static func value(path: String) -> Resource:\n\treturn load(path)\n");
	return loader != nullptr ? Variant(*loader).call("value", p_path) : Variant();
}

const Variant *interpreted_waiter() {
	return interpreted_helper(waiter, "static func wait(completed: Signal):\n\treturn await completed\n");
}

const Variant *intern_resource(const char *p_path, bool p_cyclic) {
	const String path = String::utf8(p_path);
	const uint64_t before = unfinished_reads;
	const CompiledClass *compiled = path.contains("::") ? nullptr : find_class(path);
	if (compiled != nullptr) {
		// Known from the start of its load, before its static initialisers run.
		const Variant *script = intern_compiled_script(compiled->info);
		unfinished_reads = before; // Reads of the code the load ran, not of this constant.
		return script;
	}
	Variant loaded;
	if (p_cyclic) {
		loaded = load_quietly(path);
	} else {
		const ResourceLoad load(path);
		loaded = ResourceLoader::get_singleton()->load(path);
	}
	unfinished_reads = before;
	if (loaded.get_validated_object() == nullptr) {
		// Being loaded by this thread: the object itself, once it has its path.
		loaded = ResourceLoader::get_singleton()->get_cached_ref(path);
	}
	if (loaded.get_validated_object() == nullptr && ResourceLoader::get_singleton()->exists(path)) {
		unfinished_reads++;
		return &nil_variant.get();
	}
	return intern_value(loaded);
}

const Variant *intern_singleton(const char *p_name) {
	return intern_value(singleton(p_name));
}

const Variant *intern_native_class(const char *p_class) {
	// One per class, also for runtime lookups (call_script_static()): two
	// threads would each make a value for the same class.
	std::lock_guard<std::mutex> making(making_mutex);
	{
		std::lock_guard<std::mutex> lock(intern_mutex);
		if (native_classes == nullptr) {
			native_classes = memnew((HashMap<String, const Variant *>));
		}
		if (const Variant *const *found = native_classes->getptr(String::utf8(p_class))) {
			return *found;
		}
	}
	Ref<Script> script = ClassDBSingleton::get_singleton()->instantiate("GDScript");
	ERR_FAIL_COND_V_MSG(script.is_null(), intern_value(Variant()), "The GDScript module is needed to use an engine class as a value.");
	script->set_source_code(vformat("extends RefCounted\nstatic func value():\n\treturn %s\n", String::utf8(p_class)));
	ERR_FAIL_COND_V_MSG(script->reload() != OK, intern_value(Variant()), vformat("Engine class '%s' is not available as a value.", String::utf8(p_class)));
	const Variant value = Variant(script).call("value");
	const Object *object = value.get_validated_object();
	if (object != nullptr) {
		std::lock_guard<std::mutex> lock(intern_mutex);
		if (native_class_names == nullptr) {
			native_class_names = memnew((HashMap<uint64_t, String>));
		}
		native_class_names->insert(object->get_instance_id(), String::utf8(p_class));
	}
	const Variant *interned = intern_value(value);
	std::lock_guard<std::mutex> lock(intern_mutex);
	native_classes->insert(String::utf8(p_class), interned);
	return interned;
}

String native_class_name(const Object *p_object) {
	std::lock_guard<std::mutex> lock(intern_mutex);
	const String *name = native_class_names != nullptr && p_object != nullptr ? native_class_names->getptr(p_object->get_instance_id()) : nullptr;
	return name != nullptr ? *name : String();
}

const Variant *intern_value(const Variant &p_value) {
	Variant *value = memnew(Variant(p_value));
	std::lock_guard<std::mutex> lock(intern_mutex);
	if (interned_values == nullptr) {
		interned_values = memnew(Vector<Variant *>);
	}
	interned_values->push_back(value);
	return value;
}

Variant fold_read_only(const Variant &p_value) {
	if (p_value.get_type() == Variant::ARRAY) {
		Array(p_value).make_read_only();
	} else if (p_value.get_type() == Variant::DICTIONARY) {
		Dictionary(p_value).make_read_only();
	}
	return p_value;
}

Variant fold_merged(const Variant &p_own, std::initializer_list<Variant> p_earlier) {
	for (const Variant &earlier : p_earlier) {
		if (earlier.hash_compare(p_own)) {
			return earlier;
		}
	}
	return p_own;
}

Variant fold_construct(Variant::Type p_type, std::initializer_list<Variant> p_args) {
	std::vector<const Variant *> pointers;
	for (const Variant &arg : p_args) {
		pointers.push_back(&arg);
	}
	Variant result;
	GDExtensionCallError error;
	gdextension_interface::variant_construct(static_cast<GDExtensionVariantType>(p_type), result._native_ptr(), reinterpret_cast<const GDExtensionConstVariantPtr *>(pointers.data()), static_cast<int32_t>(pointers.size()), &error);
	return result;
}

Variant fold_gdscript_utility(const char *p_name, std::initializer_list<Variant> p_args) {
	std::vector<const Variant *> pointers;
	for (const Variant &arg : p_args) {
		pointers.push_back(&arg);
	}
	Variant result;
	GDExtensionCallError error;
	call_gdscript_utility(gdscript_utility_of(p_name), pointers.data(), static_cast<int>(pointers.size()), result, error);
	return result;
}

Variant fold_operator(Variant::Operator p_op, const Variant &p_a, const Variant &p_b) {
	Variant result;
	bool valid = false;
	Variant::evaluate(p_op, p_a, p_b, result, valid);
	return result;
}

Variant fold_get_named(const Variant &p_base, const StringName &p_name) {
	bool valid = false;
	return p_base.get_named(p_name, valid);
}

Variant fold_get_indexed(const Variant &p_base, const Variant &p_index) {
	bool valid = false;
	return p_base.get(p_index, &valid);
}

Variant fold_array(const Variant &p_empty, std::initializer_list<Variant> p_elements) {
	Array array = Array(p_empty).duplicate();
	array.resize(p_elements.size());
	int64_t i = 0;
	for (const Variant &element : p_elements) {
		array[i++] = element;
	}
	return array;
}

Variant fold_dictionary(const Variant &p_empty, std::initializer_list<Variant> p_pairs) {
	Dictionary dictionary = Dictionary(p_empty).duplicate();
	for (const Variant *pair = p_pairs.begin(); pair + 1 < p_pairs.end(); pair += 2) {
		dictionary[pair[0]] = pair[1];
	}
	return dictionary;
}

const StringConstant *intern_string(const char *p_utf8) {
	std::lock_guard<std::mutex> lock(intern_mutex);
	if (interned_strings == nullptr) {
		interned_strings = memnew(Vector<StringConstant *>);
	}
	StringConstant *string = memnew(StringConstant(String::utf8(p_utf8)));
	interned_strings->push_back(string);
	return string;
}

// The UTF-8 text of a protected constant, decoded with the build key.
static std::string unprotect(const unsigned char *p_data, int p_size, uint64_t p_nonce) {
	std::string text(reinterpret_cast<const char *>(p_data), p_size);
	protect_keystream(reinterpret_cast<unsigned char *>(text.data()), p_size, gdnc_build_key, p_nonce);
	return text;
}

const NameConstant *intern_protected_name(const unsigned char *p_data, int p_size, uint64_t p_nonce) {
	return intern_name(unprotect(p_data, p_size, p_nonce).c_str());
}

const StringConstant *intern_protected_string(const unsigned char *p_data, int p_size, uint64_t p_nonce) {
	return intern_string(unprotect(p_data, p_size, p_nonce).c_str());
}

void clear_constants() {
	quiet_loader = nullptr; // One of the values below.
	waiter = nullptr;
	if (native_class_names != nullptr) {
		memdelete(native_class_names);
		native_class_names = nullptr;
	}
	if (native_classes != nullptr) {
		memdelete(native_classes);
		native_classes = nullptr;
	}
	if (interned_values != nullptr) {
		for (Variant *value : *interned_values) {
			memdelete(value);
		}
		memdelete(interned_values);
		interned_values = nullptr;
	}
	if (decoded_constants != nullptr) {
		memdelete(decoded_constants);
		decoded_constants = nullptr;
	}
	if (interned_names != nullptr) {
		for (NameConstant *name : *interned_names) {
			memdelete(name);
		}
		memdelete(interned_names);
		interned_names = nullptr;
	}
	if (interned_strings != nullptr) {
		for (StringConstant *string : *interned_strings) {
			memdelete(string);
		}
		memdelete(interned_strings);
		interned_strings = nullptr;
	}
}

Variant singleton(const char *p_name) {
	// The engine's object, not godot-cpp's wrapper: a wrapper stays bound to
	// it, and the engine frees Time, OS, ClassDB and other core singletons
	// after unloading extensions (unregister_core_types()), calling the
	// wrapper's free callback in unloaded code (a crash at exit on Windows).
	const StringName name = StringName(String::utf8(p_name));
	return object_variant(gdextension_interface::global_get_singleton(name._native_ptr()));
}

const Variant *global_slot(const StringName &p_name) {
	return GDNCLanguage::get_singleton() != nullptr ? GDNCLanguage::get_singleton()->global_slot(p_name) : &nil_variant.get();
}

} // namespace gdnc
