// GDNCExportPlugin implementation. See gdnc_export_plugin.h.

#include "gdnc_export_plugin.h"

#include "class_info.h"
#include "gdnc_export_files.h"
#include "gdnc_export_template.h"
#include "gdnc_progress.h"
#include "gdnc_script.h"
#include "gdnc_toolchain.h"

#include <godot_cpp/classes/config_file.hpp>
#include <godot_cpp/classes/crypto.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

static const char *const COMPILED_SETTING = "gdnc/compiled";
static const char *const VERSION_SETTING = "gdnc/version";
static const char *const OPTION = "gdnc/compile_scripts";
// What an exported script's file holds (script_sources() in tools/pck_ls.py):
// not GDScript in either form, so that nothing can run it by mistake.
static const char *const NO_SOURCE = "GDNC compiled this script: its source is not in the game.\n";
// Marks an export as a build that ships: its symbol files are kept, where
// other exports' replace each other (gdnc_export_build.cpp).
static const char *const KEEP_SYMBOLS = "gdnc/keep_symbols";
// Release builds' name stripping and string protection (requirements.md §7,
// §7.1; docs/exporting.md), each passed to `gdnc build` as its flag.
static const struct {
	const char *option;
	const char *flag;
} BUILD_OPTIONS[] = {
	{ "gdnc/keep_public_names", "--keep-public-names" },
	{ "gdnc/strip_names_aggressively", "--strip-names-aggressively" },
	{ "gdnc/protect_strings", "--protect-strings" },
};

bool GDNCExportPlugin::any_export_failed = false;

bool GDNCExportPlugin::compiling() const {
	// get_option() needs an export in progress (a preset).
	return get_export_preset().is_valid() && bool(get_option(OPTION));
}

bool GDNCExportPlugin::replaces_builtin_scripts() const {
	// Written by each build of a project with built-in scripts, and deleted by
	// one without (write_builtin_overlay() in compiler/modules/gdnc/gdnc_compiler.cpp).
	return compiling() && FileAccess::file_exists("res://.godot/gdnc/builtin_scripts.pck");
}

bool GDNCExportPlugin::_supports_platform(const Ref<EditorExportPlatform> &p_platform) const {
	const String os = p_platform->get_os_name();
	return os == "macOS" || os == "Linux" || os == "Windows" || os == "iOS" || os == "visionOS" || os == "Android" || os == "Web";
}

TypedArray<Dictionary> GDNCExportPlugin::_get_export_options(const Ref<EditorExportPlatform> &p_platform) const {
	TypedArray<Dictionary> options;
	const auto add = [&](const char *p_name, bool p_default, bool p_update_visibility = false) {
		Dictionary property;
		property["name"] = p_name;
		property["type"] = Variant::BOOL;
		Dictionary option;
		option["option"] = property;
		option["default_value"] = p_default;
		option["update_visibility"] = p_update_visibility;
		options.push_back(option);
	};
	// Setting it has Godot ask for the overrides again (set_linked_template()),
	// and which options to show (_get_export_option_visibility()).
	add(OPTION, true, true);
	for (const auto &build_option : BUILD_OPTIONS) {
		add(build_option.option, false);
	}
	add(KEEP_SYMBOLS, false);
	return options;
}

// Where an export's library is copied under the game's name (_export_begin()).
static const char *const SHIPPED_FOLDER = "res://.godot/gdnc/shipped";

// The filter that leaves GDNC's addon out of an export: its .gdextension's folder.
static String addon_filter() {
	return gdnc::extension_file().get_base_dir().trim_prefix("res://") + "/*";
}

bool GDNCExportPlugin::_get_export_option_visibility(const Ref<EditorExportPlatform> &p_platform, const String &p_option) const {
	// Asked about every plugin's options.
	return p_option == OPTION || !p_option.begins_with("gdnc/") || compiling();
}

String GDNCExportPlugin::_get_export_option_warning(const Ref<EditorExportPlatform> &p_platform, const String &p_option) const {
	// With compiling off Godot still ships the .gdextension (and the library
	// it names, if an earlier export left one): only the preset's filters,
	// which an extension cannot change, can leave GDNC out.
	if (p_option != OPTION || !get_export_preset().is_valid() || bool(get_option(OPTION))) {
		return String();
	}
	const String extension = gdnc::extension_file();
	if (extension.is_empty() || !gdnc::exports_file(get_export_preset(), extension)) {
		return String();
	}
	// One line of the export dialog's list; docs/exporting.md says why.
	return "For a clean export with Compile Scripts off, add " + addon_filter() + " to the Resources tab's exclude filters.";
}

