// GDNC toolchain lookup, download and builds. See gdnc_toolchain.h.

#include "gdnc_toolchain.h"

#include "gdnc_progress.h"

#include <godot_cpp/classes/config_file.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/editor_paths.hpp>
#include <godot_cpp/classes/editor_settings.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/gd_extension_manager.hpp>
#include <godot_cpp/classes/hashing_context.hpp>
#include <godot_cpp/classes/http_client.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/thread.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/tls_options.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <atomic>
#include <cstring>
#include <mutex>

using namespace godot;

namespace gdnc {

static const char *const PATH_SETTING = "gdnc/toolchain/path";
static const char *const URL_SETTING = "gdnc/toolchain/download_url";
// Each Godot version has a release, godot-<version>, holding the newest
// packs for it (.github/workflows/release.yml; requirements.md §10,
// versioning policy). The download URL setting is empty by default, which
// means that release, so the default follows the running Godot.
static const char *const RELEASES_URL = "https://github.com/anomaleigh/gdnc/releases/download/godot-";
static const int MAX_REDIRECTS = 5;
// A download gives up after this long without progress: an export waits
// for it, and a stalled connection never ends.
static const uint64_t STALL_MSEC = 30000;

// find_toolchain() runs for exports and Run Compiled (gdnc_progress.h) and on
// the prefetch thread: one at a time, so the cache is never written twice.
static std::mutex toolchain_mutex;
static Ref<Thread> prefetch_thread;
// Set when the editor closes: a download in progress gives up at once.
static std::atomic<bool> prefetch_stopping = false;

String target_for(const String &p_os, const String &p_arch) {
	if (p_os == "macOS" && (p_arch == "arm64" || p_arch == "x86_64" || p_arch == "universal")) {
		return "macos-" + p_arch;
	}
	if ((p_os == "Linux" || p_os == "Windows") && (p_arch == "arm64" || p_arch == "x86_64" || p_arch == "x86_32")) {
		return p_os.to_lower() + String("-") + p_arch;
	}
	if (p_os == "Linux" && p_arch == "arm32") {
		return "linux-arm32";
	}
	if (p_os == "Android" && (p_arch == "arm64" || p_arch == "arm32" || p_arch == "x86_64" || p_arch == "x86_32")) {
		return "android-" + p_arch;
	}
	// One .xcframework, for devices and simulators.
	if ((p_os == "iOS" || p_os == "visionOS") && p_arch == "arm64") {
		return p_os.to_lower();
	}
	return String();
}

PackedStringArray runtime_targets(const String &p_target) {
	// As BUNDLES in gdnc_cli.gd.
	if (p_target == "macos-universal") {
		return { "macos-arm64", "macos-x86_64" };
	}
	if (p_target == "ios" || p_target == "visionos") {
		return { p_target + String("-arm64"), p_target + String("-simulator-arm64") };
	}
	return { p_target };
}

static bool on_windows() {
	return OS::get_singleton()->get_name() == "Windows";
}

// The Godot version as tools/godot_version.py writes it:
// <major>.<minor>[.<patch>].<status>, as official builds print it.
static String godot_version() {
	const Dictionary version = Engine::get_singleton()->get_version_info();
	String number = String::num_int64(version["major"]) + "." + String::num_int64(version["minor"]);
	if (int64_t(version["patch"]) != 0) {
		number += "." + String::num_int64(version["patch"]);
	}
	return number + "." + String(version["status"]);
}

// The machines GDNC publishes a host pack for (.github/workflows/release.yml).
static String host_target() {
	const String target = target_for(OS::get_singleton()->get_name(), Engine::get_singleton()->get_architecture_name());
	return PackedStringArray({ "macos-arm64", "macos-x86_64", "linux-x86_64", "linux-arm64", "windows-x86_64", "windows-arm64" }).has(target) ? target : String();
}

// Pack names, as tools/package_toolchain.py writes them:
// gdnc-host-<version>-<host> and gdnc-runtime-<version>-<target>.
static String host_pack_name() {
	return "gdnc-host-" + godot_version() + "-" + host_target();
}

static String runtime_pack_name(const String &p_target) {
	return "gdnc-runtime-" + godot_version() + "-" + p_target;
}

static Ref<EditorSettings> settings() {
	return EditorInterface::get_singleton()->get_editor_settings();
}

void register_toolchain_settings() {
	const Ref<EditorSettings> editor_settings = settings();
	const char *const names[] = { PATH_SETTING, URL_SETTING };
	const char *const defaults[] = { "", "" };
	for (int i = 0; i < 2; i++) {
		if (!editor_settings->has_setting(names[i])) {
			editor_settings->set_setting(names[i], defaults[i]);
		}
		editor_settings->set_initial_value(names[i], defaults[i], false);
		Dictionary info;
		info["name"] = names[i];
		info["type"] = Variant::STRING;
		info["hint"] = i == 0 ? PROPERTY_HINT_GLOBAL_DIR : PROPERTY_HINT_NONE;
		editor_settings->add_property_info(info);
	}
}

static bool is_toolchain(const String &p_dir) {
	return FileAccess::file_exists(p_dir.path_join(on_windows() ? "gdnc.exe" : "gdnc")) && FileAccess::file_exists(p_dir.path_join("runtime/flags.json"));
}

// Where a toolchain folder keeps p_target's prebuilt runtime.
static String runtime_dir(const String &p_toolchain, const String &p_target) {
	return p_toolchain.path_join("runtime").path_join(p_target);
}

// Whether p_toolchain has p_target's runtime, built from the same source as
// the rest of the toolchain: its VERSION (written last) matches the
// toolchain's. Packs from different GDNC releases must never be mixed: the
// generated code would be compiled against one release's headers and linked
// with the other's runtime.
enum RuntimeState {
	RUNTIME_MISSING,
	RUNTIME_MISMATCHED,
	RUNTIME_MATCHING,
};

static RuntimeState runtime_state(const String &p_toolchain, const String &p_target) {
	const String version = runtime_dir(p_toolchain, p_target).path_join("VERSION");
	if (!FileAccess::file_exists(version)) {
		return RUNTIME_MISSING;
	}
	return FileAccess::get_file_as_string(version) == FileAccess::get_file_as_string(p_toolchain.path_join("VERSION")) ? RUNTIME_MATCHING : RUNTIME_MISMATCHED;
}

void remove_tree(const String &p_path) {
	if (DirAccess::dir_exists_absolute(p_path)) {
		for (const String &sub : DirAccess::get_directories_at(p_path)) {
			remove_tree(p_path.path_join(sub));
		}
		for (const String &file : DirAccess::get_files_at(p_path)) {
			DirAccess::remove_absolute(p_path.path_join(file));
		}
	}
	DirAccess::remove_absolute(p_path);
}

bool remove_library(const String &p_path) {
	// Only an Apple bundle is a folder; anything else named so is the
	// project's own, from a mistake in its .gdextension, and stays.
	if (DirAccess::dir_exists_absolute(p_path)) {
		const String extension = p_path.trim_suffix(".new").get_extension();
		if (extension != "xcframework" && extension != "framework") {
			return false;
		}
	}
	remove_tree(p_path);
	return true;
}

// Downloads p_url to the file p_dest, following redirects (GitHub release
// assets redirect to a storage host), never from HTTPS to plain HTTP: the
// checksum comes from the same server, so only TLS keeps both genuine.
// Blocks: exports wait for it; STALL_MSEC without progress fails it,
// and so does the editor closing (prefetch_stopping).
// p_report: the step's bytes go to set_progress_bytes() (a pack, not its
// checksum).
static bool download(String p_url, const String &p_dest, String &r_error, bool p_report = false) {
	const auto stalled = [](uint64_t p_since) { return prefetch_stopping || Time::get_singleton()->get_ticks_msec() - p_since > STALL_MSEC; };
	for (int redirects = 0; redirects <= MAX_REDIRECTS; redirects++) {
		const bool tls = p_url.begins_with("https://");
		if (!tls && !p_url.begins_with("http://")) {
			r_error = "unsupported URL " + p_url;
			return false;
		}
		String rest = p_url.substr(tls ? 8 : 7);
		const int slash = rest.find("/");
		String host = slash < 0 ? rest : rest.substr(0, slash);
		String path = slash < 0 ? String("/") : rest.substr(slash);
		int port = tls ? 443 : 80;
		if (host.contains(":")) {
			port = host.get_slice(":", 1).to_int();
			host = host.get_slice(":", 0);
		}

		Ref<HTTPClient> http;
		http.instantiate();
		if (http->connect_to_host(host, port, tls ? TLSOptions::client() : Ref<TLSOptions>()) != OK) {
			r_error = "cannot connect to " + host;
			return false;
		}
		const uint64_t connecting = Time::get_singleton()->get_ticks_msec();
		while ((http->get_status() == HTTPClient::STATUS_CONNECTING || http->get_status() == HTTPClient::STATUS_RESOLVING) && !stalled(connecting)) {
			http->poll();
			OS::get_singleton()->delay_msec(10);
		}
		if (http->get_status() != HTTPClient::STATUS_CONNECTED) {
			r_error = "cannot connect to " + host;
			return false;
		}
		http->request(HTTPClient::METHOD_GET, path, PackedStringArray({ "User-Agent: gdnc" }));
		const uint64_t requesting = Time::get_singleton()->get_ticks_msec();
		while (http->get_status() == HTTPClient::STATUS_REQUESTING && !stalled(requesting)) {
			http->poll();
			OS::get_singleton()->delay_msec(10);
		}
		if (!http->has_response()) {
			r_error = "no response from " + host;
			return false;
		}
		const int code = http->get_response_code();
		if (code >= 300 && code < 400) {
			const Dictionary headers = http->get_response_headers_as_dictionary();
			String location = headers.get("Location", headers.get("location", ""));
			if (location.begins_with("/")) {
				// A path on the same server (a relative reference, which HTTP allows).
				location = String(tls ? "https://" : "http://") + host + (port == (tls ? 443 : 80) ? String() : vformat(":%d", port)) + location;
			}
			if (tls && !location.begins_with("https://")) {
				r_error = "refusing a redirect from HTTPS to " + location;
				return false;
			}
			p_url = location;
			continue;
		}
		if (code != 200) {
			r_error = vformat("%s answered HTTP %d", p_url, code);
			return false;
		}
		Ref<FileAccess> file = FileAccess::open(p_dest, FileAccess::WRITE);
		if (file.is_null()) {
			r_error = "cannot write " + p_dest;
			return false;
		}
		const int64_t length = http->get_response_body_length(); // -1 when not announced.
		int64_t received = 0;
		uint64_t progress = Time::get_singleton()->get_ticks_msec();
		while (http->get_status() == HTTPClient::STATUS_BODY) {
			if (stalled(progress)) {
				r_error = "the download from " + host + " stalled";
				return false;
			}
			http->poll();
			const PackedByteArray chunk = http->read_response_body_chunk();
			if (chunk.is_empty()) {
				OS::get_singleton()->delay_msec(1);
			} else {
				file->store_buffer(chunk);
				received += chunk.size();
				progress = Time::get_singleton()->get_ticks_msec();
				if (p_report) {
					set_progress_bytes(received, MAX(length, int64_t(0)));
				}
			}
		}
		// A body that ends early leaves the connection failed, or short of
		// the announced length; either way the file is incomplete.
		const HTTPClient::Status status = http->get_status();
		if ((status != HTTPClient::STATUS_CONNECTED && status != HTTPClient::STATUS_DISCONNECTED) || (length >= 0 && received != length)) {
			r_error = "the download from " + host + " was cut off";
			return false;
		}
		return true;
	}
	r_error = "too many redirects for " + p_url;
	return false;
}

static String sha256_of_file(const String &p_path) {
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::READ);
	if (file.is_null()) {
		return String();
	}
	Ref<HashingContext> hash;
	hash.instantiate();
	hash->start(HashingContext::HASH_SHA256);
	while (file->get_position() < file->get_length()) {
		hash->update(file->get_buffer(1 << 20));
	}
	return hash->finish().hex_encode();
}

