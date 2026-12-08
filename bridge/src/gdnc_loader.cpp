// GDNCLoader implementation. See gdnc_loader.h.

#include "gdnc_loader.h"

#include "class_info.h"
#include "gdnc_script.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>

using namespace godot;

namespace gdnc {

// This run's copy of the pack, deleted at exit. (No String global: one would
// be constructed when the library loads, before the engine's interface.)
static bool overlay_loaded = false;

static String overlay_copy() {
	return OS::get_singleton()->get_temp_dir().path_join(vformat("gdnc-builtin-scripts-%d.pck", OS::get_singleton()->get_process_id()));
}

void overlay_builtin_scripts() {
	if (!has_builtin_scripts()) {
		return;
	}
	// A copy: the engine opens a pack again by its path at every load, and a
	// build while the game runs replaces the pack.
	const String pack = ProjectSettings::get_singleton()->globalize_path("res://.godot/gdnc/builtin_scripts.pck");
	const String copy = overlay_copy();
	ERR_FAIL_COND_MSG(DirAccess::copy_absolute(pack, copy) != OK, "GDNC: " + pack + " is missing (build the project again); built-in scripts will run interpreted");
	overlay_loaded = true;
	ERR_FAIL_COND_MSG(!ProjectSettings::get_singleton()->load_resource_pack(copy, true), "GDNC: cannot load " + copy + "; built-in scripts will run interpreted");
}

void remove_builtin_overlay() {
	if (overlay_loaded) {
		DirAccess::remove_absolute(overlay_copy());
		overlay_loaded = false;
	}
}

} // namespace gdnc

// The path a script is known by in the project. When a `.gd` source is
// exported, Godot remaps it to a tokenised `.gdc` file and passes the remapped
// path as `p_path`; `p_original_path` is still the `.gd` path.
static String script_path(const String &p_path, const String &p_original_path) {
	return p_original_path.is_empty() ? p_path : p_original_path;
}

PackedStringArray GDNCLoader::_get_recognized_extensions() const {
	return PackedStringArray({ "gd", "gdc" });
}

// Claims every GDScript path of the project, compiled or not, including
// exported `.gdc` files. Any of them reaching the interpreter would mix
// interpreted and compiled code, which GDNC never allows (requirements.md
// §2). Scripts from outside the project (mods in user://, §7.1) are left to
// the stock GDScript loader: they talk to compiled code only by name. So
// is a path with neither a compiled script nor a file, such as a script the
// export preset leaves out: GDScript's loader fails on it as it fails in an
// interpreted game, with the same errors.
bool GDNCLoader::_recognize_path(const String &p_path, const StringName &p_type) const {
	// In any case, as GDScript's loader (ResourceFormatLoaderGDScript) reads it.
	const String extension = p_path.get_extension().to_lower();
	return (extension == "gd" || extension == "gdc") && p_path.begins_with("res://") && (gdnc::find_class(p_path) != nullptr || FileAccess::file_exists(p_path));
}

bool GDNCLoader::_handles_type(const StringName &p_type) const {
	return p_type == StringName("Script") || p_type == StringName("GDNCScript");
}

String GDNCLoader::_get_resource_type(const String &p_path) const {
	return _recognize_path(p_path, StringName()) ? "GDNCScript" : "";
}

bool GDNCLoader::_exists(const String &p_path) const {
	return gdnc::find_class(p_path) != nullptr;
}

Variant GDNCLoader::_load(const String &p_path, const String &p_original_path, bool p_use_sub_threads, int32_t p_cache_mode) const {
	const String path = script_path(p_path, p_original_path);
	const gdnc::CompiledClass *compiled = gdnc::find_class(path);

	Ref<GDNCScript> script;
	script.instantiate();
	// A script naming a class this engine lacks fails to load, as GDScript
	// fails it: an invalid script, which the loader still returns.
	if (compiled != nullptr && gdnc::fails_to_load_here(compiled, path)) {
		return script;
	}
	script->set_compiled_class(compiled);

	if (compiled != nullptr) {
		gdnc::print_load_errors(compiled);
		gdnc::intern_loaded_script(compiled->info, script);
		gdnc::ensure_static_init(compiled);
	} else {
		// Normally the compiler rejects an incomplete export; this is the
		// runtime backstop. Returning an error code is not enough:
		// ResourceLoader::_load() in core/io/resource_loader.cpp would then
		// try the next loader, and GDScript's would run any source that
		// slipped into the export. An invalid script stops the search, and
		// objects using it get no script instance.
		ERR_PRINT("GDNC: no compiled script for " + path);
	}

	// The engine's resource cache keeps one script per path, so preload() and
	// set_script() share this resource.
	return script;
}
