// Part of gdnc_runtime.h: operators, with the interpreter's results and errors.

#pragma once

#include "gdnc_runtime_indexing.h"

namespace gdnc {

// The interpreter's message for an operator Variant::evaluate() rejected
// (OPCODE_OPERATOR): the engine's own message where it gives one ("Division
// by zero error"), else the operand types.
[[gnu::cold]] godot::String operator_error(godot::Variant::Operator p_op, const godot::Variant &p_a, const godot::Variant &p_b);

// int / and % for a non-zero divisor (the caller reports division by zero).
// INT64_MIN / -1 overflows, which is undefined in C++ (and traps on x86);
// it wraps here, to INT64_MIN and 0.
inline int64_t int_div(int64_t p_a, int64_t p_b) {
	return p_b == -1 ? int64_t(0 - uint64_t(p_a)) : p_a / p_b;
}
inline int64_t int_mod(int64_t p_a, int64_t p_b) {
	return p_b == -1 ? 0 : p_a % p_b;
}

// int << and >> as the interpreter's validated evaluators compute them
// (OperatorEvaluatorShiftLeft/Right: `a << b`). A count outside 0-63 is
// undefined in C++, so once clang knows the count it may compute anything;
// the engine's own evaluator computes those (shift_engine()), giving the
// engine's result on this platform. A negative int shifts as its bits.
[[gnu::cold]] int64_t shift_engine(godot::Variant::Operator p_op, int64_t p_a, int64_t p_b);
inline int64_t shift_left(int64_t p_a, int64_t p_b) {
	return uint64_t(p_b) < 64 ? int64_t(uint64_t(p_a) << p_b) : shift_engine(godot::Variant::OP_SHIFT_LEFT, p_a, p_b);
}
inline int64_t shift_right(int64_t p_a, int64_t p_b) {
	return uint64_t(p_b) < 64 ? p_a >> p_b : shift_engine(godot::Variant::OP_SHIFT_RIGHT, p_a, p_b);
}

// GDScript int arithmetic wraps on overflow (two's complement); signed
// overflow in C++ is undefined behaviour, so compute in uint64_t.
inline int64_t wrap_add(int64_t p_a, int64_t p_b) {
	return int64_t(uint64_t(p_a) + uint64_t(p_b));
}
inline int64_t wrap_sub(int64_t p_a, int64_t p_b) {
	return int64_t(uint64_t(p_a) - uint64_t(p_b));
}
inline int64_t wrap_mul(int64_t p_a, int64_t p_b) {
	return int64_t(uint64_t(p_a) * uint64_t(p_b));
}

// The same for the int32_t components of Vector2i, Vector3i and Vector4i:
// the engine's operators and Math::abs() compute them as plain int32_t,
// which its non-inlined evaluators leave wrapped; inlined here, the C++
// compiler would assume no overflow (`(a - b).sign()` folded to a compare).
template <typename V, typename F>
inline V wrap_components(V p_a, const V &p_b, F p_op) {
	for (int i = 0; i < V::AXIS_COUNT; i++) {
		p_a[i] = int32_t(p_op(uint32_t(p_a[i]), uint32_t(p_b[i])));
	}
	return p_a;
}
// Integer vector / and % (Vector2i::operator/ and operator%: per int32_t
// component, Math::division_no_overflow() and modulo_no_overflow(); by an
// int, its int32_t truncation). OPERATOR_VALIDATED's evaluator, which a
// release build takes, divides by a zero component in C++, undefined; ARM
// gives 0, and the dividend for %, as int_div()'s callers give for ints.
inline int32_t component_div(int32_t p_a, int32_t p_b) {
	return p_b == 0 ? 0 : p_b == -1 ? int32_t(0 - uint32_t(p_a)) : p_a / p_b;
}
inline int32_t component_mod(int32_t p_a, int32_t p_b) {
	return p_b == 0 ? p_a : p_b == -1 ? 0 : p_a % p_b;
}
template <typename V>
inline V vector_div(V p_a, const V &p_b) {
	for (int i = 0; i < V::AXIS_COUNT; i++) {
		p_a[i] = component_div(p_a[i], p_b[i]);
	}
	return p_a;
}
template <typename V>
inline V vector_div(V p_a, int64_t p_b) {
	for (int i = 0; i < V::AXIS_COUNT; i++) {
		p_a[i] = component_div(p_a[i], int32_t(p_b));
	}
	return p_a;
}
template <typename V>
inline V vector_mod(V p_a, const V &p_b) {
	for (int i = 0; i < V::AXIS_COUNT; i++) {
		p_a[i] = component_mod(p_a[i], p_b[i]);
	}
	return p_a;
}
template <typename V>
inline V vector_mod(V p_a, int64_t p_b) {
	for (int i = 0; i < V::AXIS_COUNT; i++) {
		p_a[i] = component_mod(p_a[i], int32_t(p_b));
	}
	return p_a;
}
// OperatorEvaluatorDivNZ/ModNZ's test (variant_op.h), which a debug build
// takes: any zero component, or an int divisor of 0 (before truncation).
template <typename V>
inline bool has_zero(const V &p_b) {
	for (int i = 0; i < V::AXIS_COUNT; i++) {
		if (p_b[i] == 0) {
			return true;
		}
	}
	return false;
}
inline bool has_zero(int64_t p_b) {
	return p_b == 0;
}

template <typename V>
inline V wrap_vector_add(const V &p_a, const V &p_b) {
	return wrap_components(p_a, p_b, [](uint32_t a, uint32_t b) { return a + b; });
}
template <typename V>
inline V wrap_vector_sub(const V &p_a, const V &p_b) {
	return wrap_components(p_a, p_b, [](uint32_t a, uint32_t b) { return a - b; });
}
template <typename V>
inline V wrap_vector_mul(const V &p_a, const V &p_b) {
	return wrap_components(p_a, p_b, [](uint32_t a, uint32_t b) { return a * b; });
}
template <typename V>
inline V wrap_vector_negate(const V &p_a) {
	return wrap_vector_sub(V(), p_a);
}
template <typename V>
inline V wrap_vector_abs(const V &p_a) {
	return wrap_components(p_a, p_a, [](uint32_t a, uint32_t) { return int32_t(a) > 0 ? a : 0 - a; }); // Math::abs(): p > 0 ? p : -p
}

// The engine's evaluators for two ints, or for ints and floats both read as
// double (variant_op.cpp: OperatorEvaluatorAdd<int64_t, int64_t, int64_t>,
// <double, int64_t, double> and the rest compute the same), for the
// operators untyped code uses most: arithmetic and comparisons, and int
// shifts and bitwise operators. False, with `r_target` untouched, for any other operator and for
// an int division or modulo by zero, which the engine evaluates and reports.
// Shifts are the validated evaluator's: OPCODE_OPERATOR evaluates untyped
// operands with the validated evaluator it caches on the first run (debug
// builds leave out only division and modulo), which has no check for
// negative operands, where Variant::evaluate() in a debug build reports one.
template <typename T>
inline bool evaluate_numbers(godot::Variant::Operator p_op, T p_a, T p_b, godot::Variant &r_target) {
	constexpr bool ints = std::is_same_v<T, int64_t>;
	switch (p_op) {
		case godot::Variant::OP_ADD:
			if constexpr (ints) {
				assign(r_target, wrap_add(p_a, p_b));
			} else {
				assign(r_target, p_a + p_b);
			}
			return true;
		case godot::Variant::OP_SUBTRACT:
			if constexpr (ints) {
				assign(r_target, wrap_sub(p_a, p_b));
			} else {
				assign(r_target, p_a - p_b);
			}
			return true;
		case godot::Variant::OP_MULTIPLY:
			if constexpr (ints) {
				assign(r_target, wrap_mul(p_a, p_b));
			} else {
				assign(r_target, p_a * p_b);
			}
			return true;
		case godot::Variant::OP_DIVIDE:
			if constexpr (ints) {
				if (p_b == 0) {
					return false;
				}
				assign(r_target, int_div(p_a, p_b));
			} else {
				assign(r_target, p_a / p_b);
			}
			return true;
		case godot::Variant::OP_MODULE:
			if constexpr (ints) {
				if (p_b == 0) {
					return false;
				}
				assign(r_target, int_mod(p_a, p_b));
				return true;
			} else {
				return false; // Not defined for floats (fmod() is).
			}
		case godot::Variant::OP_SHIFT_LEFT:
		case godot::Variant::OP_SHIFT_RIGHT:
			if constexpr (ints) {
				assign(r_target, p_op == godot::Variant::OP_SHIFT_LEFT ? shift_left(p_a, p_b) : shift_right(p_a, p_b));
				return true;
			} else {
				return false; // Not defined for floats.
			}
		case godot::Variant::OP_BIT_AND:
		case godot::Variant::OP_BIT_OR:
		case godot::Variant::OP_BIT_XOR:
			if constexpr (ints) {
				assign(r_target, p_op == godot::Variant::OP_BIT_AND ? p_a & p_b : p_op == godot::Variant::OP_BIT_OR ? p_a | p_b : p_a ^ p_b);
				return true;
			} else {
				return false; // Not defined for floats.
			}
		case godot::Variant::OP_EQUAL:
			assign(r_target, p_a == p_b);
			return true;
		case godot::Variant::OP_NOT_EQUAL:
			assign(r_target, p_a != p_b);
			return true;
		case godot::Variant::OP_LESS:
			assign(r_target, p_a < p_b);
			return true;
		case godot::Variant::OP_LESS_EQUAL:
			assign(r_target, p_a <= p_b);
			return true;
		case godot::Variant::OP_GREATER:
			assign(r_target, p_a > p_b);
			return true;
		case godot::Variant::OP_GREATER_EQUAL:
			assign(r_target, p_a >= p_b);
			return true;
		default:
			return false;
	}
}

// Variant::evaluate() into `r_target`; returns whether the operands were
// valid, and leaves `r_target` unchanged if not, as OPCODE_OPERATOR does.
// Two ints, or ints and floats, are computed here (evaluate_numbers());
// anything else goes to the engine (evaluate_engine(), out of line, as it
// is longer and every operator site would carry it).
bool evaluate_engine(godot::Variant::Operator p_op, const godot::Variant &p_a, const godot::Variant &p_b, godot::Variant &r_target);
// `p_a == p_b` into `r_equal` for two packed arrays of one type, as the
// engine compares them, read natively; false, computing nothing, for any
// other operands or without the packed layout (gdnc_runtime_operators.cpp).
bool packed_equal(const godot::Variant &p_a, const godot::Variant &p_b, bool &r_equal);
godot::String decimal_string(int64_t p_value);

class DecimalJoin {
	// The only owner while building. Reacquire the write pointer after
	// each resize. Capacity includes the trailing null character.
	godot::String text;
	char32_t *data = nullptr;
	int64_t capacity = 0;
	int64_t used = 0;
	const char32_t *separator;
	int64_t length;

public:
	explicit DecimalJoin(const godot::Variant &p_separator);
	DecimalJoin(const DecimalJoin &) = delete;
	DecimalJoin &operator=(const DecimalJoin &) = delete;
	void append(int64_t p_value);
	godot::String finish();
};

void format_decimal(const godot::Variant &p_format, int p_length, int p_at, int64_t p_value, godot::Variant &r_target);

// A literal format's text (`length` characters of it from `from`) and the
// placeholder after it: 'd', '0' (a 'd' padded with zeros), 's', '-' (an 's'
// padded on its right) or, after the last one, 0.
struct TextPart {
	int from;
	int length;
	char kind;
	int width;
};
inline constexpr int MAX_TEXT_VALUES = 8;

// A literal String formatted with the values its placeholders take in turn
// (String::sprintf()), written once: ints, Strings and StringNames. Any other
// is formatted by the engine, given the Array the script wrote, made in
// `r_array`; null for a single value written without one.
void format_text(const godot::Variant &p_format, const TextPart *p_parts, int p_part_count, const godot::Variant *const *p_values, int p_count, godot::Variant *r_array, godot::Variant &r_target);

// `p_format % p_values` on a String or StringName as the interpreter's
// validated evaluator computes it (OperatorEvaluatorStringFormat::
// validated_evaluate()): a formatting error is an engine error, the result
// the format string, and the script goes on.
void format_validated(const godot::Variant &p_format, const godot::Variant &p_values, godot::Variant &r_target);
inline bool evaluate(godot::Variant::Operator p_op, const godot::Variant &p_a, const godot::Variant &p_b, godot::Variant &r_target) {
	const godot::Variant::Type a_type = type_of(p_a);
	const godot::Variant::Type b_type = type_of(p_b);
	if (a_type == godot::Variant::INT && b_type == godot::Variant::INT) {
		if (evaluate_numbers(p_op, to_int(p_a), to_int(p_b), r_target)) {
			return true;
		}
	} else if ((a_type == godot::Variant::INT || a_type == godot::Variant::FLOAT) && (b_type == godot::Variant::INT || b_type == godot::Variant::FLOAT)) {
		const double a = a_type == godot::Variant::INT ? double(to_int(p_a)) : to_float(p_a);
		const double b = b_type == godot::Variant::INT ? double(to_int(p_b)) : to_float(p_b);
		if (evaluate_numbers(p_op, a, b, r_target)) {
			return true;
		}
	} else if (a_type == godot::Variant::BOOL && b_type == godot::Variant::BOOL) {
		// OperatorEvaluatorAnd, Or, Xor and Equal for two bools (variant_op.h).
		const bool a = to_bool(p_a);
		const bool b = to_bool(p_b);
		switch (p_op) {
			case godot::Variant::OP_AND:
				assign(r_target, a && b);
				return true;
			case godot::Variant::OP_OR:
				assign(r_target, a || b);
				return true;
			case godot::Variant::OP_XOR:
			case godot::Variant::OP_NOT_EQUAL:
				assign(r_target, a != b);
				return true;
			case godot::Variant::OP_EQUAL:
				assign(r_target, a == b);
				return true;
			default:
				break;
		}
	}
	return evaluate_engine(p_op, p_a, p_b, r_target);
}

// An operator on operands whose types are not both known (OPCODE_OPERATOR,
// gdscript_vm.cpp; binary and unary, the second operand nil), into
// `r_target`. The opcode keeps, per place (`r_place`, zero before the
// first run), the operand types of its first run and their validated
// evaluator, which it uses while the types stay the same (a debug build
// never for a division or modulo); other types take Variant::evaluate().
// The two differ for int shifts of negative operands, division and modulo
// by zero, formatting errors of `%` and `in` a freed object (variant_op.h).
// Returns false where the function stops: invalid operands on the first
// run, and in a debug build any failure of Variant::evaluate(); a release
// build otherwise goes on with Variant::evaluate()'s value.
bool evaluate_at_place(godot::Variant::Operator p_op, const godot::Variant &p_a, const godot::Variant &p_b, godot::Variant &r_target, std::atomic<uint32_t> &r_place);
// An integer vector / or % by the same type or an int (/ by a float too),
// on a divisor with no zero, where both builds' results are the validated
// evaluator's (gdnc::vector_div()), or a float vector, Color, Quaternion,
// Transform2D, Basis or Transform3D / by a float, an int or (a vector or a
// Color) the same type; false, computing nothing, otherwise.
// For evaluate_at_place(), which these reach: evaluate_at() inlines
// numbers only, and stays as small as that at every untyped operator.
bool evaluate_vector(godot::Variant::Operator p_op, const godot::Variant &p_a, const godot::Variant &p_b, godot::Variant &r_target);

// evaluate_at_place(), inline where its result is evaluate()'s: on the
// place's recorded types for every operator but `in`, `%` and `/` (those
// inline for numbers only: evaluate_numbers(), a zero divisor out of line),
// and, once the place has recorded types, on any types for the operators
// whose validated evaluators and Variant::evaluate() agree (all but those
// and the shifts). Failures go out of line, which tells the first run's.
[[gnu::always_inline]] inline bool evaluate_at(godot::Variant::Operator p_op, const godot::Variant &p_a, const godot::Variant &p_b, godot::Variant &r_target, std::atomic<uint32_t> &r_place) {
	const bool division = p_op == godot::Variant::OP_IN || p_op == godot::Variant::OP_MODULE || p_op == godot::Variant::OP_DIVIDE;
	const bool shift = p_op == godot::Variant::OP_SHIFT_LEFT || p_op == godot::Variant::OP_SHIFT_RIGHT;
	if (!division && !shift) {
		// Here the recorded types never change the result, only whether the
		// place has run: one load and test (nil with nil records 0, as in
		// the opcode, so it is tested apart). Comparing the types as well
		// cost three more instructions per operator (untyped_containers).
		if (r_place.load(std::memory_order_relaxed) != 0 || (type_of(p_a) == godot::Variant::NIL && type_of(p_b) == godot::Variant::NIL)) {
			// OperatorEvaluatorNeg, Pos and BitNeg of a number (variant_op.h),
			// their second operand nil, which evaluate() leaves to the engine.
			// Nothing at the other operators: `p_op` is a constant here.
			if (p_op == godot::Variant::OP_NEGATE || p_op == godot::Variant::OP_POSITIVE || p_op == godot::Variant::OP_BIT_NEGATE) {
				if (type_of(p_a) == godot::Variant::INT) {
					const int64_t a = to_int(p_a);
					assign(r_target, p_op == godot::Variant::OP_NEGATE ? wrap_sub(0, a) : p_op == godot::Variant::OP_POSITIVE ? a : ~a);
					return true;
				}
				if (type_of(p_a) == godot::Variant::FLOAT && p_op != godot::Variant::OP_BIT_NEGATE) {
					const double a = to_float(p_a);
					assign(r_target, p_op == godot::Variant::OP_NEGATE ? -a : a);
					return true;
				}
			}
			// Forced, as this function is: clang left `==`, just over its
			// inlining limit, as a call that finds the operator at run time.
			bool done;
			[[clang::always_inline]] done = evaluate(p_op, p_a, p_b, r_target);
			if (done) {
				return true;
			}
		}
		return evaluate_at_place(p_op, p_a, p_b, r_target, r_place);
	}
	const godot::Variant::Type a_type = type_of(p_a);
	const godot::Variant::Type b_type = type_of(p_b);
	const uint32_t place = r_place.load(std::memory_order_relaxed);
	const bool same_types = place == ((uint32_t(a_type) << 8) | uint32_t(b_type));
	if (same_types && !division) {
		if (evaluate(p_op, p_a, p_b, r_target)) {
			return true;
		}
	} else if (same_types && a_type == godot::Variant::INT && b_type == godot::Variant::INT) {
		if (evaluate_numbers(p_op, to_int(p_a), to_int(p_b), r_target)) {
			return true;
		}
	} else if (same_types && (a_type == godot::Variant::INT || a_type == godot::Variant::FLOAT) && (b_type == godot::Variant::INT || b_type == godot::Variant::FLOAT)) {
		const double a = a_type == godot::Variant::INT ? double(to_int(p_a)) : to_float(p_a);
		const double b = b_type == godot::Variant::INT ? double(to_int(p_b)) : to_float(p_b);
		if (evaluate_numbers(p_op, a, b, r_target)) {
			return true;
		}
	}
	return evaluate_at_place(p_op, p_a, p_b, r_target, r_place);
}

// Comparing a dynamic value with a String literal. As in evaluate_at(),
// the first evaluation records the operands even if their types match:
// a later invalid comparison depends on whether this site has run.
[[gnu::always_inline]] inline bool compare_string_literal(godot::Variant::Operator p_op, const godot::Variant &p_a, const godot::Variant &p_literal, godot::Variant &r_target, std::atomic<uint32_t> &r_place) {
	if (r_place.load(std::memory_order_relaxed) != 0) {
		if (type_of(p_a) == godot::Variant::STRING) {
			const bool same = same_string(*internal_pointer<godot::String>(p_a), *internal_pointer<godot::String>(p_literal));
			assign(r_target, same == (p_op == godot::Variant::OP_EQUAL));
			return true;
		}
		if (type_of(p_a) == godot::Variant::STRING_NAME) {
			const bool same = same_name_text(*internal_pointer<godot::StringName>(p_a), *internal_pointer<godot::String>(p_literal));
			assign(r_target, same == (p_op == godot::Variant::OP_EQUAL));
			return true;
		}
		if (evaluate_engine(p_op, p_a, p_literal, r_target)) {
			return true;
		}
	}
	return evaluate_at_place(p_op, p_a, p_literal, r_target, r_place);
}

// The same with a StringName literal.
[[gnu::always_inline]] inline bool compare_name_literal(godot::Variant::Operator p_op, const godot::Variant &p_a, const godot::Variant &p_literal, godot::Variant &r_target, std::atomic<uint32_t> &r_place) {
	if (r_place.load(std::memory_order_relaxed) != 0) {
		if (type_of(p_a) == godot::Variant::STRING_NAME) {
			const bool same = same_name(*internal_pointer<godot::StringName>(p_a), *internal_pointer<godot::StringName>(p_literal));
			assign(r_target, same == (p_op == godot::Variant::OP_EQUAL));
			return true;
		}
		if (type_of(p_a) == godot::Variant::STRING) {
			const bool same = same_name_text(*internal_pointer<godot::StringName>(p_literal), *internal_pointer<godot::String>(p_a));
			assign(r_target, same == (p_op == godot::Variant::OP_EQUAL));
			return true;
		}
		if (evaluate_engine(p_op, p_a, p_literal, r_target)) {
			return true;
		}
	}
	return evaluate_at_place(p_op, p_a, p_literal, r_target, r_place);
}

} // namespace gdnc
