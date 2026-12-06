// The progress window for long editor work. See gdnc_progress.h.

#include "gdnc_progress.h"

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/gd_extension_manager.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/theme_db.hpp>
#include <godot_cpp/classes/thread.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/world2d.hpp>

#include <atomic>
#include <mutex>
#include <string>

using namespace godot;

namespace gdnc {

static std::mutex progress_mutex;
// Not a godot::String: a global one would call into the engine before the
// library is initialised and after it is gone.
static std::string progress_step;
static int64_t progress_done = 0;
static int64_t progress_total = 0;

static std::atomic<bool> running{ false };
static const std::function<void()> *work = nullptr;
static std::atomic<bool> work_done{ false };

void set_progress(const String &p_step) {
	std::lock_guard<std::mutex> lock(progress_mutex);
	progress_step = p_step.utf8().get_data();
	progress_done = 0;
	progress_total = 0;
}

void set_progress_bytes(int64_t p_done, int64_t p_total) {
	std::lock_guard<std::mutex> lock(progress_mutex);
	progress_done = p_done;
	progress_total = p_total;
}

static void run_work() {
	(*work)();
	work_done = true;
}

static String megabytes(int64_t p_bytes) {
	return String::num(double(p_bytes) / 1e6, 1); // As docs/exporting.md gives pack sizes.
}

String progress_text(int64_t *r_done, int64_t *r_total) {
	String step;
	int64_t done;
	int64_t total;
	{
		std::lock_guard<std::mutex> lock(progress_mutex);
		step = String::utf8(progress_step.c_str());
		done = progress_done;
		total = progress_total;
	}
	if (total > 0 && !step.is_empty()) {
		step += vformat(": %s of %s MB", megabytes(done), megabytes(total));
	}
	if (r_done != nullptr) {
		*r_done = done;
		*r_total = total;
	}
	return step;
}

bool progress_window_open() {
	return running;
}

// The window's whole content: the step, the time taken, and a bar (filled
// as far as a download has got, otherwise a block sliding to show that
// GDNC is still working).
static void draw(const RID &p_item, const Vector2 &p_size, Control *p_base, double p_scale, uint64_t p_elapsed_msec) {
	int64_t done;
	int64_t total;
	const String step = progress_text(&done, &total);
	Ref<Font> font = p_base->get_theme_font("main", "EditorFonts");
	if (font.is_null()) {
		font = ThemeDB::get_singleton()->get_fallback_font();
	}
	const int font_size = p_base->get_theme_font_size("main_size", "EditorFonts");
	const Color background = p_base->get_theme_color("base_color", "Editor");
	const Color text = p_base->get_theme_color("font_color", "Label");
	const Color accent = p_base->get_theme_color("accent_color", "Editor");
	const float margin = 16 * p_scale;
	const float width = p_size.x - 2 * margin;
	const uint64_t seconds = p_elapsed_msec / 1000;
	const String time = vformat("%d:%02d", int64_t(seconds / 60), int64_t(seconds % 60));
	const float time_width = font->get_string_size(time, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x;

	RenderingServer *rs = RenderingServer::get_singleton();
	rs->canvas_item_clear(p_item);
	rs->canvas_item_add_rect(p_item, Rect2(Vector2(), p_size), background);
	const float baseline = margin + font->get_ascent(font_size);
	font->draw_string(p_item, Vector2(margin, baseline), step, HORIZONTAL_ALIGNMENT_LEFT, width - time_width - margin, font_size, text, TextServer::JUSTIFICATION_NONE);
	font->draw_string(p_item, Vector2(margin, baseline), time, HORIZONTAL_ALIGNMENT_RIGHT, width, font_size, text, TextServer::JUSTIFICATION_NONE);
	const Rect2 bar(margin, margin + font->get_height(font_size) + 12 * p_scale, width, 6 * p_scale);
	rs->canvas_item_add_rect(p_item, bar, Color(text, 0.15));
	if (total > 0) {
		rs->canvas_item_add_rect(p_item, Rect2(bar.position, Vector2(bar.size.x * MIN(1.0, double(done) / double(total)), bar.size.y)), accent);
	} else {
		const float block = bar.size.x / 4;
		const float phase = float(p_elapsed_msec % 2000) / 2000.0f;
		rs->canvas_item_add_rect(p_item, Rect2(bar.position.x + (bar.size.x - block) * phase, bar.position.y, block, bar.size.y), accent);
	}
}

bool run_with_progress(const String &p_title, bool p_exclusive, const std::function<void()> &p_work) {
	if (running) {
		return false;
	}
	OS *os = OS::get_singleton();
	if (DisplayServer::get_singleton()->get_name() == "headless" || os->get_thread_caller_id() != os->get_main_thread_id()) {
		set_progress(String());
		p_work();
		return true;
	}
	running = true;
	set_progress(p_title);

	Control *base = EditorInterface::get_singleton()->get_base_control();
	const double scale = EditorInterface::get_singleton()->get_editor_scale();
	Window *window = memnew(Window);
	window->set_title("GDNC");
	window->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	window->set_transient(true);
	window->set_exclusive(p_exclusive);
	base->add_child(window);
	window->popup_centered(Vector2i(Vector2(480, 76) * scale));
	RenderingServer *rs = RenderingServer::get_singleton();
	const RID item = rs->canvas_item_create();
	rs->canvas_item_set_parent(item, window->find_world_2d()->get_canvas());

	// godot-cpp registers an engine singleton on its first lookup, which is
	// not thread-safe: look up here every one the work uses.
	Engine::get_singleton();
	GDExtensionManager::get_singleton();
	ProjectSettings::get_singleton();
	Time *time = Time::get_singleton();

	work = &p_work;
	work_done = false;
	Ref<Thread> thread;
	thread.instantiate();
	const uint64_t start = time->get_ticks_msec();
	thread->start(callable_mp_static(&run_work));
	while (!work_done) {
		DisplayServer::get_singleton()->process_events();
		draw(item, Vector2(window->get_size()), base, scale, time->get_ticks_msec() - start);
		rs->force_draw();
		os->delay_msec(50);
	}
	thread->wait_to_finish();
	work = nullptr;

	rs->free_rid(item);
	base->remove_child(window);
	memdelete(window);
	set_progress(String());
	running = false;
	return true;
}

} // namespace gdnc
