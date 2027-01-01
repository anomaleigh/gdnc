// ScriptEmitter: operators (inline where the engine's result is certain,
// the engine's evaluators otherwise), the members and methods of builtin
// values, conversions, type tests and constructors. See gdnc_emitter_internal.h.

#include "gdnc_emitter_internal.h"

namespace gdnc::emitter_internal {

// Operators that compiled code computes inline with godot-cpp: its
// source for these is the engine's, operator for operator (core/math/:
// vector*.h, transform_3d.h, basis.h/.cpp, color.h, aabb.h), built with
// the same -ffp-contract=off, so the results are bit-identical, which
// tests/conformance/gdnc/inline_math.gd checks on every platform the
// conformance suite runs on, and tools/mirror_check.py watches those
// files for changes. The expression is the one the engine's evaluator
// computes (variant_op.h: OperatorEvaluatorMul is `a * b`,
// OperatorEvaluatorXForm is `a.xform(b)`), on the same C++ types, so it
// takes the same overloads (an int scales a float vector through
// real_t, a float scales a Color through float). Anything with a library
// call that may differ between platforms (sin, cos...) keeps the
// engine's evaluator. Returns the C++ expression, or "".
String ScriptEmitter::inline_operator(Variant::Operator p_op, Variant::Type p_left, Variant::Type p_right, const String &p_a, const String &p_b) {
	const auto is_vector = [](Variant::Type p_type) {
		return p_type == Variant::VECTOR2 || p_type == Variant::VECTOR3 || p_type == Variant::VECTOR4;
	};
	const auto is_int_vector = [](Variant::Type p_type) {
		return p_type == Variant::VECTOR2I || p_type == Variant::VECTOR3I || p_type == Variant::VECTOR4I;
	};
	if (p_op == Variant::OP_MULTIPLY) {
		// `a.xform(b)` (OperatorEvaluatorXForm).
		if ((p_left == Variant::TRANSFORM3D && (p_right == Variant::VECTOR3 || p_right == Variant::AABB)) || (p_left == Variant::BASIS && p_right == Variant::VECTOR3)) {
			return vformat("%s.xform(%s)", p_a, p_b);
		}
		if ((p_left == Variant::TRANSFORM3D || p_left == Variant::BASIS || p_left == Variant::COLOR) && p_right == p_left) {
			return vformat("(%s * %s)", p_a, p_b);
		}
		if (p_left == Variant::COLOR && p_right == Variant::FLOAT) {
			return vformat("(%s * %s)", p_a, p_b);
		}
	}
	if ((p_op == Variant::OP_ADD || p_op == Variant::OP_SUBTRACT) && p_left == Variant::COLOR && p_right == p_left) {
		return vformat(p_op == Variant::OP_ADD ? "(%s + %s)" : "(%s - %s)", p_a, p_b);
	}
	const char *symbol = nullptr;
	switch (p_op) {
		case Variant::OP_ADD:
			symbol = "+";
			break;
		case Variant::OP_SUBTRACT:
			symbol = "-";
			break;
		case Variant::OP_MULTIPLY:
			symbol = "*";
			break;
		case Variant::OP_DIVIDE:
			symbol = "/";
			break;
		case Variant::OP_EQUAL:
			symbol = "==";
			break;
		case Variant::OP_NOT_EQUAL:
			symbol = "!=";
			break;
		case Variant::OP_NEGATE:
			// Integer vectors wrap as the engine's int32_t do (gdnc::wrap_vector_*()).
			return is_vector(p_left) ? "-" + p_a : is_int_vector(p_left) ? vformat("gdnc::wrap_vector_negate(%s)", p_a) : String();
		default:
			return String();
	}
	const bool same = is_vector(p_left) && p_right == p_left;
	// Integer vectors: no division (the engine checks for zero).
	const bool same_int = is_int_vector(p_left) && p_right == p_left && p_op != Variant::OP_DIVIDE;
	const bool scaled = (p_op == Variant::OP_MULTIPLY || p_op == Variant::OP_DIVIDE) && is_vector(p_left) && (p_right == Variant::FLOAT || p_right == Variant::INT);
	const bool scaling = p_op == Variant::OP_MULTIPLY && (p_left == Variant::FLOAT || p_left == Variant::INT) && is_vector(p_right);
	if (same_int && (p_op == Variant::OP_ADD || p_op == Variant::OP_SUBTRACT || p_op == Variant::OP_MULTIPLY)) {
		return vformat("gdnc::wrap_vector_%s(%s, %s)", p_op == Variant::OP_ADD ? "add" : p_op == Variant::OP_SUBTRACT ? "sub" : "mul", p_a, p_b);
	}
	return same || same_int || scaled || scaling ? vformat("(%s %s %s)", p_a, symbol, p_b) : String();
}

// The placeholders of literal String `p_format`, or -1 unless they are only
// `%d` and `%s`, plain or with a width below 100 (`%02d`, `%5d`, `%-12s`), and
// `%%`; `r_parts` is then the C++ initialiser of its gdnc::TextParts
// (String::sprintf()).
int ScriptEmitter::text_parts(const IRAddress &p_format, String &r_parts) {
	if (p_format.mode != Address::CONSTANT || p_format.fold.is_valid() || p_format.constant.get_type() != Variant::STRING) {
		return -1;
	}
	const String format = p_format.constant;
	const int length = format.length();
	int values = 0;
	int from = 0;
	PackedStringArray parts;
	for (int i = 0; i < length; i++) {
		if (format[i] != '%') {
			continue;
		}
		const int begin = i++;
		if (i < length && format[i] == '%') {
			// `%%`: the text up to and with the first of them.
			parts.push_back(vformat("{ %d, %d, 0, 0 }", from, begin + 1 - from));
			from = i + 1;
			continue;
		}
		const char32_t flag = i < length ? format[i] : 0;
		if (flag == '-' || flag == '0') {
			i++;
		}
		int width = 0;
		// A zero here is a flag again, or the `-` flag's error.
		if (i < length && format[i] >= '1' && format[i] <= '9') {
			width = format[i++] - '0';
			if (i < length && is_digit(format[i])) {
				width = width * 10 + (format[i++] - '0');
			}
		}
		const char32_t type = i < length ? format[i] : 0;
		if ((type != 'd' && type != 's') || (type == 'd' && flag == '-') || (type == 's' && flag == '0')) {
			return -1;
		}
		const char32_t kind = flag == '0' || flag == '-' ? flag : type;
		parts.push_back(vformat("{ %d, %d, '%c', %d }", from, begin - from, kind, width));
		from = i + 1;
		values++;
	}
	if (from < length) {
		parts.push_back(vformat("{ %d, %d, 0, 0 }", from, length - from));
	}
	r_parts = String(", ").join(parts);
	return values <= 8 ? values : -1; // gdnc::MAX_TEXT_VALUES.
}

// Whether op `p_op` makes an Array that only the next op reads, a literal
// format (`"%s: %d" % [name, count]`) with a placeholder for each value:
// gdnc::format_text() then takes the values themselves.
bool ScriptEmitter::formats_array(int p_op) {
	const Vector<IROp> &ops = function->ops;
	if (p_op < 0 || p_op + 1 >= ops.size() || ops[p_op].op != StringName("construct_array") || ops[p_op + 1].op != StringName("binary_operator") || text(ops[p_op + 1], "operator") != Variant::get_operator_name(Variant::OP_MODULE)) {
		return false;
	}
	const IRAddress &array = address(ops[p_op], "target");
	const Vector<IRAddress> &values = list(ops[p_op], "args");
	const IRAddress &used = address(ops[p_op + 1], "right");
	const IRAddress &target = address(ops[p_op + 1], "target");
	if (array.mode != Address::TEMPORARY || used.mode != Address::TEMPORARY || used.slot != array.slot || (target.mode == Address::TEMPORARY && target.slot == array.slot) || !is_heap_builtin(used) || !is_heap_builtin(address(ops[p_op + 1], "left"))) {
		return false;
	}
	for (const IRAddress &value : values) {
		if (value.mode == Address::TEMPORARY && value.slot == array.slot) {
			return false;
		}
	}
	String parts;
	HashMap<int, bool> known;
	return !values.is_empty() && text_parts(address(ops[p_op + 1], "left"), parts) == values.size() && dead_from(array.slot, p_op + 2, known);
}

// `%` on a literal String with a value for each placeholder.
bool ScriptEmitter::emit_text_format(const IRAddress &p_target, const IRAddress &p_format, const IRAddress &p_values) {
	const bool array = formats_array(current_op - 1);
	const Kind kind = kind_of(p_values.type);
	String parts;
	const int count = text_parts(p_format, parts);
	if (!array && (count != 1 || !(kind == Kind::INT || (is_heap_builtin(p_values) && (p_values.type.builtin_type == Variant::STRING || p_values.type.builtin_type == Variant::STRING_NAME))))) {
		return false;
	}
	line("{");
	depth++;
	line(vformat("static constexpr gdnc::TextPart parts[] = { %s };", parts));
	PackedStringArray values;
	if (array) {
		formatted_array = -1;
		const Vector<IRAddress> &made = list(function->ops[current_op - 1], "args");
		for (int i = 0; i < made.size(); i++) {
			values.push_back(variant_argument(made[i], i));
		}
	} else {
		values.push_back(variant_argument(p_values, 0));
	}
	line(vformat("const Variant *const values[] = { %s };", String(", ").join(values)));
	const bool direct = is_variant_variable(p_target);
	if (!direct) {
		declare_storage("Variant", "result");
	}
	line(vformat("gdnc::format_text(gdnc::as_variant(%s), parts, std::size(parts), values, %d, %s, %s);", read(p_format), count, array ? "&" + write(p_values) : String("nullptr"), direct ? write(p_target) : String("result")));
	if (!direct) {
		line(store_variant(p_target, "result"));
	}
	depth--;
	line("}");
	return true;
}

// write_binary_operator()/write_unary_operator() with both operand types
// known (OPERATOR_VALIDATED): the engine's operator on native storage
// for value types, and in place inside the Variant for the builtin types
// stored on the heap (String, Array, Dictionary...), whose results here
// must be plain values (comparisons, `in`), a String from `+` or a packed
// array. Int division and modulo keep
// the checked path (emit_binary_operator()), as in the interpreter, whose
// validated evaluators do not check for zero; integer vectors check here.
// Returns false, emitting nothing, where the interpreter would not take
// its validated path either.
bool ScriptEmitter::emit_value_operator(const IRAddress &p_target, Variant::Operator p_op, const IRAddress &p_left, const IRAddress *p_right) {
	const Kind left_kind = kind_of(p_left.type);
	const Kind right_kind = p_right != nullptr ? kind_of(p_right->type) : Kind::VARIANT;
	const bool left_heap = is_heap_builtin(p_left);
	const bool right_heap = p_right != nullptr && is_heap_builtin(*p_right);
	if (!is_value(left_kind) && !is_value(right_kind) && !left_heap && !right_heap) {
		return false;
	}
	if (!(is_native(left_kind) || left_heap) || (p_right != nullptr && !(is_native(right_kind) || right_heap))) {
		return false;
	}
	const Variant::Type left_type = left_heap ? p_left.type.builtin_type : builtin_type_of(left_kind);
	const Variant::Type right_type = p_right == nullptr ? Variant::NIL : (right_heap ? p_right->type.builtin_type : builtin_type_of(right_kind));
	if (p_op == Variant::OP_DIVIDE || p_op == Variant::OP_MODULE) {
		if (left_type == Variant::INT && !(right_type != Variant::INT && p_op == Variant::OP_DIVIDE)) {
			return false;
		}
	}
	// Integer vectors by an int or the same vector type: the checked path
	// in a debug build (OPERATOR, never cached for these), the validated
	// evaluator in a release one (gdnc::vector_div(), vector_mod()).
	const bool int_vector_division = (p_op == Variant::OP_DIVIDE || p_op == Variant::OP_MODULE) && (left_type == Variant::VECTOR2I || left_type == Variant::VECTOR3I || left_type == Variant::VECTOR4I) && (right_type == Variant::INT || right_type == left_type);
	// `%` formatting a String or StringName: OPERATOR_VALIDATED's evaluator,
	// whose formatting errors are engine errors, the script going on.
	if (p_op == Variant::OP_MODULE && p_right != nullptr && (left_type == Variant::STRING || left_type == Variant::STRING_NAME) && Variant::get_ptr_operator_evaluator(p_op, left_type, right_type) != nullptr) {
		// Numbered names and labels with one plain decimal placeholder.
		// Leave flags, escaping, other operands and errors to Godot.
		String format;
		if (p_left.mode == Address::CONSTANT && p_left.fold.is_null() && p_left.constant.get_type() == Variant::STRING &&
				right_type == Variant::INT && kind_of(p_right->type) == Kind::INT) {
			const String pattern = p_left.constant;
			const int at = pattern.find("%d");
			if (at >= 0 && pattern.length() <= 64 && pattern.count("%") == 1) {
				format = vformat("gdnc::format_decimal(gdnc::as_variant(%s), %d, %d, %s, %%s);", read(p_left), pattern.length(), at, read(*p_right));
			}
		}
		if (format.is_empty() && emit_text_format(p_target, p_left, *p_right)) {
			return true;
		}
		if (format.is_empty()) {
			format = vformat("gdnc::format_validated(gdnc::as_variant(%s), gdnc::as_variant(%s), %%s);", read(p_left), read(*p_right));
		}
		if (is_variant_variable(p_target)) {
			line(vformat(format, write(p_target)));
			return true;
		}
		line("{");
		depth++;
		declare_storage("Variant", "result");
		line(vformat(format, "result"));
		line(store_variant(p_target, "result"));
		depth--;
		line("}");
		return true;
	}
	const Variant::Type result_type = Variant::get_operator_return_type(p_op, left_type, right_type);
	const Kind result_kind = kind_of_builtin(result_type);
	// `+` making a String (String + String): the engine's operator writes
	// a String, moved into the target, as OPERATOR_VALIDATED writes it
	// into the target's String. (`%` is left to evaluate(), which reports
	// format errors.)
	const bool string_result = result_type == Variant::STRING && p_op == Variant::OP_ADD;
	// A packed array (a transform of one, two joined): the engine's operator
	// writes it into an empty one (gdnc::EmptyPacked), moved into the target,
	// where the untyped path made a Variant of each native operand.
	const bool packed_result = result_type >= Variant::PACKED_BYTE_ARRAY && result_type <= Variant::PACKED_VECTOR4_ARRAY;
	if (result_type == Variant::NIL || (!is_native(result_kind) && !string_result && !packed_result) || Variant::get_ptr_operator_evaluator(p_op, left_type, right_type) == nullptr) {
		return false;
	}
	line("{");
	depth++;
	const String a = operand_storage(p_left, left_heap, "a");
	const String b = p_right != nullptr ? operand_storage(*p_right, right_heap, "b") : String();
	if (string_result) {
		line(vformat("static const GDExtensionPtrOperatorEvaluator evaluate = gdnc::ptr_operator(Variant::%s, %s, %s);", OPERATOR_ENUMS[p_op], type_enum(left_type), type_enum(right_type)));
		if (is_variant_variable(p_target)) {
			// Into the target's String (operands are read before it is written).
			line(vformat("evaluate(&%s, &%s, gdnc::string_in(%s));", a, b, write(p_target)));
		} else {
			declare_storage("String", "result");
			line(vformat("evaluate(&%s, &%s, &result);", a, b));
			line(store(p_target, "std::move(result)"));
		}
		depth--;
		line("}");
		return true;
	}
	if (packed_result) {
		line(vformat("static const GDExtensionPtrOperatorEvaluator evaluate = gdnc::ptr_operator(Variant::%s, %s, %s);", OPERATOR_ENUMS[p_op], type_enum(left_type), type_enum(right_type)));
		line(vformat("gdnc::EmptyPacked<%s> result;", Variant::get_type_name(result_type)));
		line(vformat("evaluate(&%s, %s, &result.get());", a, p_right != nullptr ? "&" + b : String("nullptr")));
		line(store(p_target, "std::move(result.get())"));
		depth--;
		line("}");
		return true;
	}
	String inlined = left_heap || right_heap ? String() : inline_operator(p_op, left_type, right_type, a, b);
	if (int_vector_division) {
		line(vformat("if (gdnc::has_zero(%s)) {", b));
		depth++;
		// Release: the validated evaluator goes on (gdnc::vector_div()).
		line(fail_runtime_or(String(p_op == Variant::OP_DIVIDE ? "String(\"Division by zero error in operator '/'.\")" : "String(\"Modulo by zero error in operator '%'.\")"), ""));
		depth--;
		line("}");
		inlined = vformat("gdnc::vector_%s(%s, %s)", p_op == Variant::OP_DIVIDE ? "div" : "mod", a, b);
	}
	// Two Strings or two StringNames: == and != as their operator==
	// computes them (gdnc::same_string(), same_name()).
	if (left_heap && right_heap && left_type == right_type && (left_type == Variant::STRING || left_type == Variant::STRING_NAME) && (p_op == Variant::OP_EQUAL || p_op == Variant::OP_NOT_EQUAL)) {
		inlined = vformat("%sgdnc::%s(%s, %s)", p_op == Variant::OP_NOT_EQUAL ? "!" : "", left_type == Variant::STRING ? "same_string" : "same_name", a, b);
	}
	// A StringName and a String, in either order (gdnc::same_name_text()).
	if (left_heap && right_heap && ((left_type == Variant::STRING_NAME && right_type == Variant::STRING) || (left_type == Variant::STRING && right_type == Variant::STRING_NAME)) && (p_op == Variant::OP_EQUAL || p_op == Variant::OP_NOT_EQUAL)) {
		const bool name_first = left_type == Variant::STRING_NAME;
		inlined = vformat("%sgdnc::same_name_text(%s, %s)", p_op == Variant::OP_NOT_EQUAL ? "!" : "", name_first ? a : b, name_first ? b : a);
	}
	const bool compared_by_integers = left_type == Variant::INT || left_type == Variant::BOOL || left_type == Variant::VECTOR2I || left_type == Variant::VECTOR3I || left_type == Variant::RECT2I || left_type == Variant::VECTOR4I;
	if (p_op == Variant::OP_IN && right_heap && right_type == Variant::ARRAY && !left_heap && compared_by_integers) {
		line(vformat("static const GDExtensionPtrOperatorEvaluator evaluate = gdnc::ptr_operator(Variant::OP_IN, %s, Variant::ARRAY);", type_enum(left_type)));
		line(vformat("const bool result = gdnc::array_has(%s, %s, %s, evaluate);", type_enum(left_type), a, read(*p_right)));
	} else if (p_op == Variant::OP_IN && right_heap && !left_heap && ((left_type == Variant::INT && right_type >= Variant::PACKED_BYTE_ARRAY && right_type <= Variant::PACKED_FLOAT64_ARRAY) || (left_type == Variant::FLOAT && (right_type == Variant::PACKED_FLOAT32_ARRAY || right_type == Variant::PACKED_FLOAT64_ARRAY)))) {
		// A float in integers is left to the engine: C++ does not define
		// every conversion.
		line(vformat("static const GDExtensionPtrOperatorEvaluator evaluate = gdnc::ptr_operator(Variant::OP_IN, %s, %s);", type_enum(left_type), type_enum(right_type)));
		line(vformat("const bool result = gdnc::packed_has<%s>(%s, %s, evaluate);", Variant::get_type_name(right_type), a, read(*p_right)));
	} else if (!inlined.is_empty()) {
		line(vformat("const %s result = %s;", cpp_type(result_kind), inlined));
	} else {
		line(vformat("static const GDExtensionPtrOperatorEvaluator evaluate = gdnc::ptr_operator(Variant::%s, %s, %s);", OPERATOR_ENUMS[p_op], type_enum(left_type), type_enum(right_type)));
		line(vformat("%s result = %s;", cpp_type(result_kind), zero_value(result_kind)));
		line(vformat("evaluate(&%s, %s, &result);", a, p_right != nullptr ? "&" + b : String("nullptr")));
	}
	line(store(p_target, through_variant("result", result_kind, kind_of(p_target.type))));
	depth--;
	line("}");
	return true;
}

// Whether `p_address` is typed with a builtin type a Variant stores on
// the heap (String, Array, Dictionary...): held in a Variant, which
// always holds that type.
bool ScriptEmitter::is_heap_builtin(const IRAddress &p_address) {
	return kind_of(p_address.type) == Kind::VARIANT && p_address.type.kind == GDScriptDataType::BUILTIN && p_address.type.builtin_type != Variant::NIL && p_address.type.builtin_type != Variant::OBJECT;
}

// An lvalue holding operand `p_address` natively, for the engine's
// pointer functions: a native value (native_lvalue()), or the value
// inside the Variant of a heap-stored builtin, read in place (a String
// or StringName constant is a godot-cpp value already, gdnc::Constant).
String ScriptEmitter::operand_storage(const IRAddress &p_address, bool p_heap, const String &p_name) {
	if (!p_heap) {
		return native_lvalue(p_address, kind_of(p_address.type), p_name);
	}
	const Variant::Type type = p_address.type.builtin_type;
	if (p_address.mode == Address::CONSTANT && p_address.fold.is_null() && (type == Variant::STRING || type == Variant::STRING_NAME)) {
		return vformat("static_cast<const %s &>(%s)", Variant::get_type_name(type), read(p_address));
	}
	return vformat("(*gdnc::internal_value<%s>(%s))", Variant::get_type_name(type), read(p_address));
}

// Member `p_name` of `p_type` as the C++ expression of a plain field (`x`,
// `columns[2]`) in both the engine's struct and godot-cpp's, which the
// engine's getter and setter read and write with a plain conversion
// (SETGET_STRUCT, SETGET_NUMBER_STRUCT and SETGET_STRUCT_CUSTOM in
// core/variant/variant_setget.h): compiled code then reads and writes the
// field itself. Empty for any other member.
String ScriptEmitter::plain_field(Variant::Type p_type, const StringName &p_name) {
	const String name = p_name;
	const auto among = [&](std::initializer_list<const char *> p_names) {
		for (const char *field : p_names) {
			if (name == field) {
				return true;
			}
		}
		return false;
	};
	// SETGET_STRUCT_CUSTOM's x, y, z, w (and origin): the columns.
	const auto column = [&](std::initializer_list<const char *> p_names) {
		int index = 0;
		for (const char *field : p_names) {
			if (name == field) {
				return vformat("columns[%d]", index);
			}
			index++;
		}
		return String();
	};
	switch (p_type) {
		case Variant::VECTOR2:
		case Variant::VECTOR2I:
			return among({ "x", "y" }) ? name : String();
		case Variant::VECTOR3:
		case Variant::VECTOR3I:
			return among({ "x", "y", "z" }) ? name : String();
		case Variant::VECTOR4:
		case Variant::VECTOR4I:
		case Variant::QUATERNION:
			return among({ "x", "y", "z", "w" }) ? name : String();
		case Variant::COLOR:
			return among({ "r", "g", "b", "a" }) ? name : String();
		case Variant::RECT2:
		case Variant::RECT2I:
		case Variant::AABB:
			return among({ "position", "size" }) ? name : String();
		case Variant::PLANE:
			return among({ "normal", "d" }) ? name : String();
		case Variant::TRANSFORM3D:
			return among({ "basis", "origin" }) ? name : String();
		case Variant::TRANSFORM2D:
			return column({ "x", "y", "origin" });
		case Variant::PROJECTION:
			return column({ "x", "y", "z", "w" });
		default:
			return String();
	}
}

// get_named/set_named on a value type (`v.x`): the engine's member getter
// and setter on native storage (GET/SET_NAMED_VALIDATED). Setting needs
// the variable itself and a value of the member's exact type.
bool ScriptEmitter::emit_value_member(const IROp &p_op, bool p_set) {
	const IRAddress &base = address(p_op, p_set ? "target" : "source");
	const Kind base_kind = kind_of(base.type);
	const StringName name = text(p_op, "name");
	if (!is_value(base_kind) || !Variant::has_member(builtin_type_of(base_kind), name)) {
		return false;
	}
	const Variant::Type type = builtin_type_of(base_kind);
	const Kind member_kind = kind_of_builtin(Variant::get_member_type(type, name));
	if (!is_native(member_kind)) {
		return false;
	}
	const String field = plain_field(type, name);
	if (p_set) {
		const IRAddress &value = address(p_op, "source");
		if (!is_variable(base) || kind_of(value.type) != member_kind) {
			return false;
		}
		line("{");
		depth++;
		if (!field.is_empty()) {
			const String member = vformat("%s.%s", read(base), field);
			line(vformat("%s = static_cast<std::remove_reference_t<decltype(%s)>>(%s);", member, member, read(value)));
			depth--;
			line("}");
			op_keeps_self_cache = true; // A plain value's member: no other code runs.
			return true;
		}
		line(vformat("static const GDExtensionPtrSetter setter = gdnc::ptr_setter(%s, %s);", type_enum(type), cached_name(name)));
		line(vformat("setter(&%s, &%s);", read(base), native_lvalue(value, member_kind, "value")));
	} else {
		line("{");
		depth++;
		const String source = native_lvalue(base, base_kind, "base");
		if (!field.is_empty()) {
			line(vformat("const %s value = static_cast<%s>(%s.%s);", cpp_type(member_kind), cpp_type(member_kind), source, field));
			const IRAddress &target = address(p_op, "target");
			line(store(target, through_variant("value", member_kind, kind_of(target.type))));
			depth--;
			line("}");
			op_keeps_self_cache = is_native(kind_of(target.type)); // A Variant store may free an object.
			return true;
		}
		line(vformat("static const GDExtensionPtrGetter getter = gdnc::ptr_getter(%s, %s);", type_enum(type), cached_name(name)));
		line(vformat("%s value = %s;", cpp_type(member_kind), zero_value(member_kind)));
		line(vformat("getter(&%s, &value);", source));
		const IRAddress &target = address(p_op, "target");
		line(store(target, through_variant("value", member_kind, kind_of(target.type))));
	}
	depth--;
	line("}");
	return true;
}

// A method call on a value type with arguments of exactly the method's
// types (write_call_builtin_type()'s validated call): the engine's method
// on native storage, on the variable itself, so a method that modifies
// its value modifies the variable, as in GDScript.
bool ScriptEmitter::emit_value_method(const IROp &p_op, const String &p_name) {
	const IRAddress &base = address(p_op, "base");
	const IRAddress &target = address(p_op, "target");
	const Vector<IRAddress> &args = list(p_op, "args");
	const Kind base_kind = kind_of(base.type);
	if (!is_value(base_kind)) {
		return false;
	}
	const Variant::Type type = builtin_type_of(base_kind);
	const StringName name = p_name;
	if (!Variant::has_builtin_method(type, name) || Variant::is_builtin_method_vararg(type, name) || Variant::is_builtin_method_static(type, name)) {
		return false;
	}
	const int count = Variant::get_builtin_method_argument_count(type, name);
	const auto parameter = [&](int i) { return Variant::get_builtin_method_argument_type(type, name, i); };
	if (!can_pass_defaults(args.size(), count, Variant::get_builtin_method_default_arguments(type, name), parameter)) {
		return false;
	}
	// An untyped argument passes where it holds the parameter's type (an
	// int too for a float, converted as the call by name converts it);
	// anything else makes the call by name (emit_dynamic_call()).
	Vector<String> guards;
	for (int i = 0; i < args.size(); i++) {
		const Kind kind = kind_of(args[i].type);
		const Kind to = kind_of_builtin(parameter(i));
		if (kind == Kind::VARIANT && !args[i].type.has_type() && is_native(to)) {
			const String value = vformat("gdnc::as_variant(%s)", read(args[i]));
			guards.push_back(to == Kind::FLOAT ? vformat("gdnc::is_number(%s)", value) : vformat("gdnc::type_of(%s) == %s", value, type_enum(parameter(i))));
		} else if (!is_native(kind) || builtin_type_of(kind) != parameter(i)) {
			return false;
		}
	}
	const bool returns = Variant::has_builtin_method_return_value(type, name);
	const Variant::Type return_type = returns ? Variant::get_builtin_method_return_type(type, name) : Variant::NIL;
	const Kind return_kind = returns ? kind_of_builtin(return_type) : Kind::VARIANT;
	// A Variant result (AABB.intersects_ray(): null or a Vector3), which the
	// method assigns to a nil Variant.
	const bool variant_result = returns && return_type == Variant::NIL;
	// A result with heap storage (Color.to_html()'s String), held as
	// emit_variant_builtin_method() holds one.
	const bool heap_result = returns && !is_native(return_kind) && !variant_result;
	const bool packed_result = return_type >= Variant::PACKED_BYTE_ARRAY && return_type <= Variant::PACKED_VECTOR4_ARRAY;
	if (returns ? return_type == Variant::OBJECT : target.mode != Address::NIL) {
		return false; // An object result, or the value of a void method (an error, reported by the dynamic call).
	}
	// Argument `p_index`, natively: an untyped one converted (guarded above).
	const auto native_argument = [&](int p_index) {
		const String name = vformat("a%d", p_index);
		if (kind_of(args[p_index].type) != Kind::VARIANT) {
			return native_lvalue(args[p_index], kind_of(args[p_index].type), name);
		}
		const Kind to = kind_of_builtin(parameter(p_index));
		const String value = vformat("gdnc::as_variant(%s)", read(args[p_index]));
		line(vformat("const %s %s = %s;", cpp_type(to), name, to == Kind::FLOAT ? vformat("gdnc::number_of(%s)", value) : read_local_variant_expr(value, to)));
		return name;
	};
	if (!guards.is_empty()) {
		line(vformat("if (%s) {", String(" && ").join(guards)));
		depth++;
	}
	const auto finish = [&]() {
		if (!guards.is_empty()) {
			depth--;
			line("} else {");
			depth++;
			emit_dynamic_call(p_op, p_name);
			depth--;
			line("}");
		}
		return true;
	};
	// Inline where godot-cpp's method is the engine's code, line for line
	// (see inline_operator(); tests/conformance/gdnc/inline_math.gd,
	// inline_methods.gd and inline_rect_basis_methods.gd hash their
	// results): arithmetic, Math::sqrt() and exact rounding only, and
	// nothing that can report an engine error (whose message would name
	// godot-cpp's file instead) unless guarded to the engine's call.
	const auto listed = [&](std::initializer_list<const char *> p_names) {
		for (const char *method : p_names) {
			if (name == StringName(method)) {
				return true;
			}
		}
		return false;
	};
	const bool vector = type == Variant::VECTOR2 || type == Variant::VECTOR3 || type == Variant::VECTOR4;
	const bool vector_2d_3d = type == Variant::VECTOR2 || type == Variant::VECTOR2I || type == Variant::VECTOR3 || type == Variant::VECTOR3I;
	const bool inline_method = (vector && listed({ "length", "length_squared", "dot", "normalized", "distance_to", "distance_squared_to", "direction_to", "is_equal_approx", "is_zero_approx", "is_normalized", "lerp", "floor", "ceil", "round", "is_finite" })) ||
			// Not cross(), Vector4.clamp() or Color.clamp(): the same source,
			// but the engine's arm32 build computes them differently.
			(type == Variant::VECTOR2 && listed({ "limit_length", "clamp", "project", "move_toward", "orthogonal" })) ||
			(type == Variant::VECTOR3 && listed({ "limit_length", "project", "move_toward", "inverse" })) ||
			(type == Variant::VECTOR4 && listed({ "inverse" })) ||
			// The component-wise min, max, abs and sign of 2D and 3D
			// vectors: MIN, MAX, Math::abs() and SIGN per component in both.
			(vector_2d_3d && listed({ "min", "max", "minf", "maxf", "mini", "maxi", "abs", "sign" })) ||
			((type == Variant::RECT2 || type == Variant::AABB) && listed({ "get_center", "is_equal_approx", "is_finite" })) ||
			// has_point() of a Rect2 with a negative size reports an engine
			// error in debug builds: the engine's call (has_point_guard).
			(type == Variant::RECT2 && listed({ "grow", "has_point" })) ||
			(type == Variant::BASIS && listed({ "scaled" })) ||
			(type == Variant::COLOR && listed({ "lerp", "darkened", "lightened", "blend", "inverted", "get_luminance", "is_equal_approx" }));
	if (returns && !variant_result && !heap_result && target.mode != Address::NIL && args.size() == count && inline_method) {
		line("{");
		depth++;
		const String self_value = native_lvalue(base, base_kind, "base");
		Vector<String> arguments;
		for (int i = 0; i < args.size(); i++) {
			arguments.push_back(native_argument(i));
		}
		// The scalar of minf()/mini() as the engine's method gets it (real_t, int32_t).
		if (name == StringName("minf") || name == StringName("maxf")) {
			arguments.write[0] = vformat("static_cast<real_t>(%s)", arguments[0]);
		} else if (name == StringName("mini") || name == StringName("maxi")) {
			arguments.write[0] = vformat("static_cast<int32_t>(%s)", arguments[0]);
		}
		const bool int_abs = name == StringName("abs") && (type == Variant::VECTOR2I || type == Variant::VECTOR3I); // Wraps, as inline_operator().
		const bool has_point_guard = type == Variant::RECT2 && name == StringName("has_point");
		if (has_point_guard) {
			// Only debug templates report negative sizes (MATH_CHECKS).
			// Let the engine report them there so the source file matches.
			line("#if defined(DEBUG_ENABLED) || defined(MATH_CHECKS)");
			line(vformat("if (!(%s.size.x < 0 || %s.size.y < 0)) {", self_value, self_value));
			line("#endif");
			depth++;
		}
		line(vformat("const %s ret = %s;", cpp_type(return_kind), int_abs ? vformat("gdnc::wrap_vector_abs(%s)", self_value) : vformat("%s.%s(%s)", self_value, name, String(", ").join(arguments))));
		line(store(target, through_variant("ret", return_kind, kind_of(target.type))));
		if (has_point_guard) {
			depth--;
			line("#if defined(DEBUG_ENABLED) || defined(MATH_CHECKS)");
			line("} else {");
			depth++;
			emit_dynamic_call(p_op, p_name);
			depth--;
			line("}");
			line("#endif");
		}
		depth--;
		line("}");
		return finish();
	}
	line("{");
	depth++;
	line(vformat("static const GDExtensionPtrBuiltInMethod method = gdnc::ptr_builtin_method(%s, %s, INT64_C(%d));", type_enum(type), cached_name(name), (int64_t)Variant::get_builtin_method_hash(type, name)));
	const String self_value = native_lvalue(base, base_kind, "base");
	Vector<String> pointers;
	for (int i = 0; i < args.size(); i++) {
		pointers.push_back("&" + native_argument(i));
	}
	const Vector<Variant> defaults = Variant::get_builtin_method_default_arguments(type, name);
	for (int i = args.size(); i < count; i++) {
		pointers.push_back(default_argument(parameter(i), defaults[i - (count - defaults.size())], i));
	}
	String arguments = "nullptr";
	if (!pointers.is_empty()) {
		line(vformat("const GDExtensionConstTypePtr args[] = { %s };", String(", ").join(pointers)));
		arguments = "args";
	}
	String result_pointer = variant_result ? "&ret.get()" : (returns ? "&ret" : "nullptr");
	if (variant_result) {
		line("gdnc::LocalVariant ret;");
	} else if (heap_result && return_type == Variant::STRING) {
		declare_storage("String", "ret"); // Empty without an engine call; the method assigns it.
	} else if (heap_result && packed_result) {
		line(vformat("gdnc::EmptyPacked<%s> ret;", Variant::get_type_name(return_type)));
		result_pointer = "&ret.get()";
	} else if (heap_result) {
		line(vformat("%s ret = %s();", Variant::get_type_name(return_type), Variant::get_type_name(return_type)));
	} else if (returns) {
		line(vformat("%s ret = %s;", cpp_type(return_kind), zero_value(return_kind)));
	}
	line(vformat("method(&%s, %s, %s, %d);", self_value, arguments, result_pointer, count));
	if (returns && target.mode != Address::NIL) {
		String value;
		if (variant_result) {
			value = read_local_variant("ret", kind_of(target.type), true);
		} else if (heap_result) {
			value = packed_result ? "std::move(ret.get())" : "std::move(ret)";
		} else {
			value = through_variant("ret", return_kind, kind_of(target.type));
		}
		line(store(target, value));
	}
	depth--;
	line("}");
	return finish();
}

// The same validated call (CALL_BUILTIN_TYPE_VALIDATED) on a base held as
// a Variant: String, Array, Dictionary and the other builtin types with
// heap storage. The engine's method works on the value inside the
// Variant, so a method that modifies it (push_back on a packed array)
// modifies the variable, as in the interpreter. The interpreter
// validates only calls whose every argument has exactly the parameter's
// builtin type (IS_BUILTIN_TYPE); a call with a Variant parameter
// (`dictionary.get(key, default)`, `array.has(value)`) it makes by name
// (OPCODE_CALL), which, the base's type being known, reaches the same
// method with the same arguments, as a Variant parameter takes any
// value: compiled code calls it directly.
bool ScriptEmitter::emit_variant_builtin_method(const IROp &p_op, const String &p_name) {
	const IRAddress &base = address(p_op, "base");
	const IRAddress &target = address(p_op, "target");
	const Vector<IRAddress> &args = list(p_op, "args");
	const Variant::Type type = Variant::get_type_by_name(text(p_op, "type"));
	const StringName name = p_name;
	if (kind_of(base.type) != Kind::VARIANT || type == Variant::NIL || type == Variant::OBJECT || type == Variant::VARIANT_MAX) {
		return false;
	}
	if (!Variant::has_builtin_method(type, name) || Variant::is_builtin_method_vararg(type, name) || Variant::is_builtin_method_static(type, name)) {
		return false;
	}
	const int count = Variant::get_builtin_method_argument_count(type, name);
	const Vector<Variant> defaults = Variant::get_builtin_method_default_arguments(type, name);
	if (!can_pass_defaults(args.size(), count, defaults, [&](int i) { return Variant::get_builtin_method_argument_type(type, name, i); })) {
		return false;
	}
	for (int i = 0; i < args.size(); i++) {
		const Variant::Type parameter = Variant::get_builtin_method_argument_type(type, name, i);
		if (parameter != Variant::NIL && (parameter == Variant::OBJECT || args[i].type.kind != GDScriptDataType::BUILTIN || args[i].type.builtin_type != parameter)) {
			return false;
		}
	}
	const bool returns = Variant::has_builtin_method_return_value(type, name);
	const Variant::Type return_type = returns ? Variant::get_builtin_method_return_type(type, name) : Variant::NIL;
	if (returns ? return_type == Variant::OBJECT : target.mode != Address::NIL) {
		return false; // An object result, or the value of a void method (an error, reported by the dynamic call).
	}
	// Array::size() and is_empty() read the size in place
	// (gdnc::array_size()), as do the packed arrays' (packed_size()),
	// Dictionary's (dictionary_size()) and String::length() and is_empty()
	// (string_length(), and name_length() of a StringName).
	const bool is_text = type == Variant::STRING || type == Variant::STRING_NAME;
	const bool is_empty = name == StringName("is_empty");
	if (target.mode != Address::NIL && (is_empty || name == StringName(is_text ? "length" : "size"))) {
		String size;
		if (type == Variant::ARRAY) {
			size = vformat("gdnc::array_size(gdnc::as_variant(%s))", read(base));
		} else if (type >= Variant::PACKED_BYTE_ARRAY && type <= Variant::PACKED_VECTOR4_ARRAY) {
			size = vformat("gdnc::packed_size<%s>(gdnc::as_variant(%s))", Variant::get_type_name(type), read(base));
		} else if (type == Variant::STRING) {
			size = vformat("gdnc::string_length(gdnc::as_variant(%s))", read(base));
		} else if (type == Variant::STRING_NAME) {
			size = vformat("gdnc::name_length(gdnc::as_variant(%s))", read(base));
		} else if (type == Variant::DICTIONARY) {
			size = vformat("gdnc::dictionary_size(gdnc::as_variant(%s))", read(base));
		}
		if (!size.is_empty()) {
			line(store(target, through_variant(is_empty ? "(" + size + " == 0)" : size, is_empty ? Kind::BOOL : Kind::INT, kind_of(target.type))));
			return true;
		}
	}
	// begins_with() and ends_with() compare the characters in place
	// (gdnc::text_has_edge()).
	const bool ends_with = name == StringName("ends_with");
	if (is_text && target.mode != Address::NIL && (ends_with || name == StringName("begins_with"))) {
		line("{");
		depth++;
		const String edge = heap_argument(args[0], 0);
		line(store(target, through_variant(vformat("gdnc::text_has_edge(gdnc::as_variant(%s), *%s, %s)", read(base), edge, ends_with ? "true" : "false"), Kind::BOOL, kind_of(target.type))));
		depth--;
		line("}");
		return true;
	}
	// Dictionary.get() and has() read natively where the runtime can
	// (gdnc::dictionary_get(), dictionary_has()); the engine's call
	// otherwise.
	const bool get = name == StringName("get") && !args.is_empty();
	if (type == Variant::DICTIONARY && target.mode != Address::NIL && !dictionary_read_fallback && (get || (name == StringName("has") && args.size() == 1))) {
		line("{");
		depth++;
		const String dictionary = vformat("gdnc::as_variant(%s)", read(base));
		// Held natively where the value is (variant_argument()): an int
		// key or default made into a Variant by godot-cpp is two engine calls.
		const String key = "*" + variant_argument(args[0], 0);
		const LazyDefault *lazy = get && args.size() == 2 && args[1].mode == Address::TEMPORARY ? lazy_defaults.getptr(args[1].slot) : nullptr;
		if (lazy != nullptr && lazy->get_op != current_op) {
			lazy = nullptr;
		}
		if (get && lazy != nullptr) {
			line("gdnc::LocalVariant found;");
			line(vformat("if (gdnc::dictionary_get_or_empty(%s, %s, %s, found.get())) {", dictionary, key, type_enum(lazy->type)));
			depth++;
			emit_function_state_check("found.get()");
			line(store(target, read_local_variant("found", kind_of(target.type), true)));
		} else if (get) {
			const String fallback = args.size() > 1 ? "*" + variant_argument(args[1], 1) : String(NIL_CONSTANT);
			line("gdnc::LocalVariant found;");
			line(vformat("if (gdnc::dictionary_get(%s, %s, %s, found.get())) {", dictionary, key, fallback));
			depth++;
			emit_function_state_check("found.get()");
			line(store(target, read_local_variant("found", kind_of(target.type), true)));
		} else {
			line("bool found = false;");
			line(vformat("if (gdnc::dictionary_has(%s, %s, found)) {", dictionary, key));
			depth++;
			line(store(target, through_variant("found", Kind::BOOL, kind_of(target.type))));
		}
		depth--;
		line("} else {");
		depth++;
		if (lazy != nullptr) {
			// The engine's call needs the default.
			line(vformat("gdnc::construct_empty(%s, %s);", write(args[1]), type_enum(lazy->type)));
		}
		dictionary_read_fallback = true;
		emit_variant_builtin_method(p_op, p_name);
		dictionary_read_fallback = false;
		depth--;
		line("}");
		depth--;
		line("}");
		if (lazy != nullptr) {
			lazy_defaults.erase(args[1].slot);
		}
		return true;
	}
	line("{");
	depth++;
	// Array::front(), back(), has() and find() read the elements in place
	// (gdnc::array_element(), array_find()); the engine's call for what they
	// leave to it (an empty Array's error, a value it converts or refuses).
	const bool array_value = type == Variant::ARRAY && target.mode != Address::NIL;
	const bool array_end = array_value && args.is_empty() && (name == StringName("front") || name == StringName("back"));
	const bool array_search = array_value && args.size() == 1 && (name == StringName("has") || name == StringName("find"));
	const String method = vformat("static const GDExtensionPtrBuiltInMethod method = gdnc::ptr_builtin_method(%s, %s, INT64_C(%d));", type_enum(type), cached_name(name), (int64_t)Variant::get_builtin_method_hash(type, name));
	if (!array_end && !array_search) {
		line(method);
	}
	String self_variant = variable_receiver(base);
	if (self_variant.is_empty() && base.mode == Address::CONSTANT && Variant::is_builtin_method_const(type, name)) {
		// A constant read in place by a method that leaves it alone, as
		// the interpreter's validated call reads its constant table.
		self_variant = vformat("gdnc::as_variant(%s)", read(base));
	}
	if (self_variant.is_empty()) {
		line(vformat("Variant base = %s;", read(base)));
		self_variant = "base";
	}
	Vector<String> pointers;
	for (int i = 0; i < args.size(); i++) {
		const Kind kind = kind_of(args[i].type);
		if (Variant::get_builtin_method_argument_type(type, name, i) == Variant::NIL) {
			pointers.push_back(variant_argument(args[i], i)); // A Variant parameter takes a Variant.
		} else if (is_native(kind)) {
			pointers.push_back("&" + native_lvalue(args[i], kind, vformat("a%d", i)));
		} else {
			pointers.push_back(heap_argument(args[i], i));
		}
	}
	for (int i = args.size(); i < count; i++) {
		pointers.push_back(default_argument(Variant::get_builtin_method_argument_type(type, name, i), defaults[i - (count - defaults.size())], i));
	}
	String arguments = "nullptr";
	if (!pointers.is_empty()) {
		line(vformat("const GDExtensionConstTypePtr args[] = { %s };", String(", ").join(pointers)));
		arguments = "args";
	}
	const Kind return_kind = return_type == Variant::NIL ? Kind::VARIANT : kind_of_builtin(return_type);
	const bool variant_result = returns && return_type == Variant::NIL;
	// A result with heap storage (a String, an Array, a Dictionary...)
	// written straight into a local or temporary target
	// holding that type, as the interpreter's validated call writes into
	// its typed target: the engine's assignment takes the result's
	// reference, and the old value goes after the call. A target of another
	// type is made an empty one first. Not a member, which code the call
	// runs (a map() callback) could read, nor a target that is also the base
	// or an argument. Not a packed array either: a Variant holds one through
	// a reference its copies share (PackedArrayRef), so writing into it
	// would change every variable the target was copied to.
	const bool packed_result = return_type >= Variant::PACKED_BYTE_ARRAY && return_type <= Variant::PACKED_VECTOR4_ARRAY;
	bool in_place = returns && !variant_result && return_kind == Kind::VARIANT && !packed_result && target.mode != Address::MEMBER && is_variant_variable(target) && takes_heap_result(target, return_type);
	const auto same_address = [&](const IRAddress &p_other) { return p_other.mode == target.mode && p_other.slot == target.slot; };
	in_place = in_place && !same_address(base);
	for (const IRAddress &arg : args) {
		in_place = in_place && !same_address(arg);
	}
	String result_pointer = variant_result ? "&ret.get()" : (returns ? "&ret" : "nullptr");
	if (in_place && return_type == Variant::STRING) {
		// The target's String, an empty one first if it holds another type
		// (gdnc::string_in(), no engine call).
		result_pointer = vformat("gdnc::string_in(%s)", write(target));
	} else if (in_place) {
		line(vformat("if (gdnc::type_of(%s) != %s) {", write(target), type_enum(return_type)));
		line(vformat("\tgdnc::construct_empty(%s, %s);", write(target), type_enum(return_type)));
		line("}");
		result_pointer = vformat("gdnc::internal_pointer<%s>(%s)", Variant::get_type_name(return_type), write(target));
	} else if (variant_result) {
		// The method assigns its Variant result to `ret`, nil until then.
		line("gdnc::LocalVariant ret;");
	} else if (returns) {
		// A result of a type with heap storage is a godot-cpp value of that type.
		const String storage = return_kind == Kind::VARIANT ? String(Variant::get_type_name(return_type)) : cpp_type(return_kind);
		if (storage == "String") {
			declare_storage("String", "ret"); // Empty without an engine call; the method assigns it.
		} else if (packed_result) {
			// The same for a packed array (gdnc::EmptyPacked).
			line(vformat("gdnc::EmptyPacked<%s> ret;", storage));
			result_pointer = "&ret.get()";
		} else {
			line(vformat("%s ret = %s();", storage, storage));
		}
	}
	const String call = vformat("method(gdnc::internal_value<%s>(%s), %s, %s, %d);", Variant::get_type_name(type), self_variant, arguments, result_pointer, count);
	if (array_end || array_search) {
		if (array_end) {
			line(vformat("if (const Variant *element = gdnc::array_element(%s, %d)) {", self_variant, name == StringName("front") ? 0 : -1));
			line("\tgdnc::assign(ret.get(), *element);");
		} else {
			line(vformat("const int64_t found = gdnc::array_find(%s, *%s);", self_variant, pointers[0]));
			line("if (found != gdnc::ARRAY_FIND_ENGINE) {");
			line(name == StringName("has") ? "\tret = found >= 0;" : "\tret = found;");
		}
		line("} else {");
		line("\t" + method);
		line("\t" + call);
		line("}");
	} else {
		line(call);
	}
	if (returns && target.mode != Address::NIL && !in_place) {
		if (variant_result) {
			// The interpreter makes this call by name (see above), and so checks its result.
			emit_function_state_check("ret.get()");
			line(store(target, read_local_variant("ret", kind_of(target.type), true)));
		} else {
			line(store(target, is_native(return_kind) ? through_variant("ret", return_kind, kind_of(target.type)) : String(packed_result ? "std::move(ret.get())" : "std::move(ret)")));
		}
	}
	depth--;
	line("}");
	return true;
}

// `p_address`, or the int constant a known temporary holds
// (known_temporaries), which reads the same value natively.
IRAddress ScriptEmitter::known_operand(const IRAddress &p_address) const {
	const int64_t *known = p_address.mode == Address::TEMPORARY ? known_temporaries.getptr(p_address.slot) : nullptr;
	if (known == nullptr) {
		return p_address;
	}
	IRAddress constant;
	constant.mode = Address::CONSTANT;
	constant.type.kind = GDScriptDataType::BUILTIN;
	constant.type.builtin_type = Variant::INT;
	constant.constant = *known;
	return constant;
}

bool ScriptEmitter::emit_binary_operator(const IROp &p_op) {
	const IRAddress left = known_operand(address(p_op, "left"));
	const IRAddress right = known_operand(address(p_op, "right"));
	const IRAddress &target = address(p_op, "target");
	if (target.mode == Address::TEMPORARY) {
		known_temporaries.erase(target.slot);
	}
	return emit_binary_operator_known(p_op, left, right);
}

bool ScriptEmitter::emit_binary_operator_known(const IROp &p_op, const IRAddress &left, const IRAddress &right) {
	const IRAddress &target = address(p_op, "target");
	const Variant::Operator op = operator_from_name(text(p_op, "operator"));
	if (op == Variant::OP_MAX) {
		return fail(p_op.line, vformat("operator '%s'", text(p_op, "operator")));
	}
	const Pair<Kind, Kind> *known = numeric_reads.getptr(current_op);
	const Kind left_kind = known ? known->first : kind_of(left.type);
	const Kind right_kind = known ? known->second : kind_of(right.type);
	const bool numeric = (left_kind == Kind::INT || left_kind == Kind::FLOAT) && (right_kind == Kind::INT || right_kind == Kind::FLOAT);
	// A proven operation still stores into its original Variant temporary.
	// Select the native operator by the result type, leaving store() to box it.
	const Kind target_kind = known ? kind_of_builtin(Variant::get_operator_return_type(op, builtin_type_of(left_kind), builtin_type_of(right_kind))) : kind_of(target.type);
	const String a = known ? through_variant(read(left), kind_of(left.type), left_kind) : read(left);
	const String b = known ? through_variant(read(right), kind_of(right.type), right_kind) : read(right);

	// `x == null` and `x != null`, either way round: gdnc::is_null(), which
	// never fails, as the engine compares every type with nil; no Variant of
	// null is built and no engine evaluator called.
	const auto is_null_constant = [](const IRAddress &p_address) {
		return p_address.mode == Address::CONSTANT && p_address.fold.is_null() && p_address.constant.get_type() == Variant::NIL;
	};
	if ((op == Variant::OP_EQUAL || op == Variant::OP_NOT_EQUAL) && (is_null_constant(left) || is_null_constant(right)) && (target_kind == Kind::BOOL || target_kind == Kind::VARIANT)) {
		const String test = vformat("gdnc::is_null(gdnc::as_variant(%s))", is_null_constant(right) ? a : b);
		line(store(target, op == Variant::OP_EQUAL ? test : "!" + test));
		return true;
	}

	// Two values typed as objects (or one and null): gdnc::objects_equal(),
	// which compares their objects as the engine's object evaluators do.
	const auto object_typed = [](const IRAddress &p_address) {
		return p_address.mode == Address::SELF || p_address.type.kind == GDScriptDataType::NATIVE || p_address.type.kind == GDScriptDataType::SCRIPT || p_address.type.kind == GDScriptDataType::GDSCRIPT;
	};
	if ((op == Variant::OP_EQUAL || op == Variant::OP_NOT_EQUAL) && object_typed(left) && object_typed(right) && (target_kind == Kind::BOOL || target_kind == Kind::VARIANT)) {
		line(store(target, vformat("gdnc::objects_equal(%s, gdnc::as_variant(%s), gdnc::as_variant(%s))", op == Variant::OP_EQUAL ? "true" : "false", a, b)));
		return true;
	}

	// Native fast paths, where C++ gives exactly GDScript's result
	// (variant_op.cpp): int / and % report division by zero, as
	// OperatorEvaluatorDivNZ/ModNZ do; float division never fails.
	if (numeric && is_scalar(target_kind)) {
		const bool ints = left_kind == Kind::INT && right_kind == Kind::INT;
		if (ints && target_kind == Kind::INT && (op == Variant::OP_DIVIDE || op == Variant::OP_MODULE)) {
			if (right.mode == Address::CONSTANT && right.fold.is_null() && right.constant.get_type() == Variant::INT && int64_t(right.constant) != 0) {
				// A constant divisor other than 0 (`i % 64`): no check to emit.
				line(store(target, vformat("gdnc::%s(%s, %s)", op == Variant::OP_DIVIDE ? "int_div" : "int_mod", a, b)));
				return true;
			}
			// A divisor computed on the device (`i / 2 ** 10`): where it holds
			// this machine's value, as wherever the device's maths agrees, C++
			// divides by that constant (a shift or a multiply); the device's
			// own value otherwise.
			if (right.mode == Address::CONSTANT && right.fold.is_valid() && right.constant.get_type() == Variant::INT && int64_t(right.constant) != 0) {
				const String here = constant_expr(right.constant);
				// Tested once per call (emit_ops()), so that the compiler can
				// keep the test out of a loop; not in a coroutine, whose
				// resume jumps would cross it.
				String test = vformat("%s == %s", b, here);
				if (!coroutine && b.begins_with("folded_") && b.is_valid_ascii_identifier()) {
					const Pair<String, String> divisor(b, here);
					if (!divisor_copies.has(divisor)) {
						divisor_copies.push_back(divisor);
					}
					test = "divisors_here";
				}
				line(vformat("if (%s) {", test));
				depth++;
				line(store(target, vformat("gdnc::%s(%s, %s)", op == Variant::OP_DIVIDE ? "int_div" : "int_mod", a, here)));
				depth--;
				line(vformat("} else if (%s == 0) {", b));
			} else {
				line(vformat("if (%s == 0) {", b));
			}
			depth++;
			// Release: the interpreter's validated evaluator divides in
			// C++, undefined by zero; ARM gives 0, and the dividend for %.
			line(fail_runtime_or(String(op == Variant::OP_DIVIDE ? "String(\"Division by zero error in operator '/'.\")" : "String(\"Modulo by zero error in operator '%'.\")"),
					store(target, op == Variant::OP_DIVIDE ? String("int64_t(0)") : a)));
			depth--;
			line("} else {");
			depth++;
			line(store(target, vformat("gdnc::%s(%s, %s)", op == Variant::OP_DIVIDE ? "int_div" : "int_mod", a, b)));
			depth--;
			line("}");
			return true;
		}
		if (op == Variant::OP_DIVIDE && !ints && target_kind == Kind::FLOAT) {
			line(store(target, vformat("double(%s) / double(%s)", a, b)));
			return true;
		}
		const char *wrap = op == Variant::OP_ADD ? "wrap_add" : op == Variant::OP_SUBTRACT ? "wrap_sub"
				: op == Variant::OP_MULTIPLY											   ? "wrap_mul"
																						   : nullptr;
		if (wrap != nullptr && ints && target_kind == Kind::INT) {
			line(store(target, vformat("gdnc::%s(%s, %s)", wrap, a, b)));
			return true;
		}
		const char *symbol = nullptr;
		switch (op) {
			case Variant::OP_ADD:
				symbol = "+";
				break;
			case Variant::OP_SUBTRACT:
				symbol = "-";
				break;
			case Variant::OP_MULTIPLY:
				symbol = "*";
				break;
			case Variant::OP_EQUAL:
				symbol = "==";
				break;
			case Variant::OP_NOT_EQUAL:
				symbol = "!=";
				break;
			case Variant::OP_LESS:
				symbol = "<";
				break;
			case Variant::OP_LESS_EQUAL:
				symbol = "<=";
				break;
			case Variant::OP_GREATER:
				symbol = ">";
				break;
			case Variant::OP_GREATER_EQUAL:
				symbol = ">=";
				break;
			default:
				break;
		}
		const bool comparison = op >= Variant::OP_EQUAL && op <= Variant::OP_GREATER_EQUAL;
		const bool float_arithmetic = !ints && target_kind == Kind::FLOAT;
		if (symbol != nullptr && ((comparison && target_kind == Kind::BOOL) || float_arithmetic)) {
			line(store(target, vformat("%s %s %s", a, symbol, b)));
			return true;
		}
	}
	// and, or and xor of ints, floats and bools (OperatorEvaluatorAnd, Or,
	// Xor: C++'s truth of each operand), comparisons of bools, and the bit
	// operators of ints, which the interpreter's validated evaluators
	// compute with the same C++ (variant_op.h). Shifts go through
	// gdnc::shift_left()/shift_right(), which leave a count outside 0-63,
	// undefined in C++, to the engine's own evaluator.
	if (is_scalar(left_kind) && is_scalar(right_kind) && is_scalar(target_kind)) {
		const bool ints = left_kind == Kind::INT && right_kind == Kind::INT;
		const bool bools = left_kind == Kind::BOOL && right_kind == Kind::BOOL;
		String value;
		if (op == Variant::OP_AND || op == Variant::OP_OR || op == Variant::OP_XOR) {
			const char *symbol = op == Variant::OP_AND ? "&&" : (op == Variant::OP_OR ? "||" : "!=");
			value = vformat("(static_cast<bool>(%s) %s static_cast<bool>(%s))", a, symbol, b);
		} else if (bools && (op == Variant::OP_EQUAL || op == Variant::OP_NOT_EQUAL || op == Variant::OP_LESS || op == Variant::OP_LESS_EQUAL || op == Variant::OP_GREATER || op == Variant::OP_GREATER_EQUAL)) {
			// OperatorEvaluatorEqual...GreaterEqual<bool, bool>: C++'s comparison of the bools.
			const char *symbol = op == Variant::OP_EQUAL ? "==" : op == Variant::OP_NOT_EQUAL ? "!=" : op == Variant::OP_LESS ? "<" : op == Variant::OP_LESS_EQUAL ? "<=" : op == Variant::OP_GREATER ? ">" : ">=";
			value = vformat("(%s %s %s)", a, symbol, b);
		} else if (ints && target_kind == Kind::INT && (op == Variant::OP_BIT_AND || op == Variant::OP_BIT_OR || op == Variant::OP_BIT_XOR)) {
			const char *symbol = op == Variant::OP_BIT_AND ? "&" : op == Variant::OP_BIT_OR ? "|"
																							: "^";
			value = vformat("(%s %s %s)", a, symbol, b);
		} else if (ints && target_kind == Kind::INT && (op == Variant::OP_SHIFT_LEFT || op == Variant::OP_SHIFT_RIGHT)) {
			value = vformat("gdnc::%s(%s, %s)", op == Variant::OP_SHIFT_LEFT ? "shift_left" : "shift_right", a, b);
		}
		if (!value.is_empty()) {
			line(store(target, value));
			return true;
		}
	}

	// A String format with an operand inferred, untyped in the source: the
	// interpreter's OPCODE_OPERATOR, whose debug build stops at a format
	// error (gdnc::evaluate_at()).
	const bool untyped_format = untyped_format_ops.has(current_op) && left.type.kind == GDScriptDataType::BUILTIN && (left.type.builtin_type == Variant::STRING || left.type.builtin_type == Variant::STRING_NAME);
	if (!untyped_format && emit_value_operator(target, op, left, &right)) {
		return true;
	}
	const String message = vformat("gdnc::operator_error(Variant::%s, gdnc::as_variant(%s), gdnc::as_variant(%s))", OPERATOR_ENUMS[op], a, b);
	const char *function = "evaluate_at";
	if ((op == Variant::OP_EQUAL || op == Variant::OP_NOT_EQUAL) && !left.type.has_type() && right.mode == Address::CONSTANT && right.fold.is_null()) {
		if (right.constant.get_type() == Variant::STRING) {
			function = "compare_string_literal";
		} else if (right.constant.get_type() == Variant::STRING_NAME) {
			function = "compare_name_literal";
		}
	}
	emit_operator_at_place(target, op, message, variant_operand(left), variant_operand(right), function);
	return true;
}

// OPCODE_OPERATOR for operands whose types are not both known: the place
// keeps the operand types of its first run, as the opcode does, and
// gdnc::evaluate_at() follows the opcode's rules for them. A failure stops
// the function, in a release build only where the interpreter's does
// (invalid operands on the first run).
void ScriptEmitter::emit_operator_at_place(const IRAddress &p_target, Variant::Operator p_op, const String &p_message, const String &p_a, const String &p_b, const char *p_function) {
	const bool into_target = is_variant_variable(p_target);
	line("{");
	depth++;
	line("static std::atomic<uint32_t> place{ 0 };");
	if (!into_target) {
		declare_storage("Variant", "result");
	}
	line(vformat("if (!gdnc::%s(Variant::%s, %s, %s, %s, place)) {", p_function, OPERATOR_ENUMS[p_op], p_a, p_b, into_target ? write(p_target) : String("result")));
	depth++;
	line(fail_runtime(p_message));
	depth--;
	line("}");
	if (!into_target) {
		line(store_variant(p_target, "result"));
	}
	depth--;
	line("}");
}

// Emits the checks write_assign_with_conversion() makes before storing
// `p_value` (held as `p_value_kind`) in a variable typed `p_type`, and
// returns the value to store, or an empty string if unsupported.
String ScriptEmitter::converted(const String &p_value, Kind p_value_kind, const GDScriptDataType &p_type, bool p_discarded) {
	const char *message = "Trying to assign value of type '%s' to a variable of type '%s'.";
	const Kind kind = kind_of(p_type);
	if (is_native(kind)) {
		if (needs_conversion_check(p_value_kind, kind)) {
			line(vformat("if (!gdnc::can_convert_strict(gdnc::as_variant(%s), %s)) {", p_value, variant_type_enum(kind)));
			depth++;
			line(conversion_error(message, p_value, p_type));
			depth--;
			line("}");
		}
		return through_variant(p_value, p_value_kind, kind);
	}
	switch (p_type.kind) {
		case GDScriptDataType::VARIANT:
			return p_value;
		case GDScriptDataType::BUILTIN:
			if (is_typed_container(p_type)) {
				return typed_container_check(p_value, p_type) ? p_value : String();
			}
			return checked_conversion(p_value, p_type.builtin_type, conversion_error(message, p_value, p_type), p_discarded);
		case GDScriptDataType::NATIVE:
		case GDScriptDataType::SCRIPT:
		case GDScriptDataType::GDSCRIPT:
			return emit_object_check(p_value, p_type) ? p_value : String();
		default:
			break;
	}
	fail(op_line, vformat("conversion to %s", type_to_text(p_type)));
	return String();
}

// The check before storing `p_value` where an engine class or a script is
// expected (ASSIGN_TYPED_NATIVE / ASSIGN_TYPED_SCRIPT, and the RETURN_
// opcodes): a runtime error unless it is null or an instance of it.
bool ScriptEmitter::emit_object_check(const String &p_value, const GDScriptDataType &p_type, bool p_return) {
	String check;
	if (p_type.kind == GDScriptDataType::NATIVE) {
		check = vformat("gdnc::check_native(gdnc::as_variant(%s), %s, error, %s)", p_value, native_class_name(p_type.native_type), p_return ? "true" : "false");
	} else {
		const String script = script_class(p_type);
		if (script.is_empty()) {
			return false;
		}
		check = vformat("gdnc::check_script(gdnc::as_variant(%s), %s, error, %s)", p_value, script, p_return ? "true" : "false");
	}
	line("{");
	depth++;
	declare_storage("String", "error");
	line(vformat("if (!%s) {", check));
	depth++;
	// Release: ASSIGN_TYPED_NATIVE/SCRIPT check nothing and assign; the
	// RETURN_ opcodes leave the function, returning null.
	line(p_return ? fail_runtime("error") : fail_runtime_or("error", ""));
	depth--;
	line("}");
	depth--;
	line("}");
	return true;
}

// A typed container type as the interpreter's messages write it:
// "Array[int]", "Dictionary[String, Player]" (_get_element_type() in
// gdscript_vm.cpp names a script element by debug_get_script_name()).
String ScriptEmitter::container_type_text(const GDScriptDataType &p_type) {
	Vector<String> elements;
	for (const GDScriptDataType &element : p_type.container_element_types) {
		switch (element.kind) {
			case GDScriptDataType::SCRIPT:
			case GDScriptDataType::GDSCRIPT:
				elements.push_back(GDScript::debug_get_script_name(element.script_type));
				break;
			case GDScriptDataType::NATIVE:
				elements.push_back(element.native_type);
				break;
			case GDScriptDataType::BUILTIN:
				elements.push_back(Variant::get_type_name(element.builtin_type));
				break;
			default:
				elements.push_back(Variant::get_type_name(Variant::NIL));
		}
	}
	return Variant::get_type_name(p_type.builtin_type) + "[" + String(", ").join(elements) + "]";
}

// ASSIGN_TYPED_ARRAY / ASSIGN_TYPED_DICTIONARY: no conversion, only a check.
bool ScriptEmitter::typed_container_check(const String &p_value, const GDScriptDataType &p_type, bool p_return) {
	const String test = typed_container_test(p_value, p_type, true);
	if (test.is_empty()) {
		return false;
	}
	line(vformat("if (!%s) {", test));
	depth++;
	line(fail_runtime(vformat("gdnc::container_type_error(gdnc::as_variant(%s), %s, %s)", p_value, string_expr(container_type_text(p_type)), p_return ? "true" : "false")));
	depth--;
	line("}");
	return true;
}

bool ScriptEmitter::emit_assign_with_conversion(const IROp &p_op) {
	const IRAddress &target = address(p_op, "target");
	const IRAddress &source = address(p_op, "source");
	return store_converted(target, read(source), kind_of(source.type), cleared_next(source) && kind_of(target.type) == Kind::VARIANT);
}

bool ScriptEmitter::emit_unary_operator(const IROp &p_op) {
	const IRAddress &target = address(p_op, "target");
	const IRAddress &operand = address(p_op, "operand");
	const Variant::Operator op = operator_from_name(text(p_op, "operator"));
	if (op == Variant::OP_MAX) {
		return fail(p_op.line, vformat("operator '%s'", text(p_op, "operator")));
	}
	const String a = read(operand);
	const Kind kind = kind_of(operand.type);
	// Native fast paths with exactly GDScript's result (int negation wraps).
	if (op == Variant::OP_NOT && is_scalar(kind) && kind_of(target.type) == Kind::BOOL) {
		line(store(target, vformat("!static_cast<bool>(%s)", a)));
		return true;
	}
	if (op == Variant::OP_BIT_NEGATE && kind == Kind::INT && kind_of(target.type) == Kind::INT) {
		line(store(target, vformat("~%s", a)));
		return true;
	}
	if (op == Variant::OP_POSITIVE && (kind == Kind::INT || kind == Kind::FLOAT) && kind_of(target.type) == kind) {
		line(store(target, a));
		return true;
	}
	if (op == Variant::OP_NEGATE && kind == Kind::INT && kind_of(target.type) == Kind::INT) {
		line(store(target, vformat("gdnc::wrap_sub(0, %s)", a)));
		return true;
	}
	if (op == Variant::OP_NEGATE && kind == Kind::FLOAT && kind_of(target.type) == Kind::FLOAT) {
		line(store(target, vformat("-%s", a)));
		return true;
	}
	if (emit_value_operator(target, op, operand, nullptr)) {
		return true;
	}
	if (op == Variant::OP_NOT) {
		// `not`: the same for every type both ways (the validated evaluator
		// is Variant::evaluate()'s), read in place where it can be.
		line("{");
		depth++;
		declare_storage("Variant", "result");
		line("bool valid = false;");
		line(vformat("gdnc::evaluate_not(%s, result, valid);", variant_operand(operand)));
		line("if (!valid) {");
		depth++;
		line(fail_runtime(vformat("gdnc::operator_error(Variant::OP_NOT, gdnc::as_variant(%s), gdnc::nil_variant.get())", a)));
		depth--;
		line("}");
		line(store_variant(target, "result"));
		depth--;
		line("}");
		return true;
	}
	// As a binary operator, its second operand nil.
	const String nil = "gdnc::nil_variant.get()";
	emit_operator_at_place(target, op, vformat("gdnc::operator_error(Variant::%s, gdnc::as_variant(%s), %s)", OPERATOR_ENUMS[op], a, nil), variant_operand(operand), nil);
	return true;
}

// `is` (write_type_test): builtin, typed container, engine class and
// script types.
bool ScriptEmitter::emit_type_test(const IROp &p_op) {
	const IRAddress &target = address(p_op, "target");
	const GDScriptDataType &type = type_of(p_op, "type");
	const String value = read(address(p_op, "source"));
	if (type.kind == GDScriptDataType::BUILTIN && !is_typed_container(type)) {
		line(store(target, vformat("gdnc::as_variant(%s).get_type() == %s", value, type_enum(type.builtin_type))));
		return true;
	}
	if (is_typed_container(type)) {
		// OPCODE_TYPE_TEST_ARRAY/DICTIONARY: every element type equal.
		const String test = typed_container_test(value, type, true);
		if (test.is_empty()) {
			return false;
		}
		line(store(target, test));
		return true;
	}
	String test;
	if (type.kind == GDScriptDataType::NATIVE) {
		test = vformat("gdnc::is_native(gdnc::as_variant(%s), %s, result, error)", value, tested_class(type.native_type));
	} else if (is_script_type(type)) {
		const String script = script_class(type);
		if (script.is_empty()) {
			return false;
		}
		test = vformat("gdnc::is_script(gdnc::as_variant(%s), %s, result, error)", value, script);
	} else {
		return fail(p_op.line, vformat("'is' with type %s", type_to_text(type)));
	}
	line("{");
	depth++;
	line("bool result = false;");
	declare_storage("String", "error");
	line(vformat("if (!%s) {", test));
	depth++;
	line(fail_runtime("error"));
	depth--;
	line("}");
	line(store(target, "result"));
	depth--;
	line("}");
	return true;
}

// The type of every argument of `p_type`'s constructor from `p_count`
// components (core/variant/variant_construct.cpp), where godot-cpp has
// the same constructor storing them as plain fields; NIL for any other.
Variant::Type ScriptEmitter::component_type(Variant::Type p_type, int p_count) {
	switch (p_type) {
		case Variant::VECTOR2:
			return p_count == 2 ? Variant::FLOAT : Variant::NIL;
		case Variant::VECTOR2I:
			return p_count == 2 ? Variant::INT : Variant::NIL;
		case Variant::VECTOR3:
			return p_count == 3 ? Variant::FLOAT : Variant::NIL;
		case Variant::VECTOR3I:
			return p_count == 3 ? Variant::INT : Variant::NIL;
		case Variant::VECTOR4:
		case Variant::RECT2:
		case Variant::QUATERNION:
		case Variant::PLANE:
			return p_count == 4 ? Variant::FLOAT : Variant::NIL;
		case Variant::VECTOR4I:
		case Variant::RECT2I:
			return p_count == 4 ? Variant::INT : Variant::NIL;
		case Variant::COLOR:
			return p_count == 3 || p_count == 4 ? Variant::FLOAT : Variant::NIL;
		default:
			return Variant::NIL;
	}
}

// Whether the engine has a constructor of `p_type` from one `p_from`.
bool ScriptEmitter::has_constructor_from(Variant::Type p_type, Variant::Type p_from) {
	for (int i = 0; i < Variant::get_constructor_count(p_type); i++) {
		if (Variant::get_constructor_argument_count(p_type, i) == 1 && Variant::get_constructor_argument_type(p_type, i, 0) == p_from) {
			return true;
		}
	}
	return false;
}

bool ScriptEmitter::emit_construct(const IROp &p_op) {
	const IRAddress &target = address(p_op, "target");
	const Vector<IRAddress> &args = list(p_op, "args");
	const Kind kind = kind_of(target.type);
	const Variant::Type type = Variant::get_type_by_name(text(p_op, "type"));
	if (args.is_empty()) {
		if (is_native(kind)) {
			line(store(target, zero_value(kind)));
		} else if (is_variant_variable(target)) {
			// `PackedStringArray()`, `String()`...: made by the engine inside
			// the target (one call), not built in godot-cpp and copied there.
			line(vformat("gdnc::construct_empty(%s, %s);", write(target), type_enum(type)));
		} else {
			line(store(target, vformat("Variant(%s())", text(p_op, "type"))));
		}
		return true;
	}
	// int(), float() and bool() of a value held as an int, float or bool:
	// the engine's constructors convert as C++ does (VariantConstruct
	// casts), with bool() true for anything but zero.
	const Kind from = kind_of(args[0].type);
	if (args.size() == 1 && is_scalar(from) && (type == Variant::INT || type == Variant::FLOAT || type == Variant::BOOL)) {
		const Kind to = type == Variant::INT ? Kind::INT : (type == Variant::FLOAT ? Kind::FLOAT : Kind::BOOL);
		const String value = read(args[0]);
		const String converted = to == Kind::BOOL ? vformat("(%s != 0)", value) : (from == Kind::FLOAT && to == Kind::INT ? scalar_conversion(value, from, to) : vformat("static_cast<%s>(%s)", cpp_type(to), value));
		line(store(target, through_variant(converted, to, kind)));
		return true;
	}
	// String, StringName or NodePath from a String, StringName or NodePath
	// of a known type: the engine's own constructor for that argument type
	// (godot-cpp's converting constructors call it through its pointer),
	// as the interpreter's CONSTRUCT_VALIDATED, instead of the lookup by
	// argument type at each call.
	const auto textual = [](Variant::Type p_type) { return p_type == Variant::STRING || p_type == Variant::STRING_NAME || p_type == Variant::NODE_PATH; };
	if (args.size() == 1 && textual(type) && is_heap_builtin(args[0]) && textual(args[0].type.builtin_type) && has_constructor_from(type, args[0].type.builtin_type)) {
		// The copy constructor: the value's copy, as the Variant's (its
		// count up natively, assign()). Conversions take the engine's
		// constructor below.
		if (args[0].type.builtin_type == type) {
			line(store(target, vformat("gdnc::as_variant(%s)", read(args[0]))));
			return true;
		}
	}
	// A value type from its components, each held natively as an int, or
	// as a float for a float component (Vector2(x, y), Vector2i(i, j),
	// Color(r, g, b)): the engine's constructor takes each as an int64_t
	// or a double (an int converted to double first) and stores it with
	// the same C++ cast.
	const Variant::Type component = component_type(type, args.size());
	bool components = component != Variant::NIL;
	for (int i = 0; components && i < args.size(); i++) {
		const Kind arg_kind = kind_of(args[i].type);
		components = arg_kind == Kind::INT || (arg_kind == Kind::FLOAT && component == Variant::FLOAT);
	}
	if (components) {
		const char *cast = component == Variant::INT ? "int32_t" : (type == Variant::COLOR ? "float" : "real_t");
		Vector<String> values;
		for (const IRAddress &arg : args) {
			const bool widen = component == Variant::FLOAT && kind_of(arg.type) == Kind::INT;
			values.push_back(vformat(widen ? "static_cast<%s>(static_cast<double>(%s))" : "static_cast<%s>(%s)", cast, read(arg)));
		}
		const String value = vformat("%s(%s)", Variant::get_type_name(type), String(", ").join(values));
		line(store(target, through_variant(value, value_kind(type), kind)));
		return true;
	}
	// One math value as another, as the engine's constructors make it:
	// a copy (Vector2(v), Color(c)); Color(c, alpha), alpha a float
	// (color.h, godot-cpp's the same); Vector2(v2i), each component
	// converted to real_t from int32 (Vector2i::operator Vector2()); and
	// Vector2i(v2), each converted to int32 as the engine's compiled
	// conversion does (float_to_int32()). The same for 3 and 4 components.
	static const struct {
		Variant::Type to;
		Variant::Type from;
		int components;
	} VECTOR_CONVERSIONS[] = {
		{ Variant::VECTOR2, Variant::VECTOR2I, 2 },
		{ Variant::VECTOR2I, Variant::VECTOR2, 2 },
		{ Variant::VECTOR3, Variant::VECTOR3I, 3 },
		{ Variant::VECTOR3I, Variant::VECTOR3, 3 },
		{ Variant::VECTOR4, Variant::VECTOR4I, 4 },
		{ Variant::VECTOR4I, Variant::VECTOR4, 4 },
	};
	if (args.size() == 1 && is_value(from) && from == value_kind(type) && has_constructor_from(type, type)) {
		line(store(target, through_variant(read_native(args[0]), value_kind(type), kind)));
		return true;
	}
	if (type == Variant::COLOR && args.size() == 2 && from == value_kind(Variant::COLOR) && (kind_of(args[1].type) == Kind::FLOAT || kind_of(args[1].type) == Kind::INT)) {
		const String alpha = vformat("static_cast<float>(static_cast<double>(%s))", read(args[1]));
		line(store(target, through_variant(vformat("Color(%s, %s)", read_native(args[0]), alpha), value_kind(Variant::COLOR), kind)));
		return true;
	}
	for (const auto &conversion : VECTOR_CONVERSIONS) {
		if (args.size() == 1 && conversion.to == type && from == kind_of_builtin(conversion.from)) {
			static const char *const COMPONENTS[] = { "x", "y", "z", "w" };
			const bool to_int = component_type(type, conversion.components) == Variant::INT;
			Vector<String> values;
			for (int i = 0; i < conversion.components; i++) {
				values.push_back(vformat(to_int ? "gdnc::float_to_int32(from.%s)" : "static_cast<real_t>(from.%s)", COMPONENTS[i]));
			}
			line("{");
			depth++;
			line(vformat("const %s from = %s;", Variant::get_type_name(conversion.from), read_native(args[0])));
			line(store(target, through_variant(vformat("%s(%s)", Variant::get_type_name(type), String(", ").join(values)), value_kind(type), kind)));
			depth--;
			line("}");
			return true;
		}
	}
	// A math value from math values (Transform3D(basis, origin),
	// AABB(position, size), Basis(x, y, z)...): the engine's
	// constructors copy each into its field, as godot-cpp's, the same
	// code, do. Plane's distance converts to real_t, as in the engine.
	static const struct {
		Variant::Type type;
		Vector<Variant::Type> args;
	} FROM_VALUES[] = {
		{ Variant::TRANSFORM3D, { Variant::BASIS, Variant::VECTOR3 } },
		{ Variant::TRANSFORM3D, { Variant::VECTOR3, Variant::VECTOR3, Variant::VECTOR3, Variant::VECTOR3 } },
		{ Variant::BASIS, { Variant::VECTOR3, Variant::VECTOR3, Variant::VECTOR3 } },
		{ Variant::AABB, { Variant::VECTOR3, Variant::VECTOR3 } },
		{ Variant::RECT2, { Variant::VECTOR2, Variant::VECTOR2 } },
		{ Variant::RECT2I, { Variant::VECTOR2I, Variant::VECTOR2I } },
		{ Variant::TRANSFORM2D, { Variant::VECTOR2, Variant::VECTOR2, Variant::VECTOR2 } },
		{ Variant::PLANE, { Variant::VECTOR3, Variant::FLOAT } },
	};
	for (const auto &from_values : FROM_VALUES) {
		bool matches = from_values.type == type && from_values.args.size() == args.size();
		for (int i = 0; matches && i < args.size(); i++) {
			matches = kind_of(args[i].type) == kind_of_builtin(from_values.args[i]);
		}
		if (matches) {
			Vector<String> values;
			for (const IRAddress &arg : args) {
				const Kind arg_kind = kind_of(arg.type);
				if (arg_kind == Kind::FLOAT) {
					values.push_back(vformat("static_cast<real_t>(%s)", read(arg)));
				} else {
					values.push_back(read_native(arg));
				}
			}
			const String value = vformat("%s(%s)", Variant::get_type_name(type), String(", ").join(values));
			line(store(target, through_variant(value, value_kind(type), kind)));
			return true;
		}
	}
	// Any other builtin type from arguments of exactly one of its
	// constructors' types (Plane(a, b, c), Basis(quaternion),
	// float(string), Array(packed_array), StringName(string)...): that constructor, through its pointer, as the
	// interpreter's CONSTRUCT_VALIDATED calls it (the same engine code, so
	// the same result and errors), instead of the lookup by argument types
	// and the Variants of construct_call(). The engine's constructors build
	// in place over raw storage: a value type's default holds nothing to
	// leak; any other result is built in raw storage (gdnc::Constructed).
	const Kind result_kind = kind_of_builtin(type);
	const bool heap_result = !is_native(result_kind) && type != Variant::NIL && type != Variant::OBJECT && type != Variant::CALLABLE && type != Variant::SIGNAL;
	// A heap result from `constructor` and `args`: built inside a Variant
	// and swapped into a variable that takes it as it is, where the
	// Variant holds it in its own bytes (gdnc::construct_in()); else built
	// in raw storage (gdnc::Constructed) and stored. Not a String, whose
	// store swaps it into the target's String already (assign()), the old
	// one destroyed by one engine call (measured: String(StringName) 2.2x
	// the interpreter's time through construct_in(), 1.4x so).
	const bool in_variant = (type == Variant::STRING_NAME || type == Variant::NODE_PATH || type == Variant::ARRAY || type == Variant::DICTIONARY) && is_variant_variable(target) &&
			!is_typed_container(target.type) && (target.type.kind == GDScriptDataType::VARIANT || (target.type.kind == GDScriptDataType::BUILTIN && target.type.builtin_type == type));
	// String(name) of a StringName, into a Variant that takes a String:
	// the name's text copied natively (gdnc::assign_name_text()), where the
	// constructor made a String and the store swapped it in, its old one
	// destroyed through the engine.
	const bool name_text = type == Variant::STRING && args.size() == 1 && is_variant_variable(target) &&
			(target.type.kind == GDScriptDataType::VARIANT || (target.type.kind == GDScriptDataType::BUILTIN && target.type.builtin_type == Variant::STRING));
	const auto emit_name_text = [&](int p_constructor) {
		if (!name_text || Variant::get_constructor_argument_type(type, p_constructor, 0) != Variant::STRING_NAME) {
			return false;
		}
		line(vformat("gdnc::assign_name_text(%s, gdnc::as_variant(%s));", write(target), read(args[0])));
		return true;
	};
	const auto emit_heap_construct = [&]() {
		if (in_variant) {
			line(vformat("gdnc::construct_in(%s, %s, constructor, args);", write(target), type_enum(type)));
			return;
		}
		line(vformat("gdnc::Constructed<%s> ret;", Variant::get_type_name(type)));
		line("constructor(ret.storage, args);");
		line(store(target, "std::move(ret.get())"));
	};
	if (is_native(result_kind) || heap_result) {
		int constructor = -1;
		for (int c = 0; constructor < 0 && c < Variant::get_constructor_count(type); c++) {
			bool exact = Variant::get_constructor_argument_count(type, c) == args.size();
			for (int i = 0; exact && i < args.size(); i++) {
				const Variant::Type parameter = Variant::get_constructor_argument_type(type, c, i);
				const Kind arg_kind = kind_of(args[i].type);
				exact = parameter != Variant::NIL && parameter != Variant::OBJECT &&
						(is_native(arg_kind) ? builtin_type_of(arg_kind) == parameter : (is_heap_builtin(args[i]) && args[i].type.builtin_type == parameter));
			}
			constructor = exact ? c : -1;
		}
		if (constructor >= 0 && emit_name_text(constructor)) {
			return true;
		}
		if (constructor >= 0) {
			line("{");
			depth++;
			line(vformat("static const GDExtensionPtrConstructor constructor = gdnc::ptr_constructor(%s, %d);", type_enum(type), constructor));
			Vector<String> pointers;
			for (int i = 0; i < args.size(); i++) {
				const Kind arg_kind = kind_of(args[i].type);
				pointers.push_back(is_native(arg_kind) ? "&" + native_lvalue(args[i], arg_kind, vformat("a%d", i)) : heap_argument(args[i], i));
			}
			line(vformat("const GDExtensionConstTypePtr args[] = { %s };", String(", ").join(pointers)));
			if (heap_result) {
				emit_heap_construct();
			} else {
				line(vformat("%s ret = %s;", cpp_type(result_kind), zero_value(result_kind)));
				line("constructor(&ret, args);");
				line(store(target, through_variant("ret", result_kind, kind)));
			}
			depth--;
			line("}");
			return true;
		}
	}
	// Components some of which are untyped (Vector2(v, 0.5), Color(r, g,
	// b) from untyped values): where each holds an int or a float (an int
	// for an int component), as the typed components above, since the
	// engine has one constructor of that many components and converts
	// each to its double or int64_t (Variant::construct()); anything else
	// goes to the engine below.
	bool untyped_components = component != Variant::NIL;
	bool any_untyped = false;
	for (int i = 0; untyped_components && i < args.size(); i++) {
		const Kind arg_kind = kind_of(args[i].type);
		any_untyped = any_untyped || arg_kind == Kind::VARIANT;
		untyped_components = arg_kind == Kind::VARIANT || arg_kind == Kind::INT || (arg_kind == Kind::FLOAT && component == Variant::FLOAT);
	}
	const bool numbers_first = untyped_components && any_untyped;
	// Untyped arguments (Transform2D(x), AABB(p, s), Basis(q)...): where
	// each holds exactly the type of a constructor's parameter, and that
	// constructor is the one Variant::construct() picks for those types
	// (the first whose parameters take them, can_convert_strict()), that
	// constructor through its pointer, as for typed arguments above; else
	// the engine below. Not int(), float() and bool(), which have their
	// own path there.
	// Variant::construct() picks the copy constructor for these sources
	// (they convert to the type strictly), which reads them through
	// Variant::operator T() (VariantCaster): there T(source), as the
	// type's own constructor from the source makes it.
	static const struct {
		Variant::Type to;
		Variant::Type from;
	} THROUGH_COPY[] = {
		{ Variant::VECTOR2, Variant::VECTOR2I },
		{ Variant::VECTOR2I, Variant::VECTOR2 },
		{ Variant::VECTOR3, Variant::VECTOR3I },
		{ Variant::VECTOR3I, Variant::VECTOR3 },
		{ Variant::VECTOR4, Variant::VECTOR4I },
		{ Variant::VECTOR4I, Variant::VECTOR4 },
		{ Variant::BASIS, Variant::QUATERNION },
		{ Variant::QUATERNION, Variant::BASIS },
		{ Variant::TRANSFORM3D, Variant::PROJECTION },
		{ Variant::PROJECTION, Variant::TRANSFORM3D },
	};
	Vector<int> guarded;
	if (!numbers_first && (is_native(result_kind) || heap_result) && type != Variant::INT && type != Variant::FLOAT && type != Variant::BOOL) {
		for (int c = 0; c < Variant::get_constructor_count(type); c++) {
			if (Variant::get_constructor_argument_count(type, c) != args.size()) {
				continue;
			}
			bool usable = true;
			bool untyped = false;
			for (int i = 0; usable && i < args.size(); i++) {
				const Variant::Type parameter = Variant::get_constructor_argument_type(type, c, i);
				const Kind arg_kind = kind_of(args[i].type);
				if (!args[i].type.has_type()) {
					untyped = true;
					usable = parameter != Variant::NIL && parameter != Variant::OBJECT;
				} else {
					usable = parameter != Variant::NIL && parameter != Variant::OBJECT &&
							(is_native(arg_kind) ? builtin_type_of(arg_kind) == parameter : (is_heap_builtin(args[i]) && args[i].type.builtin_type == parameter));
				}
			}
			int chosen = -1;
			for (int other = 0; usable && untyped && chosen < 0 && other < Variant::get_constructor_count(type); other++) {
				bool takes = Variant::get_constructor_argument_count(type, other) == args.size();
				for (int i = 0; takes && i < args.size(); i++) {
					takes = Variant::can_convert_strict(Variant::get_constructor_argument_type(type, c, i), Variant::get_constructor_argument_type(type, other, i));
				}
				chosen = takes ? other : -1;
			}
			bool through_copy = false;
			if (chosen >= 0 && chosen != c && args.size() == 1 && Variant::get_constructor_argument_type(type, chosen, 0) == type) {
				for (const auto &pair : THROUGH_COPY) {
					through_copy = through_copy || (pair.to == type && pair.from == Variant::get_constructor_argument_type(type, c, 0));
				}
			}
			if (chosen == c || through_copy) {
				guarded.push_back(c);
			}
		}
		if (guarded.size() > 4) {
			guarded.clear(); // shortcut: Array(x) and the like (one constructor per packed type) stay with the engine; a switch on the type if they matter.
		}
	}
	for (int g = 0; g < guarded.size(); g++) {
		const int c = guarded[g];
		Vector<String> tests;
		for (int i = 0; i < args.size(); i++) {
			if (!args[i].type.has_type()) {
				tests.push_back(vformat("gdnc::type_of(gdnc::as_variant(%s)) == %s", read(args[i]), type_enum(Variant::get_constructor_argument_type(type, c, i))));
			}
		}
		line(vformat("%sif (%s) {", g == 0 ? "" : "} else ", String(" && ").join(tests)));
		depth++;
		if (heap_result && args.size() == 1 && !args[0].type.has_type() && Variant::get_constructor_argument_type(type, c, 0) == type && (type < Variant::PACKED_BYTE_ARRAY || type > Variant::PACKED_VECTOR4_ARRAY)) {
			// The copy constructor: the value's copy, as the Variant's
			// (construct_call() the same); a packed array's copy gets its
			// own array, which a Variant copy would share.
			line(store(target, vformat("gdnc::as_variant(%s)", read(args[0]))));
			depth--;
			continue;
		}
		line(vformat("static const GDExtensionPtrConstructor constructor = gdnc::ptr_constructor(%s, %d);", type_enum(type), c));
		Vector<String> pointers;
		for (int i = 0; i < args.size(); i++) {
			const Variant::Type parameter = Variant::get_constructor_argument_type(type, c, i);
			const Kind arg_kind = kind_of(args[i].type);
			if (!args[i].type.has_type()) {
				const Kind parameter_kind = kind_of_builtin(parameter);
				const String parameter_type = is_native(parameter_kind) ? cpp_type(parameter_kind) : String(Variant::get_type_name(parameter));
				pointers.push_back(vformat("gdnc::internal_pointer<%s>(gdnc::as_variant(%s))", parameter_type, read(args[i])));
			} else {
				pointers.push_back(is_native(arg_kind) ? "&" + native_lvalue(args[i], arg_kind, vformat("a%d", i)) : heap_argument(args[i], i));
			}
		}
		line(vformat("const GDExtensionConstTypePtr args[] = { %s };", String(", ").join(pointers)));
		if (heap_result) {
			emit_heap_construct();
		} else {
			line(vformat("%s ret = %s;", cpp_type(result_kind), zero_value(result_kind)));
			line("constructor(&ret, args);");
			line(store(target, through_variant("ret", result_kind, kind)));
		}
		depth--;
	}
	if (!guarded.is_empty()) {
		line("} else {");
		depth++;
	}
	if (numbers_first) {
		const char *cast = component == Variant::INT ? "int32_t" : (type == Variant::COLOR ? "float" : "real_t");
		Vector<String> tests;
		Vector<String> values;
		for (const IRAddress &arg : args) {
			const Kind arg_kind = kind_of(arg.type);
			if (arg_kind == Kind::VARIANT) {
				const String value = vformat("gdnc::as_variant(%s)", read(arg));
				tests.push_back(component == Variant::INT ? vformat("gdnc::type_of(%s) == Variant::INT", value) : vformat("gdnc::is_number(%s)", value));
				values.push_back(vformat(component == Variant::INT ? "static_cast<%s>(gdnc::to_int(%s))" : "static_cast<%s>(gdnc::number_of(%s))", cast, value));
			} else {
				const bool widen = component == Variant::FLOAT && arg_kind == Kind::INT;
				values.push_back(vformat(widen ? "static_cast<%s>(static_cast<double>(%s))" : "static_cast<%s>(%s)", cast, read(arg)));
			}
		}
		line(vformat("if (%s) {", String(" && ").join(tests)));
		depth++;
		line(store(target, through_variant(vformat("%s(%s)", Variant::get_type_name(type), String(", ").join(values)), value_kind(type), kind)));
		depth--;
		line("} else {");
		depth++;
	}
	line("{");
	depth++;
	// int(), float() and bool() of an untyped value: the same casts as
	// above where it holds an int, float or bool, which is what the
	// engine's constructor does with one; anything else (a String to
	// parse, a value with no conversion) goes to the engine
	// (gdnc::construct_scalar()).
	if (args.size() == 1 && from == Kind::VARIANT && (type == Variant::INT || type == Variant::FLOAT || type == Variant::BOOL)) {
		const Kind to = type == Variant::INT ? Kind::INT : (type == Variant::FLOAT ? Kind::FLOAT : Kind::BOOL);
		line(vformat("%s value = %s;", cpp_type(to), zero_value(to)));
		declare_storage("String", "error");
		line(vformat("if (!gdnc::construct_scalar(gdnc::as_variant(%s), value, error)) {", read(args[0])));
		depth++;
		// Release: OPCODE_CONSTRUCT goes on, its target as it was.
		line(fail_runtime_or("error", failed_read_release(target)));
		depth--;
		line("} else {");
		depth++;
		line(store(target, through_variant("value", to, kind)));
		depth--;
		line("}");
	} else {
		const String arguments = argument_array(args);
		declare_storage("Variant", "ret");
		declare_storage("String", "error");
		line(vformat("if (!gdnc::construct_call(%s, %s, %d, ret, error)) {", type_enum(type), arguments, args.size()));
		depth++;
		// Release: OPCODE_CONSTRUCT goes on, its target as it was.
		line(fail_runtime_or("error", failed_read_release(target)));
		depth--;
		line("} else {");
		depth++;
		line(store_variant(target, "ret"));
		depth--;
		line("}");
	}
	depth--;
	line("}");
	if (numbers_first || !guarded.is_empty()) {
		depth--;
		line("}");
	}
	return true;
}

} // namespace gdnc::emitter_internal
