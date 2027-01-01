// The progress window for long editor work. See gdnc_progress.h.

#include "gdnc_progress.h"

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/gd_extension_manager.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_map.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/style_box.hpp>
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
// The step of an export or Run Compiled, and of the background download
// (set_background_progress()), kept apart so neither shows or clears the
// other's. Not a godot::String: a global one would call into the engine
// before the library is initialised and after it is gone.
struct Step {
	std::string text;
	int64_t done = 0;
	int64_t total = 0;
};
static Step steps[2];
static thread_local bool background = false;

static std::atomic<bool> running{ false };
static const std::function<void()> *work = nullptr;
static std::atomic<bool> work_done{ false };
static std::atomic<bool> cancelled{ false };
static thread_local bool on_work_thread = false;
// Main thread only: the Cancel button's place in the window (draw()), and
// what pressing it does.
static Rect2 cancel_button;
static void (*on_cancel)() = nullptr;

bool work_cancelled() {
	return on_work_thread && cancelled;
}

const std::atomic<bool> *work_cancel_flag() {
	return on_work_thread ? &cancelled : nullptr;
}

static void cancel() {
	if (!cancelled.exchange(true) && on_cancel != nullptr) {
		on_cancel();
	}
}

// Whether p_event was pressed since the last call with this p_action, which
// it is made the InputMap action of. Not by the window's own input signals:
// an export or Run Compiled runs inside the click that started it, and on
// Windows and macOS Godot delivers no event while it delivers another
// (_dispatch_input_event()); Input notes each before that. An action counts
// as just pressed for the rest of the frame, which lasts as long as the work
// does, so each press takes a new action.
static bool pressed(StringName &p_action, const Ref<InputEvent> &p_event) {
	static int64_t made = 0;
	InputMap *map = InputMap::get_singleton();
	const bool first = p_action.is_empty();
	if (!first && !Input::get_singleton()->is_action_just_pressed(p_action)) {
		return false;
	}
	if (!first) {
		map->erase_action(p_action);
	}
	p_action = vformat("gdnc_progress_%d", ++made);
	map->add_action(p_action);
	map->action_add_event(p_action, p_event);
	return !first;
}

void set_background_progress() {
	background = true;
}

void set_progress(const String &p_step) {
	std::lock_guard<std::mutex> lock(progress_mutex);
	steps[background] = Step{ p_step.utf8().get_data(), 0, 0 };
}

void set_progress_bytes(int64_t p_done, int64_t p_total) {
	std::lock_guard<std::mutex> lock(progress_mutex);
	steps[background].done = p_done;
	steps[background].total = p_total;
}

