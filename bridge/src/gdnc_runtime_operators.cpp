// Part of gdnc_runtime.h: operators.

#include "gdnc_runtime.h"

#include <godot_cpp/core/gdextension_interface_loader.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cstring>

using namespace godot;

namespace gdnc {

// One integer of a division or modulo by zero, as ARM computes it.
static int64_t release_divide(int64_t p_a, int64_t p_b, bool p_modulo) {
	if (p_b == 0) {
		return p_modulo ? p_a : 0;
	}
	return p_modulo ? int_mod(p_a, p_b) : int_div(p_a, p_b);
}

template <typename T, int N>
static Variant release_divide_vector(const Variant &p_a, const Variant &p_b, bool p_modulo) {
	const T a = p_a;
	const T b = p_b.get_type() == Variant::INT ? T() : T(p_b);
	T result;
	for (int i = 0; i < N; i++) {
		// The engine divides by an int as by an int32_t.
		const int64_t divisor = p_b.get_type() == Variant::INT ? int32_t(int64_t(p_b)) : b[i];
		result[i] = int32_t(release_divide(a[i], divisor, p_modulo));
	}
	return result;
}

// The result of the validated evaluator of the operands' types, which
// exists (OPERATOR_VALIDATED, and OPCODE_OPERATOR on the types it cached):
// Variant::evaluate()'s, through evaluate(), but where the validated
// evaluator differs (variant_op.h): it checks no zero divisor (int and int
// vector division and modulo, which only a release build caches: the
// result is ARM's, as release_divide(); an int vector by a float divides as
// float vectors), no formatting error (an engine error, the format string,
// format_validated()), and gives false with an engine error for `in` of a
// String or StringName in a freed object.
static void validated_result(Variant::Operator p_op, const Variant &p_a, const Variant &p_b, Variant &r_target) {
	const Variant::Type a_type = type_of(p_a);
	const Variant::Type b_type = type_of(p_b);
	if (p_op == Variant::OP_IN && b_type == Variant::OBJECT && (a_type == Variant::STRING || a_type == Variant::STRING_NAME) && held_object(p_b) == nullptr) {
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed.", "Invalid base object for 'in'.");
		assign(r_target, false);
		return;
	}
	if (p_op == Variant::OP_MODULE && (a_type == Variant::STRING || a_type == Variant::STRING_NAME)) {
		format_validated(p_a, p_b, r_target);
		return;
	}
	if (p_op == Variant::OP_DIVIDE && b_type == Variant::FLOAT) {
		const double b = p_b;
		switch (a_type) {
			case Variant::VECTOR2I: {
				const Vector2i a = p_a;
				r_target = Vector2(a.x, a.y) / b;
				return;
			}
			case Variant::VECTOR3I: {
				const Vector3i a = p_a;
				r_target = Vector3(a.x, a.y, a.z) / b;
				return;
			}
			case Variant::VECTOR4I: {
				const Vector4i a = p_a;
				r_target = Vector4(a.x, a.y, a.z, a.w) / b;
				return;
			}
			default:
				break;
		}
	}
	if (p_op == Variant::OP_DIVIDE || p_op == Variant::OP_MODULE) {
		const bool modulo = p_op == Variant::OP_MODULE;
		const bool by_int = b_type == Variant::INT;
		switch (a_type) {
			case Variant::INT:
				if (by_int) {
					r_target = release_divide(p_a, p_b, modulo);
					return;
				}
				break;
			case Variant::VECTOR2I:
				if (by_int || b_type == Variant::VECTOR2I) {
					r_target = release_divide_vector<Vector2i, 2>(p_a, p_b, modulo);
					return;
				}
				break;
			case Variant::VECTOR3I:
				if (by_int || b_type == Variant::VECTOR3I) {
					r_target = release_divide_vector<Vector3i, 3>(p_a, p_b, modulo);
					return;
				}
				break;
			case Variant::VECTOR4I:
				if (by_int || b_type == Variant::VECTOR4I) {
					r_target = release_divide_vector<Vector4i, 4>(p_a, p_b, modulo);
					return;
				}
				break;
			default:
				break;
		}
	}
	if (!evaluate(p_op, p_a, p_b, r_target)) {
		bool valid = false;
		Variant result;
		Variant::evaluate(p_op, p_a, p_b, result, valid);
		r_target = result;
	}
}

// evaluate_vector(), for an integer vector type.
template <typename V>
static bool int_vector_result(godot::Variant::Operator p_op, const godot::Variant &p_a, const godot::Variant &p_b, godot::Variant &r_target) {
	const V a = to_value<V>(p_a);
	switch (type_of(p_b)) {
		case godot::internal::VariantInternalType<V>::type: {
			const V b = to_value<V>(p_b);
			if (has_zero(b)) {
				return false;
			}
			assign(r_target, p_op == godot::Variant::OP_DIVIDE ? vector_div(a, b) : vector_mod(a, b));
			return true;
		}
		case godot::Variant::INT: {
			const int64_t b = to_int(p_b);
			if (b == 0) {
				return false;
			}
			assign(r_target, p_op == godot::Variant::OP_DIVIDE ? vector_div(a, b) : vector_mod(a, b));
			return true;
		}
		case godot::Variant::FLOAT: {
			// OperatorEvaluatorDivNZ<Vector2, Vector2i, double>: the vector
			// as floats (validated_result()).
			const double b = to_float(p_b);
			if (p_op != godot::Variant::OP_DIVIDE || b == 0) {
				return false;
			}
			if constexpr (std::is_same_v<V, godot::Vector2i>) {
				assign(r_target, godot::Vector2(a.x, a.y) / b);
			} else if constexpr (std::is_same_v<V, godot::Vector3i>) {
				assign(r_target, godot::Vector3(a.x, a.y, a.z) / b);
			} else {
				assign(r_target, godot::Vector4(a.x, a.y, a.z, a.w) / b);
			}
			return true;
		}
		default:
			return false;
	}
}

// evaluate_vector(), for a float maths type: / by a float or an int (and
// by the same type, `by_same`) is OperatorEvaluatorDiv (variant_op.cpp),
// `a / b` on the engine's types, as inline_operator() emits it for typed
// operands, with godot-cpp's copies of the engine's operators. It checks
// nothing, so its result is Variant::evaluate()'s in both builds.
template <typename V, bool by_same>
static bool float_math_result(Variant::Operator p_op, const Variant &p_a, const Variant &p_b, Variant &r_target) {
	if (p_op != Variant::OP_DIVIDE) {
		return false;
	}
	const V a = to_value<V>(p_a);
	switch (type_of(p_b)) {
		case Variant::FLOAT:
			assign(r_target, a / to_float(p_b));
			return true;
		case Variant::INT:
			assign(r_target, a / to_int(p_b));
			return true;
		default:
			if constexpr (by_same) {
				if (type_of(p_b) == godot::internal::VariantInternalType<V>::type) {
					assign(r_target, a / to_value<V>(p_b));
					return true;
				}
			}
			return false;
	}
}

bool evaluate_vector(Variant::Operator p_op, const Variant &p_a, const Variant &p_b, Variant &r_target) {
	switch (type_of(p_a)) {
		case Variant::VECTOR2:
			return float_math_result<Vector2, true>(p_op, p_a, p_b, r_target);
		case Variant::VECTOR3:
			return float_math_result<Vector3, true>(p_op, p_a, p_b, r_target);
		case Variant::VECTOR4:
			return float_math_result<Vector4, true>(p_op, p_a, p_b, r_target);
		case Variant::COLOR:
			return float_math_result<Color, true>(p_op, p_a, p_b, r_target);
		case Variant::QUATERNION:
			return float_math_result<Quaternion, false>(p_op, p_a, p_b, r_target);
		// Held on the heap: assign() writes into a target already holding
		// one, as the engine's validated evaluator does.
		case Variant::TRANSFORM2D:
			return float_math_result<Transform2D, false>(p_op, p_a, p_b, r_target);
		case Variant::BASIS:
			return float_math_result<Basis, false>(p_op, p_a, p_b, r_target);
		case Variant::TRANSFORM3D:
			return float_math_result<Transform3D, false>(p_op, p_a, p_b, r_target);
		case Variant::VECTOR2I:
			return int_vector_result<Vector2i>(p_op, p_a, p_b, r_target);
		case Variant::VECTOR3I:
			return int_vector_result<Vector3i>(p_op, p_a, p_b, r_target);
		case Variant::VECTOR4I:
			return int_vector_result<Vector4i>(p_op, p_a, p_b, r_target);
		default:
			return false;
	}
}

// evaluate_native_in(), for one packed array type: OperatorEvaluatorInArrayFind
// (variant_op.h), `b.find(a) != -1`, Vector::find() comparing each element
// with `a` converted to the element type (Span::find()).
template <typename A, typename V>
static bool packed_find(const Variant &p_array, const V &p_value, Variant &r_target) {
	if (packed_data_offset < 0) {
		return false;
	}
	using E = PackedElement<A>;
	const E value = E(p_value);
	const uint8_t *data = packed_elements<A>(p_array);
	const int64_t size = cow_size(data);
	bool found = false;
	if constexpr (std::is_arithmetic_v<E>) {
		found = has_number(data, size, value);
	} else {
		for (int64_t i = 0; i < size && !found; i++) {
			E element;
			std::memcpy(&element, data + i * int64_t(sizeof(E)), sizeof(E));
			found = element == value;
		}
	}
	assign(r_target, found);
	return true;
}

// A float searched for in an integer packed array: converted as the engine
// converts it, which C++ defines only where the truncated value fits the
// element type (`p_low` < value < `p_high`); NaN and others go to the engine.
template <typename A>
static bool packed_find_float(const Variant &p_array, double p_value, double p_low, double p_high, Variant &r_target) {
	return p_value > p_low && p_value < p_high && packed_find<A>(p_array, p_value, r_target);
}

// `a in b` for two Strings: OperatorEvaluatorInStringFind, `b.find(a) != -1`,
// String::find() finding no empty String and otherwise any run of `a`'s
// characters in `b`'s.
static bool string_has(const uint8_t *p_string, const uint8_t *p_part) {
	const int64_t size = cow_size(p_string);
	const int64_t part_size = cow_size(p_part);
	const int64_t length = size > 0 ? size - 1 : 0;
	const int64_t part_length = part_size > 0 ? part_size - 1 : 0;
	if (part_length == 0 || part_length > length) {
		return false;
	}
	const char32_t *string = reinterpret_cast<const char32_t *>(p_string);
	const char32_t *part = reinterpret_cast<const char32_t *>(p_part);
	return std::search(string, string + length, part, part + part_length) != string + length;
}

// `a in b` for a packed array `b` and an element value `a` of a type its
// evaluator takes, or Strings and StringNames (a StringName's text where
// name_string_offset is known), both builds' result, read in the engine's
// memory (packed_data_offset, string_size_native); false, computing
// nothing, for other operands.
static bool evaluate_native_in(const Variant &p_a, const Variant &p_b, Variant &r_target) {
	const Variant::Type a_type = type_of(p_a);
	// A String's characters, or a StringName's text, as
	// OperatorEvaluatorInStringFind and InArrayFind<StringName,
	// PackedStringArray> convert it to a String; false where unknown.
	const auto text = [](const Variant &p_value, const uint8_t *&r_text) {
		const Variant::Type type = type_of(p_value);
		if (type == Variant::STRING) {
			r_text = held_pointer(p_value);
			return true;
		}
		if (type == Variant::STRING_NAME && name_string_offset >= 0) {
			r_text = name_characters(p_value);
			return true;
		}
		return false;
	};
	const uint8_t *a_text;
	const uint8_t *b_text;
	switch (type_of(p_b)) {
		case Variant::STRING:
		case Variant::STRING_NAME:
			if (!string_size_native || !text(p_a, a_text) || !text(p_b, b_text)) {
				return false;
			}
			assign(r_target, string_has(b_text, a_text));
			return true;
		case Variant::PACKED_BYTE_ARRAY:
			return a_type == Variant::INT ? packed_find<PackedByteArray>(p_b, to_int(p_a), r_target)
					: a_type == Variant::FLOAT && packed_find_float<PackedByteArray>(p_b, to_float(p_a), -1.0, 256.0, r_target);
		case Variant::PACKED_INT32_ARRAY:
			return a_type == Variant::INT ? packed_find<PackedInt32Array>(p_b, to_int(p_a), r_target)
					: a_type == Variant::FLOAT && packed_find_float<PackedInt32Array>(p_b, to_float(p_a), -2147483649.0, 2147483648.0, r_target);
		case Variant::PACKED_INT64_ARRAY:
			// The low bound is the double just below -2^63, which itself converts.
			return a_type == Variant::INT ? packed_find<PackedInt64Array>(p_b, to_int(p_a), r_target)
					: a_type == Variant::FLOAT && packed_find_float<PackedInt64Array>(p_b, to_float(p_a), -9223372036854777856.0, 9223372036854775808.0, r_target);
		case Variant::PACKED_FLOAT32_ARRAY:
			return a_type == Variant::INT ? packed_find<PackedFloat32Array>(p_b, to_int(p_a), r_target)
					: a_type == Variant::FLOAT && packed_find<PackedFloat32Array>(p_b, to_float(p_a), r_target);
		case Variant::PACKED_FLOAT64_ARRAY:
			return a_type == Variant::INT ? packed_find<PackedFloat64Array>(p_b, to_int(p_a), r_target)
					: a_type == Variant::FLOAT && packed_find<PackedFloat64Array>(p_b, to_float(p_a), r_target);
		case Variant::PACKED_VECTOR2_ARRAY:
			return a_type == Variant::VECTOR2 && packed_find<PackedVector2Array>(p_b, to_value<Vector2>(p_a), r_target);
		case Variant::PACKED_VECTOR3_ARRAY:
			return a_type == Variant::VECTOR3 && packed_find<PackedVector3Array>(p_b, to_value<Vector3>(p_a), r_target);
		case Variant::PACKED_COLOR_ARRAY:
			return a_type == Variant::COLOR && packed_find<PackedColorArray>(p_b, to_value<Color>(p_a), r_target);
		case Variant::PACKED_VECTOR4_ARRAY:
			return a_type == Variant::VECTOR4 && packed_find<PackedVector4Array>(p_b, to_value<Vector4>(p_a), r_target);
		case Variant::PACKED_STRING_ARRAY: {
			if (!string_size_native || packed_data_offset < 0 || !text(p_a, a_text)) {
				return false;
			}
			const uint8_t *value = a_text;
			const uint8_t *data = packed_elements<PackedStringArray>(p_b);
			const int64_t size = cow_size(data);
			bool found = false;
			for (int64_t i = 0; i < size && !found; i++) {
				const uint8_t *element;
				std::memcpy(&element, data + i * int64_t(sizeof(element)), sizeof(element));
				found = same_string_data(element, value);
			}
			assign(r_target, found);
			return true;
		}
		default:
			return false;
	}
}

bool evaluate_at_place(Variant::Operator p_op, const Variant &p_a, const Variant &p_b, Variant &r_target, std::atomic<uint32_t> &r_place) {
	const Variant::Type a_type = type_of(p_a);
	const Variant::Type b_type = type_of(p_b);
	const uint32_t types = (uint32_t(a_type) << 8) | uint32_t(b_type);
#ifdef DEBUG_ENABLED
	// A debug build never caches a division or modulo: always the slow path.
	const bool cached_here = p_op != Variant::OP_DIVIDE && p_op != Variant::OP_MODULE;
#else
	const bool cached_here = true;
#endif
	uint32_t cached = r_place.load(std::memory_order_relaxed);
	if (cached == 0) {
		// The first run (also every run of nil with nil, whose types are 0, as in the opcode).
		if (ptr_operator(p_op, a_type, b_type) == nullptr) {
			return false; // Invalid operands: the function stops, in release too.
		}
		// Recorded even where a debug build does not cache (division and
		// modulo), for evaluate_at()'s inline path, whose results are the same.
		r_place.compare_exchange_strong(cached, types, std::memory_order_relaxed);
		cached = r_place.load(std::memory_order_relaxed); // Another thread's first run may have set it.
	}
	// String formatting on the recorded types, where cached (release builds,
	// as the opcode's): the validated evaluator's (format_validated()),
	// without the tests below for other operators and types.
	if (cached_here && cached == types && p_op == Variant::OP_MODULE && (a_type == Variant::STRING || a_type == Variant::STRING_NAME)) {
		format_validated(p_a, p_b, r_target);
		return true;
	}
	// Vectors / (and integer vectors % by no zero): both builds' result,
	// computed here (the engine's evaluators cost a call through the interface).
	if (cached == types && (p_op == Variant::OP_DIVIDE || p_op == Variant::OP_MODULE) && evaluate_vector(p_op, p_a, p_b, r_target)) {
		return true;
	}
	if (cached == types && p_op == Variant::OP_IN) {
		if (evaluate_native_in(p_a, p_b, r_target)) {
			return true;
		}
		// In anything but an object: the engine's evaluator directly, as
		// OperatorEvaluatorInStringFind, InArrayFind and InDictionaryHas
		// (and their Nil and Object variants) give Variant::evaluate() their
		// validated result (variant_op.h, CommonEvaluate), without
		// validated_result()'s and evaluate()'s tests for other operators and
		// types (measured: up to 11 % of the interpreter's time on Arrays and
		// Dictionaries, 37 % on StringNames). An object's evaluators differ
		// for a freed one (validated_result()). A failure (none on these
		// recorded types) takes the path below.
		if (b_type != Variant::OBJECT && evaluate_engine(p_op, p_a, p_b, r_target)) {
			return true;
		}
	}
	if (cached_here && cached == types) {
		validated_result(p_op, p_a, p_b, r_target);
		return true;
	}
	// The slow path: Variant::evaluate(). A debug build stops on its
	// failure; a release build keeps its value (nil, or a message) and goes on.
	if (evaluate_engine(p_op, p_a, p_b, r_target)) {
		return true;
	}
#ifdef DEBUG_ENABLED
	return false;
#else
	bool valid = false;
	Variant result;
	Variant::evaluate(p_op, p_a, p_b, result, valid);
	r_target = result;
	return true;
#endif
}

bool same_name_text(const StringName &p_name, const String &p_text) {
	if (name_string_offset < 0 || !string_size_native) {
		return p_name == p_text;
	}
	const uint8_t *name;
	const uint8_t *text;
	std::memcpy(&name, p_name._native_ptr(), sizeof(name));
	std::memcpy(&text, p_text._native_ptr(), sizeof(text));
	return same_string_data(name == nullptr ? nullptr : pointer_in(name, name_string_offset), text);
}

// The engine constructs the result in place over its destination without
// destroying it, which is safe straight into `r_target` when that holds a
// trivial value (plain bytes, saved for the failure case) and is not also
// an operand; otherwise into a nil local, then moved.
bool evaluate_engine(Variant::Operator p_op, const Variant &p_a, const Variant &p_b, Variant &r_target) {
	// Two Strings or two StringNames, compared natively as their evaluators
	// compare them (OperatorEvaluatorEqual: same_string(), same_name()).
	// Two packed arrays of one type too (packed_equal()). The types compared
	// first, then one test against all of these, so that other operands take
	// no more tests than before (measured: one more made Vector2 == and
	// StringName == String 5 % slower). Two objects too, compared as
	// OperatorEvaluatorEqualObject does: their validated objects, so that
	// two freed ones are equal.
	constexpr uint64_t NATIVE_EQUAL = (uint64_t(1) << Variant::STRING) | (uint64_t(1) << Variant::STRING_NAME) | (uint64_t(1) << Variant::OBJECT) | (uint64_t(1) << Variant::PACKED_BYTE_ARRAY) |
			(uint64_t(1) << Variant::PACKED_INT32_ARRAY) | (uint64_t(1) << Variant::PACKED_INT64_ARRAY) | (uint64_t(1) << Variant::PACKED_FLOAT32_ARRAY) |
			(uint64_t(1) << Variant::PACKED_FLOAT64_ARRAY) | (uint64_t(1) << Variant::PACKED_STRING_ARRAY) | (uint64_t(1) << Variant::PACKED_VECTOR2_ARRAY) |
			(uint64_t(1) << Variant::PACKED_VECTOR3_ARRAY) | (uint64_t(1) << Variant::PACKED_COLOR_ARRAY) | (uint64_t(1) << Variant::PACKED_VECTOR4_ARRAY);
	static_assert(Variant::VARIANT_MAX <= 64);
	const Variant::Type type = type_of(p_a);
	if (type == type_of(p_b) && ((NATIVE_EQUAL >> type) & 1) && (p_op == Variant::OP_EQUAL || p_op == Variant::OP_NOT_EQUAL)) {
		bool same = false;
		bool native = true; // Packed arrays without their layout: the engine's, below.
		if (type == Variant::STRING || type == Variant::STRING_NAME) {
			same = type == Variant::STRING ? same_string(*internal_pointer<String>(p_a), *internal_pointer<String>(p_b)) : same_name(*internal_pointer<StringName>(p_a), *internal_pointer<StringName>(p_b));
		} else if (type == Variant::OBJECT) {
			same = held_object(p_a) == held_object(p_b);
		} else {
			native = packed_equal(p_a, p_b, same);
		}
		if (native) {
			assign(r_target, same == (p_op == Variant::OP_EQUAL));
			return true;
		}
	}
	if (is_trivial(type_of(r_target)) && &r_target != &p_a && &r_target != &p_b) {
		uint8_t old[sizeof(Variant)];
		std::memcpy(old, r_target._native_ptr(), sizeof(old));
		GDExtensionBool valid = false;
		gdextension_interface::variant_evaluate(GDExtensionVariantOperator(p_op), p_a._native_ptr(), p_b._native_ptr(), r_target._native_ptr(), &valid);
		if (!valid) {
			r_target.clear(); // The engine's failure value (nil, or an error message).
			std::memcpy(r_target._native_ptr(), old, sizeof(old));
		}
		return valid;
	}
	LocalVariant result;
	bool valid = false;
	Variant::evaluate(p_op, p_a, p_b, result.get(), valid);
	if (valid) {
		assign(r_target, std::move(result.get()));
	}
	return valid;
}

// At most 19 digits and a sign. Unsigned magnitude also handles INT64_MIN.
static char32_t *write_decimal(char32_t *out, int64_t p_value) {
	uint64_t magnitude = uint64_t(p_value);
	if (p_value < 0) {
		*out++ = '-';
		magnitude = 0 - magnitude;
	}
	char32_t digits[19];
	int count = 0;
	do {
		digits[count++] = '0' + magnitude % 10;
		magnitude /= 10;
	} while (magnitude);
	while (count) {
		*out++ = digits[--count];
	}
	return out;
}

String decimal_string(int64_t p_value) {
	char32_t digits[21];
	*write_decimal(digits, p_value) = 0;
	return String(digits);
}

// Only constructed with an interned String constant, alive for the loop.
DecimalJoin::DecimalJoin(const Variant &p_separator) {
	const String &value = *internal_pointer<String>(p_separator);
	length = value.length();
	separator = length ? value.ptr() : nullptr;
}

void DecimalJoin::append(int64_t p_value) {
	// At most 20 characters for a signed integer. String::resize()
	// includes the terminator and leaves the new memory uninitialised.
	const int64_t prefix = used ? length : 0;
	const int64_t required = used + prefix + 21;
	if (required > capacity) {
		if (capacity < 0) {
			return;
		}
		// Godot's String length is signed 32-bit. Do not double past it.
		const int64_t growth = capacity ? std::min<int64_t>(capacity * 2, INT32_MAX) : 64;
		const int64_t next = std::max(required, growth);
		if (next > INT32_MAX || text.resize(next) != OK) {
			capacity = -1;
			return;
		}
		data = text.ptrw();
		capacity = next;
		data[capacity - 1] = 0;
	}
	GDNC_PROVED(used + prefix + 21 <= capacity && data == text.ptr() && text.length() + 1 == capacity, "numbers joined into text");
	if (prefix) {
		std::memcpy(data + used, separator, prefix * sizeof(char32_t));
		used += prefix;
	}
	used = write_decimal(data + used, p_value) - data;
}

String DecimalJoin::finish() {
	if (capacity <= 0) {
		return String();
	}
	data[used] = 0;
	if (text.resize(used + 1) != OK) {
		return String();
	}
	return std::move(text);
}

// The plain signed decimal case of String::sprintf(). The emitter limits
// the literal to 64 code points. The magnitude is unsigned for INT64_MIN.
void format_decimal(const Variant &p_format, int p_length, int p_at, int64_t p_value, Variant &r_target) {
	const char32_t *pattern = internal_pointer<String>(p_format)->ptr();
	char32_t text[64 + 20 + 1];
	char32_t *out = text;
	std::memcpy(out, pattern, p_at * sizeof(char32_t));
	out += p_at;
	out = write_decimal(out, p_value);
	const int suffix = p_length - p_at - 2;
	std::memcpy(out, pattern + p_at + 2, suffix * sizeof(char32_t));
	out[suffix] = 0;
	assign(r_target, String(text));
}

// The characters of a String or of a StringName's text, read in the engine's
// memory; false for other types, and where that is not known.
static bool native_text(const Variant &p_value, const char32_t *&r_text, int64_t &r_length) {
	const Variant::Type type = type_of(p_value);
	if (!string_size_native || (type != Variant::STRING && (type != Variant::STRING_NAME || name_string_offset < 0))) {
		return false;
	}
	const uint8_t *data = type == Variant::STRING ? held_pointer(p_value) : name_characters(p_value);
	const int64_t size = cow_size(data);
	r_text = reinterpret_cast<const char32_t *>(data);
	r_length = size > 0 ? size - 1 : 0;
	return true;
}

static bool format_native(const Variant &p_format, const TextPart *p_parts, int p_part_count, const Variant *const *p_values, Variant &r_target) {
	struct Piece {
		const char32_t *text;
		int64_t length;
		char32_t digits[20];
	} pieces[MAX_TEXT_VALUES];
	int64_t total = 0;
	int values = 0;
	for (int i = 0; i < p_part_count; i++) {
		const TextPart &part = p_parts[i];
		total += part.length;
		if (part.kind == 0) {
			continue;
		}
		Piece &piece = pieces[values];
		const Variant &value = *p_values[values++];
		if (type_of(value) == Variant::INT) {
			piece.text = piece.digits;
			piece.length = write_decimal(piece.digits, to_int(value)) - piece.digits;
		} else if (part.kind == 'd' || part.kind == '0' || !native_text(value, piece.text, piece.length)) {
			return false;
		}
		total += std::max<int64_t>(piece.length, part.width);
	}
	String text;
	if (total > 0) {
		// The length includes the terminator, as String::resize()'s does.
		if (total >= INT32_MAX || text.resize(total + 1) != OK) {
			return false;
		}
		const char32_t *pattern = internal_pointer<String>(p_format)->ptr();
		char32_t *out = text.ptrw();
		values = 0;
		for (int i = 0; i < p_part_count; i++) {
			const TextPart &part = p_parts[i];
			out = std::copy_n(pattern + part.from, part.length, out);
			if (part.kind == 0) {
				continue;
			}
			const Piece &piece = pieces[values++];
			const char32_t *from = piece.text;
			int64_t length = piece.length;
			const int64_t padding = std::max<int64_t>(part.width - length, 0);
			if (part.kind == '0' && *from == '-') {
				*out++ = *from++; // The sign goes before the zeros.
				length--;
			}
			if (part.kind != '-') {
				out = std::fill_n(out, padding, part.kind == '0' ? U'0' : U' ');
			}
			out = std::copy_n(from, length, out);
			if (part.kind == '-') {
				out = std::fill_n(out, padding, U' ');
			}
		}
		*out = 0;
	}
	assign(r_target, std::move(text));
	return true;
}

void format_text(const Variant &p_format, const TextPart *p_parts, int p_part_count, const Variant *const *p_values, int p_count, Variant *r_array, Variant &r_target) {
	if (format_native(p_format, p_parts, p_part_count, p_values, r_target)) {
		return;
	}
	if (r_array == nullptr) {
		format_validated(p_format, *p_values[0], r_target);
		return;
	}
	construct_empty(*r_array, Variant::ARRAY);
	internal_value<Array>(*r_array)->resize(p_count);
	for (int i = 0; i < p_count; i++) {
		set_indexed(*r_array, i, *p_values[i]);
	}
	format_validated(p_format, *r_array, r_target);
}

void format_validated(const Variant &p_format, const Variant &p_values, Variant &r_target) {
	// The engine constructs the result over its destination without
	// releasing it: straight into `r_target` where that holds a trivial
	// value and is no operand (as evaluate_engine()), else into a nil
	// LocalVariant, then moved (a godot::Variant's constructor and
	// destructor were engine calls).
	LocalVariant result;
	const bool direct = is_trivial(type_of(r_target)) && &r_target != &p_format && &r_target != &p_values;
	Variant &formatted = direct ? r_target : result.get();
	GDExtensionBool valid = false;
	gdextension_interface::variant_evaluate(GDEXTENSION_VARIANT_OP_MODULE, p_format._native_ptr(), p_values._native_ptr(), formatted._native_ptr(), &valid);
	if (!valid) {
		// `formatted` holds the formatting error's text.
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed.", vformat("String formatting error: %s.", formatted));
		r_target = String(p_format);
		return;
	}
	if (!direct) {
		assign(r_target, std::move(result.get()));
	}
}

#if !defined(__aarch64__) && !defined(__x86_64__)
int64_t float_to_int_engine(double p_value) {
	int64_t result = 0;
	String unused;
	construct_scalar_engine(Variant(p_value), result, unused);
	return result;
}

int32_t float_to_int32_engine(float p_value) {
	const Variant from = Vector2(p_value, 0);
	const Variant *args[] = { &from };
	Variant result;
	String unused;
	construct_call(Variant::VECTOR2I, args, 1, result, unused);
	return Vector2i(result).x;
}
#endif

int64_t shift_engine(Variant::Operator p_op, int64_t p_a, int64_t p_b) {
	static const GDExtensionPtrOperatorEvaluator left = ptr_operator(Variant::OP_SHIFT_LEFT, Variant::INT, Variant::INT);
	static const GDExtensionPtrOperatorEvaluator right = ptr_operator(Variant::OP_SHIFT_RIGHT, Variant::INT, Variant::INT);
	int64_t result = 0;
	(p_op == Variant::OP_SHIFT_LEFT ? left : right)(&p_a, &p_b, &result);
	return result;
}

bool objects_equal_engine(bool p_equal, const Variant &p_a, const Variant &p_b) {
	LocalVariant result;
	evaluate_engine(p_equal ? Variant::OP_EQUAL : Variant::OP_NOT_EQUAL, p_a, p_b, result.get());
	return to_bool(result.get());
}

int64_t utility::posmod_engine(int64_t p_x, int64_t p_y) {
	return UtilityFunctions::posmod(p_x, p_y);
}

double utility::roundf_engine(double p_x) {
	return UtilityFunctions::roundf(p_x);
}

// `a == b` for two packed arrays of one type: OperatorEvaluatorEqual
// (variant_op.h), Vector::operator== (vector.h), are_spans_equal()
// (span.h): equal sizes, then every element equal, integers by memcmp(),
// others by their operator!= (no shortcut for the same elements: a NaN
// equals nothing), a String by its characters (same_string_data()).
template <typename A>
static bool same_packed(const uint8_t *p_a, const uint8_t *p_b) {
	using E = PackedElement<A>;
	const int64_t size = cow_size(p_a);
	if (size != cow_size(p_b)) {
		return false;
	}
	if constexpr (std::is_integral_v<E>) {
		return size == 0 || std::memcmp(p_a, p_b, size_t(size) * sizeof(E)) == 0;
	} else if constexpr (std::is_same_v<E, String>) {
		for (int64_t i = 0; i < size; i++) {
			const uint8_t *a;
			const uint8_t *b;
			std::memcpy(&a, p_a + i * int64_t(sizeof(a)), sizeof(a));
			std::memcpy(&b, p_b + i * int64_t(sizeof(b)), sizeof(b));
			if (!same_string_data(a, b)) {
				return false;
			}
		}
		return true;
	} else {
		for (int64_t i = 0; i < size; i++) {
			E a;
			E b;
			std::memcpy(&a, p_a + i * int64_t(sizeof(E)), sizeof(E));
			std::memcpy(&b, p_b + i * int64_t(sizeof(E)), sizeof(E));
			if (a != b) {
				return false;
			}
		}
		return true;
	}
}

bool packed_equal(const Variant &p_a, const Variant &p_b, bool &r_equal) {
	if (packed_data_offset < 0) {
		return false;
	}
	switch (type_of(p_a)) {
		case Variant::PACKED_BYTE_ARRAY:
			r_equal = same_packed<PackedByteArray>(packed_elements<PackedByteArray>(p_a), packed_elements<PackedByteArray>(p_b));
			return true;
		case Variant::PACKED_INT32_ARRAY:
			r_equal = same_packed<PackedInt32Array>(packed_elements<PackedInt32Array>(p_a), packed_elements<PackedInt32Array>(p_b));
			return true;
		case Variant::PACKED_INT64_ARRAY:
			r_equal = same_packed<PackedInt64Array>(packed_elements<PackedInt64Array>(p_a), packed_elements<PackedInt64Array>(p_b));
			return true;
		case Variant::PACKED_FLOAT32_ARRAY:
			r_equal = same_packed<PackedFloat32Array>(packed_elements<PackedFloat32Array>(p_a), packed_elements<PackedFloat32Array>(p_b));
			return true;
		case Variant::PACKED_FLOAT64_ARRAY:
			r_equal = same_packed<PackedFloat64Array>(packed_elements<PackedFloat64Array>(p_a), packed_elements<PackedFloat64Array>(p_b));
			return true;
		case Variant::PACKED_STRING_ARRAY:
			if (!string_size_native) {
				return false;
			}
			r_equal = same_packed<PackedStringArray>(packed_elements<PackedStringArray>(p_a), packed_elements<PackedStringArray>(p_b));
			return true;
		case Variant::PACKED_VECTOR2_ARRAY:
			r_equal = same_packed<PackedVector2Array>(packed_elements<PackedVector2Array>(p_a), packed_elements<PackedVector2Array>(p_b));
			return true;
		case Variant::PACKED_VECTOR3_ARRAY:
			r_equal = same_packed<PackedVector3Array>(packed_elements<PackedVector3Array>(p_a), packed_elements<PackedVector3Array>(p_b));
			return true;
		case Variant::PACKED_COLOR_ARRAY:
			r_equal = same_packed<PackedColorArray>(packed_elements<PackedColorArray>(p_a), packed_elements<PackedColorArray>(p_b));
			return true;
		case Variant::PACKED_VECTOR4_ARRAY:
			r_equal = same_packed<PackedVector4Array>(packed_elements<PackedVector4Array>(p_a), packed_elements<PackedVector4Array>(p_b));
			return true;
		default:
			return false;
	}
}

} // namespace gdnc
