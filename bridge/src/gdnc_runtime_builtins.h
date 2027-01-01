// Part of gdnc_runtime.h: the engine's simple utility functions computed here, and its own
// functions for builtin types.

#pragma once

#include "gdnc_runtime_operators.h"

namespace gdnc {

// The engine's simplest utility functions, computed here as the engine
// computes them (core/variant/variant_utility.cpp, with Math::abs(),
// floor(), posmod(), lerp() and the others from core/math/math_funcs.h, and
// SIGN, MIN, MAX and CLAMP from core/typedefs.h): each is a comparison or
// a few operations, where a call through the engine costs far more.
// Generated code uses them for arguments of exactly these types.
namespace utility {
inline int64_t absi(int64_t p_x) {
	return p_x > 0 ? p_x : int64_t(0 - uint64_t(p_x)); // INT64_MIN wraps, as the engine's negation does.
}
inline double absf(double p_x) {
	return p_x == 0 ? 0.0 : (p_x < 0 ? -p_x : p_x);
}
inline int64_t signi(int64_t p_x) {
	return p_x > 0 ? 1 : (p_x < 0 ? -1 : 0);
}
inline double signf(double p_x) {
	return p_x > 0 ? 1.0 : (p_x < 0 ? -1.0 : 0.0);
}
// clang's arm64 code for "x < 0.0 ? x : 0.0" gives -0.0 for -0.0 (one minimum
// instruction, whichever zero is second), where the engine's gives 0.0: with a
// constant zero, equal numbers are told apart from it first.
inline bool constant_zero(double p_x, double p_y) {
	return (__builtin_constant_p(p_x) && p_x == 0) || (__builtin_constant_p(p_y) && p_y == 0);
}
inline int64_t maxi(int64_t p_x, int64_t p_y) {
	return p_x > p_y ? p_x : p_y;
}
inline double maxf(double p_x, double p_y) {
	if (constant_zero(p_x, p_y) && p_x == p_y) {
		return p_y;
	}
	return p_x > p_y ? p_x : p_y;
}
inline int64_t mini(int64_t p_x, int64_t p_y) {
	return p_x < p_y ? p_x : p_y;
}
inline double minf(double p_x, double p_y) {
	if (constant_zero(p_x, p_y) && p_x == p_y) {
		return p_y;
	}
	return p_x < p_y ? p_x : p_y;
}
inline int64_t clampi(int64_t p_x, int64_t p_min, int64_t p_max) {
	return p_x < p_min ? p_min : (p_x > p_max ? p_max : p_x);
}
inline double clampf(double p_x, double p_min, double p_max) {
	return p_x < p_min ? p_min : (p_x > p_max ? p_max : p_x);
}
// Rounding is exact, so std::floor() and the others give every platform's
// engine result; the conversion to int is the engine's too (float_to_int()).
// On 64-bit ARM one instruction does both (fcvtms, fcvtps, fcvtas), as
// clang compiles the engine's `int64_t(Math::floor(x))` and the others.
inline int64_t floori(double p_x) {
#if defined(__aarch64__)
	return vcvtmd_s64_f64(p_x);
#else
	return float_to_int(std::floor(p_x));
#endif
}
inline int64_t ceili(double p_x) {
#if defined(__aarch64__)
	return vcvtpd_s64_f64(p_x);
#else
	return float_to_int(std::ceil(p_x));
#endif
}
// Except the largest float below a half, and its negative: Godot's 64-bit
// Windows builds round it to 1 (their C library's round()). Which others do
// is theirs to say, so on Windows the engine is asked.
double roundf_engine(double p_x);
inline bool rounds_by_engine(double p_x) {
#ifdef _WIN32
	return std::fabs(p_x) == 0.49999999999999994;
#else
	return false;
#endif
}
inline int64_t roundi(double p_x) {
	if (rounds_by_engine(p_x)) [[unlikely]] {
		return float_to_int(roundf_engine(p_x));
	}
#if defined(__aarch64__)
	return vcvtad_s64_f64(p_x);
#else
	return float_to_int(std::round(p_x));
#endif
}
// floori(), ceili() and roundi() given an int. The engine converts it to a
// float, which rounds it past 2^53; but Godot's release builds for 32-bit
// x86 Linux give it back whole, as GCC leaves the conversion out there
// (docs/UPGRADING.md, "floori() of an int").
#if defined(__i386__) && defined(__linux__) && !defined(__ANDROID__) && !defined(DEBUG_ENABLED)
inline constexpr bool ROUNDS_INT_WHOLE = true;
#else
inline constexpr bool ROUNDS_INT_WHOLE = false;
#endif
inline int64_t floori(int64_t p_x) {
	return ROUNDS_INT_WHOLE ? p_x : floori(double(p_x));
}
inline int64_t ceili(int64_t p_x) {
	return ROUNDS_INT_WHOLE ? p_x : ceili(double(p_x));
}
inline int64_t roundi(int64_t p_x) {
	return ROUNDS_INT_WHOLE ? p_x : roundi(double(p_x));
}
// Given an untyped value, converted as the engine's call converts it.
inline int64_t floori(const godot::Variant &p_x) {
	return ROUNDS_INT_WHOLE && type_of(p_x) == godot::Variant::INT ? to_int(p_x) : floori(to_float(p_x));
}
inline int64_t ceili(const godot::Variant &p_x) {
	return ROUNDS_INT_WHOLE && type_of(p_x) == godot::Variant::INT ? to_int(p_x) : ceili(to_float(p_x));
}
inline int64_t roundi(const godot::Variant &p_x) {
	return ROUNDS_INT_WHOLE && type_of(p_x) == godot::Variant::INT ? to_int(p_x) : roundi(to_float(p_x));
}
// By zero, the engine's call, for its error message.
int64_t posmod_engine(int64_t p_x, int64_t p_y);
inline int64_t posmod(int64_t p_x, int64_t p_y) {
	if (p_y == 0) [[unlikely]] {
		return posmod_engine(p_x, p_y);
	}
	int64_t value = p_x % p_y;
	if (((value < 0) && (p_y > 0)) || ((value > 0) && (p_y < 0))) {
		value += p_y;
	}
	return value;
}
inline double fposmod(double p_x, double p_y) {
	double value = std::fmod(p_x, p_y); // Exact, as the remainder always is.
	if (((value < 0) && (p_y > 0)) || ((value > 0) && (p_y < 0))) {
		value += p_y;
	}
	value += 0.0;
	return value;
}
// The engine's subtractions and additions overflow for bounds far apart,
// which C++ leaves undefined (clang may fold constant arguments to
// anything); at run time they wrap, as here.
inline int64_t wrapi(int64_t p_value, int64_t p_min, int64_t p_max) {
	const int64_t range = wrap_sub(p_max, p_min);
	return range == 0 ? p_min : wrap_add(p_min, int_mod(wrap_add(int_mod(wrap_sub(p_value, p_min), range), range), range));
}
// Plain arithmetic, rounded step by step (compiled code is built with
// -ffp-contract=off, as the engine is).
inline double lerpf(double p_from, double p_to, double p_weight) {
	return p_from + (p_to - p_from) * p_weight;
}
inline double inverse_lerp(double p_from, double p_to, double p_value) {
	return (p_value - p_from) / (p_to - p_from);
}
inline double remap(double p_value, double p_istart, double p_istop, double p_ostart, double p_ostop) {
	return lerpf(p_ostart, p_ostop, inverse_lerp(p_istart, p_istop, p_value));
}
inline double move_toward(double p_from, double p_to, double p_delta) {
	return absf(p_to - p_from) <= p_delta ? p_to : p_from + signf(p_to - p_from) * p_delta;
}
// Math::sqrt(), deg_to_rad(), is_equal_approx() and the others
// (core/math/math_funcs.h; snapped() in math_funcs.cpp). Square root and
// floor are exact, so std::sqrt() and std::floor() give the engine's result.
inline double sqrt(double p_x) {
	return std::sqrt(p_x);
}
inline double floorf(double p_x) {
	return std::floor(p_x);
}
inline double ceilf(double p_x) {
	return std::ceil(p_x);
}
inline double roundf(double p_x) {
	if (rounds_by_engine(p_x)) [[unlikely]] {
		return roundf_engine(p_x);
	}
	return std::round(p_x);
}
inline double deg_to_rad(double p_y) {
	return p_y * (3.1415926535897932384626433833 / 180.0); // Math::PI.
}
inline double rad_to_deg(double p_y) {
	return p_y * (180.0 / 3.1415926535897932384626433833);
}
inline bool is_zero_approx(double p_value) {
	return std::fabs(p_value) < 0.00001; // CMP_EPSILON.
}
inline bool is_equal_approx(double p_left, double p_right) {
	if (p_left == p_right) { // Infinities.
		return true;
	}
	double tolerance = 0.00001 * std::fabs(p_left);
	if (tolerance < 0.00001) {
		tolerance = 0.00001;
	}
	return std::fabs(p_left - p_right) < tolerance;
}
inline double smoothstep(double p_from, double p_to, double p_s) {
	if (is_equal_approx(p_from, p_to)) {
		if (p_from <= p_to) {
			return p_s <= p_from ? 0.0 : 1.0;
		}
		return p_s <= p_to ? 1.0 : 0.0;
	}
	const double s = clampf((p_s - p_from) / (p_to - p_from), 0.0, 1.0); // CLAMP().
	return s * s * (3.0 - 2.0 * s);
}
inline double wrapf(double p_value, double p_min, double p_max) {
	const double range = p_max - p_min;
	if (is_zero_approx(range)) {
		return p_min;
	}
	const double result = p_value - (range * std::floor((p_value - p_min) / range));
	return is_equal_approx(result, p_max) ? p_min : result;
}
inline double snappedf(double p_x, double p_step) {
	return p_step != 0 ? std::floor(p_x / p_step + 0.5) * p_step : p_x;
}
// str(integer).length() counts decimal digits and a possible minus.
// Take the magnitude unsigned so INT64_MIN is representable.
inline int64_t decimal_length(int64_t p_value) {
	uint64_t magnitude = p_value < 0 ? 0 - uint64_t(p_value) : uint64_t(p_value);
	int64_t length = p_value < 0 ? 2 : 1;
	while (magnitude >= 10) {
		magnitude /= 10;
		length++;
	}
	return length;
}

// str(): join_string() of the arguments, each one's operator String()
// (Variant::stringify()), without the engine's pointer call for variadic
// utilities, which first copies the arguments into two new Vectors.
// A value held natively is stringified from a LocalVariant: as_variant()'s
// godot-cpp Variant would cost an engine call to destroy.
template <typename T>
inline godot::String stringify(const T &p_value) {
	if constexpr (std::is_same_v<T, int64_t>) {
		return decimal_string(p_value);
	} else if constexpr (std::is_same_v<T, double> || std::is_same_v<T, bool>) {
		return LocalVariant(p_value).get().stringify();
	} else if constexpr (inline_value_type<T> != godot::Variant::NIL) {
		return LocalVariant(inline_value_type<T>, p_value).get().stringify();
	} else {
		return as_variant(p_value).stringify();
	}
}
template <typename First, typename... Rest>
inline godot::String str(const First &p_first, const Rest &...p_rest) {
	godot::String s = stringify(p_first); // `s += first` with s empty.
	((s += stringify(p_rest)), ...);
	return s;
}
inline godot::String str() { return godot::String(); } // An error, reported in debug builds before the call.

// max(), min(), clamp(), abs() and sign() with Variant parameters, given
// ints and floats, as VariantUtilityFunctions computes them: comparisons
// as Variant::evaluate() makes them (OperatorEvaluatorLess and Greater: an
// int with a float as double), the winning argument itself as the result,
// and Math::abs() and SIGN of the value's own type. Each returns false,
// having done nothing, for any other argument (or too few): the engine's
// call then computes it or reports it. `r_ret` holds nothing that needs
// releasing (a new local).
inline bool number_less(const godot::Variant &p_left, const godot::Variant &p_right) {
	if (type_of(p_left) == godot::Variant::INT && type_of(p_right) == godot::Variant::INT) {
		int64_t left;
		int64_t right;
		std::memcpy(&left, reinterpret_cast<const uint8_t *>(p_left._native_ptr()) + 8, sizeof(left));
		std::memcpy(&right, reinterpret_cast<const uint8_t *>(p_right._native_ptr()) + 8, sizeof(right));
		return left < right;
	}
	return number_of(p_left) < number_of(p_right);
}
inline void write_number(godot::Variant &r_ret, const godot::Variant &p_value) {
	std::memcpy(r_ret._native_ptr(), p_value._native_ptr(), sizeof(godot::Variant));
}
inline bool all_numbers(const void *const *p_args, int p_argc) {
	for (int i = 0; i < p_argc; i++) {
		if (!is_number(*static_cast<const godot::Variant *>(p_args[i]))) {
			return false;
		}
	}
	return true;
}
// `p_greater`: min(), whose test is OP_GREATER (`base > arg`, the same as `arg < base`).
inline bool max_numbers(const void *const *p_args, int p_argc, bool p_greater, godot::Variant &r_ret) {
	if (p_argc < 2 || !all_numbers(p_args, p_argc)) {
		return false;
	}
	const godot::Variant *base = static_cast<const godot::Variant *>(p_args[0]);
	for (int i = 1; i < p_argc; i++) {
		const godot::Variant *arg = static_cast<const godot::Variant *>(p_args[i]);
		if (p_greater ? number_less(*arg, *base) : number_less(*base, *arg)) {
			base = arg;
		}
	}
	write_number(r_ret, *base);
	return true;
}
inline bool clamp_numbers(const void *const *p_args, godot::Variant &r_ret) {
	if (!all_numbers(p_args, 3)) {
		return false;
	}
	const godot::Variant *value = static_cast<const godot::Variant *>(p_args[0]);
	const godot::Variant *low = static_cast<const godot::Variant *>(p_args[1]);
	const godot::Variant *high = static_cast<const godot::Variant *>(p_args[2]);
	if (number_less(*value, *low)) {
		value = low;
	}
	if (number_less(*high, *value)) {
		value = high;
	}
	write_number(r_ret, *value);
	return true;
}
inline bool abs_number(const void *const *p_args, godot::Variant &r_ret) {
	const godot::Variant &value = *static_cast<const godot::Variant *>(p_args[0]);
	if (type_of(value) == godot::Variant::INT) {
		write_trivial(r_ret, godot::Variant::INT, absi(to_int(value)));
	} else if (type_of(value) == godot::Variant::FLOAT) {
		write_trivial(r_ret, godot::Variant::FLOAT, absf(to_float(value)));
	} else {
		return false;
	}
	return true;
}
inline bool sign_number(const void *const *p_args, godot::Variant &r_ret) {
	const godot::Variant &value = *static_cast<const godot::Variant *>(p_args[0]);
	if (type_of(value) == godot::Variant::INT) {
		write_trivial(r_ret, godot::Variant::INT, signi(to_int(value)));
	} else if (type_of(value) == godot::Variant::FLOAT) {
		write_trivial(r_ret, godot::Variant::FLOAT, signf(to_float(value)));
	} else {
		return false;
	}
	return true;
}
} // namespace utility

// The engine's own functions for operators, methods and members of builtin
// types, working on native storage (int64_t, double, bool, Vector2...), as
// the interpreter's validated opcodes use them. Generated code looks each one
// up once per call site, into a function-local static. They are plain code
// pointers into the engine, valid for the life of the process.
inline GDExtensionPtrOperatorEvaluator ptr_operator(godot::Variant::Operator p_op, godot::Variant::Type p_left, godot::Variant::Type p_right) {
	return godot::gdextension_interface::variant_get_ptr_operator_evaluator(GDExtensionVariantOperator(p_op), GDExtensionVariantType(p_left), GDExtensionVariantType(p_right));
}
// Raw storage for a value one of the engine's pointer constructors builds
// in place (memnew_placement): a godot-cpp Array or Dictionary built first
// would hold an allocation the constructor writes over.
// A packed array's elements are released natively where another holder
// keeps them (stored, it was copied into a Variant): one reference dropped,
// as CowData::_unref() drops it, where godot-cpp's destructor is an
// engine call; the last reference (or no native layout) goes to it.
template <typename T>
struct Constructed {
	alignas(T) uint8_t storage[sizeof(T)];
	T &get() { return *std::launder(reinterpret_cast<T *>(storage)); }
	~Constructed() {
		if constexpr (std::is_same_v<T, godot::String>) {
			// Moved out (assign(), String&&): empty, zero bytes, as LocalString.
			uint8_t zero[sizeof(T)] = {};
			if (empty_string_is_zero && std::memcmp(storage, zero, sizeof(T)) == 0) {
				return;
			}
		}
		if constexpr (is_packed_array(godot::internal::VariantInternalType<T>::type)) {
			if (packed_data_offset >= 0) {
				uint8_t *data;
				std::memcpy(&data, storage + packed_data_offset, sizeof(data));
				if (data == nullptr || add_if_at_least(*reinterpret_cast<std::atomic<uint64_t> *>(data + string_refcount_offset), uint64_t(2), -1)) {
					return;
				}
			}
		}
		get().~T();
	}
};
// `r_target = T(args...)` for a T a Variant holds in its own bytes (a
// String, StringName, NodePath, Array or Dictionary: after the type, as
// string_in() lays it out), built by the engine's pointer constructor
// `p_constructor` inside a nil Variant, as CONSTRUCT_VALIDATED builds it in
// its target, then swapped in, the target's old value released: no Variant
// made from a godot-cpp value, and no destructor of one.
inline void construct_in(godot::Variant &r_target, godot::Variant::Type p_type, GDExtensionPtrConstructor p_constructor, const GDExtensionConstTypePtr *p_args) {
	LocalVariant built;
	uint8_t *raw = reinterpret_cast<uint8_t *>(built.get()._native_ptr());
	const int32_t type = p_type;
	std::memcpy(raw, &type, sizeof(type));
	p_constructor(raw + 8, p_args);
	assign(r_target, std::move(built.get()));
}
// An empty packed array for a method to assign its result to: zero bytes,
// as the engine's default constructor leaves every packed type
// (check_variant_layout() verifies it), where godot-cpp's constructor is an engine
// call; released as Constructed releases it.
[[gnu::visibility("hidden")]] extern bool empty_packed_is_zero;
template <typename T>
struct EmptyPacked : Constructed<T> {
	EmptyPacked() {
		if (empty_packed_is_zero) {
			std::memset(this->storage, 0, sizeof(T));
		} else {
			new (this->storage) T();
		}
	}
};
inline GDExtensionPtrConstructor ptr_constructor(godot::Variant::Type p_type, int32_t p_index) {
	return godot::gdextension_interface::variant_get_ptr_constructor(GDExtensionVariantType(p_type), p_index);
}
inline GDExtensionPtrBuiltInMethod ptr_builtin_method(godot::Variant::Type p_type, const godot::StringName &p_name, int64_t p_hash) {
	return godot::gdextension_interface::variant_get_ptr_builtin_method(GDExtensionVariantType(p_type), p_name._native_ptr(), p_hash);
}
inline GDExtensionPtrGetter ptr_getter(godot::Variant::Type p_type, const godot::StringName &p_name) {
	return godot::gdextension_interface::variant_get_ptr_getter(GDExtensionVariantType(p_type), p_name._native_ptr());
}
inline GDExtensionPtrSetter ptr_setter(godot::Variant::Type p_type, const godot::StringName &p_name) {
	return godot::gdextension_interface::variant_get_ptr_setter(GDExtensionVariantType(p_type), p_name._native_ptr());
}

} // namespace gdnc
