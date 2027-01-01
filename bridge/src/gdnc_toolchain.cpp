// GDNC toolchain lookup, download and builds. See gdnc_toolchain.h.

#include "gdnc_toolchain.h"

#include "class_info.h"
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
#include <cerrno>
#include <cstring>
#include <mutex>
#include <string>

#include <fcntl.h>
#ifdef _WIN32
#include <io.h>
#include <share.h>
#include <sys/locking.h>
#include <sys/stat.h>
#else
#include <csignal>
#include <sys/file.h>
#include <unistd.h>
#endif
#include <thread>

using namespace godot;

namespace gdnc {

static const char *const PATH_SETTING = "gdnc/toolchain/path";
static const char *const URL_SETTING = "gdnc/toolchain/download_url";
// The emsdk folder web exports build with (gdnc_cli.gd, _find_emscripten()).
static const char *const EMSCRIPTEN_SETTING = "gdnc/web/emscripten_path";
// Each Godot version has a release, godot-<version>, holding the newest
// packs for it (.github/workflows/release.yml; requirements.md §10,
// versioning policy). The download URL setting is empty by default, which
// means that release, so the default follows the running Godot.
static const char *const RELEASES_URL = "https://github.com/anomaleigh/gdnc/releases/download/godot-";
static const int MAX_REDIRECTS = 5;
// A download gives up after this long without progress: an export waits
// for it, and a stalled connection never ends.
static const uint64_t STALL_MSEC = 30000;
// A compiler still running this long after Cancel is ended: `gdnc build`
// stops between compiler runs (--stop-file), and one stuck anywhere else
// would keep the export waiting for good. Ending it is safe: objects and
// the library are written to temporary files and renamed when complete,
// and the next build takes over the build lock it held.
static const uint64_t BUILD_KILL_MSEC = 10000;

// find_toolchain() runs for exports and Run Compiled (gdnc_progress.h) and on
// the prefetch thread: one at a time, so the cache is never written twice.
static std::mutex toolchain_mutex;
static Ref<Thread> prefetch_thread;
// Set when the editor closes: a download in progress gives up at once.
static std::atomic<bool> prefetch_stopping = false;
// Whether this editor's background download holds the ToolchainLock, so
// that an export waiting for it says whose it waits for.
static thread_local bool on_prefetch_thread = false;
static std::atomic<bool> prefetch_holds_lock = false;

static bool try_lock(int p_fd) {
#ifdef _WIN32
	_lseek(p_fd, 0, SEEK_SET);
	return _locking(p_fd, _LK_NBLCK, 1) == 0;
#else
	return flock(p_fd, LOCK_EX | LOCK_NB) == 0;
#endif
}

ToolchainLock::ToolchainLock(const std::atomic<bool> *p_stop) {
	if (p_stop == nullptr) {
		p_stop = work_cancel_flag(); // The progress window's Cancel, on its work's thread.
	}
	const String path = EditorInterface::get_singleton()->get_editor_paths()->get_data_dir().path_join("gdnc").path_join("toolchain.lock");
	DirAccess::make_dir_recursive_absolute(path.get_base_dir());
	// Not inherited: the compiler a build runs would hold it after a crash.
#ifdef _WIN32
	if (_wsopen_s(&fd, reinterpret_cast<const wchar_t *>(path.utf16().get_data()), _O_RDWR | _O_CREAT | _O_NOINHERIT | _O_BINARY, _SH_DENYNO, _S_IREAD | _S_IWRITE) != 0) {
		fd = -1;
	}
#else
	fd = open(path.utf8().get_data(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
#endif
	if (fd < 0) {
		return;
	}
	bool told = false;
	while (!try_lock(fd)) {
		if (p_stop != nullptr && *p_stop) {
			return;
		}
		if (!told) {
			const String whose = prefetch_holds_lock ? "GDNC's background download" : "another Godot editor's GDNC export or download";
			UtilityFunctions::print("GDNC: waiting for ", whose, " to finish");
			set_progress("Waiting for " + whose);
			told = true;
		}
		OS::get_singleton()->delay_usec(200000);
	}
	locked = true;
	if (on_prefetch_thread) {
		background = true;
		prefetch_holds_lock = true;
	}
}

ToolchainLock::~ToolchainLock() {
	if (background) {
		prefetch_holds_lock = false;
	}
	if (fd < 0) {
		return;
	}
#ifdef _WIN32
	if (locked) {
		_lseek(fd, 0, SEEK_SET);
		_locking(fd, _LK_UNLCK, 1);
	}
	_close(fd);
#else
	close(fd); // Releases the flock().
#endif
}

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
	if (p_os == "Web" && (p_arch == "threads" || p_arch == "nothreads")) {
		return "web-" + p_arch;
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

// GDNC_TOOLCHAIN and GDNC_DOWNLOAD_URL, read once on the main thread
// (register_toolchain_settings()): the prefetch thread reading the
// environment while Run Compiled sets GDNC_RUN_COMPILED in it
// (GDNCEditorPlugin::start_compiled()) is undefined behaviour in the C
// library. UTF-8 in std::string: a godot::String cannot be built before the
// library initializes, nor destroyed after.
static std::string environment_toolchain;
static std::string environment_download_url;
// GDNC_CANCEL_BUILD_AFTER_MSEC, for tests (tools/phase5_check.py): a build
// cancels itself this long after the compiler starts, as Cancel would, in
// a headless export with no progress window. 0: never.
static uint64_t environment_cancel_after = 0;
// The loaded GDNC addon's bridge digest ([gdnc] bridge in its .gdextension)
// and folder, read with them.
static std::string addon_bridge;
static std::string addon_folder;

// Whether the toolchain p_toolchain was built from the loaded addon's bridge
// sources (BRIDGE, tools/package_toolchain.py). Either unknown (a
// development build, or packs from before BRIDGE) counts as matching.
static bool addon_matches(const String &p_toolchain) {
	const String bridge = FileAccess::get_file_as_string(p_toolchain.path_join("BRIDGE")).strip_edges();
	return bridge.is_empty() || addon_bridge.empty() || bridge == String::utf8(addon_bridge.c_str());
}

void register_toolchain_settings() {
	environment_toolchain = OS::get_singleton()->get_environment("GDNC_TOOLCHAIN").utf8().get_data();
	environment_download_url = OS::get_singleton()->get_environment("GDNC_DOWNLOAD_URL").utf8().get_data();
	const int64_t cancel_after = OS::get_singleton()->get_environment("GDNC_CANCEL_BUILD_AFTER_MSEC").to_int();
	environment_cancel_after = cancel_after > 0 ? uint64_t(cancel_after) : 0;
	for (const String &extension : GDExtensionManager::get_singleton()->get_loaded_extensions()) {
		Ref<ConfigFile> config;
		config.instantiate();
		if (config->load(extension) == OK && String(config->get_value("configuration", "entry_symbol", "")) == "gdnc_library_init") {
			addon_bridge = String(config->get_value("gdnc", "bridge", "")).utf8().get_data();
			addon_folder = extension.get_base_dir().utf8().get_data();
			break;
		}
	}
	const Ref<EditorSettings> editor_settings = settings();
	for (const char *name : { PATH_SETTING, URL_SETTING, EMSCRIPTEN_SETTING }) {
		if (!editor_settings->has_setting(name)) {
			editor_settings->set_setting(name, "");
		}
		editor_settings->set_initial_value(name, "", false);
		Dictionary info;
		info["name"] = name;
		info["type"] = Variant::STRING;
		info["hint"] = name == URL_SETTING ? PROPERTY_HINT_NONE : PROPERTY_HINT_GLOBAL_DIR;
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
	const Ref<DirAccess> dir = DirAccess::dir_exists_absolute(p_path) ? DirAccess::open(p_path) : Ref<DirAccess>();
	if (dir.is_valid()) {
		dir->set_include_hidden(true); // .build-id, .DS_Store: one left keeps the folder.
		for (const String &sub : dir->get_directories()) {
			remove_tree(p_path.path_join(sub));
		}
		for (const String &file : dir->get_files()) {
			DirAccess::remove_absolute(p_path.path_join(file));
		}
	}
	DirAccess::remove_absolute(p_path);
}

// Takes the folder p_path out of use in one step, renamed aside and then
// removed, so a removal stopped partway (a file another program holds open,
// as on Windows) never leaves a half-deleted toolchain where a whole one is
// looked for. False, leaving it whole, if it could not be moved. What could
// not be removed is left as <p_path>.old.<pid>, which
// remove_discarded() retries.
static bool discard_tree(const String &p_path) {
	if (!DirAccess::dir_exists_absolute(p_path)) {
		return true;
	}
	const String aside = p_path + vformat(".old.%d", OS::get_singleton()->get_process_id());
	remove_tree(aside);
	if (DirAccess::rename_absolute(p_path, aside) != OK) {
		return false;
	}
	remove_tree(aside);
	return true;
}

// What discard_tree() could not remove beside p_path, by any editor. Call
// with the ToolchainLock held: nothing else uses them then.
static void remove_discarded(const String &p_path) {
	const String folder = p_path.get_base_dir();
	// Listing a missing folder prints an engine error.
	if (!DirAccess::dir_exists_absolute(folder)) {
		return;
	}
	for (const String &name : DirAccess::get_directories_at(folder)) {
		if (name.begins_with(p_path.get_file() + ".old.")) {
			remove_tree(folder.path_join(name));
		}
	}
}

// Whether p_path holds p_size bytes once closed: a full disk can fail a
// write only when the file is flushed, which reports nothing.
static bool written_in_full(const String &p_path, int64_t p_size) {
	const Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::READ);
	return file.is_valid() && int64_t(file->get_length()) == p_size;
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
// checksum). HTTPClient rather than the HTTPRequest node: this runs on
// worker threads, outside the scene tree, and HTTPRequest follows a
// redirect from HTTPS to plain HTTP.
static bool download(String p_url, const String &p_dest, String &r_error, bool p_report = false) {
	const auto stalled = [](uint64_t p_since) { return prefetch_stopping || work_cancelled() || Time::get_singleton()->get_ticks_msec() - p_since > STALL_MSEC; };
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
		// The editor's proxy, as Godot's asset library sets it
		// (setup_http_request() in asset_library_editor_plugin.cpp); an
		// empty host is none.
		const String proxy_host = settings()->get_setting("network/http_proxy/host");
		const int proxy_port = settings()->get_setting("network/http_proxy/port");
		http->set_http_proxy(proxy_host, proxy_port);
		http->set_https_proxy(proxy_host, proxy_port);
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
				if (!file->store_buffer(chunk)) {
					r_error = "cannot write " + p_dest + " (is the disk full?)";
					return false;
				}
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
		file.unref();
		if (!written_in_full(p_dest, received)) {
			r_error = "cannot write " + p_dest + " (is the disk full?)";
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
		const PackedByteArray chunk = file->get_buffer(1 << 20);
		// A read that fails (a disk gone) moves the position no further:
		// without this the loop never ended, and Cancel could not stop it.
		// Empty, the caller reports the download as damaged.
		if (chunk.is_empty()) {
			return String();
		}
		hash->update(chunk);
	}
	return hash->finish().hex_encode();
}

// Unpacks the zip p_zip into the new folder p_dest; stops, failing, if the
// editor closes (prefetch_stopping).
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
		// The editor closing stops an unpack as it stops a download, rather
		// than holding the editor open until the pack is out.
		if (prefetch_stopping || work_cancelled()) {
			r_error = prefetch_stopping ? "stopped: the editor is closing" : "cancelled";
			return false;
		}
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
		const bool stored = file->store_buffer(contents);
		file.unref();
		if (!stored || !written_in_full(target, contents.size())) {
			r_error = "cannot write " + target + " (is the disk full?)";
			return false;
		}
	}
	return true;
}

// Downloads the pack p_name (<p_name>.zip from the download URL), checks it
// against the .sha256 file published beside it, and unpacks it into p_dest,
// replacing whatever is there.
// Where packs are downloaded from, without a trailing slash.
static String download_base() {
	String base = String::utf8(environment_download_url.c_str());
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
	DirAccess::make_dir_recursive_absolute(p_dest.get_base_dir());
	// Beside p_dest, which is this process's own (ToolchainLock, or a
	// staging folder: check_for_update()).
	const String zip = p_dest + String(".zip");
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
	// A damaged earlier install, if any: a rename cannot replace a folder.
	if (!discard_tree(p_dest) || DirAccess::rename_absolute(partial, p_dest) != OK) {
		remove_tree(partial);
		r_error = "could not move " + p_name + " into " + p_dest + ".";
		return false;
	}
	UtilityFunctions::print("GDNC: installed ", p_name, " in ", p_dest);
	return true;
}

// GDNC_TOOLCHAIN or the path setting: a local toolchain, or empty.
static String local_toolchain() {
	const String local = String::utf8(environment_toolchain.c_str());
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
	if (!addon_matches(update)) {
		// Exports keep the release the addon is from until it is updated
		// (check_addon() said how): another bridge may hand the compiler
		// other options, or expect other files.
		return;
	}
	if (!discard_tree(p_cache)) {
		UtilityFunctions::push_warning("GDNC: could not replace ", p_cache, " with the newer GDNC release (a file in it is in use); the next export tries again.");
		return;
	}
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
	remove_discarded(cache);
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
		if (!discard_tree(cache)) {
			r_error = "cannot replace " + cache + " with the newer GDNC release (a file in it is in use); close other programs using it and export again.";
			return String();
		}
	}
	r_error = "the GDNC packs being downloaded are from different releases (one is probably being published); try the export again in a few minutes.";
	return String();
}

String find_toolchain(const PackedStringArray &p_targets, String &r_error) {
	// Cancelled while waiting for the ToolchainLock, which is then not held:
	// another editor may be building from the cache this would change.
	if (work_cancelled()) {
		r_error = "cancelled";
		return String();
	}
	// Waiting for the background download, if it runs, unless cancelled
	// (which leaves the download running).
	std::unique_lock<std::mutex> lock(toolchain_mutex, std::defer_lock);
	while (!lock.try_lock()) {
		if (work_cancelled()) {
			r_error = "cancelled";
			return String();
		}
		OS::get_singleton()->delay_usec(100000);
	}
	// A newer release only before the first: every target of an export
	// from the same one.
	String toolchain;
	for (int64_t i = 0; i < p_targets.size(); i++) {
		const String found = find_toolchain_locked(p_targets[i], i == 0, r_error);
		if (found.is_empty()) {
			return String();
		}
		if (!toolchain.is_empty() && found != toolchain) {
			r_error = "the GDNC toolchain changed during the export; try the export again.";
			return String();
		}
		toolchain = found;
	}
	return toolchain;
}

// The SHA-256 published beside p_name's zip, or empty with r_error.
static String published_checksum(const String &p_name, const String &p_folder, String &r_error) {
	DirAccess::make_dir_recursive_absolute(p_folder);
	const String file = p_folder.path_join(p_name + vformat(".%d.zip.sha256", OS::get_singleton()->get_process_id()));
	const bool downloaded = download(download_base() + "/" + p_name + ".zip.sha256", file, r_error);
	const String checksum = downloaded ? FileAccess::get_file_as_string(file).strip_edges().get_slice(" ", 0) : String();
	DirAccess::remove_absolute(file);
	if (downloaded && checksum.is_empty()) {
		r_error = p_name + String(".zip.sha256 is empty");
	}
	return checksum;
}

// How old a staging folder of check_for_update() must be before another
// editor counts it as left by an editor closed during its download.
static const uint64_t STALE_STAGING_SECONDS = 24 * 3600;

// Whether the published packs differ from the newest ones here (the host
// pack and each runtime in it): an update waiting in update_dir() if there
// is one, else the cache. If so, downloads them all into a staging folder of
// this process's own (other editors may be downloading too), then moves it
// into update_dir() in place of the one it was compared with, where the next
// export finds it. Exports meanwhile use the cache: the ToolchainLock is
// held only to read the cache and to move the update into place.
static void check_for_update(const String &p_cache) {
	const String update = update_dir();
	const String staging = update + vformat(".%d", OS::get_singleton()->get_process_id());
	PackedStringArray targets;
	PackedStringArray cached; // The checksum of each pack: the host's, then each target's runtime's.
	// A waiting update is never applied while the addon is from another
	// release (apply_update()): compared with the cache instead, a newer
	// release than it would never be found.
	bool waiting = false;
	{
		const ToolchainLock lock(&prefetch_stopping);
		if (prefetch_stopping) {
			return;
		}
		waiting = FileAccess::file_exists(update.path_join(UPDATE_READY));
		const String newest = waiting ? update : p_cache;
		// Staging folders and checksums (published_checksum()) of editors
		// closed during their download.
		const String folder = update.get_base_dir();
		const auto stale = [&](const String &p_path, bool p_own) {
			return p_own || Time::get_singleton()->get_unix_time_from_system() - FileAccess::get_modified_time(p_path) > STALE_STAGING_SECONDS;
		};
		// Listing a missing folder prints an engine error (the first start
		// has no update folder yet).
		const bool staged = DirAccess::dir_exists_absolute(folder);
		for (const String &name : staged ? DirAccess::get_directories_at(folder) : PackedStringArray()) {
			const String path = folder.path_join(name);
			if (name.begins_with(update.get_file() + ".") && stale(path, path == staging)) {
				remove_tree(path);
			}
		}
		for (const String &name : staged ? DirAccess::get_files_at(folder) : PackedStringArray()) {
			const String path = folder.path_join(name);
			if (name.ends_with(".zip.sha256") && stale(path, name.ends_with(vformat(".%d.zip.sha256", OS::get_singleton()->get_process_id())))) {
				DirAccess::remove_absolute(path);
			}
		}
		const String runtimes = newest.path_join("runtime");
		for (const String &target : DirAccess::dir_exists_absolute(runtimes) ? DirAccess::get_directories_at(runtimes) : PackedStringArray()) {
			// Not one install_pack() or discard_tree() left (`<target>.partial`, `.old.<pid>`).
			if (!target.contains(".") && runtime_state(newest, target) == RUNTIME_MATCHING) {
				targets.push_back(target);
			}
		}
		cached.push_back(FileAccess::get_file_as_string(newest.path_join(PACK_CHECKSUM)));
		for (const String &target : targets) {
			cached.push_back(FileAccess::get_file_as_string(runtime_dir(newest, target).path_join(PACK_CHECKSUM)));
		}
	}
	String error;
	bool current = true;
	for (int64_t i = -1; i < targets.size() && current; i++) {
		const String name = i < 0 ? host_pack_name() : runtime_pack_name(targets[i]);
		const String published = published_checksum(name, update.get_base_dir(), error);
		if (published.is_empty()) {
			UtilityFunctions::print_verbose("GDNC: could not check for a newer GDNC release: ", error);
			return;
		}
		current = published == cached[i + 1];
	}
	if (current) {
		UtilityFunctions::print_verbose("GDNC: no newer GDNC release");
		return;
	}
	UtilityFunctions::print("GDNC: a newer GDNC release is out; downloading it in the background");
	bool complete = install_pack(host_pack_name(), staging, error) && is_toolchain(staging);
	for (int64_t i = 0; i < targets.size() && complete; i++) {
		complete = install_pack(runtime_pack_name(targets[i]), runtime_dir(staging, targets[i]), error) && runtime_state(staging, targets[i]) == RUNTIME_MATCHING;
	}
	if (complete) {
		Ref<FileAccess> ready = FileAccess::open(staging.path_join(UPDATE_READY), FileAccess::WRITE);
		complete = ready.is_valid();
	}
	if (!complete) {
		remove_tree(staging);
		if (!prefetch_stopping) {
			UtilityFunctions::print("GDNC: could not download the newer GDNC release", error.is_empty() ? String(" (its packs are from different releases)") : ": " + error, "; the editor tries again when it next opens.");
		}
		return;
	}
	{
		const ToolchainLock lock(&prefetch_stopping);
		// Another editor's is there unless it is the one compared with (or the editor is closing).
		const bool replaceable = !FileAccess::file_exists(update.path_join(UPDATE_READY)) ||
				(waiting && FileAccess::get_file_as_string(update.path_join(PACK_CHECKSUM)) == cached[0]);
		if (prefetch_stopping || !replaceable) {
			remove_tree(staging);
			return;
		}
		// An incomplete one from an older GDNC, if any.
		if (!discard_tree(update) || DirAccess::rename_absolute(staging, update) != OK) {
			remove_tree(staging);
			return;
		}
	}
	UtilityFunctions::print("GDNC: the newer GDNC release is downloaded; the next export or Run Compiled uses it");
}

// Says once in the Output panel when the project's addon was built from
// other bridge sources than p_toolchain (BRIDGE, tools/package_toolchain.py;
// the addon's .gdextension records its own): a library the editor has loaded
// cannot replace itself, so the addon is updated by hand.
// Where check_addon() found the addon outdated: the toolchain it compared
// with (its BRIDGE), set before addon_outdated_flag.
static std::string outdated_against;
static std::atomic<bool> addon_outdated_flag{ false };

static String manual_addon_update() {
	return "To update it by hand, download " + download_base() + "/gdnc-addon-" + godot_version() + ".zip, replace the addon's folder with the one inside it, and restart the editor.";
}

static void check_addon(const String &p_toolchain) {
	if (!addon_matches(p_toolchain)) {
		UtilityFunctions::print("GDNC: a new version of the GDNC addon (", String::utf8(addon_folder.c_str()), ") is ready. ", manual_addon_update());
		outdated_against = p_toolchain.utf8().get_data();
		addon_outdated_flag.store(true, std::memory_order_release);
	}
}

bool addon_outdated() {
	return addon_outdated_flag.load(std::memory_order_acquire);
}

// What a file of the addon becomes when update_addon() replaces it: a
// loaded library can be renamed (on Windows too), not overwritten or
// deleted. Removed once it can be (remove_replaced_addon_files()).
static const char *const REPLACED_SUFFIX = ".gdnc-replaced";

// p_folder's files, recursively, as paths relative to it.
static void list_files(const String &p_folder, const String &p_prefix, PackedStringArray &r_files) {
	for (const String &file : DirAccess::get_files_at(p_folder.path_join(p_prefix))) {
		r_files.push_back(p_prefix.path_join(file));
	}
	for (const String &sub : DirAccess::get_directories_at(p_folder.path_join(p_prefix))) {
		list_files(p_folder, p_prefix.path_join(sub), r_files);
	}
}

// A file set aside is removed once its replacement is there; one without
// (an update whose rollback could not put it back) is put back instead.
void remove_replaced_addon_files() {
	const String addon = ProjectSettings::get_singleton()->globalize_path(String::utf8(addon_folder.c_str()));
	if (addon_folder.empty() || !DirAccess::dir_exists_absolute(addon)) {
		return;
	}
	PackedStringArray files;
	list_files(addon, "", files);
	for (const String &file : files) {
		if (file.ends_with(REPLACED_SUFFIX)) {
			const String replaced = addon.path_join(file);
			const String original = replaced.substr(0, replaced.length() - String(REPLACED_SUFFIX).length());
			if (FileAccess::file_exists(original)) {
				DirAccess::remove_absolute(replaced);
			} else {
				DirAccess::rename_absolute(replaced, original);
			}
		}
	}
}

static bool replace_addon(String &r_error, bool &r_changed) {
	const String addon = ProjectSettings::get_singleton()->globalize_path(String::utf8(addon_folder.c_str()));
	if (addon_folder.empty() || !DirAccess::dir_exists_absolute(addon) || !addon_outdated()) {
		r_error = "the addon's folder is not known.";
		return false;
	}
	// Downloaded, checked against its published SHA-256 and unpacked where
	// nothing reads it: the project changes only once all of it is there.
	const String staging = EditorInterface::get_singleton()->get_editor_paths()->get_data_dir().path_join("gdnc").path_join(vformat("addon.%d", OS::get_singleton()->get_process_id()));
	remove_tree(staging);
	if (!install_pack("gdnc-addon-" + godot_version(), staging, r_error)) {
		return false;
	}
	const String source = staging.path_join("addons").path_join("gdnc");
	const String bridge = FileAccess::get_file_as_string(String::utf8(outdated_against.c_str()).path_join("BRIDGE")).strip_edges();
	Ref<ConfigFile> config;
	config.instantiate();
	if (config->load(source.path_join("gdnc.gdextension")) != OK || String(config->get_value("gdnc", "bridge", "")) != bridge) {
		remove_tree(staging);
		r_error = "the published addon is not from the toolchain's release (one may be being published now).";
		return false;
	}
	PackedStringArray files;
	list_files(source, "", files);
	// Each file the new addon has: the old one set aside, then the new one
	// copied in (the editor data folder may be on another disk). On any
	// failure, everything goes back as it was.
	PackedStringArray set_aside;
	PackedStringArray placed;
	PackedStringArray made_folders; // Deepest last.
	bool done = true;
	for (const String &file : files) {
		const String path = addon.path_join(file);
		if (FileAccess::file_exists(path)) {
			DirAccess::remove_absolute(path + String(REPLACED_SUFFIX));
			if (DirAccess::rename_absolute(path, path + String(REPLACED_SUFFIX)) != OK) {
				r_error = "could not set " + path + " aside.";
				done = false;
				break;
			}
			set_aside.push_back(path);
		}
	}
	for (int i = 0; done && i < files.size(); i++) {
		const String path = addon.path_join(files[i]);
		PackedStringArray missing;
		for (String folder = path.get_base_dir(); !DirAccess::dir_exists_absolute(folder); folder = folder.get_base_dir()) {
			missing.insert(0, folder);
		}
		made_folders.append_array(missing);
		DirAccess::make_dir_recursive_absolute(path.get_base_dir());
		// Listed first: a copy that fails may leave part of the file.
		placed.push_back(path);
		if (DirAccess::copy_absolute(source.path_join(files[i]), path) != OK) {
			r_error = "could not write " + path + ".";
			done = false;
			break;
		}
	}
	if (!done) {
		PackedStringArray kept;
		for (const String &path : placed) {
			if (FileAccess::file_exists(path) && DirAccess::remove_absolute(path) != OK) {
				kept.push_back(path);
			}
		}
		for (int i = made_folders.size() - 1; i >= 0; i--) {
			DirAccess::remove_absolute(made_folders[i]); // Only if empty.
		}
		// A new file that could not be removed is reported; its old copy
		// stays set aside.
		PackedStringArray not_restored = kept;
		for (const String &path : set_aside) {
			if (!FileAccess::file_exists(path) && DirAccess::rename_absolute(path + String(REPLACED_SUFFIX), path) != OK) {
				not_restored.push_back(path);
			}
		}
		r_changed = !not_restored.is_empty();
		if (r_changed) {
			// The editor's next start puts back what it can (remove_replaced_addon_files()).
			r_error += " These files could not be put back as they were: " + String(", ").join(not_restored) + " (the old ones are beside them, ending in " + String(REPLACED_SUFFIX) + "; the editor puts back the missing ones when it next starts).";
		}
	}
	remove_tree(staging);
	if (done) {
		remove_replaced_addon_files(); // Not a loaded library on Windows: the next start removes those.
		UtilityFunctions::print("GDNC: updated the addon (", String::utf8(addon_folder.c_str()), "); restarting the editor");
	}
	return done;
}

bool update_addon() {
	String error;
	bool changed = false;
	if (replace_addon(error, changed)) {
		return true;
	}
	UtilityFunctions::push_warning("GDNC: could not update the addon: ", error, changed ? " " : " Nothing was changed. ", manual_addon_update());
	return false;
}

// Background downloads report through set_progress() as the background
// step (the Run Compiled button shows it); cleared when the thread ends.
static void prefetch_work();

static void prefetch() {
	on_prefetch_thread = true;
	set_background_progress();
	prefetch_work();
	set_progress(String());
}

static void prefetch_work() {
	String error;
	String toolchain;
	{
		const ToolchainLock lock(&prefetch_stopping);
		if (prefetch_stopping) {
			return;
		}
		std::lock_guard<std::mutex> mutex(toolchain_mutex);
		toolchain = find_toolchain_locked(host_target(), false, error);
	}
	if (toolchain.is_empty()) {
		if (!prefetch_stopping) {
			UtilityFunctions::push_warning("GDNC: could not download the toolchain in advance: ", error, " The next export tries again.");
		}
		return;
	}
	check_for_update(toolchain);
	const String update = update_dir();
	check_addon(FileAccess::file_exists(update.path_join(UPDATE_READY)) ? update : toolchain);
}

bool command_line_export() {
	for (const String &argument : OS::get_singleton()->get_cmdline_args()) {
		if (argument.begins_with("--export-")) {
			return true;
		}
	}
	return false;
}

void start_prefetch() {
	if (prefetch_thread.is_valid() || host_target().is_empty() || !local_toolchain().is_empty()) {
		return;
	}
	// A command-line export (CI) runs once and quits: it downloads what its
	// targets need itself (find_toolchain()), and would only wait behind a
	// download of this machine's runtime, or of an update it never uses.
	if (command_line_export()) {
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

// The file whose existence asks a running `gdnc build` to stop (its
// --stop-file): this project's, so that each project's builds are its own.
static String build_stop_file() {
	return ProjectSettings::get_singleton()->globalize_path("res://.godot/gdnc/build.stop");
}

void stop_build() {
	DirAccess::make_dir_recursive_absolute(build_stop_file().get_base_dir());
	FileAccess::open(build_stop_file(), FileAccess::WRITE);
}

// Runs the compiler p_path and waits for it: its exit code, -1 if it
// cannot start (r_output says so). r_output gets its output (stdout, then stderr),
// r_cancelled whether Cancel asked it to stop (ended BUILD_KILL_MSEC
// later if it had not). Each pipe is read to
// its end on a thread of its own, so the compiler never blocks on a full
// pipe and this thread can watch for Cancel.
static int run_compiler(const String &p_path, const PackedStringArray &p_args, String &r_output, bool &r_cancelled) {
	const Dictionary process = OS::get_singleton()->execute_with_pipe(p_path, p_args, true);
	if (process.is_empty()) {
		r_output = "cannot start the GDNC compiler: " + p_path;
		r_cancelled = false;
		return -1;
	}
	const int64_t pid = process["pid"];
	const Ref<FileAccess> pipes[2] = { process["stdio"], process["stderr"] };
	PackedByteArray bytes[2];
	std::thread readers[2];
	for (int i = 0; i < 2; i++) {
		readers[i] = std::thread([&pipe = pipes[i], &read = bytes[i]] {
			// get_buffer() waits for data and is empty once every writer is gone.
			for (PackedByteArray chunk = pipe->get_buffer(4096); !chunk.is_empty(); chunk = pipe->get_buffer(4096)) {
				read.append_array(chunk);
			}
		});
	}
	const uint64_t start = Time::get_singleton()->get_ticks_msec();
	uint64_t cancelled_at = 0;
	bool ended = false;
	r_cancelled = false;
	while (OS::get_singleton()->is_process_running(pid)) {
		const uint64_t now = Time::get_singleton()->get_ticks_msec();
		if (!r_cancelled && (work_cancelled() || (environment_cancel_after > 0 && now - start >= environment_cancel_after))) {
			r_cancelled = true;
			cancelled_at = now;
			stop_build(); // Cancel's own request, for the test's cancel.
		}
		if (r_cancelled && !ended && now - cancelled_at >= BUILD_KILL_MSEC) {
			ended = true;
#ifdef _WIN32
			// With the compiles it started, which hold the pipes too.
			if (OS::get_singleton()->execute("taskkill", { "/PID", String::num_int64(pid), "/T", "/F" }) != 0) {
				OS::get_singleton()->kill(pid);
			}
#else
			// Its process group (execute_with_pipe() calls setsid()): the
			// compiles it started hold the pipes too.
			::kill(-pid_t(pid), SIGKILL);
#endif
		}
		OS::get_singleton()->delay_msec(20);
	}
	for (std::thread &reader : readers) {
		reader.join();
	}
	r_output = bytes[0].get_string_from_utf8() + bytes[1].get_string_from_utf8();
	return OS::get_singleton()->get_process_exit_code(pid);
}

bool build_library(const String &p_toolchain, const String &p_target, const String &p_config, const PackedByteArray &p_key, const String &p_fingerprint, const String &p_symbols, const PackedStringArray &p_options, const String &p_library, String &r_error) {
	DirAccess::remove_absolute(build_stop_file()); // One a crashed editor left.
	if (work_cancelled()) {
		r_error = "cancelled";
		return false;
	}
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
	// Only when the key does not give it (GDNC_BUILD_KEY): a toolchain from
	// before --fingerprint builds everything else.
	const bool own_fingerprint = !p_fingerprint.is_empty() && p_fingerprint != key_fingerprint(p_key);
	if (own_fingerprint) {
		args.append_array({ "--fingerprint", p_fingerprint });
	}
	if (!p_symbols.is_empty()) {
		args.append_array({ "--symbols", p_symbols });
	}
	args.append_array(p_options);
	const String emscripten = settings()->get_setting(EMSCRIPTEN_SETTING);
	if (p_target.begins_with("web-") && !emscripten.is_empty()) {
		args.append_array({ "--emscripten", emscripten });
	}
	// Cancel (the progress window) makes the file: the build stops between
	// compiler runs, rather than being killed while they write the cache
	// (run_compiler() ends it only if it does not stop).
	args.append_array({ "--stop-file", build_stop_file() });
	// A compiler whose editor is killed ends with it, as Cancel cannot reach it.
	args.append_array({ "--parent-pid", String::num_int64(OS::get_singleton()->get_process_id()) });
	args.push_back(temporary);
	const String compiler = p_toolchain.path_join(on_windows() ? "gdnc.exe" : "gdnc");
	String text;
	bool cancelled = false;
	const int code = run_compiler(compiler, args, text, cancelled);
	DirAccess::remove_absolute(build_stop_file());
	if (cancelled || work_cancelled()) {
		remove_library(temporary);
		r_error = "cancelled";
		return false;
	}
	// Godot exits with 0 when a --script fails to load, so also require the
	// success line `gdnc build` prints.
	if (code != 0 || !(FileAccess::file_exists(temporary) || DirAccess::dir_exists_absolute(temporary)) || !text.contains("gdnc: built")) {
		remove_library(temporary);
		// The compiler's own lines: errors name res:// files.
		PackedStringArray lines;
		for (const String &line : text.split("\n", false)) {
			if (line.begins_with("gdnc") || line.begins_with("SCRIPT ERROR") || line.contains("res://") || line.contains("error")) {
				lines.push_back(line);
			}
		}
		r_error = String("\n").join(lines.is_empty() ? text.split("\n", false) : lines);
		return false;
	}
	// That toolchain takes --fingerprint for a path, and says nothing.
	if (own_fingerprint && !text.contains(", build key " + p_fingerprint)) {
		remove_library(temporary);
		r_error = "GDNC_BUILD_KEY needs a newer GDNC toolchain than the one in " + p_toolchain + ".";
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

String extension_file() {
	for (const String &extension : GDExtensionManager::get_singleton()->get_loaded_extensions()) {
		Ref<ConfigFile> config;
		config.instantiate();
		if (config->load(extension) == OK && String(config->get_value("configuration", "entry_symbol", "")) == "gdnc_library_init") {
			return extension;
		}
	}
	return String();
}

// The library the .gdextension `p_config` names for a game with the features
// `p_has_feature`, or empty. As GDExtensionLibraryLoader::find_extension_library():
// the key with the most dot-separated tags, all of them features.
static String library_in(const Ref<ConfigFile> &p_config, const HasFeature &p_has_feature) {
	String library;
	int64_t best = 0;
	const PackedStringArray keys = p_config->has_section("libraries") ? p_config->get_section_keys("libraries") : PackedStringArray();
	for (const String &key : keys) {
		const PackedStringArray tags = key.split(".");
		bool met = true;
		for (const String &tag : tags) {
			met = met && p_has_feature(tag.strip_edges());
		}
		if (met && tags.size() > best) {
			library = p_config->get_value("libraries", key);
			best = tags.size();
		}
	}
	return library;
}

bool links_into_web_engine(const HasFeature &p_has_feature, bool p_extensions) {
	const String own = extension_file();
	Ref<ConfigFile> config;
	config.instantiate();
	if (own.is_empty() || config->load(own) != OK || !PackedStringArray(config->get_value("configuration", "exclude_tags", PackedStringArray())).has("web_noextensions")) {
		return false; // One from an older addon: Godot would look for a library beside the game.
	}
	if (!p_extensions) {
		return true;
	}
	// The project's extensions, as the editor lists them for the game: those
	// with no library for this editor too.
	const bool hidden = ProjectSettings::get_singleton()->get_setting("application/config/use_hidden_project_data_directory", true);
	const String list = FileAccess::get_file_as_string(hidden ? "res://.godot/extension_list.cfg" : "res://godot/extension_list.cfg");
	for (const String &line : list.split("\n", false)) {
		const String extension = line.strip_edges();
		Ref<ConfigFile> other;
		other.instantiate();
		if (!extension.is_empty() && extension != own && (other->load(extension) != OK || !library_in(other, p_has_feature).is_empty())) {
			return false;
		}
	}
	return true;
}

String library_path(const HasFeature &p_has_feature, String &r_error) {
	const String extension = extension_file();
	if (!extension.is_empty()) {
		Ref<ConfigFile> config;
		config.instantiate();
		config->load(extension);
		const String library = library_in(config, p_has_feature);
		if (library.is_empty()) {
			r_error = extension + String(" lists no library for this build.");
			return String();
		}
		return library.is_relative_path() ? extension.get_base_dir().path_join(library) : library;
	}
	r_error = "the project has no GDNC .gdextension loaded.";
	return String();
}

// The lines naming each export library a GDNC .gdextension in p_folder
// lists: <platform>.template.<debug|release>[.<arch>] =
// "<p_folder>/bin/libgdnc.<platform>.template_<debug|release>[.<arch>]<suffix>".
static PackedStringArray export_library_lines(const String &p_folder) {
	static const struct {
		const char *platform;
		const char *archs; // Space-separated; empty for one library of every architecture.
		const char *suffix;
	} PLATFORMS[] = {
		{ "macos", "", ".dylib" },
		{ "linux", "x86_64 arm64 x86_32 arm32", ".so" },
		{ "windows", "x86_64 arm64 x86_32", ".dll" },
		{ "android", "arm64 arm32 x86_64 x86_32", ".so" },
		{ "ios", "", ".xcframework" },
		{ "visionos", "", ".xcframework" },
		{ "web", "threads nothreads", ".wasm" }, // Always wasm32; the thread modes are feature tags too.
	};
	PackedStringArray lines;
	for (const auto &platform : PLATFORMS) {
		PackedStringArray archs = String(platform.archs).split(" ", false);
		if (archs.is_empty()) {
			archs.push_back(String());
		}
		for (const char *config : { "debug", "release" }) {
			for (const String &arch : archs) {
				const String tail = arch.is_empty() ? String() : "." + arch;
				const String file = vformat("bin/libgdnc.%s.template_%s%s%s", platform.platform, config, tail, platform.suffix);
				lines.push_back(vformat("%s.template.%s%s = \"%s\"", platform.platform, config, tail, p_folder.path_join(file)));
			}
		}
	}
	return lines;
}

bool add_export_libraries(String &r_error) {
	const String extension = extension_file();
	Ref<ConfigFile> config;
	config.instantiate();
	if (extension.is_empty() || config->load(extension) != OK) {
		r_error = extension.is_empty() ? String("the project has no GDNC .gdextension loaded.") : "cannot read " + extension + ".";
		return false;
	}
	PackedStringArray missing;
	for (const String &line : export_library_lines(extension.get_base_dir())) {
		if (!config->has_section_key("libraries", line.get_slice(" = ", 0))) {
			missing.push_back(line);
		}
	}
	if (missing.is_empty()) {
		return true;
	}
	// At the end of the [libraries] section, the rest of the file as it was.
	const String text = FileAccess::get_file_as_string(extension);
	const int64_t section = text.begins_with("[libraries]") ? 0 : text.find("\n[libraries]");
	const int64_t next = section < 0 ? -1 : text.find("\n[", section + 1);
	const int64_t at = next < 0 ? text.length() : next + 1;
	String head = text.substr(0, at).rstrip(" \t\r\n") + "\n";
	if (section < 0) {
		head += "\n[libraries]\n\n";
	}
	const String rest = text.substr(at);
	const String updated = head + String("\n").join(missing) + "\n" + (rest.is_empty() ? String() : "\n" + rest);
	const Ref<FileAccess> file = FileAccess::open(extension, FileAccess::WRITE);
	if (file.is_null() || !file->store_string(updated)) {
		r_error = "cannot add the export libraries to " + extension + " (" + UtilityFunctions::error_string(file.is_null() ? FileAccess::get_open_error() : file->get_error()) +
				"). Make it writable, or add these lines to its [libraries] section:\n" + String("\n").join(missing);
		return false;
	}
	UtilityFunctions::print("GDNC: added the export libraries to ", extension);
	return true;
}

bool remove_missing_export_libraries(String &r_error) {
	const String extension = extension_file();
	if (extension.is_empty() || !FileAccess::file_exists(extension)) {
		return true; // Godot's export reports a missing .gdextension itself.
	}
	const PackedStringArray ours = export_library_lines(extension.get_base_dir());
	const PackedStringArray lines = FileAccess::get_file_as_string(extension).split("\n");
	PackedStringArray kept;
	PackedStringArray removed;
	for (const String &line : lines) {
		const String library = line.get_slice("\"", 1);
		if (ours.has(line.strip_edges()) && !FileAccess::file_exists(library) && !DirAccess::dir_exists_absolute(library)) { // An .xcframework is a folder.
			removed.push_back(line.strip_edges());
		} else {
			kept.push_back(line);
		}
	}
	if (removed.is_empty()) {
		return true;
	}
	const Ref<FileAccess> file = FileAccess::open(extension, FileAccess::WRITE);
	if (file.is_null() || !file->store_string(String("\n").join(kept))) {
		r_error = "cannot take the export libraries not built out of " + extension + " (" + UtilityFunctions::error_string(file.is_null() ? FileAccess::get_open_error() : file->get_error()) +
				"), which Godot's export would fail on. Make it writable, or remove these lines from its [libraries] section:\n" + String("\n").join(removed);
		return false;
	}
	UtilityFunctions::print("GDNC: took the export libraries not built out of ", extension, " (a compiled export for one of them adds them back)");
	return true;
}

HasFeature export_features(const PackedStringArray &p_features, const String &p_arch) {
	// GDExtensionExportPlugin::_export_file()'s all_archs.
	static const char *const ARCHS[] = { "x86_32", "x86_64", "arm32", "arm64", "rv64", "ppc64", "wasm32", "loongarch64", "universal" };
	return [p_features, p_arch](const String &p_feature) {
		if (p_feature == p_arch) {
			return true;
		}
		for (const char *arch : ARCHS) {
			if (p_feature == arch) {
				return false;
			}
		}
		return p_features.has(p_feature);
	};
}

HasFeature editor_features() {
	return [](const String &p_feature) { return OS::get_singleton()->has_feature(p_feature); };
}

HasFeature editor_runtime_features() {
	// shortcut: a run instance's custom features (Debug > Customize Run
	// Instances) are left out; a library keyed by one is not found.
	return [](const String &p_feature) {
		return p_feature == "editor_runtime" || (p_feature != "editor_hint" && OS::get_singleton()->has_feature(p_feature));
	};
}

} // namespace gdnc
