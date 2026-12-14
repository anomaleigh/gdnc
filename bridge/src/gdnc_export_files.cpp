// The files an export leaves out. See gdnc_export_files.h.
//
// Each function copies the engine function it names
// (editor/export/editor_export_platform.cpp unless said otherwise), through
// the API; tools/mirror_check.py watches them.

#include "gdnc_export_files.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/editor_file_system.hpp>
#include <godot_cpp/classes/editor_file_system_directory.hpp>
#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/resource_uid.hpp>
#include <godot_cpp/templates/hash_set.hpp>

using namespace godot;

namespace gdnc {

using Paths = HashSet<String>;

static EditorFileSystem *file_system() {
	return EditorInterface::get_singleton()->get_resource_filesystem();
}

// As EditorExportPlatform::_export_find_resources().
static void find_resources(EditorFileSystemDirectory *p_dir, Paths &p_paths) {
	for (int i = 0; i < p_dir->get_subdir_count(); i++) {
		find_resources(p_dir->get_subdir(i), p_paths);
	}
	for (int i = 0; i < p_dir->get_file_count(); i++) {
		if (p_dir->get_file_type(i) == StringName("TextFile")) {
			continue;
		}
		p_paths.insert(p_dir->get_file_path(i));
	}
}

// As EditorExportPlatform::_export_find_customized_resources().
static void find_customized_resources(const Ref<EditorExportPreset> &p_preset, EditorFileSystemDirectory *p_dir, EditorExportPreset::FileExportMode p_mode, Paths &p_paths) {
	for (int i = 0; i < p_dir->get_subdir_count(); i++) {
		EditorFileSystemDirectory *subdir = p_dir->get_subdir(i);
		find_customized_resources(p_preset, subdir, p_preset->get_file_export_mode(subdir->get_path(), p_mode), p_paths);
	}
	for (int i = 0; i < p_dir->get_file_count(); i++) {
		if (p_dir->get_file_type(i) == StringName("TextFile")) {
			continue;
		}
		const String path = p_dir->get_file_path(i);
		if (p_preset->get_file_export_mode(path, p_mode) != EditorExportPreset::MODE_FILE_REMOVE) {
			p_paths.insert(path);
		}
	}
}

// As EditorFileSystemDirectory::get_file_deps() (editor/file_system/
// editor_file_system.cpp), of the dependencies the editor keeps for the file
// (EditorFileSystem::_get_dependencies()), which the API does not offer:
// listed again here.
static PackedStringArray file_deps(const String &p_path) {
	PackedStringArray deps;
	for (String dep : ResourceLoader::get_singleton()->get_dependencies(p_path)) {
		const int64_t separator = dep.find("::"); // May contain type information, unwanted.
		if (separator != -1) {
			dep = dep.substr(0, separator);
		}
		const int64_t uid = ResourceUID::get_singleton()->text_to_id(dep);
		if (uid != ResourceUID::INVALID_ID) {
			if (!ResourceUID::get_singleton()->has_id(uid)) {
				continue;
			}
			dep = ResourceUID::get_singleton()->get_id_path(uid);
		}
		deps.push_back(dep);
	}
	return deps;
}

// As EditorExportPlatform::_export_find_dependencies().
static void find_dependencies(const String &p_path, Paths &p_paths) {
	if (p_paths.has(p_path)) {
		return;
	}
	p_paths.insert(p_path);
	// As EditorFileSystem::find_file().
	EditorFileSystemDirectory *dir = file_system()->get_filesystem_path(p_path.get_base_dir());
	if (dir == nullptr || dir->find_file_index(p_path.get_file()) == -1) {
		return;
	}
	for (const String &dep : file_deps(p_path)) {
		find_dependencies(dep, p_paths);
	}
}

// As EditorFileSystem::_should_skip_directory() (editor/file_system/
// editor_file_system.cpp), without its warning.
static bool should_skip_directory(const String &p_path) {
	// As ProjectSettings::get_project_data_path().
	const String project_data_path = String(bool(ProjectSettings::get_singleton()->get_setting("application/config/use_hidden_project_data_directory")) ? "res://.godot" : "res://godot");
	if (p_path == project_data_path || p_path.begins_with(project_data_path + String("/"))) {
		return true;
	}
	return FileAccess::file_exists(p_path.path_join("project.godot")) || FileAccess::file_exists(p_path.path_join(".gdignore"));
}

// As EditorExportPlatform::_edit_files_with_filter().
static void edit_files_with_filter(const Ref<DirAccess> &p_da, const PackedStringArray &p_filters, Paths &r_list, bool p_exclude) {
	p_da->list_dir_begin();
	String cur_dir = p_da->get_current_dir().replace_char('\\', '/');
	if (!cur_dir.ends_with("/")) {
		cur_dir += "/";
	}
	const String cur_dir_no_prefix = cur_dir.replace("res://", "");
	PackedStringArray dirs;
	String file = p_da->get_next();
	while (!file.is_empty()) {
		if (p_da->current_is_dir()) {
			dirs.push_back(file);
		} else {
			const String fullpath = cur_dir + file;
			// Also without res://, so that filters like `file.txt` work.
			const String fullpath_no_prefix = cur_dir_no_prefix + file;
			for (const String &filter : p_filters) {
				if (fullpath.matchn(filter) || fullpath_no_prefix.matchn(filter)) {
					if (!p_exclude) {
						r_list.insert(fullpath);
					} else {
						r_list.erase(fullpath);
					}
				}
			}
		}
		file = p_da->get_next();
	}
	p_da->list_dir_end();
	for (const String &dir : dirs) {
		if (dir.begins_with(".") || should_skip_directory(cur_dir + dir)) {
			continue;
		}
		p_da->change_dir(dir);
		edit_files_with_filter(p_da, p_filters, r_list, p_exclude);
		p_da->change_dir("..");
	}
}

// As EditorExportPlatform::_edit_filter_list().
static void edit_filter_list(Paths &r_list, const String &p_filter, bool p_exclude) {
	if (p_filter.is_empty()) {
		return;
	}
	PackedStringArray filters;
	for (const String &split : p_filter.split(",")) {
		const String filter = split.strip_edges();
		if (!filter.is_empty()) {
			filters.push_back(filter);
		}
	}
	const Ref<DirAccess> da = DirAccess::open("res://");
	ERR_FAIL_COND(da.is_null());
	edit_files_with_filter(da, filters, r_list, p_exclude);
}

// Whether edit_filter_list() would find `p_path` with `p_filter`: a filter
// naming it (with or without res://), in a folder edit_files_with_filter()
// enters. Without walking the project.
static bool filter_names(const String &p_filter, const String &p_path) {
	for (String dir = p_path.get_base_dir(); dir != "res://" && !dir.is_empty(); dir = dir.get_base_dir()) {
		if (dir.get_file().begins_with(".") || should_skip_directory(dir)) {
			return false;
		}
	}
	const String no_prefix = p_path.replace("res://", "");
	for (const String &split : p_filter.split(",")) {
		const String filter = split.strip_edges();
		if (!filter.is_empty() && (p_path.matchn(filter) || no_prefix.matchn(filter))) {
			return true;
		}
	}
	return false;
}

bool exports_file(const Ref<EditorExportPreset> &p_preset, const String &p_path) {
	const EditorExportPreset::ExportFilter filter = p_preset->get_export_filter();
	if (filter != EditorExportPreset::EXPORT_ALL_RESOURCES && filter != EditorExportPreset::EXCLUDE_SELECTED_RESOURCES) {
		// shortcut: the other modes walk the project (left_out_files()), slow in the export dialog; fine while rare.
		return !left_out_files(p_preset).has(p_path);
	}
	// As left_out_files(), for one file: find_resources() lists it...
	EditorFileSystemDirectory *dir = file_system()->get_filesystem_path(p_path.get_base_dir());
	const int64_t index = dir == nullptr ? -1 : dir->find_file_index(p_path.get_file());
	bool shipped = index != -1 && dir->get_file_type(index) != StringName("TextFile");
	if (filter == EditorExportPreset::EXCLUDE_SELECTED_RESOURCES && p_preset->get_files_to_export().has(p_path)) {
		shipped = false;
	}
	// ...then the filters, in order.
	if (filter_names("*.icns", p_path) || filter_names("*.ico", p_path) || filter_names(p_preset->get_include_filter(), p_path)) {
		shipped = true;
	}
	return shipped && !filter_names(p_preset->get_exclude_filter(), p_path);
}

PackedStringArray left_out_files(const Ref<EditorExportPreset> &p_preset) {
	EditorFileSystemDirectory *root = file_system()->get_filesystem();
	// As the start of EditorExportPlatform::export_project_files(): the files it ships.
	Paths paths;
	const EditorExportPreset::ExportFilter filter = p_preset->get_export_filter();
	if (filter == EditorExportPreset::EXPORT_ALL_RESOURCES) {
		find_resources(root, paths);
	} else if (filter == EditorExportPreset::EXCLUDE_SELECTED_RESOURCES) {
		find_resources(root, paths);
		for (const String &file : p_preset->get_files_to_export()) {
			paths.erase(file);
		}
	} else if (filter == EditorExportPreset::EXPORT_CUSTOMIZED) {
		find_customized_resources(p_preset, root, p_preset->get_file_export_mode("res://"), paths);
	} else {
		const bool scenes_only = filter == EditorExportPreset::EXPORT_SELECTED_SCENES;
		for (const String &file : p_preset->get_files_to_export()) {
			// ResourceLoader::get_resource_type(), which the API does not offer: the type the editor found.
			if (scenes_only && file_system()->get_file_type(file) != "PackedScene") {
				continue;
			}
			find_dependencies(file, paths);
		}
		// Autoload resources and their dependencies.
		for (const Variant &property : ProjectSettings::get_singleton()->get_property_list()) {
			const String name = Dictionary(property)["name"];
			if (!name.begins_with("autoload/")) {
				continue;
			}
			String autoload_path = p_preset->get_project_setting(name);
			if (autoload_path.begins_with("*")) {
				autoload_path = autoload_path.substr(1);
			}
			find_dependencies(ResourceUID::ensure_path(autoload_path), paths);
		}
	}
	// Native icons, added to the non-resource include list.
	edit_filter_list(paths, "*.icns", false);
	edit_filter_list(paths, "*.ico", false);
	edit_filter_list(paths, p_preset->get_include_filter(), false);
	edit_filter_list(paths, p_preset->get_exclude_filter(), true);

	// Every file the editor lists that the export does not ship (the
	// "Export all resources" set); a text file is never a dependency.
	Paths all;
	find_resources(root, all);
	PackedStringArray left_out;
	for (const String &path : all) {
		if (!paths.has(path)) {
			left_out.push_back(path);
		}
	}
	left_out.sort();
	return left_out;
}

} // namespace gdnc