// Unpacks the zip p_zip into the new folder p_dest.
//
// ZIPReader finds each entry by name, scanning from the start of the archive,
// so reading every file of the host pack (11,000 files) took 90 seconds. This
// walks the central directory once instead. Packs are plain zips (stored or
// deflated entries, no zip64; tools/package_toolchain.py writes them).
static bool unzip(const String &p_zip, const String &p_dest, String &r_error) {
	const PackedByteArray data = FileAccess::get_file_as_bytes(p_zip);
	const int64_t size = data.size();
	const uint8_t *bytes = data.ptr();
	auto u16 = [&](int64_t p_at) { return uint32_t(bytes[p_at]) | uint32_t(bytes[p_at + 1]) << 8; };
	auto u32 = [&](int64_t p_at) { return u16(p_at) | u16(p_at + 2) << 16; };
	const String corrupt = "damaged toolchain archive: " + p_zip;

	// The end of central directory record: the last one, as a comment may follow it.
	int64_t end = size - 22;
	while (end >= 0 && u32(end) != 0x06054b50) {
		end--;
	}
	if (end < 0) {
		r_error = corrupt;
		return false;
	}
	const uint32_t count = u16(end + 10);
	int64_t at = u32(end + 16);
	for (uint32_t i = 0; i < count; i++) {
		if (at + 46 > size || u32(at) != 0x02014b50) {
			r_error = corrupt;
			return false;
		}
		const uint32_t method = u16(at + 10);
		const uint32_t crc = u32(at + 16);
		const uint32_t packed = u32(at + 20);
		const uint32_t unpacked = u32(at + 24);
		const uint32_t name_length = u16(at + 28);
		const int64_t local = u32(at + 42);
		if (at + 46 + name_length > size) {
			r_error = corrupt;
			return false;
		}
		const String entry = String::utf8((const char *)bytes + at + 46, name_length);
		at += 46 + name_length + u16(at + 30) + u16(at + 32);
		if (entry.ends_with("/")) {
			continue;
		}
		// Archive entries are relative; refuse any that would land outside p_dest.
		if (entry.begins_with("/") || entry.contains("..") || entry.contains(":")) {
			r_error = "unsafe path in toolchain archive: " + entry;
			return false;
		}
		if (local + 30 > size || u32(local) != 0x04034b50) {
			r_error = corrupt;
			return false;
		}
		const int64_t start = local + 30 + u16(local + 26) + u16(local + 28);
		if (start + packed > size) {
			r_error = corrupt;
			return false;
		}
		PackedByteArray contents;
		if (method == 0) {
			contents = data.slice(start, start + packed);
		} else if (method == 8 && unpacked > 0) {
			// Wrapped as gzip (header, the raw deflate data, CRC-32, size),
			// which the engine inflates; zlib then checks the CRC too.
			PackedByteArray gzip;
			gzip.resize(10 + packed + 8);
			uint8_t *out = gzip.ptrw();
			const uint8_t header[10] = { 0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 255 };
			memcpy(out, header, 10);
			memcpy(out + 10, bytes + start, packed);
			for (int k = 0; k < 4; k++) {
				out[10 + packed + k] = uint8_t(crc >> (8 * k));
				out[14 + packed + k] = uint8_t(unpacked >> (8 * k));
			}
			contents = gzip.decompress(unpacked, FileAccess::COMPRESSION_GZIP);
		} else if (method != 8) {
			r_error = vformat("unsupported compression in toolchain archive: %s", entry);
			return false;
		}
		if (contents.size() != int64_t(unpacked)) {
			r_error = corrupt;
			return false;
		}
		const String target = p_dest.path_join(entry);
		DirAccess::make_dir_recursive_absolute(target.get_base_dir());
		Ref<FileAccess> file = FileAccess::open(target, FileAccess::WRITE);
		if (file.is_null()) {
			r_error = "cannot write " + target;
			return false;
		}
		file->store_buffer(contents);
	}
	return true;
}

