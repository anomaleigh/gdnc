// The GDNC toolchain, as the editor finds and uses it (requirements.md §8.1).
//
// The toolchain is one self-contained folder (tools/package_toolchain.py):
// the gdnc compiler, its command line, zig, and a prebuilt runtime per
// target in runtime/<target>/. It is looked for, in order:
//   1. GDNC_TOOLCHAIN (environment) or the editor setting gdnc/toolchain/path:
//      a copy the developer already has, with the runtimes of the targets it
//      is used for; nothing is downloaded;
//   2. the cache, <editor data dir>/gdnc/<host pack name>/, next to Godot's
//      own export templates;
//   3. a download of the host pack, <GDNC_DOWNLOAD_URL or the editor setting
//      gdnc/toolchain/download_url, by default the GitHub release
//      godot-<Godot version>>/gdnc-host-<Godot version>-<host>.zip, checked
//      against the .sha256 file published beside it, and unpacked into the
//      cache.
// A cached toolchain gets each target's runtime the same way, from
// gdnc-runtime-<Godot version>-<target>.zip, the first time an export needs
// that target. The editor fetches the host pack and this machine's runtime
// in the background when it opens (start_prefetch()), so the first export
// usually finds them cached. A runtime is used only with the host pack it
// was built with (their VERSION files match); a mismatch fetches both again.
// After that, the same thread compares each cached pack with the checksum
// published beside it; when a newer release is out (a bug fix for the same
// Godot version), it downloads the host pack and every cached runtime into
// <editor data dir>/gdnc/update/, and the next export or Run Compiled moves
// them into the cache, so a build never sees half of each. It also says in
// the Output panel when the project's addon is from another release than
// the toolchain; the editor plugin then offers to replace it with the
// published one and restart (a loaded library cannot replace itself).
// Nothing is written anywhere else, so removing GDNC's toolchain means
// deleting that one folder.
//
// Editor-only: the export plugin and the "Run Compiled" button use it.

#pragma once

#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <atomic>
#include <functional>

