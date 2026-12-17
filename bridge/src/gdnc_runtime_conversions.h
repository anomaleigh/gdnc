// Part of gdnc_runtime.h: Variants converted to and from int, float, bool and the value types.

#pragma once

#include "gdnc_runtime_locals.h"

namespace gdnc {

// A Variant converted to int, float or bool, read in place when it already
// holds that type.
inline int64_t to_int(const godot::Variant &p_value) {
	if (type_of(p_value) == godot::Variant::INT) {
		int64_t value;
		std::memcpy(&value, reinterpret_cast<const uint8_t *>(p_value._native_ptr()) + 8, sizeof(value));
		return value;
	}
	return p_value;
}
inline double to_float(const godot::Variant &p_value) {
	if (type_of(p_value) == godot::Variant::FLOAT) {
		double value;
		std::memcpy(&value, reinterpret_cast<const uint8_t *>(p_value._native_ptr()) + 8, sizeof(value));
		return value;
	}
	return p_value;
}
inline bool to_bool(const godot::Variant &p_value) {
	if (type_of(p_value) == godot::Variant::BOOL) {
		bool value;
		std::memcpy(&value, reinterpret_cast<const uint8_t *>(p_value._native_ptr()) + 8, sizeof(value));
		return value;
	}
	return p_value;
}

// int(x) of a float, as the engine converts one (`int64_t(x)`, in
// VariantConstructor and in floori() and the rest). A value outside int's
// range (NaN, infinities, |x| >= 2^63) is undefined in C++, so once clang
// knows the value it may compute anything. On 64-bit ARM and x86 the
// engine's cast is the one instruction that converts (fcvtzs: saturating,
// NaN 0; cvttsd2si: INT64_MIN), and its intrinsic is defined for every
// value, constant or not. Elsewhere the engine converts the values outside
// int's range (float_to_int_engine()), giving its result on that platform.
#if defined(__aarch64__)
inline int64_t float_to_int(double p_value) {
	return vcvtd_s64_f64(p_value);
}
#elif defined(__x86_64__)
inline int64_t float_to_int(double p_value) {
	return _mm_cvttsd_si64(_mm_set_sd(p_value));
}
#else
[[gnu::cold]] int64_t float_to_int_engine(double p_value);
inline int64_t float_to_int(double p_value) {
	return p_value >= -9223372036854775808.0 && p_value < 9223372036854775808.0 ? int64_t(p_value) : float_to_int_engine(p_value);
}
#endif

// Whether this is a debug build, whose engine makes the checks debug builds
// make (MATH_CHECKS): a folded constant one of them refuses has another
// value in a release build (gdnc_fold.h, Fold::debug_check).
#ifdef DEBUG_ENABLED
inline constexpr bool DEBUG_BUILD = true;
#else
inline constexpr bool DEBUG_BUILD = false;
#endif

// A NaN constant with its exact bits (sign and payload), which NAN, a
// positive quiet NaN, cannot give.
inline double double_from_bits(uint64_t p_bits) {
	double value;
	std::memcpy(&value, &p_bits, sizeof(value));
	return value;
}

// An argument of a folded utility call as the engine's
// typed parameter takes it: Variant::call_utility_function() converts it
// with VariantCaster, the Variant's own conversion to float or int.
inline double fold_float(const godot::Variant &p_value) {
	const godot::Variant::Type type = type_of(p_value);
	return type == godot::Variant::INT ? static_cast<double>(to_int(p_value)) : type == godot::Variant::BOOL ? (to_bool(p_value) ? 1.0 : 0.0) : to_float(p_value);
}
inline int64_t fold_int(const godot::Variant &p_value) {
	const godot::Variant::Type type = type_of(p_value);
	return type == godot::Variant::FLOAT ? float_to_int(to_float(p_value)) : type == godot::Variant::BOOL ? (to_bool(p_value) ? 1 : 0) : to_int(p_value);
}

// A vector component converted to int32, as the engine's Vector2i(Vector2),
// Vector3i(Vector3) and Vector4i(Vector4) convert one (Vector2::operator
// Vector2i(): an implicit float-to-int32 conversion), with the same
// instruction (fcvtzs: saturating, NaN 0; cvttss2si: INT32_MIN), or
// elsewhere the engine's conversion for values outside int32's range.
static_assert(sizeof(godot::real_t) == sizeof(float), "double precision: convert from double here");
#if defined(__aarch64__)
inline int32_t float_to_int32(float p_value) {
	return vcvts_s32_f32(p_value);
}
#elif defined(__x86_64__)
inline int32_t float_to_int32(float p_value) {
	return _mm_cvtt_ss2si(_mm_set_ss(p_value));
}
#else
[[gnu::cold]] int32_t float_to_int32_engine(float p_value);
inline int32_t float_to_int32(float p_value) {
	return p_value >= -2147483648.0f && p_value < 2147483648.0f ? int32_t(p_value) : float_to_int32_engine(p_value);
}
#endif

// Whether `p_value` holds an int or a float, and the value of one that
// does as a double: a component the engine's vector and Color constructors
// take as a double, or a number compared by utility::max_numbers().
inline bool is_number(const godot::Variant &p_value) {
	return type_of(p_value) == godot::Variant::INT || type_of(p_value) == godot::Variant::FLOAT;
}
// Whether the `p_argc` arguments of a utility function are all numbers,
// which its debug check (utility_argument_error()) then has nothing to say of.
inline bool all_numbers(const godot::Variant **p_args, int p_argc) {
	for (int i = 0; i < p_argc; i++) {
		if (!is_number(*p_args[i])) {
			return false;
		}
	}
	return true;
}
inline double number_of(const godot::Variant &p_value) {
	const uint8_t *data = reinterpret_cast<const uint8_t *>(p_value._native_ptr()) + 8;
	if (type_of(p_value) == godot::Variant::INT) {
		int64_t value;
		std::memcpy(&value, data, sizeof(value));
		return double(value);
	}
	double value;
	std::memcpy(&value, data, sizeof(value));
	return value;
}

// int(), float() or bool() of a Variant into `r_value`: a Variant holding an
// int, float or bool converts as the engine's constructors convert one (a
// C++ cast, so bool() is true for anything but zero; float_to_int() for
// int()); anything else goes to the engine's constructor
// (construct_scalar_engine(), out of line), which parses a String or
// reports a value with no conversion in `r_error`.
bool construct_scalar_engine(const godot::Variant &p_value, int64_t &r_value, godot::String &r_error);
bool construct_scalar_engine(const godot::Variant &p_value, double &r_value, godot::String &r_error);
bool construct_scalar_engine(const godot::Variant &p_value, bool &r_value, godot::String &r_error);
template <typename T>
inline bool construct_scalar(const godot::Variant &p_value, T &r_value, godot::String &r_error) {
	switch (type_of(p_value)) {
		case godot::Variant::INT:
			r_value = static_cast<T>(to_int(p_value));
			return true;
		case godot::Variant::FLOAT:
			if constexpr (std::is_same_v<T, int64_t>) {
				r_value = float_to_int(to_float(p_value));
			} else {
				r_value = static_cast<T>(to_float(p_value));
			}
			return true;
		case godot::Variant::BOOL:
			r_value = static_cast<T>(to_bool(p_value));
			return true;
		default:
			return construct_scalar_engine(p_value, r_value, r_error);
	}
}

// A Variant converted to a value type (Vector2i, Color...), read in place
// when it already holds that type and the Variant stores it inline.
template <typename T>
inline T to_value(const godot::Variant &p_value) {
	constexpr godot::Variant::Type type = godot::internal::VariantInternalType<T>::type;
	if (type_of(p_value) == type && is_trivial(type)) {
		T value;
		std::memcpy(&value, reinterpret_cast<const uint8_t *>(p_value._native_ptr()) + 8, sizeof(T));
		return value;
	}
	return p_value;
}

// A parameter typed int, float, bool or a value type (`p_type`), as the
// interpreter accepts it: true, with the value in `r_value`, if the argument
// converts strictly. An argument of exactly that type, the usual case, is
// read in place: no engine call, where godot-cpp's get_type() and
// conversion are one each.
template <typename T>
inline bool read_argument(const godot::Variant &p_argument, godot::Variant::Type p_type, T &r_value) {
	const godot::Variant::Type type = type_of(p_argument);
	if (type == p_type && is_trivial(type)) {
		std::memcpy(&r_value, reinterpret_cast<const uint8_t *>(p_argument._native_ptr()) + 8, sizeof(T));
		return true;
	}
	if (!godot::Variant::can_convert_strict(type, p_type)) {
		return false;
	}
	r_value = p_argument;
	return true;
}

// Reports a typed variable that does not hold its type: a GDNC bug in a
// debug build, which checks every assignment. A release build checks none,
// as Godot's release interpreter, and a function aborted by an error
// returns null (ScriptEmitter::fail_runtime()), so there it is expected
// and not reported.
void report_mistyped_variable(godot::Variant::Type p_expected, godot::Variant::Type p_actual);

// The value inside a Variant typed T (String, Array...), for the engine's
// pointer functions, which work on it in place. Typed variables always hold
// their type; should one not, it is reset to T's empty value and reported,
// rather than misread.
template <typename T>
inline T *internal_value(const godot::Variant &p_variant) {
	godot::Variant &variant = const_cast<godot::Variant &>(p_variant);
	constexpr godot::Variant::Type type = godot::internal::VariantInternalType<T>::type;
	if (type_of(variant) != type) [[unlikely]] {
		report_mistyped_variable(type, type_of(variant));
		variant = T();
	}
	return internal_pointer<T>(variant);
}

} // namespace gdnc
