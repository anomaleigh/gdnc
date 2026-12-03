// The fallback report. See gdnc_report.h.

#include "gdnc_report.h"

#include "modules/gdscript/gdscript_codegen.h"

namespace gdnc {

namespace {

using Address = GDScriptCodeGenerator::Address;

bool is_untyped(const IRAddress &p_address) {
	return p_address.type.kind == GDScriptDataType::VARIANT;
}

// Whether `p_address` is a variable the developer named (a local, a
// parameter, a member), which an annotation can type. Temporaries (a signal
// read, an intermediate result) are left out: there is nothing to annotate.
bool is_value(const IRAddress &p_address) {
	switch (p_address.mode) {
		case Address::MEMBER:
		case Address::LOCAL_VARIABLE:
		case Address::FUNCTION_PARAMETER:
			return true;
		default:
			return false;
	}
}

const IRField *field(const IROp &p_op, const char *p_key) {
	return find_field(p_op, p_key);
}

struct FindingOrder {
	bool operator()(const ReportFinding &p_a, const ReportFinding &p_b) const {
		return p_a.line < p_b.line;
	}
};

} // namespace

Vector<ReportFinding> dynamic_code(const IRClass &p_class) {
	Vector<ReportFinding> findings;
	for (const IRFunction &function : p_class.functions) {
		const String name = function.name;
		if (name.begins_with("@")) {
			continue; // Generated: initialisers and accessors report through their members.
		}
		const String display = name + "()";
		for (const IRVariable &param : function.params) {
			if (param.type.kind == GDScriptDataType::VARIANT) {
				findings.push_back({ function.initial_line, display, vformat("untyped parameter '%s'", param.name), vformat("give it a type: `%s: <type>`", param.name) });
			}
		}
		for (const IRVariable &local : function.locals) {
			if (local.slot == uint32_t(function.rest_slot)) {
				continue;
			}
			if (local.type.kind == GDScriptDataType::VARIANT) {
				// The line where it is first written.
				int line = function.initial_line;
				for (const IROp &op : function.ops) {
					const IRField *target = field(op, "target");
					if (target != nullptr && target->address.mode == Address::LOCAL_VARIABLE && target->address.slot == local.slot) {
						line = op.line;
						break;
					}
				}
				findings.push_back({ line, display, vformat("untyped variable '%s'", local.name), vformat("give it a type, or infer one: `var %s := ...`", local.name) });
			}
		}
		for (const IROp &op : function.ops) {
			const String op_name = op.op;
			if (op_name == "binary_operator") {
				const IRField *left = field(op, "left");
				const IRField *right = field(op, "right");
				if ((left && is_value(left->address) && is_untyped(left->address)) || (right && is_value(right->address) && is_untyped(right->address))) {
					findings.push_back({ op.line, display, vformat("operator %s on an untyped value", field(op, "operator") ? field(op, "operator")->text : String("?")), "type the operands" });
				}
			} else if (op_name == "call") {
				const IRField *base = field(op, "base");
				if (base && is_value(base->address) && is_untyped(base->address)) {
					findings.push_back({ op.line, display, vformat("call to '%s' on an untyped value", field(op, "function") ? field(op, "function")->text : String("?")), "type the value the method is called on" });
				}
			} else if (op_name == "get_named" || op_name == "set_named") {
				const IRField *base = field(op, op_name == "get_named" ? "source" : "target");
				if (base && is_value(base->address) && is_untyped(base->address)) {
					findings.push_back({ op.line, display, vformat("property '%s' of an untyped value", field(op, "name") ? field(op, "name")->text : String("?")), "type the value the property belongs to" });
				}
			} else if (op_name == "get" || op_name == "set") {
				const IRField *base = field(op, op_name == "get" ? "source" : "target");
				if (base && is_value(base->address) && is_untyped(base->address)) {
					findings.push_back({ op.line, display, "index into an untyped value", "type the container (`Array[int]`, `Dictionary[String, int]`...)" });
				}
			}
		}
	}
	findings.sort_custom<FindingOrder>();
	return findings;
}

String format_findings(const IRClass &p_class, const Vector<ReportFinding> &p_findings) {
	String text;
	for (const ReportFinding &finding : p_findings) {
		text += vformat("%s:%d: %s: %s (%s)\n", p_class.script_path, finding.line, finding.function, finding.what, finding.suggestion);
	}
	return text;
}

} // namespace gdnc