// Downloads the pack p_name (<p_name>.zip from the download URL), checks it
// against the .sha256 file published beside it, and unpacks it into p_dest,
// replacing whatever is there.
// Where packs are downloaded from, without a trailing slash.
static String download_base() {
	String base = OS::get_singleton()->get_environment("GDNC_DOWNLOAD_URL");
	if (base.is_empty()) {
		base = settings()->get_setting(URL_SETTING);
	}
	if (base.is_empty()) {
		base = RELEASES_URL + godot_version();
	}
	return base.trim_suffix("/");
}

// The SHA-256 an installed pack was checked against (install_pack()), kept
// in its folder so an update check can tell whether a newer one is out.
static const char *const PACK_CHECKSUM = "PACK.sha256";

static bool install_pack(const String &p_name, const String &p_dest, String &r_error) {
	const String url = download_base() + "/" + p_name + ".zip";
	const String parent = p_dest.get_base_dir();
	DirAccess::make_dir_recursive_absolute(parent);
	const String zip = parent.path_join(p_name + String(".zip"));
	const String sums = zip + String(".sha256");
	UtilityFunctions::print("GDNC: downloading ", url);
	set_progress("Downloading " + p_name);
	if (!download(url + String(".sha256"), sums, r_error) || !download(url, zip, r_error, true)) {
		DirAccess::remove_absolute(sums);
		DirAccess::remove_absolute(zip);
		r_error = "could not download " + p_name + ".zip: " + r_error + ". Set Editor Settings > " + PATH_SETTING + " to a local toolchain instead.";
		return false;
	}
	const String expected = FileAccess::get_file_as_string(sums).strip_edges().get_slice(" ", 0);
	const String actual = sha256_of_file(zip);
	DirAccess::remove_absolute(sums);
	if (expected.is_empty() || actual != expected) {
		DirAccess::remove_absolute(zip);
		r_error = "the downloaded " + p_name + ".zip is damaged (SHA-256 mismatch); try the export again.";
		return false;
	}
	// Unpacked beside p_dest and renamed into place, so an interrupted
	// unpack never looks like a complete pack.
	const String partial = p_dest + String(".partial");
	remove_tree(partial);
	UtilityFunctions::print("GDNC: unpacking ", p_name);
	set_progress("Unpacking " + p_name);
	const bool unpacked = unzip(zip, partial, r_error);
	DirAccess::remove_absolute(zip);
	if (!unpacked) {
		remove_tree(partial);
		r_error = "could not unpack " + p_name + ".zip: " + r_error;
		return false;
	}
	// Zip entries carry no permissions that ZIPReader applies. Set before
	// the rename, so an installed host pack is always runnable.
	if (!on_windows()) {
		for (const String &program : { String("gdnc"), String("zig/zig") }) {
			if (FileAccess::file_exists(partial.path_join(program))) {
				FileAccess::set_unix_permissions(partial.path_join(program), FileAccess::UNIX_READ_OWNER | FileAccess::UNIX_WRITE_OWNER | FileAccess::UNIX_EXECUTE_OWNER | FileAccess::UNIX_READ_GROUP | FileAccess::UNIX_EXECUTE_GROUP | FileAccess::UNIX_READ_OTHER | FileAccess::UNIX_EXECUTE_OTHER);
			}
		}
	}
	Ref<FileAccess> checksum = FileAccess::open(partial.path_join(PACK_CHECKSUM), FileAccess::WRITE);
	if (checksum.is_valid()) {
		checksum->store_string(expected);
		checksum.unref();
	}
	remove_tree(p_dest); // A damaged earlier install, if any: a rename cannot replace a folder.
	if (DirAccess::rename_absolute(partial, p_dest) != OK) {
		remove_tree(partial);
		r_error = "could not move " + p_name + " into " + p_dest + ".";
		return false;
	}
	UtilityFunctions::print("GDNC: installed ", p_name, " in ", p_dest);
	return true;
}

