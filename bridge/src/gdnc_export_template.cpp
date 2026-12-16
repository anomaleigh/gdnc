// The export template check. See gdnc_export_template.h.

#include "gdnc_export_template.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/zip_reader.hpp>

#include <string_view>

using namespace godot;

namespace gdnc {

String export_template(const Ref<EditorExportPlatform> &p_platform, const Ref<EditorExportPreset> &p_preset, const PackedStringArray &p_features, const String &p_arch, bool p_debug) {
	const String os = p_platform->get_os_name();
	const String config = p_debug ? "debug" : "release";
	if (os == "Android" && bool(p_preset->get("gradle_build/use_gradle_build"))) {
		// Gradle builds use the engine library unpacked from
		// android_source.zip, and no APK (ExportTemplateManager::get_android_build_directory()).
		String folder = p_preset->get("gradle_build/gradle_build_directory");
		folder = folder.is_empty() ? String("res://android") : folder;
		return folder.path_join("build/libs").path_join(config).path_join("godot-lib.template_" + config + ".aar");
	}
	const String own = String(p_preset->get("custom_template/" + config)).strip_edges();
	if (!own.is_empty()) {
		return own;
	}
	String name = os.to_lower() + ".zip"; // macOS, iOS and visionOS.
	if (os == "Linux") {
		name = "linux_" + config + "." + p_arch;
	} else if (os == "Windows") {
		name = "windows_" + config + "_" + p_arch + ".exe";
	} else if (os == "Android") {
		name = "android_" + config + ".apk";
	} else if (os == "Web") {
		// With Extensions Support: an export without it is refused already.
		name = String("web_dlink") + (p_features.has("threads") ? "" : "_nothreads") + "_" + config + ".zip";
	}
	return p_platform->find_export_template(name)["path"];
}

String standard_web_template(const Ref<EditorExportPlatform> &p_platform, const PackedStringArray &p_features) {
	return p_platform->find_export_template(p_features.has("threads") ? "web_release.zip" : "web_nothreads_release.zip")["path"];
}

static bool holds(const PackedByteArray &p_data, const CharString &p_text) {
	return std::string_view((const char *)p_data.ptr(), p_data.size()).find(p_text.get_data()) != std::string_view::npos;
}

String template_error(const String &p_path) {
	const Dictionary version = Engine::get_singleton()->get_version_info();
	const String hash = version["hash"];
	// An editor built without git names no commit to compare with.
	if (hash.is_empty() || !FileAccess::file_exists(p_path)) {
		return String();
	}
	const CharString commit = hash.utf8();
	const String extension = p_path.get_extension().to_lower();
	if (extension == "zip" || extension == "apk" || extension == "aar") {
		Ref<ZIPReader> zip;
		zip.instantiate();
		if (zip->open(p_path) == OK) {
			for (const String &file : zip->get_files()) {
				if (!file.ends_with("/") && holds(zip->read_file(file), commit)) {
					return String();
				}
			}
		}
	} else if (holds(FileAccess::get_file_as_bytes(p_path), commit)) {
		return String();
	}
	return "the export template " + p_path + " was not built from the same Godot commit as this editor (" + String(version["string"]) + ", " + hash.left(9) + "), so the compiled game could crash. Use Godot's official export templates for this version, or build the template from a git checkout of that commit (one built from a source archive does not name its commit). To export to this template anyway, interpreted, turn off Compile Scripts.";
}

} // namespace gdnc