PackedStringArray GDNCExportPlugin::_get_export_features(const Ref<EditorExportPlatform> &p_platform, bool p_debug) const {
	return compiling() ? PackedStringArray({ "gdnc" }) : PackedStringArray();
}

void GDNCExportPlugin::set_linked_template(const String &p_path) {
	linked_template = p_path;
	// Godot reads the overrides before an export starts, when it does not
	// tell whether it is a debug one, and again when an option with
	// update_visibility is set (EditorExportPreset::_set()): so the option
	// is set to what it is. EditorExportPlatformWeb::export_project() reads
	// the template after _export_begin().
	get_export_preset()->set(OPTION, get_option(OPTION));
}

Dictionary GDNCExportPlugin::_get_export_options_overrides(const Ref<EditorExportPlatform> &p_platform) const {
	Dictionary overrides;
	if (!linked_template.is_empty() && p_platform->get_os_name() == "Web") {
		overrides["custom_template/release"] = linked_template;
		// What the engine in it is, which picks the files Godot ships and
		// those an installed web app waits for.
		overrides["variant/extensions_support"] = false;
	}
	return overrides;
}

void GDNCExportPlugin::_export_end() {
	ProjectSettings::get_singleton()->set_setting(COMPILED_SETTING, previous_compiled_setting);
	ProjectSettings::get_singleton()->set_setting(VERSION_SETTING, previous_version_setting);
	if (!unshipped_library.is_empty()) {
		DirAccess::remove_absolute(unshipped_library);
		unshipped_library = String();
	}
	if (!linked_template.is_empty()) {
		DirAccess::remove_absolute(linked_template); // As large as the engine, and made again by each export.
		set_linked_template(String());
	}
}