// GDNC_TOOLCHAIN or the path setting: a local toolchain, or empty.
static String local_toolchain() {
	const String local = OS::get_singleton()->get_environment("GDNC_TOOLCHAIN");
	return local.is_empty() ? String(settings()->get_setting(PATH_SETTING)) : local;
}

static String cache_dir() {
	return EditorInterface::get_singleton()->get_editor_paths()->get_data_dir().path_join("gdnc").path_join(host_pack_name());
}

// A newer release, downloaded complete by check_for_update() (UPDATE_READY
// written last) and waiting for the next export or Run Compiled to take its
// place: never while a build may be using the cache.
static String update_dir() {
	return EditorInterface::get_singleton()->get_editor_paths()->get_data_dir().path_join("gdnc").path_join("update").path_join(host_pack_name());
}

static const char *const UPDATE_READY = "UPDATE_READY";

static void apply_update(const String &p_cache) {
	const String update = update_dir();
	if (!FileAccess::file_exists(update.path_join(UPDATE_READY))) {
		return;
	}
	remove_tree(p_cache);
	if (DirAccess::rename_absolute(update, p_cache) != OK) {
		UtilityFunctions::push_warning("GDNC: could not move the newer GDNC release from ", update, " to ", p_cache, "; downloading it again.");
		remove_tree(update);
		return;
	}
	DirAccess::remove_absolute(p_cache.path_join(UPDATE_READY));
	UtilityFunctions::print("GDNC: now using the newer GDNC release");
}

