// Script instances for compiled scripts.
//
// When a GDNCScript is attached to an object, the engine asks it for a script
// instance: the per-object state that receives property access and method
// calls before the engine class does. GDExtension expresses a script
// instance as a table of C callbacks (GDExtensionScriptInstanceInfo3) plus
// an opaque data pointer. This file provides that table; each callback
// forwards to the compiled code through the CompiledClass descriptors.

#pragma once

#include <gdextension_interface.h>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace godot {
class Object;
}
class GDNCScript;

namespace gdnc {

struct CompiledClass;

// Creates the engine-side script instance for `p_owner`, running `p_script`'s
// compiled code. Returns the pointer that ScriptExtension::_instance_create
// must return.
// Its _init() gets the arguments of the instantiate_script() call in
// progress on this thread, if any, and none otherwise (set_script(), scenes).
// Returns nullptr if _init() fails.
void *create_script_instance(GDNCScript *p_script, GDExtensionObjectPtr p_owner);

// The member storage of `p_owner`'s compiled script instance (what compiled
// functions get as `self`), or nullptr if it has none.
void *instance_storage(godot::Object *p_owner);
// The same, for the engine object `p_object` (no godot-cpp wrapper needed).
void *instance_storage(GDExtensionObjectPtr p_object);
// The compiled class of `p_object`'s script instance, or nullptr.
const CompiledClass *instance_class(GDExtensionObjectPtr p_object);
// Both at once, the instance read once: the storage, its class in `r_class`
// (nullptr for both if `p_object` has no compiled script instance).
void *instance_storage(GDExtensionObjectPtr p_object, const CompiledClass *&r_class);

// Whether any object has `p_script` itself (not a script extending it) as
// its script instance's script, as GDScript::instances counts them.
bool has_instances(const GDNCScript *p_script);

// Detaches every compiled script instance still alive, as
// GDScriptLanguage::finish() does at shutdown: their owners (objects the
// game leaked) get no script (Object::set_script(null)), so the scripts,
// and the resources they hold as constants, are released, as interpreted
// scripts are.
void detach_instances();

// `Script.new(args)` for a compiled script, as GDScript::_new(): an
// instance of the script's engine base class with the script attached and
// _init(args) run. On failure returns false with the call error (an
// unexpected argument count or type for _init) or the message in
// `r_message`; a non-RefCounted object is freed again.
bool instantiate_script(GDNCScript *p_script, const godot::Variant *const *p_args, GDExtensionInt p_argc, godot::Variant &r_ret, GDExtensionCallError &r_error, godot::String &r_message);

// `new()` called by name on a compiled script (`script.new()`, a Callable),
// as GDScript::callp() answers it: instantiate_script(), and where that
// finds no method for a script that is not abstract, the native class's
// new() (an engine object without the script, or null if its class cannot
// be instantiated).
bool call_new(GDNCScript *p_script, const godot::Variant *const *p_args, GDExtensionInt p_argc, godot::Variant &r_ret, GDExtensionCallError &r_error, godot::String &r_message);

} // namespace gdnc