void GDNCExportPlugin::_export_begin(const PackedStringArray &p_features, bool p_is_debug, const String &p_path, uint32_t p_flags) {
	const bool compile_scripts = compiling();
	ProjectSettings *settings = ProjectSettings::get_singleton();
	previous_compiled_setting = settings->get_setting(COMPILED_SETTING);
	previous_version_setting = settings->get_setting(VERSION_SETTING);
	settings->set_setting(COMPILED_SETTING, compile_scripts);
	settings->set_setting(VERSION_SETTING, String(_MKSTR(GDNC_VERSION)));
	if (!compile_scripts) {
		// Godot would fail on a library a compiled export (or one that
		// failed) named but never built for this platform.
		String error;
		if (!gdnc::remove_missing_export_libraries(error)) {
			any_export_failed = true;
			get_export_platform()->add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, "GDNC", error);
			UtilityFunctions::printerr("GDNC: export failed: ", error);
		}
		return;
	}
	context = gdnc::ExportContext();
	context.platform = get_export_platform();
	// The preset's architectures, as feature tags: one, except that a
	// universal macOS export has "universal" and both of its own, and an
	// Android export one per enabled ABI, each built separately.
	const String os = context.platform->get_os_name();
	PackedStringArray archs;
	for (const char *candidate : { "universal", "arm64", "x86_64", "x86_32", "arm32", "wasm32" }) {
		if (p_features.has(candidate) && (archs.is_empty() || os == "Android")) {
			archs.push_back(candidate);
		}
	}
	for (const String &arch : archs) {
		// The web has one architecture, and a library per thread mode.
		const String target = gdnc::target_for(os, arch == "wasm32" ? String(p_features.has("threads") ? "threads" : "nothreads") : arch);
		if (target.is_empty()) {
			context.error = "GDNC cannot build for " + os + " " + arch + " (supported: macOS universal, arm64 and x86_64; Linux x86_64, x86_32, arm64 and arm32; Windows x86_64, x86_32 and arm64; Android arm64, arm32, x86_64 and x86_32; iOS and visionOS arm64; Web).";
			break;
		}
		context.targets.push_back(target);
		context.archs.push_back(arch);
	}
	context.features = p_features;
	if (archs.is_empty()) {
		context.error = "GDNC found no architecture in the " + os + " export's features.";
	} else {
		context.export_template = gdnc::export_template(context.platform, get_export_preset(), p_features, archs[0], p_is_debug);
	}
	if (os == "Web") {
		// A release game is linked into Godot's standard engine, which is
		// faster than a library beside it (docs/benchmarks.md); not with a
		// template of the project's own, or beside another extension's
		// library, which only the engine with Extensions Support loads.
		const String standard = gdnc::standard_web_template(context.platform, p_features);
		if (!p_is_debug && String(get_export_preset()->get("custom_template/release")).strip_edges().is_empty() && FileAccess::file_exists(standard) &&
				gdnc::links_into_web_engine(gdnc::export_features(p_features, "wasm32"), p_features.has("web_extensions"))) {
			context.export_template = standard;
			context.linked_template = ProjectSettings::get_singleton()->globalize_path("res://.godot/gdnc/web_template.zip");
		} else if (!p_features.has("web_extensions")) {
			// Godot's other web template loads no GDExtension: the game would
			// start without any of its scripts.
			context.error = "this compiled web export needs Extensions Support (docs/exporting.md, Web exports): turn it on in the preset's Variant options, or turn off Compile Scripts to export it interpreted.";
		}
	}
	context.config = p_is_debug ? "template_debug" : "template_release";
	Ref<Crypto> crypto;
	crypto.instantiate();
	context.key = crypto->generate_random_bytes(32);
	context.fingerprint = gdnc::key_fingerprint(context.key);
	// A key kept between exports (docs/exporting.md): the same constants give
	// the same code, so only changed scripts compile again. The fingerprint
	// stays this export's own: it names its symbol files.
	const String kept_key = OS::get_singleton()->get_environment("GDNC_BUILD_KEY");
	if (!kept_key.is_empty()) {
		// Empty if it is no key: compile_scripts() fails.
		context.key = kept_key.length() == 64 ? kept_key.hex_decode() : PackedByteArray();
	}
	for (const auto &build_option : BUILD_OPTIONS) {
		if (bool(get_option(build_option.option))) {
			context.build_options.push_back(build_option.flag);
		}
	}
	// The files this export does not ship, which the compile must not see.
	const PackedStringArray left_out = gdnc::left_out_files(get_export_preset());
	if (context.error.is_empty() && left_out.has(gdnc::extension_file())) {
		context.error = "the preset's filters leave out " + gdnc::extension_file() + ", so the game could not load its compiled scripts. For a clean export, turn off Compile Scripts; to compile, stop excluding " + addon_filter() + ".";
	}
	if (!left_out.is_empty()) {
		const String list = ProjectSettings::get_singleton()->globalize_path("res://.godot/gdnc/left_out.txt");
		DirAccess::make_dir_recursive_absolute(list.get_base_dir());
		const Ref<FileAccess> file = FileAccess::open(list, FileAccess::WRITE);
		if (file.is_null()) {
			context.error = "cannot write " + list;
		} else {
			file->store_string(String("\n").join(left_out) + "\n");
			context.build_options.append_array({ "--leave-out", list });
		}
	}
	context.keep_symbols = bool(get_option(KEEP_SYMBOLS));
	context.preset = get_export_preset()->get_preset_name();
	context.path = p_path;
	context.shipped_library = gdnc::shipped_library_name(os, p_path);
	const auto work = [&]() {
		gdnc::compile_scripts(context);
		if (gdnc::work_cancelled()) {
			context.error = "the export was cancelled.";
		}
	};
	if (context.error.is_empty() && !gdnc::run_with_progress("Exporting", work, gdnc::stop_build)) {
		context.error = "GDNC is already compiling the project (Run Compiled or another export); export again once it has finished.";
	}
	if (context.error.is_empty() && !context.shipped_library.is_empty()) {
		// Godot copies a library beside the game under its own file name, so
		// this copy has the game's (_export_file()). Only the current
		// export's copy is kept.
		const String folder = ProjectSettings::get_singleton()->globalize_path(SHIPPED_FOLDER);
		DirAccess::make_dir_recursive_absolute(folder);
		for (const String &old : DirAccess::get_files_at(folder)) {
			DirAccess::remove_absolute(folder.path_join(old));
		}
		String unused;
		const String built = ProjectSettings::get_singleton()->globalize_path(gdnc::library_path(gdnc::export_features(context.features, context.archs[0]), unused));
		if (DirAccess::copy_absolute(built, folder.path_join(context.shipped_library)) != OK) {
			context.error = "cannot copy " + built + " to " + folder.path_join(context.shipped_library) + ".";
		}
	}
	if (!context.error.is_empty()) {
		// The editor's export dialog shows the message; the command line
		// (CI) sees the printed error and the exit code (see the header).
		any_export_failed = true;
		context.platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, "GDNC", context.error);
		UtilityFunctions::printerr("GDNC: export failed: ", context.error);
	} else if (!context.linked_template.is_empty()) {
		UtilityFunctions::print("GDNC: the game's scripts are linked into the web engine");
		set_linked_template(context.linked_template);
	}
}

