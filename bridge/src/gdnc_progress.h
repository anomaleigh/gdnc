// Long editor work (toolchain downloads, compiling the project) without a
// frozen editor. run_with_progress() runs the work on a thread while the
// main thread keeps the editor's windows answering the system and shows a
// small window with the current step and the time taken.
//
// Exports call GDNC from inside Godot's own export, which offers extensions
// no progress steps (EditorProgress is not exposed) and does not return to
// the main loop until it ends, so deferred calls (and with them Controls'
// redraws) wait until then. The window is therefore drawn straight through
// the RenderingServer, and the editor kept responsive with
// DisplayServer::process_events() and RenderingServer::force_draw(), as
// Godot's progress dialog does between steps (ProgressDialog::_update_ui).
//
// Editor-only: the export plugin and the "Run Compiled" button use it.

#pragma once

#include <godot_cpp/variant/string.hpp>

#include <atomic>
#include <cstdint>
#include <functional>

namespace gdnc {

// Runs p_work, on a thread with the progress window titled p_title when the
// editor has a display and this is the main thread, otherwise right here
// (command-line exports print their lines as they go). p_exclusive blocks
// the editor's input meanwhile; an export leaves that to Godot's own
// export dialog, which already does it. Returns false, without running
// p_work, while other work is still running.
//
// The window has no title bar, and a Cancel button (Escape too), as
// Godot's export progress dialog (ProgressDialog) has: pressed, it calls
// p_on_cancel on the main thread, once, and work_cancelled() turns true
// for p_work, which then stops at its next check.
bool run_with_progress(const godot::String &p_title, bool p_exclusive, const std::function<void()> &p_work, void (*p_on_cancel)());

// Whether the progress window's work was cancelled: true only on the
// thread running that work, so a background download carries on.
bool work_cancelled();
// The flag work_cancelled() reads, for waits that take one
// (ToolchainLock); null off the work's thread.
const std::atomic<bool> *work_cancel_flag();

// The step the window shows; callable from any thread.
void set_progress(const godot::String &p_step);
// Makes this thread's steps the background download's, which the Run
// Compiled button shows when no export or Run Compiled has one of its own.
void set_background_progress();
// Bytes done of p_total for the current step (p_total 0: not known).
void set_progress_bytes(int64_t p_done, int64_t p_total);
// The step as shown ("Downloading x: 3.0 of 70.1 MB"), empty when nothing
// runs; with the bytes done and their total if asked.
godot::String progress_text(int64_t *r_done = nullptr, int64_t *r_total = nullptr);
// Whether run_with_progress() is running (its window is showing the step).
bool progress_window_open();

} // namespace gdnc
