// GDNCLanguage implementation. See gdnc_language.h.

#include "gdnc_language.h"

#include "gdnc_debugger.h"
#include "gdnc_instance.h"

#include <godot_cpp/classes/engine_debugger.hpp>
#include <godot_cpp/classes/os.hpp>

using namespace godot;

GDNCLanguage *GDNCLanguage::singleton = nullptr;
thread_local int GDNCLanguage::debug_parse_line = -1;
thread_local String *GDNCLanguage::debug_parse_file = nullptr;
thread_local const String *GDNCLanguage::debug_error = nullptr;

GDNCLanguage::GDNCLanguage() {
	singleton = this;
}

GDNCLanguage::~GDNCLanguage() {
	if (singleton == this) {
		singleton = nullptr;
	}
	for (const KeyValue<StringName, Variant *> &slot : global_slots) {
		memdelete(slot.value);
	}
}

void GDNCLanguage::_add_global_constant(const StringName &p_name, const Variant &p_value) {
	global_constants[p_name] = p_value;
	set_global(p_name, p_value);
}

void GDNCLanguage::_add_named_global_constant(const StringName &p_name, const Variant &p_value) {
	global_constants[p_name] = p_value;
	set_global(p_name, p_value);
}

void GDNCLanguage::_remove_named_global_constant(const StringName &p_name) {
	global_constants.erase(p_name);
	set_global(p_name, Variant());
}

void GDNCLanguage::set_global(const StringName &p_name, const Variant &p_value) {
	*const_cast<Variant *>(global_slot(p_name)) = p_value;
}

const Variant *GDNCLanguage::global_slot(const StringName &p_name) {
	std::lock_guard<std::mutex> lock(global_slots_mutex);
	Variant **slot = global_slots.getptr(p_name);
	if (slot == nullptr) {
		slot = &global_slots.insert(p_name, memnew(Variant))->value;
	}
	return *slot;
}

String GDNCLanguage::_get_name() const {
	return "GDNC";
}

String GDNCLanguage::_get_type() const {
	return "GDNCScript";
}

// Deliberately not "gd": ScriptServer looks languages up by extension, and
// the built-in GDScript language must keep owning ".gd". Compiled scripts
// keep their original ".gd" paths; GDNCLoader is what serves those paths.
String GDNCLanguage::_get_extension() const {
	return "gdnc";
}

PackedStringArray GDNCLanguage::_get_recognized_extensions() const {
	return PackedStringArray({ "gdnc" });
}

void GDNCLanguage::_finish() {
	gdnc::release_statics();
	gdnc::detach_instances();
}

void GDNCLanguage::_frame() {
	if (gdnc::profiling) {
		gdnc::advance_profile_frame();
	}
}

void GDNCLanguage::debug_break(const String &p_error, bool p_allow_continue) {
	// As GDScriptLanguage::debug_break() (modules/gdscript/gdscript_editor.cpp).
	debug_error = &p_error;
	EngineDebugger::get_singleton()->script_debug(this, p_allow_continue, p_error != "Breakpoint");
	debug_error = nullptr;
	gdnc::debug_stopped(); // The breakpoints and stepping may have changed.
}

void GDNCLanguage::debug_break_parse(const String &p_file, int p_line, const String &p_error) {
	OS *os = OS::get_singleton();
	if (!EngineDebugger::get_singleton()->is_active() || os->get_thread_caller_id() != os->get_main_thread_id()) {
		return;
	}
	String file = p_file;
	debug_parse_line = p_line;
	debug_parse_file = &file;
	debug_error = &p_error;
	EngineDebugger::get_singleton()->script_debug(this, false, true);
	debug_parse_line = -1;
	debug_parse_file = nullptr;
	debug_error = nullptr;
}

// Stack level `p_level` as a DebugFrame: every frame of a debug build is
// one; a release build has none.
// None while stopped by debug_break_parse().
static const gdnc::DebugFrame *debug_frame(int32_t p_level) {
#ifdef DEBUG_ENABLED
	if (GDNCLanguage::debug_parse_line >= 0) {
		return nullptr;
	}
	return static_cast<const gdnc::DebugFrame *>(gdnc::stack_level(p_level));
#else
	(void)p_level;
	return nullptr;
#endif
}

int32_t GDNCLanguage::_debug_get_stack_level_count() const {
	return debug_parse_line >= 0 ? 1 : gdnc::stack_size();
}

int32_t GDNCLanguage::_debug_get_stack_level_line(int32_t p_level) const {
	if (debug_parse_line >= 0) {
		return debug_parse_line;
	}
	const gdnc::StackFrame *frame = gdnc::stack_level(p_level);
	return frame != nullptr ? frame->line : -1;
}

String GDNCLanguage::_debug_get_stack_level_function(int32_t p_level) const {
	if (debug_parse_line >= 0) {
		return String();
	}
	const gdnc::StackFrame *frame = gdnc::stack_level(p_level);
	return frame != nullptr ? String::utf8(frame->function.name) : String();
}

String GDNCLanguage::_debug_get_stack_level_source(int32_t p_level) const {
	if (debug_parse_line >= 0) {
		return *debug_parse_file;
	}
	const gdnc::StackFrame *frame = gdnc::stack_level(p_level);
	return frame != nullptr ? String::utf8(frame->function.source) : String();
}

