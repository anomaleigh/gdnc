// GDNC fallback report (requirements.md §6.6): where a script's compiled code
// still works on untyped values (Variant), which is the code that gains least
// from compilation, with a suggestion for each place.
//
// `gdnc report` prints it for a project; `--strict` (on report, emit and
// emit-all) makes every finding a compile error, for projects that want all
// their code typed.
//
// Its own, not GDScript's UNTYPED_DECLARATION and UNSAFE_* warnings: those
// follow each project's warning levels and @warning_ignore, and say nothing
// of untyped operators and indexing.

#pragma once

#include "gdnc_ir.h"

namespace gdnc {

struct ReportFinding {
	int line = 0;
	String function;
	String what; // E.g. "untyped variable 'speed'".
	String suggestion; // E.g. "give it a type: `var speed: float`".
};

// The dynamic code of `p_class`, in function and line order.
Vector<ReportFinding> dynamic_code(const IRClass &p_class);

// "res://a.gd:12: move(): untyped variable 'speed' (give it a type)", one per line.
String format_findings(const IRClass &p_class, const Vector<ReportFinding> &p_findings);

} // namespace gdnc