void GDNCExportPlugin::_export_file(const String &p_path, const String &p_type, const PackedStringArray &p_features) {
	if (!compiling()) {
		return;
	}
	if (!context.shipped_library.is_empty() && context.error.is_empty() && p_path == gdnc::extension_file()) {
		// The game's .gdextension names the library by the game's name, which
		// Godot's loader finds beside the game by file name
		// (OS_Unix/OS_Windows::open_dynamic_library()). Godot's GDExtension
		// plugin has already seen this file (plugins run sorted by name,
		// EditorExportPlatform::export_project_files()) and shipped the
		// library under the project's name too; _export_end() removes that.
		String unused;
		const String library = gdnc::library_path(gdnc::export_features(context.features, context.archs[0]), unused);
		Ref<ConfigFile> config;
		config.instantiate();
		bool named = false;
		if (config->load(p_path) == OK && config->has_section("libraries")) {
			for (const String &key : config->get_section_keys("libraries")) {
				if (String(config->get_value("libraries", key)) == library) {
					config->set_value("libraries", key, library.get_base_dir().path_join(context.shipped_library));
					named = true;
				}
			}
		}
		if (named) { // Else Godot's plugin ships it under the project's name, as before.
			skip();
			add_file(p_path, config->encode_to_text().to_utf8_buffer(), false);
			add_shared_object(String(SHIPPED_FOLDER).path_join(context.shipped_library), PackedStringArray(), String());
			unshipped_library = context.path.get_base_dir().path_join(library.get_file());
			return;
		}
	}
	if (p_path.get_extension().to_lower() == "gd") { // Every script compile_project() found, in any case.
		// Left out; in its place a file with no source, of the name GDScript's
		// export gives it (GDScriptExportPlugin::_export_file()): `x.gdc`, with
		// the engine's `x.gd.remap`, or `x.gd` if the preset exports scripts as
		// text or the file is empty. A game listing its scripts with DirAccess finds the same names,
		// and this library's loader serves them.
		skip();
		const Ref<EditorExportPreset> preset = get_export_preset();
		const bool text = p_path.get_extension() != "gd" || (preset.is_valid() && preset->get_script_export_mode() == EditorExportPreset::MODE_SCRIPT_TEXT) || FileAccess::get_file_as_bytes(p_path).is_empty();
		add_file(text ? p_path : p_path.get_basename() + String(".gdc"), String(NO_SOURCE).to_utf8_buffer(), !text);
	}
}

Ref<Resource> GDNCExportPlugin::stand_in(const Ref<Resource> &p_resource) {
	if (p_resource.is_null() || !p_resource->is_class("GDScript") || !p_resource->get_path().begins_with(customizing + String("::"))) {
		return Ref<Resource>();
	}
	if (Object::cast_to<Script>(p_resource.ptr())->get_source_code().is_empty()) {
		return Ref<Resource>(); // Not compiled: GDNCCompiler::find_builtin_scripts().
	}
	if (const Ref<Resource> *made = stand_ins.getptr(p_resource->get_instance_id())) {
		return *made;
	}
	Ref<GDNCScript> script;
	script.instantiate();
	script->make_stand_in(p_resource->get_path(), p_resource);
	stand_ins.insert(p_resource->get_instance_id(), script);
	return script;
}

bool GDNCExportPlugin::replace_builtin_script(Object *p_object) {
	const Ref<Script> original = p_object->get_script();
	const Ref<Resource> script = stand_in(original);
	if (script.is_null()) {
		return false;
	}
	// The values the object's placeholder instance holds, which a new
	// script drops; the stand-in's placeholder takes them back.
	Dictionary values;
	for (const Variant &property : original->get_script_property_list()) {
		const StringName name = Dictionary(property)["name"];
		values[name] = p_object->get(name);
	}
	p_object->set_script(script);
	for (const Variant &name : values.keys()) {
		p_object->set(name, values[name]);
	}
	return true;
}

Node *GDNCExportPlugin::_customize_scene(Node *p_scene, const String &p_path) {
	customizing = p_path;
	stand_ins.clear();
	// The nodes this scene saves (as the export's resource customizing
	// picks them); nodes of scenes it instances keep their own files'.
	bool changed = false;
	TypedArray<Node> nodes = p_scene->find_children("*", "", true, false);
	nodes.push_front(p_scene);
	for (const Variant &node : nodes) {
		Node *each = Object::cast_to<Node>(node);
		if (each == p_scene || each->get_owner() == p_scene) {
			changed = replace_builtin_script(each) || changed;
		}
	}
	return changed ? p_scene : nullptr;
}

Ref<Resource> GDNCExportPlugin::_customize_resource(const Ref<Resource> &p_resource, const String &p_path) {
	if (!p_path.is_empty()) {
		// A resource file, rather than one inside the file being customized.
		customizing = p_path;
		stand_ins.clear();
	}
	// A built-in script held as a value (an exported Script variable).
	const Ref<Resource> script = stand_in(p_resource);
	if (script.is_valid()) {
		return script;
	}
	// A resource whose script is a built-in one.
	return p_resource.is_valid() && replace_builtin_script(p_resource.ptr()) ? p_resource : Ref<Resource>();
}