// The locals GDScript lists at the frame's line, in its order, but for the
// hidden ones its bytecode adds for a `for` loop ("@counter_pos"...). Before
// a local's declaration has run, GDScript may show what an ended block's
// local left in its stack slot; compiled code shows null or an empty value.
Dictionary GDNCLanguage::_debug_get_stack_level_locals(int32_t p_level, int32_t p_max_subitems, int32_t p_max_depth) {
	Dictionary result;
	// Release builds' frames (StackFrame) keep no locals.
	const gdnc::DebugFrame *frame = debug_frame(p_level);
	if (frame == nullptr) {
		return result;
	}
	PackedStringArray names;
	Array values;
	frame->list_locals(names, values);
	result["locals"] = names;
	result["values"] = values;
	return result;
}

// The instance itself as "self" (RemoteDebugger::debug() adds it for
// GDScript from its script instance, which an extension cannot hand over),
// then its script's variables as GDScript lists them (its member_indices):
// the instance's script's, whichever class's function runs, each class's
// own from the first base down, group entries under GDScript's names with
// no value.
Dictionary GDNCLanguage::_debug_get_stack_level_members(int32_t p_level, int32_t p_max_subitems, int32_t p_max_depth) {
	Dictionary result;
	const gdnc::DebugFrame *frame = debug_frame(p_level);
	const gdnc::CompiledClass *compiled = frame != nullptr && frame->owner != nullptr ? gdnc::instance_class(frame->owner) : nullptr;
	if (compiled == nullptr || frame->self == nullptr) {
		return result;
	}
	PackedStringArray names({ "self" });
	Array values({ gdnc::object_variant(frame->owner) });
	for (auto level = compiled->levels.rbegin(); level != compiled->levels.rend(); ++level) {
		for (size_t i = level->properties_begin; i < level->properties_end; i++) {
			const gdnc::PropertyDesc &property = compiled->info->properties[i];
			names.push_back(gdnc::member_name(property, i - level->properties_begin));
			gdnc::LocalVariant value;
			if (property.is_property()) {
				property.get(frame->self, &value.get());
			}
			values.push_back(value.get());
		}
	}
	result["members"] = names;
	result["values"] = values;
	return result;
}

// The autoload singletons, as GDScript lists its global constants.
Dictionary GDNCLanguage::_debug_get_globals(int32_t p_max_subitems, int32_t p_max_depth) {
	PackedStringArray names;
	Array values;
	for (const KeyValue<StringName, Variant> &constant : global_constants) {
		names.push_back(constant.key);
		values.push_back(constant.value);
	}
	Dictionary result;
	result["globals"] = names;
	result["values"] = values;
	return result;
}

// The stack the engine attaches to errors, for the debugger's error list.
TypedArray<Dictionary> GDNCLanguage::_debug_get_current_stack_info() {
	// The keys ScriptLanguageExtension::debug_get_current_stack_info() reads.
	return gdnc::stack_info("file", "func");
}

void GDNCLanguage::_profiling_start() {
	gdnc::reset_profile();
	gdnc::profiling = true;
}

void GDNCLanguage::_profiling_stop() {
	gdnc::profiling = false;
}

// The engine's ScriptLanguage::ProfilingInfo (core/object/script_language.h).
// The extension API describes ScriptLanguageExtensionProfilingInfo without
// its last field, internal_time (extension_api.json), but the
// engine passes an array of the full struct; indexing it with godot-cpp's
// shorter struct writes across entries and corrupts the engine's memory.
// shortcut: remove once the API describes the struct as the engine has it
// (worth reporting upstream).
struct EngineProfilingInfo {
	StringName signature;
	uint64_t call_count;
	uint64_t total_time;
	uint64_t self_time;
	uint64_t internal_time;
};

// Fills p_array with each function's counters, for functions called at
// least once, as GDScript's profiler reports them.
static int32_t fill_profile(ScriptLanguageExtensionProfilingInfo *p_array, int32_t p_max, bool p_last_frame) {
	EngineProfilingInfo *entries = reinterpret_cast<EngineProfilingInfo *>(p_array);
	int32_t count = 0;
	for (gdnc::DebugFunction *function = gdnc::first_debug_function(); function != nullptr && count < p_max; function = function->next_registered) {
		const uint64_t calls = p_last_frame ? function->last_frame_call_count : function->call_count.load();
		if (calls == 0) {
			continue;
		}
		EngineProfilingInfo &entry = entries[count++];
		entry.signature = StringName(function->signature());
		entry.call_count = calls;
		entry.total_time = p_last_frame ? function->last_frame_total_time : function->total_time.load();
		entry.self_time = p_last_frame ? function->last_frame_self_time : function->self_time.load();
		entry.internal_time = 0; // Time in native calls, which GDNC does not separate.
	}
	return count;
}

int32_t GDNCLanguage::_profiling_get_accumulated_data(ScriptLanguageExtensionProfilingInfo *p_info_array, int32_t p_info_max) {
	return fill_profile(p_info_array, p_info_max, false);
}

int32_t GDNCLanguage::_profiling_get_frame_data(ScriptLanguageExtensionProfilingInfo *p_info_array, int32_t p_info_max) {
	return fill_profile(p_info_array, p_info_max, true);
}
