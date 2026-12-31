// GDNCScript: the Script resource for one compiled GDScript file.
//
// GDNCLoader returns a GDNCScript wherever the game loads a `.gd` path, so
// scenes, preload() and set_script() all work unchanged. A GDNCScript has no
// source code; it wraps the CompiledClass registered for that path and
// creates script instances (see gdnc_instance.h) that run the compiled code.

#pragma once

#include "class_info.h"

#include <godot_cpp/classes/script_extension.hpp>
#include <godot_cpp/classes/script_language.hpp>

class GDNCScript : public godot::ScriptExtension {
	GDCLASS(GDNCScript, godot::ScriptExtension)

	const gdnc::CompiledClass *compiled = nullptr;

	// In the editor, during a GDNC export: the stand-in for a built-in
	// GDScript (make_stand_in()).
	godot::String stand_in_path;
	godot::Ref<godot::Script> original;

	// Source text the game set (Script.source_code, "script/source"), which
	// GDScript keeps and returns; its code does not change (in an export it
	// reloads from its tokens, ignoring the text).
	godot::String set_source;
	bool source_was_set = false;

protected:
	static void _bind_methods();

	// The script's own names, as GDScript::_get()/_set() answer them for a
	// script value (`var s = Helper; s.count`): "script/source", then
	// constants, static variables and static functions (as Callables).
	bool _get(const godot::StringName &p_name, godot::Variant &r_ret) const;
	bool _set(const godot::StringName &p_name, const godot::Variant &p_value);
	// The script's own properties: its static variables, bases' first, as
	// GDScript::_get_property_list().
	void _get_property_list(godot::List<godot::PropertyInfo> *p_list) const;
	// As a GDScript prints (Resource::_to_string()).
	godot::String _to_string() const;

public:
	// As godot-cpp's Wrapped constructor, but for its signals' lock
	// (gdnc::construct_with_signal_lock()): a lambda without `self` or a static
	// function connected to a signal connects to its script, on any thread.
	GDNCScript();

	// Also gives this script object a script instance of its own, which
	// answers calls on it by name (Object::callp() asks only that) with its
	// static functions, as GDScript::callp() does: `s.twice(1)` on a script
	// value, and interpreted code (mods) calling `Helper.twice(1)`.
	void set_compiled_class(const gdnc::CompiledClass *p_compiled);
	// The script those instances give the engine; made before the first
	// compiled script, freed after the last.
	static void make_no_script();
	static void free_no_script();

	// Makes this script, in the editor while an export customizes a scene or
	// resource (gdnc_export_plugin.h), the stand-in for the built-in GDScript
	// `p_original` ("res://a.tscn::GDScript_x1", `p_path`). Saved, it is a
	// GDNCScript naming the compiled class ("script/compiled", which _set()
	// reads in the game). Until then it answers for the GDScript: its
	// variables, their defaults, and a placeholder instance holding the
	// values an object sets, as the GDScript's own does in the editor, so
	// the scene saves the same values.
	void make_stand_in(const godot::String &p_path, const godot::Ref<godot::Script> &p_original);
	const gdnc::CompiledClass *get_compiled_class() const { return compiled; }
	// The compiled class of `p_object` if it is a compiled script, else
	// null: its script instance (set_compiled_class()) read as
	// gdnc::compiled_head() reads an instance's, recognised by its info
	// table, with no engine call; the wrapper until that lookup is known.
	static const gdnc::CompiledClass *compiled_class_of(GDExtensionObjectPtr p_object);

	// `new()` on a script value, as GDScript.new(): an instance of the
	// script's base class with this script attached.
	godot::Variant _new(const godot::Variant **p_args, GDExtensionInt p_argc, GDExtensionCallError &r_error);

	// Instancing.
	bool _can_instantiate() const override;
	godot::StringName _get_instance_base_type() const override;
	// ScriptExtension::_instance_create, bound raw in _bind_methods().
	void *instance_create(GDExtensionObjectPtr p_for_object) const;
	void *_placeholder_instance_create(godot::Object *p_for_object) const override;
	bool _instance_has(godot::Object *p_object) const override;
	godot::ScriptLanguage *_get_language() const override;
	// What GDScript answers in an exported game; the engine reports an
	// error for any of these an extension's script leaves out.
	godot::Error _reload(bool p_keep_state) override;
	bool _editor_can_reload_from_file() override { return false; }
	int32_t _get_member_line(const godot::StringName &p_member) const override { return -1; }
	bool _is_placeholder_fallback_enabled() const override { return false; }

	// Members.
	const gdnc::MethodDesc *own_method(const godot::StringName &p_method) const;
	bool _has_method(const godot::StringName &p_method) const override;
	bool _has_static_method(const godot::StringName &p_method) const override;
	godot::Variant _get_script_method_argument_count(const godot::StringName &p_method) const override;
	godot::Dictionary _get_method_info(const godot::StringName &p_method) const override;
	godot::TypedArray<godot::Dictionary> _get_script_method_list() const override;
	godot::TypedArray<godot::Dictionary> _get_script_property_list() const override;
	bool _has_property_default_value(const godot::StringName &p_property) const override;
	godot::Variant _get_property_default_value(const godot::StringName &p_property) const override;
	godot::TypedArray<godot::StringName> _get_members() const override;

	// Properties of the script itself.
	bool _is_valid() const override;
	bool _is_tool() const override { return compiled != nullptr && compiled->info->is_tool; }
	bool _is_abstract() const override { return compiled != nullptr && compiled->info->is_abstract; }
	// The script's text, as GDScript keeps it (Script.source_code): read
	// from its .gd file where the project has it (Run Compiled); an export
	// ships none, so there it has none, as for an inner or built-in class.
	// Tools that read their scripts' source (gdUnit4 finds tests that way)
	// then work as interpreted. Text the game sets replaces it (set_source).
	bool _has_source_code() const override { return !_get_source_code().is_empty(); }
	godot::String _get_source_code() const override;
	void _set_source_code(const godot::String &p_code) override {
		set_source = p_code;
		source_was_set = true;
	}
	godot::StringName _get_global_name() const override;
	godot::Ref<godot::Script> _get_base_script() const override;
	// Script::inherits_script() is bound by hand (inherits_script_virtual() in
	// gdnc_script.cpp): typed Arrays of script objects ask it at every write.
	bool inherits_compiled(const gdnc::CompiledClass *p_class) const;
	bool _has_script_signal(const godot::StringName &p_signal) const override;
	godot::TypedArray<godot::Dictionary> _get_script_signal_list() const override;
	godot::Dictionary _get_constants() const override;
	// Must be a Dictionary: the engine reports an error for a null RPC config.
	godot::Variant _get_rpc_config() const override;

	// Asked by the editor when it reads a property's default value
	// (PropertyUtils::get_property_default_value()), as when an export saves
	// a scene holding a stand-in built-in script. A compiled script's
	// exports never change, so there is nothing to refresh.
	void _update_exports() override {}

	// Editor documentation: never needed at runtime.
	godot::StringName _get_doc_class_name() const override { return {}; }
	godot::TypedArray<godot::Dictionary> _get_documentation() const override { return {}; }
};
