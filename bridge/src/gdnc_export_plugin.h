// GDNCExportPlugin: Godot's normal export, compiled (requirements.md §8.3).
//
// Adds the export option "Compile scripts with GDNC" (gdnc/compile_scripts,
// on by default) to the presets of every platform GDNC builds for (desktop,
// Android, iOS, visionOS, web), and four more, off by
// default: "Keep Public Names", "Strip Names Aggressively", "Protect
// Strings" and "Keep Symbols", which marks a build that ships,
// so its symbol files are kept (docs/exporting.md). With the first on, an
// export:
//   - builds the game's GDNC library, of the scripts the preset exports
//     (gdnc_export_files.h), for the preset's platform and
//     architecture with `gdnc build` (debug or release follows "Export With
//     Debug"), into the path the project's GDNC .gdextension names, which
//     Godot's own GDExtension export then ships; for Windows and Linux,
//     GDNC ships it instead, under the export file's name (`Game.dll`,
//     `Game.x86_64.so`), with a .gdextension naming that file;
//   - adds the "gdnc" feature, which activates the runtime bridge in the
//     exported game (register_types.cpp);
//   - leaves every .gd file out;
//   - replaces each built-in script (a GDScript saved inside a scene or
//     resource) with a stand-in that is saved as a GDNCScript naming its
//     compiled class (GDNCScript::make_stand_in()). This is done while
//     Godot's export customizes scenes and resources, so the file is then
//     saved and shipped as Godot's export does any other: converted to
//     binary, and seen by the other plugins that customize files (Godot's
//     shader baker and dedicated server export among them).
// A failed compile fails the export, with the compiler's errors in the
// export log. On the command line (CI) Godot reports a platform's export
// errors only as warnings and exits with 0, so GDNCEditorPlugin sets a
// non-zero exit code when the editor exits after a failed GDNC export.
//
// Files are left out with skip(), not an exclude filter: skipped files stay
// in the export's path set, so their global classes (class_name) and UIDs
// are kept (EditorExportPlatform::_get_filtered_cache() in
// editor/export/editor_export_platform.cpp). This only works if this plugin
// runs before GDScript's, which turns each .gd into a .gdc and ends the
// plugin chain for it; GDNCEditorPlugin's constructor takes care of that.

#pragma once

#include "gdnc_export_build.h"

#include <godot_cpp/classes/editor_export_platform.hpp>
#include <godot_cpp/classes/editor_export_plugin.hpp>
#include <godot_cpp/classes/editor_export_preset.hpp>
#include <godot_cpp/templates/hash_map.hpp>


class GDNCExportPlugin : public godot::EditorExportPlugin {
	GDCLASS(GDNCExportPlugin, godot::EditorExportPlugin)

	// The current export's; its error is reported when the build fails.
	gdnc::ExportContext context;

	// Restored after Godot writes project.binary. Nil removes a temporary setting.
	godot::Variant previous_compiled_setting;
	godot::Variant previous_version_setting;

	// Whether the current export compiles (the preset's option).
	bool compiling() const;

	// Whether the current export compiles and its files hold built-in
	// scripts, which the build has just looked for. Only then does GDNC
	// customize any: customizing resources, Godot follows one that leads
	// back to itself without end, and the editor crashes
	// (EditorExportPlatform::_export_customize_object()).
	bool replaces_builtin_scripts() const;

	// While a release web export whose game is linked into the engine runs:
	// the template that holds both, which _get_export_options_overrides()
	// gives Godot in place of the preset's.
	godot::String linked_template;
	// The copy of the library Godot's GDExtension plugin ships beside the
	// game under the project's name, when GDNC ships it under the game's:
	// that plugin sorts first by name, so skip() comes too late to stop it,
	// and _export_end(), after the copy, removes it.
	godot::String unshipped_library;
	// Sets linked_template, and has Godot ask for the overrides again.
	void set_linked_template(const godot::String &p_path);

	// The file being customized, and the stand-ins made for its built-in
	// scripts, by instance ID of the GDScript, so one shared by several
	// objects gets one stand-in.
	godot::String customizing;
	godot::HashMap<uint64_t, godot::Ref<godot::Resource>> stand_ins;

	// Gives `p_object` the stand-in for its script if that is a built-in
	// script of the file being customized, keeping the values set on the
	// script's variables. Returns whether it did.
	bool replace_builtin_script(godot::Object *p_object);
	// The stand-in for a built-in GDScript of the file being customized, or
	// null for any other resource.
	godot::Ref<godot::Resource> stand_in(const godot::Ref<godot::Resource> &p_resource);

protected:
	static void _bind_methods() {}

public:
	// Whether a GDNC step failed in any export of this editor run.
	static bool any_export_failed;

	godot::String _get_name() const override { return "GDNC"; }
	bool _supports_platform(const godot::Ref<godot::EditorExportPlatform> &p_platform) const override;
	godot::TypedArray<godot::Dictionary> _get_export_options(const godot::Ref<godot::EditorExportPlatform> &p_platform) const override;
	// With compiling off, its other options do nothing: not shown.
	bool _get_export_option_visibility(const godot::Ref<godot::EditorExportPlatform> &p_platform, const godot::String &p_option) const override;
	godot::String _get_export_option_warning(const godot::Ref<godot::EditorExportPlatform> &p_platform, const godot::String &p_option) const override;
	godot::PackedStringArray _get_export_features(const godot::Ref<godot::EditorExportPlatform> &p_platform, bool p_debug) const override;
	godot::Dictionary _get_export_options_overrides(const godot::Ref<godot::EditorExportPlatform> &p_platform) const override;
	void _export_begin(const godot::PackedStringArray &p_features, bool p_is_debug, const godot::String &p_path, uint32_t p_flags) override;
	void _export_end() override;
	void _export_file(const godot::String &p_path, const godot::String &p_type, const godot::PackedStringArray &p_features) override;

	bool _begin_customize_scenes(const godot::Ref<godot::EditorExportPlatform> &p_platform, const godot::PackedStringArray &p_features) const override { return replaces_builtin_scripts(); }
	bool _begin_customize_resources(const godot::Ref<godot::EditorExportPlatform> &p_platform, const godot::PackedStringArray &p_features) const override { return replaces_builtin_scripts(); }
	godot::Node *_customize_scene(godot::Node *p_scene, const godot::String &p_path) override;
	godot::Ref<godot::Resource> _customize_resource(const godot::Ref<godot::Resource> &p_resource, const godot::String &p_path) override;
	// The stand-ins depend on the files, which Godot's export cache already
	// compares, and on the GDNC release that makes them: without it, an
	// export after an update would ship scenes an earlier release saved.
	uint64_t _get_customization_configuration_hash() const override { return godot::String(_MKSTR(GDNC_VERSION)).hash(); }
	void _end_customize_scenes() override { stand_ins.clear(); }
	void _end_customize_resources() override { stand_ins.clear(); }
};