static String find_toolchain_locked(const String &p_target, bool p_apply_update, String &r_error) {
	String local = local_toolchain();
	if (!local.is_empty()) {
		if (!is_toolchain(local)) {
			r_error = local + " (from GDNC_TOOLCHAIN or " + PATH_SETTING + ") is not a GDNC toolchain folder.";
			return String();
		}
		// A local folder is never added to: it holds the targets it is used for.
		for (const String &target : runtime_targets(p_target)) {
			switch (runtime_state(local, target)) {
				case RUNTIME_MATCHING:
					break;
				case RUNTIME_MISSING:
					r_error = local + " has no runtime for " + target + ": unpack " + runtime_pack_name(target) + ".zip into " + runtime_dir(local, target) + ".";
					return String();
				case RUNTIME_MISMATCHED:
					r_error = "the runtime in " + runtime_dir(local, target) + " is from a different GDNC release than " + local + ".";
					return String();
			}
		}
		return local;
	}
	if (host_target().is_empty()) {
		r_error = "GDNC has no toolchain for this machine.";
		return String();
	}
	const String cache = cache_dir();
	if (p_apply_update) {
		apply_update(cache);
	}
	// The host pack once, then each target's runtime the first time an
	// export needs it. A runtime from another release than the cached host
	// pack means a newer GDNC was published: everything is fetched again. A
	// second mismatch means the release is being published right now.
	for (int attempt = 0; attempt < 2; attempt++) {
		if (!is_toolchain(cache)) {
			if (!install_pack(host_pack_name(), cache, r_error)) {
				return String();
			}
			if (!is_toolchain(cache)) {
				r_error = host_pack_name() + ".zip does not hold a GDNC toolchain.";
				return String();
			}
		}
		bool matching = true;
		for (const String &target : runtime_targets(p_target)) {
			if (runtime_state(cache, target) == RUNTIME_MISSING && !install_pack(runtime_pack_name(target), runtime_dir(cache, target), r_error)) {
				return String();
			}
			matching = matching && runtime_state(cache, target) == RUNTIME_MATCHING;
		}
		if (matching) {
			return cache;
		}
		remove_tree(cache);
	}
	r_error = "the GDNC packs being downloaded are from different releases (one is probably being published); try the export again in a few minutes.";
	return String();
}

