// Part of gdnc_runtime.h: resources, engine classes, singletons, names and other constants, each
// made once and kept until clear_constants().

#pragma once

#include "gdnc_runtime_calls.h"

#include <atomic>

namespace gdnc {

// A constant generated code makes when it is first read (a function-local
// static of its accessor). Not a static the C++ compiler initialises: making
// one may run the project's code (a setter as a resource loads, a script's
// static initialisers), and that code may read the same constant, on this
// thread or on one this thread waits for. C++ aborts on the first and hangs
// on the second. Here each of those reads makes the constant too, and all
// keep the first one made.
class FirstUse {
	std::atomic<const godot::Variant *> held{ nullptr };

	[[gnu::cold]] const godot::Variant &make(const godot::Variant *(*p_make)());

public:
	const godot::Variant &get(const godot::Variant *(*p_make)()) {
		const godot::Variant *value = held.load(std::memory_order_acquire);
		return value != nullptr ? *value : make(p_make);
	}
};

// A load of a file by compiled code, as long as this lives; `again` if this
// thread is in one of the same file already (load_quietly()).
class ResourceLoad {
public:
	bool again = false;
	explicit ResourceLoad(const godot::String &p_path); // Kept by address: it outlives this.
	explicit ResourceLoad(godot::String &&) = delete;
	~ResourceLoad();
	ResourceLoad(const ResourceLoad &) = delete;
	ResourceLoad &operator=(const ResourceLoad &) = delete;

private:
	const godot::String &path;
	const ResourceLoad *const outer; // The load on this thread that this one is inside.
};

// GDScript's load(): null, with no error, for a resource this thread is loading.
godot::Variant load_quietly(const godot::String &p_path);
// An interpreted script whose wait(completed: Signal) awaits it
// (hand_out_state()); null without the GDScript module.
const godot::Variant *interpreted_waiter();
// A resource constant (a preload, another script of the project), loaded
// on first use and held until clear_constants(), as the interpreter holds
// its constants. Code the load itself runs gets the very object being
// loaded, as GDScriptAnalyzer::reduce_preload() gives it, or null where the
// engine does not let an extension reach it yet (docs/debugging.md): that
// null is never kept (FirstUse). `p_cyclic`: loading it may load the script
// that holds it, so finding it being loaded is no error to report.
const godot::Variant *intern_resource(const char *p_path, bool p_cyclic = false);
// The engine singleton `p_name` (`Time`, `Input`...), looked up once and kept until clear_constants().
const godot::Variant *intern_singleton(const char *p_name);

// An engine class as a value (`var c = JSON`): the interpreter's own
// GDScriptNativeClass object for `p_class`, so calls, `new`, static methods
// as Callables and errors on it are exactly the interpreter's. Extensions
// cannot create one, so a small GDScript made at run time (a static
// function returning `JSON`) asks GDScript for it, once per class.
const godot::Variant *intern_native_class(const char *p_class);
// The engine class a GDScriptNativeClass object intern_native_class() made
// stands for, or an empty string for any other object.
godot::String native_class_name(const godot::Object *p_object);

// Object::is_class() and Object::get_script() on the engine object, through
// their method binds: no godot-cpp wrapper, which would add an instance
// binding that slows the object's reference counting from then on.
bool object_is_class(GDExtensionObjectPtr p_object, const godot::StringName &p_class);
// object_is_class(), a compiled script counting as a GDScript, as it does for
// `is`, `as` and typed values.
bool is_engine_class(GDExtensionObjectPtr p_object, const godot::StringName &p_class);
// Writes the script into `r_script`, which must be nil.
void object_script(GDExtensionObjectPtr p_object, godot::Variant &r_script);

// Any value, kept until clear_constants(): constant Arrays and Dictionaries
// the emitter builds element by element (they hold resources or other
// values var_to_bytes() cannot carry), built once on first use.
const godot::Variant *intern_value(const godot::Variant &p_value);

// A constant whose folded value depends on the machine (the compiler's
// gdnc_fold.h), computed on the device with the engine calls the analyser
// made on the build machine: Variant::construct(), Variant::evaluate(),
// GDScript's utility functions, get_named(), get(), and an Array or
// Dictionary filled element by element (make_expression_reduced_value()).
// fold_read_only() makes an Array or Dictionary read-only, as the analyser
// makes a constant's.
godot::Variant fold_construct(godot::Variant::Type p_type, std::initializer_list<godot::Variant> p_args);
// GDScript's own utility function `p_name` (call_gdscript_utility()).
godot::Variant fold_gdscript_utility(const char *p_name, std::initializer_list<godot::Variant> p_args);
godot::Variant fold_operator(godot::Variant::Operator p_op, const godot::Variant &p_a, const godot::Variant &p_b);
godot::Variant fold_get_named(const godot::Variant &p_base, const godot::StringName &p_name);
godot::Variant fold_get_indexed(const godot::Variant &p_base, const godot::Variant &p_index);
godot::Variant fold_array(const godot::Variant &p_empty, std::initializer_list<godot::Variant> p_elements);
godot::Variant fold_dictionary(const godot::Variant &p_empty, std::initializer_list<godot::Variant> p_pairs);
godot::Variant fold_read_only(const godot::Variant &p_value);
// A constant the bytecode generator would put in one slot with earlier ones:
// the first of `p_earlier` equal to `p_own` as the generator compares
// constants (Variant::hash_compare()), else `p_own`.
godot::Variant fold_merged(const godot::Variant &p_own, std::initializer_list<godot::Variant> p_earlier);

// A constant of a builtin type (Vector2, Array, Dictionary, ...), embedded by
// the emitter as var_to_bytes() data. Decoded on first use and kept until
// clear_constants(); `p_read_only` restores Array/Dictionary read-only
// status, which the encoding does not carry, on nested containers too (the
// analyzer makes a constant read-only all the way down). Returns the same Variant for
// the same `p_data` every time.
const godot::Variant &constant(const uint8_t *p_data, int p_size, bool p_read_only);

// A String or StringName constant of compiled code (intern_string(),
// intern_name()), with a Variant holding it for as_variant(), so that a use
// as a value (an argument, a Dictionary key, a `%` format) reads it in
// place, as the interpreter reads its constants, without building and
// destroying a Variant each time.
template <typename T>
struct Constant : T {
	godot::Variant variant;
	explicit Constant(const T &p_value) :
			T(p_value), variant(p_value) {}
};
using StringConstant = Constant<godot::String>;
using NameConstant = Constant<godot::StringName>;

// A StringName or String built once from UTF-8 text and kept until
// clear_constants(). Generated code holds the pointer in a function-local
// static, so names and string constants are not rebuilt on every use.
const NameConstant *intern_name(const char *p_utf8);
const StringConstant *intern_string(const char *p_utf8);

// The same for a protected constant (export option "Protect string
// constants", requirements.md §7): generated code holds its UTF-8 bytes
// XOR-ed with protect_keystream(), and these decode them once. A light
// obfuscation against `strings`, not encryption: the key ships in the game.
const NameConstant *intern_protected_name(const unsigned char *p_data, int p_size, uint64_t p_nonce);
const StringConstant *intern_protected_string(const unsigned char *p_data, int p_size, uint64_t p_nonce);

// XORs `p_size` bytes of `p_data` with a keystream from the 32-byte build
// key and `p_nonce` (unique per constant): splitmix64 seeded with an FNV-1a
// fold of both. The compiler encodes with the same code (protect_bytes() in
// compiler/modules/gdnc/gdnc_emitter.cpp); keep the two identical.
inline void protect_keystream(unsigned char *p_data, int p_size, const unsigned char *p_key, uint64_t p_nonce) {
	uint64_t state = p_nonce * 0x9E3779B97F4A7C15ULL;
	for (int i = 0; i < 32; i++) {
		state = (state ^ p_key[i]) * 0x100000001B3ULL;
	}
	uint64_t word = 0;
	for (int i = 0; i < p_size; i++) {
		if (i % 8 == 0) {
			uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
			z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
			z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
			word = z ^ (z >> 31);
		}
		p_data[i] ^= static_cast<unsigned char>(word >> (8 * (i % 8)));
	}
}

// Frees the decoded constants and interned names. Call during
// deinitialisation; generated code must not run afterwards.
void clear_constants();

// Where a global constant of the project is held: an autoload singleton
// (`GameState` for an autoload named so), as GDScript's global array holds
// it (OPCODE_STORE_GLOBAL). The address never changes, so each read site
// looks it up once and then reads it in place, as the interpreter reads
// its array slot. Nil before the engine has created it, and once removed.
const godot::Variant *global_slot(const godot::StringName &p_name);

// An engine singleton by name (e.g. "OS"), for GDScript's singleton constants.
godot::Variant singleton(const char *p_name);

} // namespace gdnc
