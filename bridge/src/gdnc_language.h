// GDNCLanguage: the script language that compiled scripts belong to.
//
// Godot requires every Script to report a ScriptLanguage. GDNC compiles
// scripts ahead of time and only runs inside exported games, so the editing
// half of the interface (completion, validation, templates) has nothing to
// do; those methods are empty stubs, because the engine reports an error if
// a required virtual method is missing. The debugging and profiling half
// answers Godot's debugger in debug builds, from the frames compiled code
// keeps (gdnc_debugger.h).

#pragma once

#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/classes/script_language_extension.hpp>
#include <godot_cpp/templates/hash_map.hpp>

#include <mutex>

class GDNCLanguage : public godot::ScriptLanguageExtension {
	GDCLASS(GDNCLanguage, godot::ScriptLanguageExtension)

	static GDNCLanguage *singleton;

	// The global constants the engine hands every script language: the
	// autoload singletons by name (main.cpp adds each one as nil first, then
	// as its node).
	godot::HashMap<godot::StringName, godot::Variant> global_constants;
	// Each one's value again, at an address that never moves, which compiled
	// code keeps per read site (gdnc::global_slot()); also made for a name
	// read before it is added, and nil once it is removed. The mutex guards
	// the map: a site may first run on another thread.
	godot::HashMap<godot::StringName, godot::Variant *> global_slots;
	std::mutex global_slots_mutex;
	void set_global(const godot::StringName &p_name, const godot::Variant &p_value);

protected:
	static void _bind_methods() {}

public:
	static GDNCLanguage *get_singleton() { return singleton; }

	GDNCLanguage();
	~GDNCLanguage();

	// Identity.
	godot::String _get_name() const override;
	godot::String _get_type() const override;
	godot::String _get_extension() const override;
	godot::PackedStringArray _get_recognized_extensions() const override;

	// Global constants (autoloads).
	void _add_global_constant(const godot::StringName &p_name, const godot::Variant &p_value) override;
	void _add_named_global_constant(const godot::StringName &p_name, const godot::Variant &p_value) override;
	void _remove_named_global_constant(const godot::StringName &p_name) override;
	// Where global constant `p_name` is held (global_slots).
	const godot::Variant *global_slot(const godot::StringName &p_name);

	// Lifecycle.
	void _init() override {}
	// As GDScriptLanguage::finish(): static variables release their values
	// (gdnc::release_statics()), then instances still alive (leaked by the
	// game) are detached, releasing their scripts (gdnc::detach_instances()).
	void _finish() override;
	void _frame() override;
	void _thread_enter() override {}
	void _thread_exit() override {}

	// The debugger (gdnc_debugger.h). Level 0 is the innermost frame.
	// Stops the calling thread in the attached debugger, which then asks the
	// methods below about the stack; p_error is what it shows ("Breakpoint"
	// for a breakpoint or a step).
	void debug_break(const godot::String &p_error, bool p_allow_continue = true);
	// As GDScriptLanguage::debug_break_parse(): on the main thread, a stop
	// that cannot continue, whose stack is the one level `p_file`:`p_line`.
	void debug_break_parse(const godot::String &p_file, int p_line, const godot::String &p_error);
	// While stopped by debug_break_parse(): the one stack level it shows
	// (a line of -1 otherwise), per thread, as GDScriptLanguage keeps it.
	[[clang::require_constant_initialization]] static thread_local int debug_parse_line;
	[[clang::require_constant_initialization]] static thread_local godot::String *debug_parse_file;
	// What the debugger shows while this thread is stopped (debug_break()),
	// per thread as GDScriptLanguage keeps it: threads may stop at once.
	// The caller's text, which lives while the stop lasts; null otherwise.
	[[clang::require_constant_initialization]] static thread_local const godot::String *debug_error;
	godot::String _debug_get_error() const override { return debug_error != nullptr ? *debug_error : godot::String(); }
	int32_t _debug_get_stack_level_count() const override;
	int32_t _debug_get_stack_level_line(int32_t p_level) const override;
	godot::String _debug_get_stack_level_function(int32_t p_level) const override;
	godot::String _debug_get_stack_level_source(int32_t p_level) const override;
	godot::Dictionary _debug_get_stack_level_locals(int32_t p_level, int32_t p_max_subitems, int32_t p_max_depth) override;
	godot::Dictionary _debug_get_stack_level_members(int32_t p_level, int32_t p_max_subitems, int32_t p_max_depth) override;
	godot::Dictionary _debug_get_globals(int32_t p_max_subitems, int32_t p_max_depth) override;
	godot::TypedArray<godot::Dictionary> _debug_get_current_stack_info() override;

	// The script profiler.
	void _profiling_start() override;
	void _profiling_stop() override;
	int32_t _profiling_get_accumulated_data(godot::ScriptLanguageExtensionProfilingInfo *p_info_array, int32_t p_info_max) override;
	int32_t _profiling_get_frame_data(godot::ScriptLanguageExtensionProfilingInfo *p_info_array, int32_t p_info_max) override;

	// Required by the engine but unused by compiled scripts (see file comment).
	godot::PackedStringArray _get_reserved_words() const override { return {}; }
	godot::PackedStringArray _get_comment_delimiters() const override { return {}; }
	godot::PackedStringArray _get_string_delimiters() const override { return {}; }
	godot::TypedArray<godot::Dictionary> _get_built_in_templates(const godot::StringName &p_object) const override { return {}; }
	godot::Dictionary _validate(const godot::String &p_script, const godot::String &p_path, bool p_validate_functions, bool p_validate_errors, bool p_validate_warnings, bool p_validate_safe_lines) const override { return {}; }
	int32_t _find_function(const godot::String &p_function, const godot::String &p_code) const override { return -1; }
	godot::Dictionary _complete_code(const godot::String &p_code, const godot::String &p_path, godot::Object *p_owner) const override { return {}; }
	godot::Dictionary _lookup_code(const godot::String &p_code, const godot::String &p_symbol, const godot::String &p_path, godot::Object *p_owner) const override { return {}; }
	godot::String _auto_indent_code(const godot::String &p_code, int32_t p_from_line, int32_t p_to_line) const override { return p_code; }
	void *_debug_get_stack_level_instance(int32_t p_level) override { return nullptr; }
	void _reload_scripts(const godot::Array &p_scripts, bool p_soft_reload) override {}
	void _reload_tool_script(const godot::Ref<godot::Script> &p_script, bool p_soft_reload) override {}
	godot::TypedArray<godot::Dictionary> _get_public_functions() const override { return {}; }
	godot::Dictionary _get_public_constants() const override { return {}; }
	godot::TypedArray<godot::Dictionary> _get_public_annotations() const override { return {}; }
	godot::Dictionary _get_global_class_name(const godot::String &p_path) const override { return {}; }
};