String find_toolchain(const String &p_target, String &r_error) {
	std::lock_guard<std::mutex> lock(toolchain_mutex);
	return find_toolchain_locked(p_target, true, r_error);
}

// The SHA-256 published beside p_name's zip, or empty with r_error.
static String published_checksum(const String &p_name, const String &p_folder, String &r_error) {
	DirAccess::make_dir_recursive_absolute(p_folder);
	const String file = p_folder.path_join(p_name + String(".zip.sha256"));
	const bool downloaded = download(download_base() + "/" + p_name + ".zip.sha256", file, r_error);
	const String checksum = downloaded ? FileAccess::get_file_as_string(file).strip_edges().get_slice(" ", 0) : String();
	DirAccess::remove_absolute(file);
	if (downloaded && checksum.is_empty()) {
		r_error = p_name + String(".zip.sha256 is empty");
	}
	return checksum;
}

// Whether the published packs differ from the cached ones (the host pack and
// each runtime in it); if so, downloads them all into update_dir(), where
// the next export finds them. Exports meanwhile use the cache: nothing here
// holds toolchain_mutex or writes to the cache.
static void check_for_update(const String &p_cache) {
	const String update = update_dir();
	if (FileAccess::file_exists(update.path_join(UPDATE_READY))) {
		return;
	}
	remove_tree(update); // An update the editor closed during.
	PackedStringArray targets;
	for (const String &target : DirAccess::get_directories_at(p_cache.path_join("runtime"))) {
		if (runtime_state(p_cache, target) == RUNTIME_MATCHING) {
			targets.push_back(target);
		}
	}
	String error;
	bool current = true;
	for (int64_t i = -1; i < targets.size() && current; i++) {
		const String name = i < 0 ? host_pack_name() : runtime_pack_name(targets[i]);
		const String folder = i < 0 ? p_cache : runtime_dir(p_cache, targets[i]);
		const String published = published_checksum(name, update.get_base_dir(), error);
		if (published.is_empty()) {
			UtilityFunctions::print_verbose("GDNC: could not check for a newer GDNC release: ", error);
			return;
		}
		current = published == FileAccess::get_file_as_string(folder.path_join(PACK_CHECKSUM));
	}
	if (current) {
		UtilityFunctions::print_verbose("GDNC: no newer GDNC release");
		return;
	}
	UtilityFunctions::print("GDNC: a newer GDNC release is out; downloading it in the background");
	bool complete = install_pack(host_pack_name(), update, error) && is_toolchain(update);
	for (int64_t i = 0; i < targets.size() && complete; i++) {
		complete = install_pack(runtime_pack_name(targets[i]), runtime_dir(update, targets[i]), error) && runtime_state(update, targets[i]) == RUNTIME_MATCHING;
	}
	if (!complete) {
		remove_tree(update);
		if (!prefetch_stopping) {
			UtilityFunctions::print("GDNC: could not download the newer GDNC release", error.is_empty() ? String(" (its packs are from different releases)") : ": " + error, "; the editor tries again when it next opens.");
		}
		return;
	}
	Ref<FileAccess> ready = FileAccess::open(update.path_join(UPDATE_READY), FileAccess::WRITE);
	if (ready.is_null()) {
		remove_tree(update);
		return;
	}
	ready.unref();
	UtilityFunctions::print("GDNC: the newer GDNC release is downloaded; the next export or Run Compiled uses it");
}

