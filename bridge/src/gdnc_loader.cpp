// GDNCLoader implementation. See gdnc_loader.h.

#include "gdnc_loader.h"

#include "class_info.h"
#include "gdnc_script.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/resource_loader.hpp>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef NOGDI
#define NOGDI
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#endif

using namespace godot;

namespace gdnc {

// Whether the process `p_pid` is running. OS.is_process_running() knows
// only the engine's own child processes.
static bool process_running(int64_t p_pid) {
#ifdef _WIN32
	HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(p_pid));
	if (process == nullptr) {
		return GetLastError() == ERROR_ACCESS_DENIED; // Another user's.
	}
	DWORD code = 0;
	const bool running = GetExitCodeProcess(process, &code) && code == STILL_ACTIVE;
	CloseHandle(process);
	return running;
#else
	return kill(pid_t(p_pid), 0) == 0 || errno == EPERM;
#endif
}

// This run's copy of the pack, deleted at exit. (No String global: one would
// be constructed when the library loads, before the engine's interface.)
static bool overlay_loaded = false;

static String overlay_copy() {
	return OS::get_singleton()->get_temp_dir().path_join(vformat("gdnc-builtin-scripts-%d.pck", OS::get_singleton()->get_process_id()));
}

void overlay_builtin_scripts() {
	// The copies of runs that ended without deleting theirs (a crash, a
	// stop from the editor): their process is gone.
	const String temp = OS::get_singleton()->get_temp_dir();
	for (const String &file : DirAccess::get_files_at(temp)) {
		if (file.begins_with("gdnc-builtin-scripts-") && file.ends_with(".pck")) {
			const String pid = file.trim_prefix("gdnc-builtin-scripts-").trim_suffix(".pck");
			if (pid.is_valid_int() && pid.to_int() > 0 && !process_running(pid.to_int())) {
				DirAccess::remove_absolute(temp.path_join(file));
			}
		}
	}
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

// The class of a script file: `x.gdc`, as an export names `x.gd`'s file, has
// x.gd's.
static const gdnc::CompiledClass *class_of_file(const String &p_path) {
	if (p_path.get_extension().to_lower() == "gdc") {
		return FileAccess::file_exists(p_path) ? gdnc::find_class(p_path.get_basename() + String(".gd")) : nullptr;
	}
	return gdnc::find_class(p_path);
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
	gdnc::loads_file(p_path);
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
	return class_of_file(p_path) != nullptr;
}

Variant GDNCLoader::_load(const String &p_path, const String &p_original_path, bool p_use_sub_threads, int32_t p_cache_mode) const {
	const String path = script_path(p_path, p_original_path);
	const gdnc::CompiledClass *compiled = class_of_file(path);
	if (compiled != nullptr && path.get_extension().to_lower() == "gdc") {
		// Loaded as `x.gdc`, a name found by listing the folder: a script
		// object of its own, as GDScript makes, with the code and static
		// variables of x.gd's, which loads first.
		Ref<GDNCScript> script;
		script.instantiate();
		const Ref<GDNCScript> loaded = *gdnc::intern_compiled_script(compiled->info);
		if (loaded.is_valid()) {
			script->set_compiled_class(loaded->get_compiled_class()); // None if x.gd fails to load.
		}
		return script;
	}

	// ResourceFormatLoaderGDScript::load(): the script compiles on its first
	// load (gdnc::first_load()) and on one that ignores the cache, which
	// reloads the one script there is in place; any other load gives it as
	// it is.
	const bool first = compiled != nullptr && gdnc::first_load(compiled);
	const bool ignoring = p_cache_mode == ResourceLoader::CACHE_MODE_IGNORE || p_cache_mode == ResourceLoader::CACHE_MODE_IGNORE_DEEP;
	const bool compiles = first || ignoring;
	Ref<GDNCScript> script;
	if (compiled != nullptr) {
		script = *gdnc::make_script(compiled->info); // Now: what it preloads may name it.
	} else {
		script.instantiate();
	}
	// A script naming a class this engine lacks fails to load, as GDScript
	// fails it: an invalid script, which the loader still returns.
	if (compiled != nullptr && gdnc::fails_to_load_here(compiled, path, compiles ? gdnc::PRINT_RELOAD_AND_LOADER : gdnc::PRINT_NOTHING)) {
		gdnc::cache_script(compiled->info);
		return script;
	}
	if (script->get_compiled_class() != compiled) { // Else loaded before, and maybe in use on another thread.
		script->set_compiled_class(compiled);
	}

	if (compiled != nullptr) {
		const gdnc::ScriptLoad load(compiled);
		if (first) {
			gdnc::print_load_errors(compiled, true);
		}
		if (first && gdnc::load_dependencies(compiled)) {
			gdnc::fail_dependent(compiled, path, true);
		}
		if (!gdnc::initialised_later(compiled)) {
			gdnc::ensure_static_init(compiled);
		}
		if (ignoring) {
			if (!first) {
				script->reload(true);
			}
		}
		gdnc::cache_script(compiled->info);
		if (ignoring) {
			script->take_over_path(path); // As GDScriptCache::get_full_script(), from any resource there.
		}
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
