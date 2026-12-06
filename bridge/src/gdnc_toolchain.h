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
// the toolchain (the addon cannot replace its own loaded library).
// Nothing is written anywhere else, so removing GDNC's toolchain means
// deleting that one folder.
//
// Editor-only: the export plugin and the "Run Compiled" button use it.

#pragma once

#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gdnc {

// A `gdnc build` target for an OS name as Godot reports it ("macOS",
// "Linux", "Windows", "Android", "iOS", "visionOS") and an architecture ("arm64",
// "x86_64", "x86_32", "arm32", or "universal" for macOS). Empty if GDNC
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

// The toolchain folder with p_target's runtime, downloading what is missing.
// On failure returns an empty string and says why in r_error.
godot::String find_toolchain(const godot::String &p_target, godot::String &r_error);

// Fetches the host pack and this machine's runtime on a background thread
// if they are not cached and no local toolchain is set; an export meanwhile
// waits for it. stop_prefetch() cancels the download and waits for the
// thread: call it before the editor plugin goes away.
void start_prefetch();
void stop_prefetch();

// Builds the open project's GDNC library for p_target and p_config
// (template_debug or template_release) at the absolute path p_library, with
// `gdnc build`, compiling in the per-build key p_key (empty: none). Its
// symbol files go into the absolute directory p_symbols (empty: none; see
// `gdnc build --symbols`). `p_options` are more `gdnc build` flags. The new library replaces the old one by rename, so an editor
// that has the old one loaded keeps its mapping. On failure the old library
// is gone (so stale code can never ship), and r_error holds the compiler's
// output.
bool build_library(const godot::String &p_toolchain, const godot::String &p_target, const godot::String &p_config, const godot::PackedByteArray &p_key, const godot::String &p_symbols, const godot::PackedStringArray &p_options, const godot::String &p_library, godot::String &r_error);

// The res:// path of the library the project's GDNC .gdextension names for
// p_target and p_config, or empty (with r_error) if there is none. p_feature
// is the tag that picks the file: "template" (exports), "editor_runtime" (a
// game the editor runs) or "editor_hint" (the editor itself).
godot::String library_path(const godot::String &p_target, const godot::String &p_config, godot::String &r_error, const godot::String &p_feature = "template");

} // namespace gdnc