// Says once in the Output panel when the project's addon was built from
// other bridge sources than p_toolchain (BRIDGE, tools/package_toolchain.py;
// the addon's .gdextension records its own): a library the editor has loaded
// cannot replace itself, so the addon is updated by hand.
static void check_addon(const String &p_toolchain) {
	const String bridge = FileAccess::get_file_as_string(p_toolchain.path_join("BRIDGE")).strip_edges();
	for (const String &extension : GDExtensionManager::get_singleton()->get_loaded_extensions()) {
		Ref<ConfigFile> config;
		config.instantiate();
		if (config->load(extension) != OK || String(config->get_value("configuration", "entry_symbol", "")) != "gdnc_library_init") {
			continue;
		}
		const String own = config->get_value("gdnc", "bridge", "");
		// Either unknown: a development build, or packs from before BRIDGE.
		if (!bridge.is_empty() && !own.is_empty() && own != bridge) {
			UtilityFunctions::print("GDNC: this project's GDNC addon (", extension.get_base_dir(), ") is from another GDNC release than the toolchain. Download ",
					download_base(), "/gdnc-addon-", godot_version(), ".zip, replace the addon's folder with the one in it, and restart the editor.");
		}
		return;
	}
}

// Background downloads report through set_progress() (the Run Compiled
// button shows them); cleared when the prefetch thread ends, unless an
// export's window is showing its own step.
static void prefetch_work();

static void prefetch() {
	prefetch_work();
	if (!progress_window_open()) {
		set_progress(String());
	}
}

static void prefetch_work() {
	String error;
	String toolchain;
	{
		std::lock_guard<std::mutex> lock(toolchain_mutex);
		toolchain = find_toolchain_locked(host_target(), false, error);
	}
	if (toolchain.is_empty()) {
		if (!prefetch_stopping) {
			UtilityFunctions::push_warning("GDNC: could not download the toolchain in advance: ", error, " The next export tries again.");
		}
		return;
	}
	// A command-line export (CI) runs once and quits: an update downloaded
	// beside it would never be used, and it gets a newer release anyway when
	// it needs a target's runtime (find_toolchain()).
	for (const String &argument : OS::get_singleton()->get_cmdline_args()) {
		if (argument.begins_with("--export-")) {
			return;
		}
	}
	check_for_update(toolchain);
	const String update = update_dir();
	check_addon(FileAccess::file_exists(update.path_join(UPDATE_READY)) ? update : toolchain);
}

void start_prefetch() {
	if (prefetch_thread.is_valid() || host_target().is_empty() || !local_toolchain().is_empty()) {
		return;
	}
	// godot-cpp registers each engine singleton on its first lookup, which is
	// not thread-safe: look up here the one only the thread would use first.
	Time::get_singleton();
	prefetch_stopping = false;
	prefetch_thread.instantiate();
	prefetch_thread->start(callable_mp_static(&prefetch));
}

