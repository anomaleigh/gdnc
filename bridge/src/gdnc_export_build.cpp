// The library build of a GDNC export. See gdnc_export_build.h.

#include "gdnc_export_build.h"

#include "class_info.h"
#include "gdnc_export_template.h"
#include "gdnc_progress.h"
#include "gdnc_toolchain.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace gdnc {

// Symbol files of an export carry a record of it (export.txt): what was
// built, and whether it was marked as shipped ("Keep Symbols"). The
// symbol files of an export not marked are replaced by the next export for
// the same target and configuration, so they do not pile up while a game is
// developed; those of a shipped build stay until deleted.
// Plain `key=value` lines rather than a ConfigFile: people read it
// (docs/debugging.md); only the first `=` of a line splits it.
static const char *const EXPORT_RECORD = "export.txt";

static void write_export_record(const String &p_symbols, const ExportContext &p_context) {
	const Ref<FileAccess> file = FileAccess::open(p_symbols.path_join(EXPORT_RECORD), FileAccess::WRITE);
	ERR_FAIL_COND_MSG(file.is_null(), "GDNC: cannot write the export record in " + p_symbols);
	file->store_string("# The export these GDNC symbol files belong to (docs/debugging.md).\n");
	file->store_string("# shipped=true keeps them; otherwise the next export for the same target and configuration replaces them.\n");
	file->store_string(vformat("target=%s\nconfig=%s\npreset=%s\npath=%s\ndate=%s\nshipped=%s\n", String(",").join(p_context.targets), p_context.config, p_context.preset, p_context.path,
			Time::get_singleton()->get_datetime_string_from_system(false, true), p_context.keep_symbols ? "true" : "false"));
	if (!p_context.shipped_library.is_empty()) {
		file->store_string("library=" + p_context.shipped_library + "\n"); // The name crash logs give it (`gdnc symbolize`).
	}
}

// The keys and values of `p_folder`'s export record, or an empty Dictionary
// if it has none (symbol files written before records were).
static Dictionary read_export_record(const String &p_folder) {
	Dictionary record;
	const String text = FileAccess::get_file_as_string(p_folder.path_join(EXPORT_RECORD));
	for (const String &line : text.split("\n", false)) {
		if (!line.begins_with("#") && line.contains("=")) {
			record[line.get_slice("=", 0).strip_edges()] = line.substr(line.find("=") + 1).strip_edges();
		}
	}
	return record;
}

// Deletes the symbol files of earlier exports for this target and
// configuration that were not marked as shipped. Folders without a record
// are left alone: whether they shipped is unknown.
static void remove_unshipped_symbols(const String &p_root, const String &p_current, const ExportContext &p_context) {
	for (const String &name : DirAccess::get_directories_at(p_root)) {
		const String folder = p_root.path_join(name);
		if (folder == p_current) {
			continue;
		}
		const Dictionary record = read_export_record(folder);
		if (record.get("shipped", "") == "false" && record.get("target", "") == String(",").join(p_context.targets) && record.get("config", "") == p_context.config) {
			remove_tree(folder);
		}
	}
}

// The DLLs Godot's Windows templates load, linked or by name (LoadLibrary()
// in its sources), without `.dll`. Windows looks beside the game before its
// own folder for most, so a game's library must not take these names.
// tools/phase5_check.py compares the linked ones with the template's.
static const char *const WINDOWS_LIBRARIES[] = {
	"advapi32", "avrt", "bcrypt", "cfgmgr32", "combase", "comctl32", "coremessaging", "crypt32", "d3d11", "d3d12", "d3d12core",
	"d3d9", "dbghelp", "dcomp", "dinput8", "dsound", "dwmapi", "dwrite", "dxgi", "gdi32", "hid", "imm32", "iphlpapi", "kernel32",
	"kernelbase", "msvcrt", "ntdll", "nvapi", "nvapi64", "ole32", "oleaut32", "opengl32", "propsys", "psapi", "sapi", "shcore",
	"shell32", "shlwapi", "uiautomationcore", "user32", "userenv", "uxtheme", "version", "vulkan-1", "winmm", "wintab32", "ws2_32",
	"wsock32", "xinput1_3", "xinput1_4", "xinput9_1_0"
};

