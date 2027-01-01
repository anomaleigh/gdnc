// The library build of a GDNC export.
//
// When an export starts, GDNCExportPlugin fills an ExportContext from the
// preset and calls compile_scripts(), which builds the game's GDNC library
// and its symbol files; the plugin itself then leaves every .gd file out.
// The context carries the per-build key (requirements.md §7) and the build's
// fingerprint, both compiled into the library.

#pragma once

#include <godot_cpp/classes/editor_export_platform.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gdnc {

struct ExportContext {
	godot::Ref<godot::EditorExportPlatform> platform;
	// `gdnc build` targets, e.g. linux-x86_64: one, or one per architecture
	// of an Android export, which can hold several.
	godot::PackedStringArray targets;
	// The export's features, and each target's architecture among them,
	// which pick its library as Godot's GDExtension export picks it.
	godot::PackedStringArray features;
	godot::PackedStringArray archs;
	godot::String config; // template_debug or template_release.
	godot::PackedByteArray key; // 32 bytes: random, or GDNC_BUILD_KEY's.
	godot::String fingerprint; // New for each export (gdnc_build_fingerprint).
	// `gdnc build` flags from the preset's options (gdnc_export_plugin.cpp).
	godot::PackedStringArray build_options;
	// The preset's "Keep Symbols" option: this export is a build that ships,
	// so its symbol files are kept (compile_scripts()).
	bool keep_symbols = false;
	godot::String preset; // For the symbol files' export record.
	godot::String path; // Where the export goes.
	godot::String export_template; // The engine it ships (gdnc_export_template.h).
	// A web game linked into its engine: where the template made of
	// export_template and the game goes, in place of a library; else empty.
	godot::String linked_template;
	// Set by compile_scripts() when it fails; the export then fails with it.
	godot::String error;
	// Windows and Linux: the file name the game's library ships under beside
	// the game, after the export file (shipped_library_name()); empty to ship
	// it under the name the .gdextension gives it.
	godot::String shipped_library;
};

// The file name a Windows or Linux game's library ships under, after the
// export file `p_path`: `Game.exe` -> `Game.dll`, `Game.x86_64` ->
// `Game.x86_64.so` (so two architectures in one folder keep apart). Empty
// for other platforms, for a Windows game named as a DLL Godot loads
// (`hid.exe`), and for a .pck or .zip, which an export of the game
// data alone writes and ships no library with.
godot::String shipped_library_name(const godot::String &p_os, const godot::String &p_path);

// Builds the game's library for every target of `p_context`, into the path
// the project's GDNC .gdextension names (or linked_template), and its symbol files; sets
// `p_context.error` on failure.
void compile_scripts(ExportContext &p_context);

} // namespace gdnc