static void run_work() {
	on_work_thread = true;
	(*work)();
	on_work_thread = false;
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
		// An export's own step while its window shows; else the download's.
		const Step &shown = running || !steps[0].text.empty() ? steps[0] : steps[1];
		step = String::utf8(shown.text.c_str());
		done = shown.done;
		total = shown.total;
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

// The window's whole content, laid out as Godot's ProgressDialog and drawn
// with its theme items: the title (a HeaderSmall Label), a PopupProgressBar
// (a download's share done, otherwise indeterminate), the step and the time
// taken (a Label), and Cancel centred under them (a focused Button). Returns
// the height it takes, so that the window can be sized to it.
static float draw(const RID &p_item, const Vector2 &p_size, Control *p_base, const String &p_title, uint64_t p_elapsed_msec) {
	int64_t done;
	int64_t total;
	const String step = progress_text(&done, &total);
	RenderingServer *rs = RenderingServer::get_singleton();
	rs->canvas_item_clear(p_item);
	const Ref<StyleBox> panel = p_base->get_theme_stylebox("panel", "PopupPanel");
	panel->draw(p_item, Rect2(Vector2(), p_size));
	const float separation = p_base->get_theme_constant("separation", "VBoxContainer");
	const float left = panel->get_margin(SIDE_LEFT);
	const float width = p_size.x - left - panel->get_margin(SIDE_RIGHT);
	float y = panel->get_margin(SIDE_TOP);

	// HeaderSmall sets a bold font and its size; the colour is Label's.
	const Ref<Font> header = p_base->get_theme_font("font", "HeaderSmall");
	const int header_size = p_base->get_theme_font_size("font_size", "HeaderSmall");
	header->draw_string(p_item, Vector2(left, y + header->get_ascent(header_size)), p_title, HORIZONTAL_ALIGNMENT_LEFT, width, header_size, p_base->get_theme_color("font_color", "Label"), TextServer::JUSTIFICATION_NONE);
	y += header->get_height(header_size) + separation;

	// As ProgressBar's NOTIFICATION_DRAW, filling from the left. PopupProgressBar
	// sets only the two style boxes; the text is ProgressBar's.
	const Ref<StyleBox> background = p_base->get_theme_stylebox("background", "PopupProgressBar");
	const Ref<StyleBox> fill = p_base->get_theme_stylebox("fill", "PopupProgressBar");
	const Ref<Font> bar_font = p_base->get_theme_font("font", "ProgressBar");
	const int bar_font_size = p_base->get_theme_font_size("font_size", "ProgressBar");
	const Rect2 bar(left, y, width, MAX(fill->get_minimum_size().y, background->get_minimum_size().y + bar_font->get_height(bar_font_size)));
	background->draw(p_item, bar);
	if (total > 0) {
		const double ratio = MIN(1.0, double(done) / double(total));
		const float fill_min = fill->get_minimum_size().x;
		const float filled = Math::round(ratio * (bar.size.x - fill_min));
		if (filled > 0) {
			fill->draw(p_item, Rect2(bar.position, Vector2(filled + fill_min, bar.size.y)));
		}
		const String percent = String::num_int64(int64_t(Math::round(ratio * 100))) + "%";
		const float baseline = Math::round(bar.position.y + (bar.size.y - bar_font->get_height(bar_font_size)) / 2) + bar_font->get_ascent(bar_font_size);
		bar_font->draw_string(p_item, Vector2(bar.position.x, baseline), percent, HORIZONTAL_ALIGNMENT_CENTER, bar.size.x, bar_font_size, p_base->get_theme_color("font_color", "ProgressBar"), TextServer::JUSTIFICATION_NONE);
	} else {
		// Indeterminate: a block twice the bar's height crossing it, again and again.
		const float block = MIN(bar.size.x, bar.size.y) * 2;
		const float speed = MAX(200.0f, bar.size.x / 2); // ProgressBar's indeterminate_min_speed.
		const float x = Math::fmod(float(p_elapsed_msec) / 1000.0f * speed, bar.size.x + block) - block;
		const Rect2 moving = Rect2(bar.position.x + x, bar.position.y, block, bar.size.y).intersection(bar);
		if (moving.has_area()) {
			fill->draw(p_item, moving);
		}
	}
	y += bar.size.y + separation;

	const Ref<Font> font = p_base->get_theme_font("font", "Label");
	const int font_size = p_base->get_theme_font_size("font_size", "Label");
	const Color text = p_base->get_theme_color("font_color", "Label");
	const uint64_t seconds = p_elapsed_msec / 1000;
	const String time = vformat("%d:%02d", int64_t(seconds / 60), int64_t(seconds % 60));
	const float time_width = font->get_string_size(time, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x;
	const float baseline = y + font->get_ascent(font_size);
	font->draw_string(p_item, Vector2(left, baseline), step, HORIZONTAL_ALIGNMENT_LEFT, width - time_width - separation, font_size, text, TextServer::JUSTIFICATION_NONE);
	font->draw_string(p_item, Vector2(left, baseline), time, HORIZONTAL_ALIGNMENT_RIGHT, width, font_size, text, TextServer::JUSTIFICATION_NONE);
	y += font->get_height(font_size) + separation;

	// As Button: its style box around the text, the focus box over it.
	const String label = cancelled ? "Cancelling..." : "Cancel";
	const Ref<Font> button_font = p_base->get_theme_font("font", "Button");
	const int button_font_size = p_base->get_theme_font_size("font_size", "Button");
	const Ref<StyleBox> button = p_base->get_theme_stylebox(cancelled ? "disabled" : "normal", "Button");
	const Vector2 label_size(button_font->get_string_size(label, HORIZONTAL_ALIGNMENT_LEFT, -1, button_font_size).x, button_font->get_height(button_font_size));
	const Vector2 button_size = button->get_minimum_size() + label_size;
	cancel_button = Rect2(Vector2(Math::round(left + (width - button_size.x) / 2), y), button_size);
	button->draw(p_item, cancel_button);
	if (!cancelled) {
		p_base->get_theme_stylebox("focus", "Button")->draw(p_item, cancel_button);
	}
	button_font->draw_string(p_item, cancel_button.position + Vector2(button->get_margin(SIDE_LEFT), button->get_margin(SIDE_TOP) + button_font->get_ascent(button_font_size)),
			label, HORIZONTAL_ALIGNMENT_CENTER, label_size.x, button_font_size, p_base->get_theme_color(cancelled ? "font_disabled_color" : "font_color", "Button"), TextServer::JUSTIFICATION_NONE);
	return cancel_button.get_end().y + panel->get_margin(SIDE_BOTTOM);
}

bool run_with_progress(const String &p_title, const std::function<void()> &p_work, void (*p_on_cancel)()) {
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
	cancelled = false;
	on_cancel = p_on_cancel;
	set_progress(p_title);

	Control *base = EditorInterface::get_singleton()->get_base_control();
	const double scale = EditorInterface::get_singleton()->get_editor_scale();
	Window *window = memnew(Window);
	// As Godot's dialogs: shown only at its full size. Resized while shown, an
	// X11 window stays at 100x100: Godot reads the size back before the window
	// manager has changed it, and asks for that.
	window->set_visible(false);
	window->set_title("GDNC");
	window->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	window->set_flag(Window::FLAG_BORDERLESS, true); // As ProgressDialog: no close or minimise button.
	window->set_transient(true);
	window->set_exclusive(true);
	// The export dialog or its file picker may already be exclusive. Make
	// this window modal over the innermost dialog so clicks cannot raise it
	// above the progress window.
	Window *parent = base->get_last_exclusive_window();
	parent->add_child(window);
	RenderingServer *rs = RenderingServer::get_singleton();
	const RID item = rs->canvas_item_create();
	rs->canvas_item_set_parent(item, window->find_world_2d()->get_canvas());
	// As ProgressDialog::_popup(): 500 wide (and the panel's margins), as tall as the content.
	const float width = 500 * scale + base->get_theme_stylebox("panel", "PopupPanel")->get_minimum_size().x;
	window->popup_centered(Vector2i(Vector2(width, draw(item, Vector2(width, 0), base, p_title, 0)).ceil()));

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
	Ref<InputEventMouseButton> left;
	left.instantiate();
	left->set_button_index(MOUSE_BUTTON_LEFT);
	left->set_device(-1); // Any: the click of a tap is not the mouse's.
	Ref<InputEventKey> escape;
	escape.instantiate();
	escape->set_keycode(KEY_ESCAPE);
	StringName click;
	StringName key;
	pressed(click, left);
	pressed(key, escape);
	while (!work_done) {
		draw(item, Vector2(window->get_size()), base, p_title, time->get_ticks_msec() - start);
		rs->force_draw();
		for (int i = 0; i < 5 && !work_done; i++) { // Often, so that the mouse is still where it clicked.
			DisplayServer::get_singleton()->process_events();
			if (pressed(click, left) && cancel_button.has_point(window->get_mouse_position())) {
				cancel();
			}
			if (pressed(key, escape)) {
				cancel();
			}
			os->delay_msec(10);
		}
	}
	InputMap::get_singleton()->erase_action(click);
	InputMap::get_singleton()->erase_action(key);
	thread->wait_to_finish();
	work = nullptr;
	on_cancel = nullptr;

	rs->free_rid(item);
	parent->remove_child(window);
	memdelete(window);
	set_progress(String());
	running = false;
	return true;
}

} // namespace gdnc