String shipped_library_name(const String &p_os, const String &p_path) {
	const String extension = p_path.get_extension().to_lower();
	if (extension == "pck" || extension == "zip") {
		return String();
	}
	if (p_os == "Windows") {
		const String name = p_path.get_file().get_basename();
		for (const char *library : WINDOWS_LIBRARIES) {
			if (name.to_lower() == library) {
				return String();
			}
		}
		return name + String(".dll");
	}
	if (p_os == "Linux") {
		return p_path.get_file() + ".so";
	}
	return String();
}

void compile_scripts(ExportContext &p_context) {
	PackedStringArray libraries;
	if (!p_context.linked_template.is_empty()) {
		libraries.push_back(p_context.linked_template);
		p_context.build_options.append_array({ "--web-template", p_context.export_template });
	}
	for (int64_t i = libraries.size(); i < p_context.targets.size(); i++) {
		const HasFeature features = export_features(p_context.features, p_context.archs[i]);
		String library = library_path(features, p_context.error);
		if (library.is_empty()) {
			// The addon's .gdextension names the editor's libraries only.
			p_context.error = String();
			if (!add_export_libraries(p_context.error)) {
				return;
			}
			library = library_path(features, p_context.error);
		}
		if (library.is_empty()) {
			return;
		}
		libraries.push_back(ProjectSettings::get_singleton()->globalize_path(library));
		// Gone before anything can fail, so a failed export never ships a
		// library from an earlier build.
		if (!remove_library(libraries[libraries.size() - 1])) {
			p_context.error = library_folder_error(libraries[libraries.size() - 1]);
			return;
		}
	}
	// Here, and not where it is read: the libraries of an earlier export are gone.
	if (p_context.key.size() != 32) {
		p_context.error = "GDNC_BUILD_KEY must be 64 hex digits (32 bytes).";
		return;
	}
	set_progress("Checking the export template");
	p_context.error = template_error(p_context.export_template);
	if (!p_context.error.is_empty()) {
		return;
	}
	const String fingerprint = key_fingerprint(p_context.key);
	// Symbol files, keyed by the build's fingerprint, stay in the project
	// (.godot/ is never exported): `gdnc symbolize` reads them to turn this
	// build's crash backtraces into .gd lines (docs/debugging.md). An export
	// of several architectures keeps a folder per target in it.
	const String root = ProjectSettings::get_singleton()->globalize_path("res://.godot/gdnc/symbols");
	const String symbols = root.path_join(fingerprint);
	// Until the builds are done: no other editor changes the toolchain meanwhile.
	const ToolchainLock lock;
	set_progress("Getting the GDNC toolchain");
	const String toolchain = find_toolchain(p_context.targets, p_context.error);
	if (toolchain.is_empty()) {
		return;
	}
	for (int64_t i = 0; i < p_context.targets.size(); i++) {
		const String &target = p_context.targets[i];
		UtilityFunctions::print("GDNC: compiling scripts for ", target, " (", p_context.config, "), build key ", fingerprint);
		set_progress("Compiling scripts...");
		const String target_symbols = p_context.targets.size() == 1 ? symbols : symbols.path_join(target);
		const uint64_t start = Time::get_singleton()->get_ticks_msec();
		if (!build_library(toolchain, target, p_context.config, p_context.key, target_symbols, p_context.build_options, libraries[i], p_context.error)) {
			return;
		}
		UtilityFunctions::print(vformat("GDNC: compiled scripts for %s in %.1f s", target, (Time::get_singleton()->get_ticks_msec() - start) / 1000.0));
	}
	// None written (macOS without Xcode's command line tools: gdnc build warned).
	if (!DirAccess::dir_exists_absolute(symbols)) {
		return;
	}
	write_export_record(symbols, p_context);
	remove_unshipped_symbols(root, symbols, p_context);
	UtilityFunctions::print("GDNC: symbol files in ", symbols, p_context.keep_symbols ? " (kept: marked as shipped)" : "");
}

} // namespace gdnc