void stop_prefetch() {
	if (prefetch_thread.is_null()) {
		return;
	}
	prefetch_stopping = true;
	prefetch_thread->wait_to_finish();
	prefetch_thread.unref();
	prefetch_stopping = false;
}

String library_folder_error(const String &p_library) {
	return p_library + String(" is a folder: the project's .gdextension must name a library file (or an .xcframework) there.");
}

bool build_library(const String &p_toolchain, const String &p_target, const String &p_config, const PackedByteArray &p_key, const String &p_symbols, const PackedStringArray &p_options, const String &p_library, String &r_error) {
	// An .xcframework (iOS, visionOS) is a folder.
	String temporary = p_library + String(".new");
	if (!remove_library(p_library) || !remove_library(temporary)) {
		r_error = library_folder_error(p_library);
		return false;
	}
	PackedStringArray args({ "--headless", "--path", ProjectSettings::get_singleton()->globalize_path("res://"),
			"--script", p_toolchain.path_join("gdnc_cli.gd"), "--",
			"build", "--toolchain", p_toolchain, "--target", p_target, "--config", p_config });
	if (!p_key.is_empty()) {
		args.append_array({ "--key", p_key.hex_encode() });
	}
	if (!p_symbols.is_empty()) {
		args.append_array({ "--symbols", p_symbols });
	}
	args.append_array(p_options);
	args.push_back(temporary);
	Array output;
	const int code = OS::get_singleton()->execute(p_toolchain.path_join(on_windows() ? "gdnc.exe" : "gdnc"), args, output, true);
	String text;
	for (const Variant &chunk : output) {
		text += String(chunk);
	}
	// Godot exits with 0 when a --script fails to load, so also require the
	// success line `gdnc build` prints.
	if (code != 0 || !(FileAccess::file_exists(temporary) || DirAccess::dir_exists_absolute(temporary)) || !text.contains("gdnc: built")) {
		remove_library(temporary);
		// The compiler's own lines: errors name res:// files.
		PackedStringArray lines;
		for (const String &line : text.split("\n", false)) {
			if (line.begins_with("gdnc") || line.contains("res://") || line.contains("error")) {
				lines.push_back(line);
			}
		}
		r_error = String("\n").join(lines.is_empty() ? text.split("\n", false) : lines);
		return false;
	}
	if (DirAccess::rename_absolute(temporary, p_library) != OK) {
		r_error = "cannot move the new library to " + p_library;
		return false;
	}
	// What the compiler says about a build that worked: which names a
	// release build keeps and why, and its warnings (docs/exporting.md).
	for (const String &line : text.split("\n", false)) {
		if (line.begins_with("gdnc: names:") || line.begins_with("gdnc: warning:")) {
			UtilityFunctions::print("GDNC: ", line.trim_prefix("gdnc: "));
		}
	}
	return true;
}

String library_path(const String &p_target, const String &p_config, String &r_error, const String &p_feature) {
	// The key in the .gdextension's [libraries]: platform, debug or release,
	// and the architecture except for Apple's platforms, whose one library
	// may hold several (tests/projects/*/bin/gdnc.gdextension). The addon's
	// .gdextension (tools/package_addon.py) adds a feature tag, so that the
	// editor, a game the editor runs, and exports each load their own file:
	// macos.editor_hint, macos.editor_runtime, macos.template.debug.
	const String platform = p_target.get_slice("-", 0);
	const String arch = platform == "macos" || platform == "ios" || platform == "visionos" ? String() : String(".") + p_target.get_slice("-", 1);
	const String build = p_config == "template_debug" ? ".debug" : ".release";
	const String key = platform + build + arch;
	const String tagged = platform + String(".") + p_feature + (p_feature == "template" ? build : String()) + arch;
	for (const String &extension : GDExtensionManager::get_singleton()->get_loaded_extensions()) {
		Ref<ConfigFile> config;
		config.instantiate();
		if (config->load(extension) != OK || String(config->get_value("configuration", "entry_symbol", "")) != "gdnc_library_init") {
			continue;
		}
		String library = config->get_value("libraries", tagged, config->get_value("libraries", key, ""));
		if (library.is_empty()) {
			r_error = extension + String(" lists no library for ") + key + ".";
			return String();
		}
		return library.is_relative_path() ? extension.get_base_dir().path_join(library) : library;
	}
	r_error = "the project has no GDNC .gdextension loaded.";
	return String();
}

} // namespace gdnc