namespace gdnc {

// A `gdnc build` target for an OS name as Godot reports it ("macOS",
// "Linux", "Windows", "Android", "iOS", "visionOS") and an architecture ("arm64",
// "x86_64", "x86_32", "arm32", or "universal" for macOS), or "Web" and
// "threads" or "nothreads". Empty if GDNC
// cannot build for it.
godot::String target_for(const godot::String &p_os, const godot::String &p_arch);

// The targets whose prebuilt runtimes p_target links (tools/zig_build.py
// TARGETS): a universal macOS library and an .xcframework have two slices.
godot::PackedStringArray runtime_targets(const godot::String &p_target);

// Deletes the file or folder p_path, with everything in it.
void remove_tree(const godot::String &p_path);
// remove_tree() for a library a build replaces: a file, or a folder only if
// it is an Apple bundle (.xcframework, .framework, or one being built,
// ".new"). Returns false, deleting nothing, for any other folder.
bool remove_library(const godot::String &p_path);
// The error for a library path that names some other folder.
godot::String library_folder_error(const godot::String &p_library);

// Registers the editor settings above, with their defaults.
void register_toolchain_settings();

// Held while this process installs, updates or builds with the downloaded
// toolchain, which every Godot editor of the user shares: an OS lock on a
// file in the editor data folder (gone with the process if it dies), so
// editors open at once never change the cache under each other's builds.
// Waits for it, saying so as the progress step; with p_stop, gives up
// waiting once that is set, and held() is false. Where the file cannot be
// opened it is not held, and nothing waits.
class ToolchainLock {
	int fd = -1;
	bool locked = false;
	bool background = false; // Held by this editor's background download.

public:
	explicit ToolchainLock(const std::atomic<bool> *p_stop = nullptr);
	~ToolchainLock();
	ToolchainLock(const ToolchainLock &) = delete;
	ToolchainLock &operator=(const ToolchainLock &) = delete;
	bool held() const { return locked; }
};

// The toolchain folder with the runtime of each of p_targets (one export's),
// downloading what is missing; a newer release downloaded in the background
// is taken first, so all come from one release. On failure returns an empty
// string and says why in r_error. Call with a ToolchainLock held until the
// builds with it are done.
godot::String find_toolchain(const godot::PackedStringArray &p_targets, godot::String &r_error);

// Fetches the host pack and this machine's runtime on a background thread
// if they are not cached and no local toolchain is set; an export meanwhile
// waits for it. stop_prefetch() cancels the download and waits for the
// thread: call it before the editor plugin goes away.
// Whether the background thread found the project's addon from another
// GDNC release than the toolchain (the Output panel says how to update it
// by hand).
bool addon_outdated();
// Replaces the project's addon with the published one of the toolchain's
// release (checked against its SHA-256), for an editor restart to load:
// each file it has is set aside and the new one copied in. On failure,
// returns false and warns, saying how to update it by hand; the addon is
// as it was.
bool update_addon();
// Removes the files of the addon update_addon() set aside that it could
// not remove (a library still loaded on Windows): at the editor's start.
void remove_replaced_addon_files();
void start_prefetch();
void stop_prefetch();
// Whether this editor was started to export from the command line
// (`--export-release`, `--export-debug`, `--export-pack`...), with or
// without --headless.
bool command_line_export();

// Builds the open project's GDNC library for p_target and p_config
// (template_debug or template_release) at the absolute path p_library, with
// `gdnc build`, compiling in the per-build key p_key and the build's
// fingerprint p_fingerprint (empty: none). Its
// symbol files go into the absolute directory p_symbols (empty: none; see
// `gdnc build --symbols`). `p_options` are more `gdnc build` flags. The new library replaces the old one by rename, so an editor
// that has the old one loaded keeps its mapping. On failure the old library
// is gone (so stale code can never ship), and r_error holds the compiler's
// output.
bool build_library(const godot::String &p_toolchain, const godot::String &p_target, const godot::String &p_config, const godot::PackedByteArray &p_key, const godot::String &p_fingerprint, const godot::String &p_symbols, const godot::PackedStringArray &p_options, const godot::String &p_library, godot::String &r_error);

// Asks the project's running build_library() to stop (the progress
// window's Cancel): it fails with "cancelled" once the compiler runs
// already started finish, leaving no library.
void stop_build();

// A game's features, as the .gdextension's [libraries] keys name them.
using HasFeature = std::function<bool(const godot::String &)>;

// The res:// path of the project's GDNC .gdextension (the loaded extension
// whose entry symbol is GDNC's), or empty if none is loaded.
godot::String extension_file();

// The res:// path of the library the project's GDNC .gdextension names for
// a game with the features `p_has_feature`, picked as Godot picks it
// (GDExtensionLibraryLoader::find_extension_library()), or empty (with
// r_error) if there is none.
godot::String library_path(const HasFeature &p_has_feature, godot::String &r_error);

// Whether a release web game with the features `p_has_feature` can have GDNC
// linked into its engine (tools/build_web_engine.py): GDNC's .gdextension
// says to skip it there, and, if the preset has Extensions Support on
// (`p_extensions`), no other extension of the project has a web library for
// the game, which an engine without it would not load.
bool links_into_web_engine(const HasFeature &p_has_feature, bool p_extensions);

// Adds to the project's GDNC .gdextension, at the end of its [libraries]
// section, the line for each export library it lacks (the editor's are
// all the addon ships: the Asset Library refuses a .gdextension naming
// files its download lacks); the rest of the file stays as it is. False,
// with r_error, if the file cannot be written.
bool add_export_libraries(godot::String &r_error);

// Takes out of the project's GDNC .gdextension the export libraries' lines
// (those add_export_libraries() adds, exactly) whose library is not there,
// for an export with Compile Scripts off: Godot's GDExtension export would
// fail on each (GDExtensionExportPlugin::_export_file()), and a compiled
// export for one of those libraries puts them all back (compile_scripts()). False, with r_error, if the file cannot be
// written.
bool remove_missing_export_libraries(godot::String &r_error);

// The features an export's library is picked with, as Godot's GDExtension
// export picks the one it ships for architecture `p_arch`
// (GDExtensionExportPlugin::_export_file()): the export's own, without
// its other architectures.
HasFeature export_features(const godot::PackedStringArray &p_features, const godot::String &p_arch);
// The editor's own features, and those of a game the editor runs: the
// same binary, run as a game (editor_runtime, not editor_hint).
HasFeature editor_features();
HasFeature editor_runtime_features();

} // namespace gdnc
