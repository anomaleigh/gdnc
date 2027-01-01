#!/usr/bin/env python3
"""Names the engine code GDNC mirrors that the pinned Godot has changed.

For speed, and to behave as the interpreter does, compiled code and the
runtime copy some of the engine's rules: small routines (utility
functions, operators), the conditions of a native fast path (when a packed
array may be written in place, how Strings compare), the interpreter's
opcodes and script rules (errors, construction order, how an instance
answers by name), and a struct the extension API does not describe
(docs/UPGRADING.md, "Code that mirrors the engine"). Every engine function
or opcode GDNC's sources name ("as GDScript::_new()", "OPCODE_AWAIT") must
be watched here or listed in NOT_COPIES: the check fails on any other. Layouts read from the
engine's memory are not listed here: the library finds and checks those
when it loads, and conformance.py fails if any falls back.

Each entry below names an engine snippet (a function, struct, macro or
whole file of thirdparty/godot) and GDNC's copy of it. The reviewed text of
each snippet is kept in tests/engine_mirrors/. After moving the pin, this
check extracts every snippet again: one that differs (or is no longer
found) fails, with the engine's diff and the GDNC code to bring in line.
Port the change, then record the new text with --update. An entry whose note
on GDNC's copy names a function no longer in that file fails too.

Usage:
    python3 tools/mirror_check.py                 # check; exit 1 on any change
    python3 tools/mirror_check.py --update [NAME...]  # record the current text (all, or the named)
    python3 tools/mirror_check.py --self-test
"""

import argparse
import difflib
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
GODOT = REPO / "thirdparty" / "godot"
REVIEWED = REPO / "tests" / "engine_mirrors"

EMITTER = "compiler/modules/gdnc/gdnc_emitter*.cpp"

# (name, engine file, selector, pattern, GDNC's copy). The selector says what
# to take from the first line matching the pattern: "block" (to the end of
# its braces, or the line alone if it ends before any brace), "define" (a
# macro, with its continuation lines), "lines:N" (N lines), or "file" (the
# whole file; no pattern).
MIRRORS = [
    # What the engine calls by name on an object of any class.
    ("engine_call_get_rid", "core/variant/variant.cpp", "block", r"^Variant::operator ::RID\(\)", "compiler/modules/gdnc/gdnc_names.cpp: ENGINE_CALLS"),
    ("engine_call_set_text", "scene/main/viewport.cpp", "block", r"^void Viewport::_push_text_input\(", "compiler/modules/gdnc/gdnc_names.cpp: ENGINE_CALLS"),
    ("engine_call_get_meshes", "scene/3d/voxel_gi.cpp", "block", r"^void VoxelGI::_find_meshes\(", "compiler/modules/gdnc/gdnc_names.cpp: ENGINE_CALLS"),
    # Utility functions computed inline (namespace utility).
    *[(f"utility_{name}", "core/variant/variant_utility.cpp", "block", rf"^\S.* VariantUtilityFunctions::{name}\(", f"bridge/src/gdnc_runtime_builtins.h: utility::{name}()")
      for name in ("absi", "absf", "signi", "signf", "maxi", "maxf", "mini", "minf", "clampi", "clampf", "floori", "ceili", "roundi", "floorf", "ceilf", "roundf",
                   "posmod", "fposmod", "wrapi", "lerpf", "inverse_lerp", "remap", "move_toward", "str", "join_string",
                   "sqrt", "deg_to_rad", "rad_to_deg", "is_zero_approx", "is_equal_approx", "smoothstep", "wrapf", "snappedf")],
    *[(f"math_{name}_{argument}", "core/math/math_funcs.h", "block", rf"\b{name}\({argument} p_", "bridge/src/gdnc_runtime_builtins.h: namespace utility")
      for name, argument in (("abs", "double"), ("abs", "int64_t"), ("floor", "double"), ("ceil", "double"), ("round", "double"), ("fmod", "double"),
                             ("fposmod", "double"), ("posmod", "int64_t"), ("division_no_overflow", "int64_t"), ("modulo_no_overflow", "int64_t"),
                             ("lerp", "double"), ("lerp", "float"), ("inverse_lerp", "double"), ("remap", "double"),
                             ("move_toward", "double"), ("wrapi", "int64_t"), ("sqrt", "double"), ("sqrt", "float"),
                             ("is_finite", "double"), ("is_finite", "float"), ("is_zero_approx", "double"), ("is_zero_approx", "float"),
                             ("deg_to_rad", "double"), ("rad_to_deg", "double"), ("smoothstep", "double"), ("wrapf", "double"))],
    ("math_snapped", "core/math/math_funcs.cpp", "block", r"^double Math::snapped\(", "bridge/src/gdnc_runtime_builtins.h: utility::snappedf()"),
    # max(), min(), clamp(), abs() and sign() with Variant parameters, for ints and floats
    # (max(), min() and clamp() of typed ints or floats also emitted natively, their result
    # types inferred).
    *[(f"utility_{name}", "core/variant/variant_utility.cpp", "block", rf"^Variant VariantUtilityFunctions::{name}\(",
       f"bridge/src/gdnc_runtime_builtins.h: utility::{copy}()" + ("; compiler/modules/gdnc/gdnc_emitter_calls.cpp: emit_number_utility(); compiler/modules/gdnc/gdnc_emitter_flow.cpp: infer_local_types()" if name in ("max", "min", "clamp") else ""))
      for name, copy in (("max", "max_numbers"), ("min", "max_numbers"), ("clamp", "clamp_numbers"), ("abs", "abs_number"), ("sign", "sign_number"))],
    # Math::is_equal_approx() without a tolerance, as the inline vector, Rect2 and AABB methods call it (and utility::is_equal_approx()).
    *[(f"math_is_equal_approx_{argument}", "core/math/math_funcs.h", "block", rf"\bis_equal_approx\({argument} p_left, {argument} p_right\)",
       f"thirdparty/godot-cpp's copy; {EMITTER}: emit_value_method(); bridge/src/gdnc_runtime_builtins.h: utility::is_equal_approx()") for argument in ("double", "float")],
    *[(f"typedefs_{name}", "core/typedefs.h", "block", rf"constexpr .*\b{name}\(", "bridge/src/gdnc_runtime_builtins.h: namespace utility")
      for name in ("SIGN", "MIN", "MAX", "CLAMP")],
    # Operators of ints, floats and bools computed inline (evaluate_numbers(),
    # evaluate() and the emitter's native operators).
    *[(f"operator_{name}", "core/variant/variant_op.h", "block", rf"^class OperatorEvaluator{name}\b(?!<)", f"bridge/src/gdnc_runtime_operators.h: evaluate(), evaluate_at() (Neg, Pos, BitNeg); {EMITTER}: emit_binary_operator(); bridge/src/gdnc_runtime_operators.cpp: float_math_result() (Div)")
      for name in ("Add", "Sub", "Mul", "Div", "Mod", "Neg", "Pos", "ShiftLeft", "ShiftRight", "BitOr", "BitAnd", "BitXor", "BitNeg",
                   "Equal", "NotEqual", "Less", "LessEqual", "Greater", "GreaterEqual", "And", "Or", "Xor", "Not")],
    # `in` of a String or StringName in a freed object, as the validated evaluator the interpreter caches gives it.
    *[(f"operator_{name}", "core/variant/variant_op.h", "block", rf"^class OperatorEvaluator{name}\b(?!<)", "bridge/src/gdnc_runtime_operators.cpp: validated_result()")
      for name in ("ObjectHasPropertyString", "ObjectHasPropertyStringName")],
    # `%` formatting a String with the validated evaluator: an engine error and the format string on failure.
    ("operator_StringFormat", "core/variant/variant_op.h", "block", r"^class OperatorEvaluatorStringFormat<S, void>", "bridge/src/gdnc_runtime_operators.cpp: format_validated(), validated_result()"),
    # Which operators the interpreter evaluates with OPCODE_OPERATOR (operands not both built-in types, int division and modulo).
    ("codegen_binary_operator", "modules/gdscript/gdscript_byte_codegen.cpp", "block", r"^void GDScriptByteCodeGenerator::write_binary_operator\(",
     "bridge/src/gdnc_runtime_operators.h: evaluate_numbers(), evaluate_at(), compare_string_literal(); bridge/src/gdnc_runtime_operators.cpp: evaluate_at_place(); compiler/modules/gdnc/gdnc_emitter_operators.cpp: emit_value_operator()"),
    # Conditions and `not` read in place (booleanize(), evaluate_not()).
    ("variant_booleanize", "core/variant/variant_op.cpp", "block", r"^bool Variant::booleanize\(\) const", f"bridge/src/gdnc_runtime_assign.h: booleanize(); {EMITTER}: condition()"),
    ("variant_is_zero", "core/variant/variant.cpp", "block", r"^bool Variant::is_zero\(\) const", "bridge/src/gdnc_runtime_assign.h: booleanize()"),
    *[(f"operator_{name}", "core/variant/variant_op.h", "block", rf"^class OperatorEvaluator{name}\b(?!<)", "bridge/src/gdnc_runtime_assign.h: evaluate_not()")
      for name in ("AlwaysTrue", "NotBool", "NotInt", "NotFloat", "NotObject")],
    ("operator_not_registrations", "core/variant/variant_op.cpp", "lines:5", r"register_op<OperatorEvaluatorAlwaysTrue>\(Variant::OP_NOT, Variant::NIL, Variant::NIL\);", "bridge/src/gdnc_runtime_assign.h: evaluate_not()"),
    # `x == null` and `x != null` (is_null()): every type has an evaluator against nil.
    *[(f"operator_{name}", "core/variant/variant_op.h", "block", rf"^class OperatorEvaluator{name}\b(?!<)", f"bridge/src/gdnc_runtime_assign.h: is_null()" + ("" if name == "AlwaysFalse" else ", objects_equal()") + f"; {EMITTER}: emit_binary_operator()")
      for name in ("AlwaysFalse", "EqualObjectNil", "EqualNilObject", "NotEqualObjectNil", "NotEqualNilObject")],
    *[(f"operator_null_{name}", "core/variant/variant_op.cpp", f"lines:{count}", pattern, "bridge/src/gdnc_runtime_assign.h: is_null()") for name, count, pattern in (
        ("equal_nil", 1, r"register_op<OperatorEvaluatorAlwaysTrue>\(Variant::OP_EQUAL, Variant::NIL, Variant::NIL\);"),
        ("equal_object", 2, r"register_op<OperatorEvaluatorEqualObjectNil>\(Variant::OP_EQUAL, Variant::OBJECT, Variant::NIL\);"),
        ("equal_others", 75, r"register_op<OperatorEvaluatorAlwaysFalse>\(Variant::OP_EQUAL, Variant::BOOL, Variant::NIL\);"),
        ("not_equal_nil", 1, r"register_op<OperatorEvaluatorAlwaysFalse>\(Variant::OP_NOT_EQUAL, Variant::NIL, Variant::NIL\);"),
        ("not_equal_object", 2, r"register_op<OperatorEvaluatorNotEqualObjectNil>\(Variant::OP_NOT_EQUAL, Variant::OBJECT, Variant::NIL\);"),
        ("not_equal_others", 75, r"register_op<OperatorEvaluatorAlwaysTrue>\(Variant::OP_NOT_EQUAL, Variant::BOOL, Variant::NIL\);"))],
    # Two objects `==` and `!=`: their validated objects compared (evaluate_engine()).
    *[(f"operator_{name}", "core/variant/variant_op.h", "block", rf"^class OperatorEvaluator{name}\b(?!<)", f"bridge/src/gdnc_runtime_operators.cpp: evaluate_engine(); bridge/src/gdnc_runtime_assign.h: objects_equal(); {EMITTER}: emit_binary_operator()")
      for name in ("EqualObject", "NotEqualObject")],
    *[(f"operator_objects_{name}", "core/variant/variant_op.cpp", "lines:1", pattern, "bridge/src/gdnc_runtime_operators.cpp: evaluate_engine(); bridge/src/gdnc_runtime_assign.h: objects_equal()") for name, pattern in (
        ("equal", r"register_op<OperatorEvaluatorEqualObject>\(Variant::OP_EQUAL, Variant::OBJECT, Variant::OBJECT\);"),
        ("not_equal", r"register_op<OperatorEvaluatorNotEqualObject>\(Variant::OP_NOT_EQUAL, Variant::OBJECT, Variant::OBJECT\);"))],
    # An int vector divided by a float: the validated evaluator divides as float vectors, unchecked (validated_result()).
    *[(f"operator_DivNZ_{name}", "core/variant/variant_op.cpp", "block", rf"^class OperatorEvaluatorDivNZ<{name}, {name}i, double>", "bridge/src/gdnc_runtime_operators.cpp: validated_result(), int_vector_result()")
      for name in ("Vector2", "Vector3", "Vector4")],
    # Untyped float maths and transforms / by a float, an int or the same type: `a / b` (evaluate_vector(); OperatorEvaluatorDiv is operator_Div), registered for these types.
    ("operator_Div_float_maths", "core/variant/variant_op.cpp", "lines:39", r"register_op<OperatorEvaluatorDiv<Vector2, Vector2, Vector2>>\(Variant::OP_DIVIDE", "bridge/src/gdnc_runtime_operators.cpp: evaluate_vector()"),
    ("operator_XForm", "core/variant/variant_op.h", "block", r"^class OperatorEvaluatorXForm\b(?!<)", f"{EMITTER}: inline_operator()"),
    ("operator_DivNZ_int", "core/variant/variant_op.h", "block", r"^class OperatorEvaluatorDivNZ<int64_t, int64_t, int64_t>", f"bridge/src/gdnc_runtime_operators.h: int_div(); {EMITTER}: emit_binary_operator()"),
    ("operator_ModNZ_int", "core/variant/variant_op.h", "block", r"^class OperatorEvaluatorModNZ<int64_t, int64_t, int64_t>", f"bridge/src/gdnc_runtime_operators.h: int_mod(); {EMITTER}: emit_binary_operator()"),
    *[(f"operator_{kind}_{part}", "core/variant/variant_op.h", "block", rf"^class OperatorEvaluator{kind}{pattern}", f"bridge/src/gdnc_runtime_operators.h: has_zero(), vector_div(), vector_mod(); {EMITTER}: emit_value_operator()")
      for kind in ("DivNZ", "ModNZ") for part, pattern in (("template", r" \{"), ("Vector2i", "<Vector2i, Vector2i, Vector2i>"), ("Vector3i", "<Vector3i, Vector3i, Vector3i>"), ("Vector4i", "<Vector4i, Vector4i, Vector4i>"))],
    *[(f"{vector.lower()}_{name}_{argument}", f"core/math/{vector.lower()}.h", "block", rf"^constexpr {vector} {vector}::operator{symbol}\({argument}", "bridge/src/gdnc_runtime_operators.h: vector_div(), vector_mod()")
      for vector in ("Vector2i", "Vector3i", "Vector4i") for name, symbol in (("div", "/"), ("mod", "%")) for argument in ("const", "int32_t")],
    *[(f"math_{name}_int32_t", "core/math/math_funcs.h", "block", rf"\b{name}\(int32_t p_", "bridge/src/gdnc_runtime_operators.h: component_div(), component_mod()")
      for name in ("division_no_overflow", "modulo_no_overflow")],
    # Indexed access of packed arrays (packed_get(), packed_set()) and
    # Variant::is_type_shared() (is_shared()).
    ("setget_typed_numeric", "core/variant/variant_setget.cpp", "define", r"^#define INDEXED_SETGET_STRUCT_TYPED_NUMERIC\(", "bridge/src/gdnc_runtime_arrays.h: packed_get(), packed_set(), PackedLoop; bridge/src/gdnc_runtime_containers.cpp: get_indexed_engine(), set_indexed_engine()"),
    ("setget_typed", "core/variant/variant_setget.cpp", "define", r"^#define INDEXED_SETGET_STRUCT_TYPED\(", "bridge/src/gdnc_runtime_arrays.h: packed_get(), packed_set(), PackedLoop; bridge/src/gdnc_runtime_containers.cpp: packed_string_get(), packed_string_set()"),
    *[(f"setget_builtin_{kind.lower()}", "core/variant/variant_setget.cpp", "define", rf"^#define INDEXED_SETGET_STRUCT_BUILTIN_{kind}\(", f"{EMITTER}: emit_value_index(); bridge/src/gdnc_runtime_containers.cpp: write_component(), write_column()")
      for kind in ("NUMERIC", "ACCESSOR", "FUNC")],
    ("setget_builtin_types", "core/variant/variant_setget.cpp", "lines:12", r"^INDEXED_SETGET_STRUCT_BUILTIN_NUMERIC\(Vector2,", f"{EMITTER}: emit_value_index(); bridge/src/gdnc_runtime_containers.cpp: set_indexed_engine()"),
    ("setget_packed_types", "core/variant/variant_setget.cpp", "lines:10", r"^INDEXED_SETGET_STRUCT_TYPED_NUMERIC\(PackedByteArray,", f"{EMITTER}: emit_indexed()"),
    ("variant_iter_get", "core/variant/variant_setget.cpp", "block", r"^Variant Variant::iter_get\(", "bridge/src/gdnc_runtime_assign.h: iter_get(); bridge/src/gdnc_runtime_containers.cpp: iter_get_other()"),
    ("variant_is_type_shared", "core/variant/variant.cpp", "block", r"^bool Variant::is_type_shared\(", "bridge/src/gdnc_runtime_assign.cpp: is_shared()"),
    # When a packed array's elements may be written in place, and how they
    # are counted (packed_set(), packed_size(), string_length()).
    ("cowdata_offsets", "core/templates/cowdata.h", "lines:4", r"static constexpr size_t REF_COUNT_OFFSET", "bridge/src/gdnc_runtime_arrays.h: cow_size(), packed_set()"),
    ("cowdata_copy_on_write", "core/templates/cowdata.h", "block", r"^\S.* CowData<T>::_copy_on_write\(\)", "bridge/src/gdnc_runtime_arrays.h: packed_set(), PackedLoop"),
    ("cowdata_ptrw", "core/templates/cowdata.h", "block", r"_FORCE_INLINE_ T \*ptrw\(\)", "bridge/src/gdnc_runtime_arrays.h: packed_set(), PackedLoop"),
    ("engine_cowdata__unref", "core/templates/cowdata.h", "block", r"^void CowData<T>::_unref\(\)", "bridge/src/gdnc_runtime_builtins.h: Constructed; bridge/src/gdnc_runtime_assign.cpp: add_shared_reference()"),
    ("engine_cowdata__ref", "core/templates/cowdata.h", "block", r"^void CowData<T>::_ref\(const CowData &p_from\)", "bridge/src/gdnc_runtime_containers.cpp: packed_string_get(), packed_string_set()"),
    ("packed_array_ref_base", "core/variant/variant.h", "block", r"struct PackedArrayRefBase \{", "bridge/src/gdnc_runtime_arrays.h: PackedLoop"),
    ("packed_array_ref", "core/variant/variant.h", "block", r"struct PackedArrayRef : public PackedArrayRefBase", "bridge/src/gdnc_runtime_values.h: internal_pointer()"),
    # String and StringName == (same_string(), same_name()).
    ("variant_stringify_int", "core/variant/variant.cpp", "lines:8", r"^String Variant::stringify\(", "bridge/src/gdnc_runtime_builtins.h: stringify()"),
    ("string_itos", "core/string/ustring.cpp", "block", r"^String itos\(", "bridge/src/gdnc_runtime_operators.cpp: write_decimal()"),
    ("string_num_int64", "core/string/ustring.cpp", "block", r"^String String::num_int64\(", "bridge/src/gdnc_runtime_operators.cpp: write_decimal()"),
    ("string_resize_extension", "core/extension/gdextension_interface.cpp", "block", r"^static GDExtensionInt gdextension_string_resize\(", "bridge/src/gdnc_runtime_operators.cpp: DecimalJoin"),
    ("string_write_extension", "core/extension/gdextension_interface.cpp", "block", r"^static char32_t \*gdextension_string_operator_index\(", "bridge/src/gdnc_runtime_operators.cpp: DecimalJoin"),
    ("string_join", "core/string/ustring.cpp", "block", r"^String String::join\(", "bridge/src/gdnc_runtime_operators.cpp: DecimalJoin"),
    ("string_sprintf", "core/string/ustring.cpp", "block", r"^String String::sprintf\(", "bridge/src/gdnc_runtime_operators.cpp: format_decimal(), format_native(); compiler/modules/gdnc/gdnc_emitter_operators.cpp: text_parts()"),
    ("string_lpad", "core/string/ustring.cpp", "block", r"^String String::lpad\(", "bridge/src/gdnc_runtime_operators.cpp: format_native()"),
    ("string_rpad", "core/string/ustring.cpp", "block", r"^String String::rpad\(", "bridge/src/gdnc_runtime_operators.cpp: format_native()"),
    ("string_equal", "core/string/ustring.cpp", "block", r"^bool String::operator==\(const String &p_str\) const", "bridge/src/gdnc_runtime_arrays.h: same_string()"),
    ("span_equal", "core/templates/span.h", "block", r"^bool operator==\(const Span<LHS> &p_lhs, const Span<RHS> &p_rhs\)", "bridge/src/gdnc_runtime_arrays.h: same_string(); bridge/src/gdnc_runtime_operators.cpp: same_packed()"),
    ("string_length", "core/string/ustring.h", "block", r"_FORCE_INLINE_ int length\(\) const", "bridge/src/gdnc_runtime_arrays.h: string_length()"),
    ("string_begins_with", "core/string/ustring.cpp", "block", r"^bool String::begins_with\(const String &p_string\) const", "bridge/src/gdnc_runtime_arrays.h: text_has_edge()"),
    ("string_ends_with", "core/string/ustring.cpp", "block", r"^bool String::ends_with\(const String &p_string\) const", "bridge/src/gdnc_runtime_arrays.h: text_has_edge()"),
    ("bind_string_method", "core/variant/variant_call.cpp", "define", r"^#define bind_string_method\(", "bridge/src/gdnc_runtime_arrays.h: name_length()"),
    ("bind_string_methodv", "core/variant/variant_call.cpp", "define", r"^#define bind_string_methodv\(", "bridge/src/gdnc_runtime_arrays.h: text_has_edge()"),
    ("string_name_equal", "core/string/string_name.h", "block", r"_FORCE_INLINE_ bool operator==\(const StringName &p_name\) const", "bridge/src/gdnc_runtime_arrays.h: same_name()"),
    ("string_name_equal_string", "core/string/string_name.cpp", "block", r"^bool StringName::operator==\(const String &p_name\) const", "bridge/src/gdnc_runtime_operators.cpp: same_name_text()"),
    ("string_equal_string_name", "core/string/string_name.cpp", "block", r"^bool operator==\(const String &p_name, const StringName &p_string_name\)", "bridge/src/gdnc_runtime_operators.cpp: same_name_text()"),
    # A StringName's text read in the engine's memory (name_characters(), find_name_string()): _Data's `name`, what
    # string() returns, and String(StringName) a copy of it (assign_name_text()); `in` with StringNames reading it
    # (evaluate_native_in(); OperatorEvaluatorInStringFind's operand types, InArrayFind<StringName, PackedStringArray>
    # is in operator_in_packed).
    ("engine_stringname_string", "core/string/string_name.h", "block", r"_FORCE_INLINE_ const String &string\(\) const", "bridge/src/gdnc_runtime_locals.h: name_characters(); bridge/src/gdnc_runtime_assign.h: assign_name_text(); bridge/src/gdnc_runtime_layout.cpp: find_name_string()"),
    ("string_name_text_data", "core/string/string_name.h", "block", r"struct _Data \{", "bridge/src/gdnc_runtime_locals.h: name_characters(); bridge/src/gdnc_runtime_layout.cpp: find_name_string()"),
    ("construct_string_from_name", "core/variant/variant_construct.cpp", "lines:1", r"add_constructor<VariantConstructor<String, StringName>>", f"bridge/src/gdnc_runtime_assign.h: assign_name_text(); {EMITTER}: emit_construct()"),
    ("operator_InStringFind_name", "core/variant/variant_op.h", "block", r"^class OperatorEvaluatorInStringFind<Left, StringName>", "bridge/src/gdnc_runtime_operators.cpp: evaluate_native_in()"),
    ("operator_in_strings", "core/variant/variant_op.cpp", "lines:1", r"register_string_op\(OperatorEvaluatorInStringFind, Variant::OP_IN\);", "bridge/src/gdnc_runtime_operators.cpp: evaluate_native_in()"),
    ("register_string_op", "core/variant/variant_op.cpp", "define", r"^#define register_string_op\(", "bridge/src/gdnc_runtime_operators.cpp: evaluate_native_in()"),
    # A signal of the script emitted through Object.emit_signal
    # (emit_own_signal_emit()), as Signal.emit() would.
    ("signal_connect", "core/variant/callable.cpp", "block", r"^Error Signal::connect\(", "bridge/src/gdnc_coroutine.cpp: connect_self()"),
    # Each engine class overrides it, so each has a vtable of its own.
    ("object_is_class_ptr", "core/object/object.h", "lines:3", r"^\tvirtual bool is_class_ptr\(void \*p_ptr\) const override", "bridge/src/gdnc_runtime_calls.h: ObjectClass"),
    ("object_connect", "core/object/object.cpp", "lines:1", r"^Error Object::connect\(", "bridge/src/gdnc_coroutine.cpp: connect_self()"),
    ("object_connect_binding", "core/object/object.cpp", "lines:1", r'ClassDB::bind_method\(D_METHOD\("connect",', "bridge/src/gdnc_coroutine.cpp: connect_self()"),
    ("signal_emit", "core/variant/callable.cpp", "block", r"^Error Signal::emit\(", f"{EMITTER}: emit_own_signal_emit()"),
    ("object_emit_signal", "core/object/object.cpp", "block", r"^Error Object::_emit_signal\(", f"{EMITTER}: emit_own_signal_emit()"),
    # Dictionary reads with int, StringName and String keys in the engine's memory
    # (dictionary_element(), get_keyed(), get_indexed(), get_named(),
    # iter_next(), dictionary_get(), dictionary_has(); check_dictionary_layout()).
    # iter_init and iter_next are also iter_init()'s and iter_next()'s Array cases, and iter_init_other()'s and iter_next_other()'s number, vector, packed array and String cases.
    # Dictionary sizes read from the HashMap's count (dictionary_size(); check_dictionary_layout()).
    *[(f"dictionary_{name}", path, selector, pattern, "bridge/src/gdnc_runtime_dictionary.h: dictionary_size()") for name, path, selector, pattern in (
        ("size", "core/variant/dictionary.cpp", "block", r"^int Dictionary::size\(\) const"),
        ("is_empty", "core/variant/dictionary.cpp", "block", r"^bool Dictionary::is_empty\(\) const"),
        ("hashmap_size", "core/templates/hash_map.h", "lines:1", r"_FORCE_INLINE_ uint32_t size\(\) const \{ return _size; \}"))],
    *[(f"dictionary_{name}", path, "block", pattern, "bridge/src/gdnc_runtime_assign.h: dictionary_element()") for name, path, pattern in (
        ("private", "core/variant/dictionary.cpp", r"^struct DictionaryPrivate \{"),
        ("getptr", "core/variant/dictionary.cpp", r"^const Variant \*Dictionary::getptr\(const Variant &p_key\) const"),
        ("get", "core/variant/dictionary.cpp", r"^Variant Dictionary::get\(const Variant &p_key, const Variant &p_default\) const"),
        ("has", "core/variant/dictionary.cpp", r"^bool Dictionary::has\(const Variant &p_key\) const"),
        ("next", "core/variant/dictionary.cpp", r"^const Variant \*Dictionary::next\("),
        ("hashmap_element", "core/templates/hash_map.h", r"^struct HashMapElement \{"),
        ("hashmap_hash", "core/templates/hash_map.h", r"_FORCE_INLINE_ static uint32_t _hash\(const TKey &p_key\)"),
        ("hashmap_probe_length", "core/templates/hash_map.h", r"static constexpr bool _probe_length_cmp\("),
        ("hashmap_lookup", "core/templates/hash_map.h", r"bool _lookup_idx_unchecked\("),
        ("hash_one_uint64", "core/templates/hashfuncs.h", r"_FORCE_INLINE_ uint32_t hash_one_uint64\("),
        ("size_primes", "core/templates/hashfuncs.h", r"inline constexpr uint32_t hash_table_size_primes\["),
        ("fastmod", "core/templates/hashfuncs.h", r"static _FORCE_INLINE_ uint32_t fastmod\("),
        ("string_name_data", "core/string/string_name.h", r"struct _Data \{"),
        ("string_name_hash", "core/string/string_name.h", r"_FORCE_INLINE_ uint32_t hash\(\) const"),
        ("string_hash", "core/string/ustring.cpp", r"^uint32_t String::hash\(\) const"),
        ("variant_hash", "core/variant/variant.cpp", r"^uint32_t Variant::recursive_hash\("),
        ("variant_hash_compare", "core/variant/variant.cpp", r"^bool Variant::hash_compare\("),
        ("key_comparator", "core/variant/variant.cpp", r"^bool StringLikeVariantComparator::compare\("),
        ("container_type", "core/variant/container_type_validate.h", r"^struct ContainerType \{"),
        ("key_validate", "core/variant/container_type_validate.h", r"_FORCE_INLINE_ const Variant \*_internal_validate\("),
        ("keyed_get", "core/variant/variant_setget.cpp", r"^struct VariantKeyedSetGetDictionary \{"),
        ("indexed_get", "core/variant/variant_setget.cpp", r"^struct VariantIndexedSetGet_Dictionary \{"),
        ("get_named", "core/variant/variant_setget.cpp", r"^Variant Variant::get_named\("),
        ("iter_init", "core/variant/variant_setget.cpp", r"^bool Variant::iter_init\("),
        ("iter_next", "core/variant/variant_setget.cpp", r"^bool Variant::iter_next\("))],
    # Array writes in the engine's memory (set_indexed(); check_array_writes()).
    ("array_private", "core/variant/array.cpp", "block", r"^struct ArrayPrivate \{", "bridge/src/gdnc_runtime_indexing.h: set_indexed()"),
    ("array_set", "core/variant/array.cpp", "block", r"^void Array::set\(int p_idx", "bridge/src/gdnc_runtime_indexing.h: set_indexed()"),
    ("array_indexed_set", "core/variant/variant_setget.cpp", "block", r"^struct VariantIndexedSetGet_Array \{", "bridge/src/gdnc_runtime_indexing.h: set_indexed(), NativeArray::get(), NativeArray::set()"),
    # A typed local Array[bool/int/float] held natively (gdnc::NativeArray): Array's own rules.
    ("array_element_initialize", "core/variant/variant_internal.h", "block", r"static void initialize\(Variant \*r_variant, Variant::Type p_type\)", "bridge/src/gdnc_runtime_indexing.h: NativeArray::resize()"),
    ("variant_default_storage", "core/variant/variant.h", "lines:1", r"uint8_t _mem\[sizeof\(ObjData\)", "bridge/src/gdnc_runtime_indexing.h: NativeArray::resize()"),
    ("array_resize", "core/variant/array.cpp", "block", r"^Error Array::resize\(int p_new_size\)", "bridge/src/gdnc_runtime_indexing.h: NativeArray::resize()"),
    ("array_fill", "core/variant/array.cpp", "block", r"^void Array::fill\(const Variant &p_value\)", "bridge/src/gdnc_runtime_indexing.h: NativeArray::fill()"),
    ("array_append", "core/variant/array.h", "lines:1", r"_FORCE_INLINE_ void append\(const Variant &p_value\)", f"{EMITTER}: infer_local_types()"),
    ("array_push_back", "core/variant/array.cpp", "block", r"^void Array::push_back\(const Variant &p_value\)", "bridge/src/gdnc_runtime_indexing.h: NativeArray::append(); compiler/modules/gdnc/gdnc_emitter_flow.cpp: infer_local_types()"),
    ("array_clear", "core/variant/array.cpp", "block", r"^void Array::clear\(\)", "bridge/src/gdnc_runtime_indexing.h: NativeArray::clear()"),
    ("string_indexed_set", "core/variant/variant_setget.cpp", "block", r"^struct VariantIndexedSetGet_String \{", "bridge/src/gdnc_runtime_containers.cpp: string_set_char(), string_get_char()"),
    ("string_chr", "core/string/ustring.h", "block", r"^\tstatic String chr\(char32_t p_char\)", "bridge/src/gdnc_runtime_containers.cpp: string_get_char()"),
    # A String loop's character (string_character()): substr()'s copy of
    # it as it is, which the engine's UTF-32 constructor matches but for
    # the characters it replaces, and the interface's constructor.
    ("string_substr", "core/string/ustring.cpp", "block", r"^String String::substr\(int p_from, int p_chars\) const", "bridge/src/gdnc_runtime_containers.cpp: string_character()"),
    ("string_append_utf32", "core/string/ustring.cpp", "block", r"^Error String::append_utf32\(const Span<char32_t> &p_cstr\)", "bridge/src/gdnc_runtime_containers.cpp: string_character(), string_get_char()"),
    ("string_append_utf32_unchecked", "core/string/ustring.cpp", "block", r"^void String::append_utf32_unchecked\(", "bridge/src/gdnc_runtime_containers.cpp: string_character()"),
    ("interface_string_new_utf32_len", "core/extension/gdextension_interface.cpp", "block", r"^static void gdextension_string_new_with_utf32_chars_and_len\(", "bridge/src/gdnc_runtime_containers.cpp: string_character()"),
    # An Array, Dictionary or NodePath result written over null data (ResultSlot; find_empty_results()).
    ("engine_array__ref", "core/variant/array.cpp", "block", r"^void Array::_ref\(", "bridge/src/gdnc_runtime_assign.h: ResultSlot"),
    ("engine_array__unref", "core/variant/array.cpp", "block", r"^void Array::_unref\(", "bridge/src/gdnc_runtime_assign.h: ResultSlot"),
    ("engine_dictionary__ref", "core/variant/dictionary.cpp", "block", r"^void Dictionary::_ref\(", "bridge/src/gdnc_runtime_assign.h: ResultSlot"),
    ("engine_nodepath_assign", "core/string/node_path.cpp", "block", r"^void NodePath::operator=\(const NodePath &p_path\)", "bridge/src/gdnc_runtime_assign.h: ResultSlot"),
    # `x in array` scanned natively (array_has(); hash_compare and the comparator are the dictionary_ entries above).
    ("array_find", "core/variant/array.cpp", "block", r"^int Array::find\(const Variant &p_value", "bridge/src/gdnc_runtime_indexing.h: array_has(); bridge/src/gdnc_runtime_containers.cpp: array_find()"),
    ("array_has", "core/variant/array.cpp", "block", r"^bool Array::has\(const Variant &p_value\) const", "bridge/src/gdnc_runtime_containers.cpp: array_find()"),
    ("array_front", "core/variant/array.cpp", "block", r"^Variant Array::front\(\) const", "compiler/modules/gdnc/gdnc_emitter_operators.cpp: emit_variant_builtin_method()"),
    ("array_back", "core/variant/array.cpp", "block", r"^Variant Array::back\(\) const", "compiler/modules/gdnc/gdnc_emitter_operators.cpp: emit_variant_builtin_method()"),
    ("operator_InArrayFind", "core/variant/variant_op.h", "block", r"^class OperatorEvaluatorInArrayFind\b(?!Nil)", f"bridge/src/gdnc_runtime_indexing.h: array_has(); {EMITTER}: emit_value_operator(); bridge/src/gdnc_runtime_indexing.h: packed_has(); bridge/src/gdnc_runtime_operators.cpp: packed_find(), evaluate_at_place()"),
    ("operator_InDictionaryHas", "core/variant/variant_op.h", "block", r"^class OperatorEvaluatorInDictionaryHas\b(?!Nil)", "bridge/src/gdnc_runtime_operators.cpp: evaluate_at_place()"),
    # `in` a packed array, untyped (evaluate_native_in()): the operand types registered, and Vector::find() comparing
    # each element with the operand converted to the element type.
    # `in` of two Strings, untyped (string_has()): String::find() finding no empty String, else any run of the characters.
    ("operator_InStringFind", "core/variant/variant_op.h", "block", r"^class OperatorEvaluatorInStringFind<Left, String>", "bridge/src/gdnc_runtime_operators.cpp: string_has(), evaluate_at_place()"),
    ("are_spans_equal", "core/templates/span.h", "block", r"^bool are_spans_equal\(", "bridge/src/gdnc_runtime_operators.cpp: same_packed()"),
    ("vector_equal", "core/templates/vector.h", "lines:2", r"^\tbool operator==\(const Vector<T> &p_arr\) const", "bridge/src/gdnc_runtime_operators.cpp: same_packed()"),
    # Every `in` evaluator but an object's, all CommonEvaluate (evaluate() gives the validated result).
    ("operator_in_evaluators", "core/variant/variant_op.h", "lines:107", r"^class OperatorEvaluatorInStringFind;", "bridge/src/gdnc_runtime_operators.cpp: evaluate_at_place()"),
    ("engine_string_find", "core/string/ustring.cpp", "block", r"^int String::find\(const String &p_str, int p_from\) const", "bridge/src/gdnc_runtime_operators.cpp: string_has()"),
    ("operator_in_packed", "core/variant/variant_op.cpp", "lines:22", r"register_op<OperatorEvaluatorInArrayFind<int64_t, PackedByteArray>>", "bridge/src/gdnc_runtime_operators.cpp: evaluate_native_in()"),
    ("engine_vector_find", "core/templates/vector.h", "block", r"^\s+Size find\(const T &p_val, Size p_from = 0\) const \{", "bridge/src/gdnc_runtime_operators.cpp: packed_find(); bridge/src/gdnc_runtime_indexing.h: has_number()"),
    ("engine_span_find", "core/templates/span.h", "block", r"^constexpr int64_t Span<T>::find\(const T &p_val", "bridge/src/gdnc_runtime_operators.cpp: packed_find(); bridge/src/gdnc_runtime_indexing.h: has_number()"),
    ("dictionary_hashmap_fields", "core/templates/hash_map.h", "lines:7", r"HashMapElement<TKey, TValue> \*\*_elements = nullptr;", "bridge/src/gdnc_runtime_assign.h: dictionary_element(); bridge/src/gdnc_runtime_dictionary.h: dictionary_size()"),
    # Overwrites of a key a Dictionary holds, in the engine's memory (dictionary_overwrite(), check_dictionary_writes();
    # keyed_get above covers VariantKeyedSetGetDictionary::set(), key_validate the value check, dictionary_private the struct).
    ("dictionary_set", "core/variant/dictionary.cpp", "block", r"^bool Dictionary::set\(", "bridge/src/gdnc_runtime_dictionary.cpp: dictionary_overwrite()"),
    # The text format of scenes and resources, as the compiler finds built-in scripts in it and rewrites them for
    # Run Compiled (find_builtin_scripts(), rewrite_builtin_scripts(); in binary files, found by the source property's name).
    *[(name, path, "lines:" + str(lines), pattern, "compiler/modules/gdnc/gdnc_compiler.cpp: find_builtin_scripts(), rewrite_builtin_scripts()")
      for name, path, lines, pattern in (
        ("text_sub_resource_header", "scene/resources/resource_format_text.cpp", 3, r"String id = res->get_scene_unique_id\(\);"),
        ("text_string_escape", "core/variant/variant_parser.cpp", 1, r'str = "\\"" \+ str\.c_escape_multiline\(\)'),
        ("gdscript_source_property", "modules/gdscript/gdscript.cpp", 1, r"strings\._script_source = StringName\("))],
    ("c_escape_multiline", "core/string/ustring.cpp", "block", r"^String String::c_escape_multiline\(", "compiler/modules/gdnc/gdnc_compiler.cpp: rewrite_builtin_scripts()"),
    # The export's stand-ins for built-in scripts keep a scene's values in a placeholder, which stores one only if its script has a default for it.
    ("placeholder_set", "core/object/script_language.cpp", "block", r"^bool PlaceHolderScriptInstance::set\(", "bridge/src/gdnc_script.cpp: _has_property_default_value(), _placeholder_instance_create()"),
    # How a script instance answers by name and lists its properties, walking the script chain (gdnc_instance.cpp's
    # callbacks and CompiledClass::levels/names in class_info.cpp; conformance gdnc/script_hooks_per_level.gd).
    *[(f"script_instance_{name}", "modules/gdscript/gdscript.cpp", "block", rf"^\S.* GDScriptInstance::{name}\(",
       "bridge/src/gdnc_instance.cpp: instance_" + name + "(); bridge/src/class_info.cpp: describe_level(), link_classes()")
      for name in ("set", "get", "get_property_list", "property_can_revert", "property_get_revert", "validate_property")],
    # The Dictionary form a script's _validate_property() gets and gives back (validate_listed() in gdnc_instance.cpp).
    *[(f"property_info_{name}", "core/object/property_info.cpp", "block", pattern, "bridge/src/gdnc_instance.cpp: validate_listed()") for name, pattern in (
        ("to_dictionary", r"^PropertyInfo::operator Dictionary\(\) const"), ("from_dict", r"^PropertyInfo PropertyInfo::from_dict\("))],
    # Engine code that compiled code and the runtime reproduce, named where they do ("as GDScript::_new()",
    # "OPCODE_AWAIT"): every such name in GDNC's sources is watched here (cited(), below) or listed in NOT_COPIES.
    ("analyzer_update_array_literal_element_type", "modules/gdscript/gdscript_analyzer.cpp", "block", r"^\S.* GDScriptAnalyzer::update_array_literal_element_type\(", "compiler/modules/gdnc/gdnc_emitter_calls.cpp"),
    ("engine_callable_get_method", "core/variant/callable.cpp", "block", r"^\S[^;]*\bCallable::get_method\(", "bridge/src/gdnc_callable.cpp; bridge/src/gdnc_runtime_calls.h"),
    ("engine_hashmap__lookup_idx", "core/templates/hash_map.h", "lines:3", r"\tbool _lookup_idx\(const TKey &p_key, uint32_t &r_idx\) const \{", "bridge/src/gdnc_runtime_dictionary.h"),
    ("engine_containertypevalidate_validate_object", "core/variant/container_type_validate.h", "block", r"_FORCE_INLINE_ bool validate_object\(", "bridge/src/gdnc_script.cpp"),
    ("engine_saferefcount_refval", "core/templates/safe_refcount.h", "block", r"_ALWAYS_INLINE_ uint32_t refval\(\)", "bridge/src/gdnc_runtime_locals.h"),
    ("engine_saferefcount_unrefval", "core/templates/safe_refcount.h", "block", r"_ALWAYS_INLINE_ uint32_t unrefval\(\)", "bridge/src/gdnc_runtime_locals.h"),
    ("engine_objectid_is_ref_counted", "core/object/object_id.h", "lines:1", r"_ALWAYS_INLINE_ bool is_ref_counted\(\) const", "bridge/src/gdnc_runtime_assign.h; bridge/src/gdnc_runtime_values.h"),
    ("engine_object_get_class", "core/object/object.h", "lines:1", r"_FORCE_INLINE_ String get_class\(\) const", "bridge/src/gdnc_runtime_calls.cpp"),
    ("engine_script_inherits_script", "core/object/script_language.h", "lines:1", r"virtual bool inherits_script\(const Ref<Script> &p_script\) const = 0;", "bridge/src/gdnc_script.h"),
    ("engine_script_instance_create", "core/object/script_language.h", "lines:1", r"virtual ScriptInstance \*instance_create\(Object \*p_this\) = 0;", "bridge/src/gdnc_instance.cpp"),
    ("engine_scriptextension__inherits_script", "core/object/script_language_extension.h", "lines:1", r"EXBIND1RC\(bool, inherits_script, const Ref<Script> &\)", "bridge/src/gdnc_script.cpp"),
    ("engine_scriptinstanceextension_refcount_decremented", "core/object/script_language_extension.h", "block", r"virtual bool refcount_decremented\(\) override \{", "bridge/src/gdnc_script.cpp; bridge/src/gdnc_instance.cpp"),
    ("engine_scriptlanguageextension_debug_get_current_stack_info", "core/object/script_language_extension.h", "block", r"virtual Vector<StackInfo> debug_get_current_stack_info\(\) override \{", "bridge/src/gdnc_language.cpp"),
    ("engine_gdscriptlanguage_enter_function", "modules/gdscript/gdscript.h", "block", r"_FORCE_INLINE_ void enter_function\(", "bridge/src/gdnc_debugger.cpp"),
    ("engine_variant_clear", "core/variant/variant.h", "block", r"_FORCE_INLINE_ void clear\(\) \{", "bridge/src/gdnc_runtime_locals.h: release(); bridge/src/gdnc_runtime_assign.h: clear()"),
    ("vm_construct_typed_dictionary", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CONSTRUCT_TYPED_DICTIONARY\)", "bridge/src/gdnc_runtime_types.cpp: typed_dictionary()"),
    ("engine_variant_get_call_error_text", "core/variant/variant.cpp", "block", r"^String Variant::get_call_error_text\(Object \*p_base", "bridge/src/gdnc_runtime_errors.cpp: engine_call_error_text()"),
    # GDScript::reload() in an exported game, as GDNCScript::_reload() and reload_statics() do it.
    ("engine_gdscript_reload_guard", "modules/gdscript/gdscript.cpp", "lines:20", r"^Error GDScript::reload\(bool p_keep_state\) \{", "bridge/src/gdnc_script.cpp: _reload()"),
    # The profiler's counters, atomic: functions run on any thread.
    ("engine_gdscriptfunction_profile", "modules/gdscript/gdscript_function.h", "lines:11", r"^\tstruct Profile \{$", "bridge/src/gdnc_debugger.h: DebugFunction's counters"),
    # Release templates raise no GDScript warnings (only under DEBUG_ENABLED), and the project's setting turns them all off.
    ("engine_gdscriptparser_warnings_debug_only", "modules/gdscript/gdscript_parser.h", "lines:4", r"^\tvoid push_error\(const String &p_message, const GDScriptTokenizer::Token &p_origin\);$", "compiler/modules/gdnc/gdnc_compiler.cpp: GDNCCompiler::ignore_warnings()"),
    ("engine_gdscriptparser_push_warning", "modules/gdscript/gdscript_parser.cpp", "block", r"^void GDScriptParser::push_warning\(int p_start_line,", "compiler/modules/gdnc/gdnc_compiler.cpp: GDNCCompiler::ignore_warnings()"),
    ("engine_gdscriptparser_update_project_settings", "modules/gdscript/gdscript_parser.cpp", "lines:3", r"^void GDScriptParser::update_project_settings\(\) \{$", "compiler/modules/gdnc/gdnc_compiler.cpp: GDNCCompiler::ignore_warnings()"),
    # The parser fills its annotation table on first use without a lock; GDNC compiles under one of its own.
    ("engine_gdscriptparser_constructor", "modules/gdscript/gdscript_parser.cpp", "lines:4", r"^GDScriptParser::GDScriptParser\(\) \{$", "bridge/src/gdnc_runtime_constants.cpp: intern_native_class()"),
    # A script compiles and initialises holding the cache's one lock: one thread at a time.
    ("engine_gdscriptcache_get_full_script_lock", "modules/gdscript/gdscript_cache.cpp", "lines:2", r"^Ref<GDScript> GDScriptCache::get_full_script\(", "bridge/src/class_info.cpp: ensure_static_init()"),
    # Loading a script: compiled on its first load and on one ignoring the cache, then its dependencies fully loaded in order.
    ("engine_gdscriptcache_get_full_script_cached", "modules/gdscript/gdscript_cache.cpp", "lines:15", r"^Ref<GDScript> GDScriptCache::get_full_script\(", "bridge/src/class_info.cpp: first_load()"),
    ("engine_gdscriptcache_finish_compiling", "modules/gdscript/gdscript_cache.cpp", "block", r"^Error GDScriptCache::finish_compiling\(", "bridge/src/class_info.cpp: load_dependencies(), which reports whether one failed"),
    # A script whose dependency failed: its compile error, after it is taken as loaded.
    ("engine_gdscriptcompiler_compile_depended", "modules/gdscript/gdscript_compiler.cpp", "lines:5", r"^\tError err = GDScriptCache::finish_compiling\(main_script->path\);", "bridge/src/class_info.cpp: fail_dependent()"),
    # A script that fails to load is cached as loaded all the same (the `finish:` label), so later dependents find it.
    ("engine_gdscriptcache_get_shallow_script", "modules/gdscript/gdscript_cache.cpp", "block", r"^Ref<GDScript> GDScriptCache::get_shallow_script\(", "bridge/src/class_info.cpp: make_script()"),
    ("engine_gdscriptcache_get_full_script", "modules/gdscript/gdscript_cache.cpp", "block", r"^Ref<GDScript> GDScriptCache::get_full_script\(", "bridge/src/class_info.cpp: load_dependencies() (first_load() before fails_to_load_here())"),
    ("engine_gdscript_reload_static_init", "modules/gdscript/gdscript.cpp", "lines:12", r"^\tif \(can_run\) \{$", "bridge/src/class_info.cpp: run_static_init(), rerun_static_init(); skip_static_init() (a compile error returns before it)"),
    ("engine_gdscriptcompiler__compile_class", "modules/gdscript/gdscript_compiler.cpp", "lines:1", r"^\tp_script->_static_default_init\(\);", "bridge/src/class_info.cpp: reset_statics()"),
    ("engine_gdscript__static_default_init", "modules/gdscript/gdscript.cpp", "block", r"^void GDScript::_static_default_init\(\)", "bridge/src/class_info.cpp: default_statics(), reset_statics(); compiler/modules/gdnc/gdnc_emitter.cpp: static_default"),
    ("engine_gdscript_get_constants", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScript::get_constants\(", "bridge/src/gdnc_script.cpp: _get_constants()"),
    ("engine_gdscript_get_members", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScript::get_members\(", "bridge/src/gdnc_script.cpp: _get_members()"),
    ("engine_gdscriptcompiler__prepare_compilation", "modules/gdscript/gdscript_compiler.cpp", "lines:1", r'StringName name = vformat\("@group_%d_%s", p_script->members\.size\(\)', "bridge/src/class_info.h: member_name()"),
    ("engine_gdscript_instance_create", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScript::instance_create\(", "bridge/src/gdnc_script.cpp: _instance_create()"),
    ("engine_gdscriptlanguage_debug_break_parse", "modules/gdscript/gdscript_editor.cpp", "block", r"^\S[^;]*\bGDScriptLanguage::debug_break_parse\(", "bridge/src/gdnc_language.cpp: debug_break_parse()"),
    ("engine_gdscript_has_static_method", "modules/gdscript/gdscript.cpp", "block", r"^bool GDScript::has_static_method\(", "bridge/src/gdnc_script.cpp: _has_static_method()"),
    ("engine_variant_can_convert_strict", "core/variant/variant.cpp", "lines:4", r"^bool Variant::can_convert_strict\(", "bridge/src/gdnc_runtime_assign.h; bridge/src/gdnc_runtime_conversions.h"),
    ("engine_classdb_get_property", "core/object/class_db.cpp", "block", r"^\S[^;]*\bClassDB::get_property\(", "compiler/modules/gdnc/gdnc_emitter_members.cpp"),
    ("engine_classdb_has_property", "core/object/class_db.cpp", "block", r"^\S[^;]*\bClassDB::has_property\(", "bridge/src/gdnc_runtime_errors.cpp"),
    ("engine_classdb_instantiate_no_placeholders", "core/object/class_db.cpp", "block", r"^\S[^;]*\bClassDB::instantiate_no_placeholders\(", "bridge/src/gdnc_runtime_calls.cpp"),
    ("engine_editorexportplatform_export_project_files", "editor/export/editor_export_platform.cpp", "lines:56", r"^Error EditorExportPlatform::export_project_files\(", "bridge/src/gdnc_export_files.cpp: left_out_files(), exports_file()"),
    ("engine_editorexportplatform__export_find_resources", "editor/export/editor_export_platform.cpp", "block", r"^\S[^;]*\bEditorExportPlatform::_export_find_resources\(", "bridge/src/gdnc_export_files.cpp: find_resources()"),
    ("engine_editorexportplatform__export_find_customized_resources", "editor/export/editor_export_platform.cpp", "block", r"^\S[^;]*\bEditorExportPlatform::_export_find_customized_resources\(", "bridge/src/gdnc_export_files.cpp: find_customized_resources()"),
    ("engine_editorexportplatform__export_find_dependencies", "editor/export/editor_export_platform.cpp", "block", r"^\S[^;]*\bEditorExportPlatform::_export_find_dependencies\(", "bridge/src/gdnc_export_files.cpp: find_dependencies()"),
    ("engine_editorexportplatform__edit_files_with_filter", "editor/export/editor_export_platform.cpp", "block", r"^\S[^;]*\bEditorExportPlatform::_edit_files_with_filter\(", "bridge/src/gdnc_export_files.cpp: edit_files_with_filter(), filter_names()"),
    ("engine_editorexportplatform__edit_filter_list", "editor/export/editor_export_platform.cpp", "block", r"^\S[^;]*\bEditorExportPlatform::_edit_filter_list\(", "bridge/src/gdnc_export_files.cpp: edit_filter_list()"),
    ("engine_editorfilesystemdirectory_get_file_deps", "editor/file_system/editor_file_system.cpp", "block", r"^\S[^;]*\bEditorFileSystemDirectory::get_file_deps\(", "bridge/src/gdnc_export_files.cpp: file_deps()"),
    ("engine_editorfilesystem__get_dependencies", "editor/file_system/editor_file_system.cpp", "block", r"^\S[^;]*\bEditorFileSystem::_get_dependencies\(", "bridge/src/gdnc_export_files.cpp: file_deps()"),
    ("engine_editorfilesystem__should_skip_directory", "editor/file_system/editor_file_system.cpp", "block", r"^\S[^;]*\bEditorFileSystem::_should_skip_directory\(", "bridge/src/gdnc_export_files.cpp: should_skip_directory(), filter_names()"),
    ("engine_editorfilesystem__find_file", "editor/file_system/editor_file_system.cpp", "block", r"^\S[^;]*\bEditorFileSystem::_find_file\(", "bridge/src/gdnc_export_files.cpp: find_dependencies()"),
    ("engine_projectsettings_project_data_dir_name", "core/config/project_settings.cpp", "lines:2", r'bool use_hidden_directory = GLOBAL_GET\("application/config/use_hidden_project_data_directory"\);', "bridge/src/gdnc_export_files.cpp: should_skip_directory()"),
    # Follows a resource that leads back to itself without end: GDNC customizes only what holds built-in scripts.
    ("engine_editorexportplatform__export_customize_object", "editor/export/editor_export_platform.cpp", "block", r"^\S[^;]*\bEditorExportPlatform::_export_customize_object\(", "bridge/src/gdnc_export_plugin.cpp: replaces_builtin_scripts()"),
    # The names an exported game's scripts have.
    ("engine_gdscriptexportplugin__export_file", "modules/gdscript/register_types.cpp", "block", r"^\tvirtual void _export_file\(", "bridge/src/gdnc_export_plugin.cpp: _export_file()"),
    ("engine_editorexportplatform__get_filtered_cache", "editor/export/editor_export_platform.cpp", "block", r"^\S[^;]*\bEditorExportPlatform::_get_filtered_cache\(", "bridge/src/gdnc_export_plugin.h"),
    # Which file an export takes the engine from.
    *[(f"export_template_{name}", file, selector, pattern, "bridge/src/gdnc_export_template.cpp: export_template()") for name, file, selector, pattern in (
        ("linux", "platform/linuxbsd/export/export_plugin.cpp", "block", r"^String EditorExportPlatformLinuxBSD::get_template_file_name\("),
        ("windows", "platform/windows/export/export_plugin.cpp", "block", r"^String EditorExportPlatformWindows::get_template_file_name\("),
        ("web", "platform/web/export/export_plugin.h", "block", r"^\tString _get_template_name\("),
        ("macos", "platform/macos/export/export_plugin.cpp", "lines:10", r'^\t\tsrc_pkg_name = p_preset->get\("custom_template/debug"\);'),
        ("apple_embedded", "editor/export/editor_export_platform_apple_embedded.cpp", "lines:10", r'^\t\tsrc_pkg_name = p_preset->get\("custom_template/debug"\);'),
        ("android", "platform/android/export/export_plugin.cpp", "lines:12", r'^\t\tsrc_apk = p_preset->get\("custom_template/debug"\);'),
        ("android_build", "editor/export/export_template_manager.cpp", "block", r"^String ExportTemplateManager::get_android_build_directory\("),
        ("android_libs", "platform/android/java/app/build.gradle", "lines:2", r"debugImplementation fileTree\(dir: 'libs/debug'"))],
    ("engine_editorexportplugin_add_file", "editor/export/editor_export_plugin.cpp", "block", r"^\S[^;]*\bEditorExportPlugin::add_file\(", "bridge/src/gdnc_export_plugin.cpp"),
    ("engine_enginedebugger_script_debug", "core/core_bind.cpp", "block", r"^\S[^;]*\bEngineDebugger::script_debug\(", "bridge/src/gdnc_debugger.h"),
    ("engine_gdscript__create_instance", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScript::_create_instance\(", "bridge/src/class_info.h; bridge/src/gdnc_instance.cpp"),
    ("engine_gdscript__get", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScript::_get\(", "bridge/src/gdnc_callable.cpp; bridge/src/gdnc_runtime_calls.h; bridge/src/gdnc_script.h; compiler/modules/gdnc/gdnc_emitter_values.cpp"),
    ("engine_gdscript__get_property_list", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScript::_get_property_list\(", "bridge/src/gdnc_script.h"),
    ("engine_gdscript__new", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScript::_new\(", "bridge/src/gdnc_instance.cpp; bridge/src/gdnc_instance.h; bridge/src/gdnc_runtime_calls.cpp; bridge/src/gdnc_script.cpp; bridge/src/gdnc_utility.cpp"),
    ("engine_gdscript__set", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScript::_set\(", "compiler/modules/gdnc/gdnc_emitter.cpp; compiler/modules/gdnc/gdnc_emitter_values.cpp"),
    ("engine_gdscript__static_init", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScript::_static_init\(", "bridge/src/class_info.h; compiler/modules/gdnc/gdnc_compiler.cpp"),
    ("engine_gdscript__super_constructor", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScript::_super_constructor\(", "compiler/modules/gdnc/gdnc_emitter.cpp"),
    ("engine_gdscript__super_implicit_constructor", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScript::_super_implicit_constructor\(", "compiler/modules/gdnc/gdnc_emitter.cpp"),
    ("engine_gdscript_callp", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScript::callp\(", "bridge/src/gdnc_runtime_calls.cpp; bridge/src/gdnc_runtime_types.cpp; bridge/src/gdnc_runtime_calls.h; bridge/src/gdnc_script.h; compiler/modules/gdnc/gdnc_emitter_calls.cpp"),
    ("engine_gdscript_debug_get_script_name", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScript::debug_get_script_name\(", "bridge/src/gdnc_runtime_values.h"),
    ("engine_gdscript_get_property_default_value", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScript::get_property_default_value\(", "bridge/src/gdnc_script.cpp"),
    ("engine_gdscript_get_rpc_config", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScript::get_rpc_config\(", "bridge/src/class_info.h; compiler/modules/gdnc/gdnc_ir.h"),
    ("engine_gdscript_reload", "modules/gdscript/gdscript.cpp", "lines:1", r'_err_print_error\("GDScript::reload", path\.is_empty\(\) \? "built-in" : \(const char \*\)path\.utf8\(\)\.get_data\(\), parser\.get_errors\(\)\.front\(\)', "compiler/modules/gdnc/gdnc_compiler.cpp: first_reload_error(), compile_failure()"),
    # The types a Variant holds without heap storage (a private table).
    ("variant_needs_deinit", "core/variant/variant.h", "block", r"static constexpr bool needs_deinit\[Variant::VARIANT_MAX\] = \{", f"{EMITTER}: is_trivial_type(); bridge/src/gdnc_runtime_assign.h: is_trivial()"),
    # Which utility calls the interpreter validates at compile time.
    ("codegen_write_call_utility", "modules/gdscript/gdscript_byte_codegen.cpp", "lines:16", r"^void GDScriptByteCodeGenerator::write_call_utility\(", "compiler/modules/gdnc/gdnc_emitter_calls.cpp: emit_utility_argument_check()"),
    # The members a builtin type's getter and setter read and write as plain fields.
    ("setget_struct_members", "core/variant/variant_setget.h", "lines:67", r"^SETGET_NUMBER_STRUCT\(Vector2, double, x\)$", "compiler/modules/gdnc/gdnc_emitter_operators.cpp: plain_field()"),
    # The argument checks and messages of the utility functions taking Variants.
    *[(f"utility_check_{name}", "core/variant/variant_utility.cpp", "block", rf"^Variant VariantUtilityFunctions::{name}\(", "bridge/src/gdnc_runtime_calls.cpp: variant_utility_checks(); compiler/modules/gdnc/gdnc_emitter_calls.cpp: numbers_pass_check()"
       + ("; lerp() of two ints or two floats, a float: compiler/modules/gdnc/gdnc_emitter_calls.cpp: emit_number_utility(); compiler/modules/gdnc/gdnc_emitter_flow.cpp: infer_local_types()" if name == "lerp" else ""))
      for name in ("floor", "ceil", "round", "snapped", "lerp", "wrap", "weakref")],
    # Which library of a .gdextension a game loads, and which an export ships.
    ("gdextension_find_extension_library", "core/extension/gdextension_library_loader.cpp", "block", r"^String GDExtensionLibraryLoader::find_extension_library\(", "bridge/src/gdnc_toolchain.cpp: library_path()"),
    # A web game linked into its engine: the template is read after _export_begin(), setting an option asks for the
    # overrides again, and an extension that excludes web_noextensions is skipped by the export and by the game.
    ("web_export_project", "platform/web/export/export_plugin.cpp", "lines:90", r"^Error EditorExportPlatformWeb::export_project\(", "bridge/src/gdnc_export_plugin.cpp: set_linked_template(), _get_export_options_overrides()"),
    ("export_preset_set", "editor/export/editor_export_preset.cpp", "block", r"^bool EditorExportPreset::_set\(", "bridge/src/gdnc_export_plugin.cpp: set_linked_template()"),
    ("export_preset_update_value_overrides", "editor/export/editor_export_preset.cpp", "block", r"^void EditorExportPreset::update_value_overrides\(", "bridge/src/gdnc_export_plugin.cpp: set_linked_template()"),
    ("gdextension_export_exclude_tags", "editor/export/gdextension_export_plugin.h", "lines:7", r"^\tif \(exclude_tags\.size\(\)\) \{", "tools/package_addon.py: the addon's exclude_tags"),
    ("gdextension_load_exclude_tags", "core/extension/gdextension_library_loader.cpp", "lines:7", r"^\tif \(exclude_tags\.size\(\)\) \{", "tools/package_addon.py: the addon's exclude_tags"),
    ("web_noextensions_feature", "platform/web/os_web.cpp", "lines:14", r'^\tif \(p_feature == "web_extensions"\) \{', "tools/package_addon.py: the addon's exclude_tags"),
    ("gdextension_manager_load_extension_from_function", "core/extension/gdextension_manager.cpp", "block", r"^\S[^;]*\bGDExtensionManager::load_extension_from_function\(", "bridge/web_engine/gdnc_linked/register_types.cpp"),
    # How the standard template's godot.js is put together.
    ("web_template_scripts", "platform/web/SCsub", "lines:20", r"^js_engine = env\.CreateEngineFile\(", "compiler/tools/gdnc_cli.gd: _link_web_template(); tools/zig_build.py: link_web_template()"),
    # Whether Play starts the main scene at once (Run Compiled refuses where it would not).
    ("editor_ensure_main_scene", "editor/editor_node.cpp", "block", r"^bool EditorNode::ensure_main_scene\(", "bridge/src/gdnc_editor_plugin.cpp: main_scene_problem()"),
    # What Play saves before it runs the game (Run Compiled saves it before its build).
    ("editor_try_autosave", "editor/editor_node.cpp", "block", r"^void EditorNode::try_autosave\(", "bridge/src/gdnc_editor_plugin.cpp: run_compiled()"),
    ("gdextension_export_all_archs", "editor/export/gdextension_export_plugin.h", "lines:10", r"^\tHashSet<String> all_archs;$", "bridge/src/gdnc_toolchain.cpp: export_features()"),
    # A script that fails to load: GDScript::reload()'s analysis errors, and its loader's error.
    ("engine_gdscript_reload_analysis_errors", "modules/gdscript/gdscript.cpp", "lines:5", r"^\t\tconst List<GDScriptParser::ParserError>::Element \*e = parser\.get_errors\(\)\.front\(\);", "bridge/src/class_info.cpp: fails_to_load_here()"),
    ("engine_resourceformatloadergdscript_load", "modules/gdscript/gdscript_resource_format.cpp", "lines:8", r"^Ref<Resource> ResourceFormatLoaderGDScript::load\(", "bridge/src/class_info.cpp: fails_to_load_here()"),
    # The compile error GDScript::reload() prints, which gdnc reports as its own (first_reload_error()).
    ("engine_gdscript_reload_compile_error", "modules/gdscript/gdscript.cpp", "lines:1", r'_err_print_error\("GDScript::reload", .*"Compile Error: "', "compiler/modules/gdnc/gdnc_compiler.cpp: first_reload_error()"),
    ("engine_gdscriptbytecodegenerator_clear_address", "modules/gdscript/gdscript_byte_codegen.cpp", "block", r"^\S[^;]*\bGDScriptByteCodeGenerator::clear_address\(", "compiler/modules/gdnc/gdnc_emitter_flow.cpp"),
    ("engine_gdscriptbytecodegenerator_write_assign", "modules/gdscript/gdscript_byte_codegen.cpp", "block", r"^\S[^;]*\bGDScriptByteCodeGenerator::write_assign\(", "compiler/modules/gdnc/gdnc_emitter.cpp"),
    ("engine_gdscriptcompiler__parse_function", "modules/gdscript/gdscript_compiler.cpp", "lines:3", r"if \(p_func->is_vararg\(\)\) \{", "compiler/modules/gdnc/gdnc_compiler.cpp"),
    ("engine_gdscriptdatatype_is_type", "modules/gdscript/gdscript_function.cpp", "block", r"^\S[^;]*\bGDScriptDataType::is_type\(", "bridge/src/gdnc_runtime_types.cpp; bridge/src/gdnc_runtime_types.h"),
    ("engine_gdscriptdatatype_is_type_exact", "modules/gdscript/gdscript_function.cpp", "block", r"^\S[^;]*\bGDScriptDataType::is_type_exact\(", "bridge/src/gdnc_runtime_types.cpp"),
    # Also the value an aborted function returns: the return type's empty
    # value only in a debug build (construct_empty_value_for_data_type()
    # inside DEBUG_ENABLED), null in a release build.
    ("engine_gdscriptfunction_call_exit", "modules/gdscript/gdscript_vm.cpp", "lines:70", r"^\t\tOPCODES_END$", "bridge/src/class_info.h; bridge/src/gdnc_debugger.cpp; bridge/src/gdnc_debugger.h; bridge/src/gdnc_runtime_errors.cpp; bridge/src/gdnc_runtime_locals.h; bridge/src/gdnc_runtime_instance.h: SelfReference; compiler/modules/gdnc/gdnc_emitter.cpp: fail_runtime(), set_empty_result()"),
    ("engine_gdscriptfunction_call_setup", "modules/gdscript/gdscript_vm.cpp", "lines:252", r"^Variant GDScriptFunction::call\(", "bridge/src/class_info.h; bridge/src/gdnc_debugger.cpp; bridge/src/gdnc_debugger.h; bridge/src/gdnc_runtime_errors.cpp; bridge/src/gdnc_runtime_assign.h; bridge/src/gdnc_runtime_instance.h; bridge/src/gdnc_runtime_types.h; compiler/modules/gdnc/gdnc_emitter.cpp"),
    # A script recompiled cancels the waiting coroutines of its class and inner classes, newest first, with a warning each.
    ("engine_gdscript_cancel_pending_functions", "modules/gdscript/gdscript.cpp", "block", r"^void GDScript::cancel_pending_functions\(", "bridge/src/gdnc_coroutine.cpp: cancel_suspended(); bridge/src/class_info.cpp: cancel_coroutines()"),
    ("engine_gdscriptcompiler__prepare_compilation_cancel", "modules/gdscript/gdscript_compiler.cpp", "lines:3", r"^\tp_script->clearing = true;$", "bridge/src/gdnc_script.cpp: GDNCScript::_reload()"),
    ("engine_gdscriptfunctionstate_clear", "modules/gdscript/gdscript_function.cpp", "block", r"^\S[^;]*\bGDScriptFunctionState::clear\(", "bridge/src/gdnc_coroutine.h; bridge/src/gdnc_runtime_calls.h"),
    # A hand call's checks: too few arguments, the last not a function state.
    ("engine_gdscriptfunctionstate__signal_callback", "modules/gdscript/gdscript_function.cpp", "block", r"^\S[^;]*\bGDScriptFunctionState::_signal_callback\(", "bridge/src/gdnc_coroutine.cpp: GDNCFunctionState::_signal_callback()"),
    ("engine_gdscriptfunctionstate_resume", "modules/gdscript/gdscript_function.cpp", "block", r"^\S[^;]*\bGDScriptFunctionState::resume\(", "bridge/src/gdnc_coroutine.cpp"),
    ("engine_gdscriptinstance__call_implicit_ready_recursively", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScriptInstance::_call_implicit_ready_recursively\(", "compiler/modules/gdnc/gdnc_emitter.cpp"),
    # Calling `_ready` by name runs the @onready initialisers first.
    ("engine_gdscriptinstance_callp", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScriptInstance::callp\(", "bridge/src/gdnc_instance.cpp: run_implicit_ready(); compiler/modules/gdnc/gdnc_emitter_calls.cpp: emit_call_self(), emit_devirtualized_call()"),
    ("engine_resource_to_string", "core/io/resource.cpp", "block", r"^String Resource::_to_string\(", "bridge/src/gdnc_script.cpp: GDNCScript::_to_string()"),
    # What the engine makes of a callback GDNC's script objects leave out, and of their script without references (no_script).
    ("engine_script_instance_extension", "core/object/script_language_extension.h", "block", r"^class ScriptInstanceExtension : ", "bridge/src/gdnc_script.cpp: held_script_info"),
    ("engine_object_has_signal", "core/object/object.cpp", "block", r"^bool Object::has_signal\(", "bridge/src/gdnc_script.cpp: no_script"),
    ("engine_refcounted_init_ref", "core/object/ref_counted.cpp", "block", r"^bool RefCounted::init_ref\(", "bridge/src/gdnc_script.cpp: no_script"),
    ("engine_gdscriptinstance_set", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScriptInstance::set\(", "compiler/modules/gdnc/gdnc_self_members.cpp"),
    ("engine_gdscriptinstance_get_method_list", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScriptInstance::get_method_list\(", "compiler/modules/gdnc/gdnc_emitter.cpp"),
    ("engine_gdscriptinstance_notification", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScriptInstance::notification\(", "bridge/src/class_info.h"),
    ("engine_gdscriptinstance_to_string", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScriptInstance::to_string\(", "bridge/src/gdnc_instance.cpp"),
    ("engine_gdscriptlanguage_debug_break", "modules/gdscript/gdscript_editor.cpp", "block", r"^\S[^;]*\bGDScriptLanguage::debug_break\(", "bridge/src/gdnc_language.cpp"),
    ("engine_gdscriptlanguage_finish", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScriptLanguage::finish\(", "bridge/src/gdnc_instance.cpp; bridge/src/gdnc_instance.h; bridge/src/gdnc_language.h"),
    # Whether a release build tracks call stacks (gdnc::reports_call_stack), set in GDScriptLanguage's constructor.
    ("engine_gdscriptlanguage_track_call_stack", "modules/gdscript/gdscript.cpp", "lines:7", r"^\ttrack_call_stack = GLOBAL_DEF_RST\(\"debug/settings/gdscript/always_track_call_stacks\"", "bridge/src/register_types.cpp: initialize_gdnc_module()"),
    ("engine_gdscriptnativeclass__new", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScriptNativeClass::_new\(", "bridge/src/gdnc_runtime_calls.cpp: native_new(); bridge/src/gdnc_instance.cpp: call_new()"),
    ("engine_gdscriptnativeclass_instantiate", "modules/gdscript/gdscript.cpp", "block", r"^\S[^;]*\bGDScriptNativeClass::instantiate\(", "bridge/src/gdnc_runtime_calls.cpp"),
    ("engine_methodbind_get_hash", "core/object/method_bind.cpp", "block", r"^\S[^;]*\bMethodBind::get_hash\(", "compiler/modules/gdnc/gdnc_ir.h"),
    ("engine_object_callp", "core/object/object.cpp", "block", r"^\S[^;]*\bObject::callp\(", f"bridge/src/gdnc_script.h; bridge/src/gdnc_runtime_values.h: call_member_named(); {EMITTER}: emit_dynamic_call()"),
    # A call by name on an object with a compiled script reaches it with a nil result first (gdnc::call_named()).
    ("engine_variant_callp", "core/variant/variant_call.cpp", "block", r"^void Variant::callp\(", "bridge/src/gdnc_runtime_values.h: call_named()"),
    ("engine_scriptinstanceextension_callp", "core/object/script_language_extension.h", "block", r"virtual Variant callp\(const StringName &p_method, const Variant \*\*p_args, int p_argcount, Callable::CallError &r_error\) override \{", "bridge/src/gdnc_instance.cpp: call_member_named()"),
    ("engine_object_get", "core/object/object.cpp", "block", r"^\S[^;]*\bObject::get\(", "bridge/src/class_info.cpp; bridge/src/gdnc_runtime_calls.cpp; bridge/src/gdnc_runtime_calls.h; bridge/src/gdnc_runtime_values.h; compiler/modules/gdnc/gdnc_emitter_members.cpp"),
    ("engine_object_get_method_list", "core/object/object.cpp", "block", r"^\S[^;]*\bObject::get_method_list\(", "bridge/src/gdnc_script.cpp"),
    ("engine_object_get_property_list", "core/object/object.cpp", "block", r"^\S[^;]*\bObject::get_property_list\(", "bridge/src/gdnc_script.cpp"),
    ("engine_object_get_script", "core/object/object.cpp", "block", r"^\S[^;]*\bObject::get_script\(", "bridge/src/gdnc_runtime_constants.h"),
    ("engine_object_get_signal_list", "core/object/object.cpp", "block", r"^\S[^;]*\bObject::get_signal_list\(", "bridge/src/gdnc_script.cpp"),
    ("engine_object_is_class", "core/object/object.cpp", "block", r"^\S[^;]*\bObject::is_class\(", "bridge/src/gdnc_runtime_constants.h"),
    ("engine_object_set", "core/object/object.cpp", "block", r"^\S[^;]*\bObject::set\(", "bridge/src/gdnc_instance.cpp; bridge/src/gdnc_runtime_calls.cpp; bridge/src/gdnc_runtime_values.h; bridge/src/class_info.cpp"),
    ("engine_object_set_script", "core/object/object.cpp", "block", r"^\S[^;]*\bObject::set_script\(", "bridge/src/gdnc_instance.cpp; bridge/src/gdnc_script.cpp: no_script, static_set()"),
    ("engine_object_to_string", "core/object/object.cpp", "block", r"^\S[^;]*\bObject::to_string\(", "bridge/src/gdnc_coroutine.h"),
    ("engine_objectdb_get_instance", "core/object/object.h", "block", r"^\s+[^;()\n]*\bget_instance\([^;]*\{\s*$", "bridge/src/gdnc_callable.cpp; bridge/src/gdnc_coroutine.cpp"),
    ("engine_refcounted_reference", "core/object/ref_counted.cpp", "block", r"^\S[^;]*\bRefCounted::reference\(", "bridge/src/gdnc_runtime_locals.h"),
    ("engine_remotedebugger_debug", "core/debugger/remote_debugger.cpp", "lines:3", r'members\.push_back\("self"\);', "bridge/src/gdnc_language.cpp"),
    ("resourceloaderbinary_load", "core/io/resource_format_binary.cpp", "block", r"^Error ResourceLoaderBinary::load\(", "bridge/src/gdnc_runtime_constants.cpp: intern_resource() (the path set before the properties)"),
    ("engine_resourceloader__load", "core/io/resource_loader.cpp", "block", r"^\S[^;]*\bResourceLoader::_load\(", "bridge/src/gdnc_loader.cpp; bridge/src/gdnc_loader.h"),
    ("engine_resourceloader_exists", "core/io/resource_loader.cpp", "block", r"^\S[^;]*\bResourceLoader::exists\(", "bridge/src/class_info.cpp: file_as_loaded() (the file it asks its loaders for is the one _load() does)"),
    ("engine_resourceloader_load", "core/io/resource_loader.cpp", "block", r"^\S[^;]*\bResourceLoader::load\(", "bridge/src/class_info.cpp: loads_file() (a load on a pool thread is a task of its own)"),
    ("engine_resourceloader_ref_override_for_outer_load", "core/io/resource_loader.cpp", "block", r"^\S[^;]*\bResourceLoader::ensure_resource_ref_override_for_outer_load\(", "bridge/src/class_info.cpp: load_circle() (a script holds only the resource whose load is directly around its own)"),
    ("engine_resourceloader__load_complete_inner", "core/io/resource_loader.cpp", "block", r"^\S[^;]*\bResourceLoader::_load_complete_inner\(", "bridge/src/gdnc_runtime_constants.cpp: load_quietly() (which loads under way it finds)"),
    ("engine_scenetree_quit", "scene/main/scene_tree.cpp", "block", r"^\S[^;]*\bSceneTree::quit\(", "bridge/src/gdnc_editor_plugin.cpp"),
    ("engine_variant_call_utility_function", "core/variant/variant_utility.cpp", "block", r"^\S[^;]*\bVariant::call_utility_function\(", "bridge/src/gdnc_runtime_calls.h; bridge/src/gdnc_runtime_conversions.h; compiler/modules/gdnc/gdnc_emitter_values.cpp"),
    ("engine_variant_evaluate", "core/variant/variant_op.cpp", "block", r"^\S[^;]*\bVariant::evaluate\(", "bridge/src/gdnc_runtime_assign.h; bridge/src/gdnc_runtime_builtins.h; bridge/src/gdnc_runtime_constants.h; bridge/src/gdnc_runtime_operators.h"),
    ("engine_variant_get", "core/variant/variant_setget.cpp", "block", r"^\S[^;]*\bVariant::get\(", "bridge/src/gdnc_runtime_dictionary.cpp; bridge/src/gdnc_runtime_errors.cpp"),
    ("engine_variant_get_operator_name", "core/variant/variant_op.cpp", "block", r"^\S[^;]*\bVariant::get_operator_name\(", "bridge/src/gdnc_runtime_errors.cpp"),
    ("engine_variant_get_validated_object", "core/variant/variant.cpp", "block", r"^\S[^;]*\bVariant::get_validated_object\(", "bridge/src/gdnc_runtime_values.h"),
    ("engine_variant_hash", "core/variant/variant.cpp", "block", r"^\S[^;]*\bVariant::hash\(", "bridge/src/gdnc_runtime_dictionary.h"),
    ("engine_variant_is_shared", "core/variant/variant.cpp", "block", r"^\S[^;]*\bVariant::is_shared\(", "bridge/src/gdnc_runtime_types.h"),
    ("engine_variant_set", "core/variant/variant_setget.cpp", "block", r"^\S[^;]*\bVariant::set\(", "bridge/src/gdnc_runtime_dictionary.cpp: set_keyed()"),
    ("engine_variant_set_named", "core/variant/variant_setget.cpp", "block", r"^\S[^;]*\bVariant::set_named\(", "bridge/src/gdnc_runtime_dictionary.h"),
    # An engine method's object result by pointer call (gdnc::object_result()): who holds the reference, and how the Variant is written.
    ("engine_ptrtoarg_ref", "core/variant/method_ptrcall.h", "block", r"^struct PtrToArg<Ref<T>> \{", "bridge/src/gdnc_runtime_assign.h: object_result(); compiler/modules/gdnc/gdnc_emitter_internal.h: emit_method_ptrcall()"),
    # An object argument of another class is null to a method that requires one; a pointer call casts nothing.
    ("engine_variantinternalaccessor_requiredparam", "core/variant/variant_internal.h", "block", r"^struct VariantInternalAccessor<RequiredParam<T>> \{", "compiler/modules/gdnc/gdnc_emitter_internal.h: emit_method_ptrcall(); bridge/src/gdnc_runtime_locals.h: object_argument()"),
    ("engine_variantinternal_object_assign", "core/variant/variant_internal.h", "block", r"static void object_assign\(Variant \*r_variant, Object \*p_object\)", "bridge/src/gdnc_runtime_assign.h: object_result()"),
    ("engine_objdata_ref_pointer", "core/variant/variant.cpp", "block", r"^void Variant::ObjData::ref_pointer\(", "bridge/src/gdnc_runtime_assign.h: object_result()"),
    # A number written over a value with reference counts: the old value is
    # released first, as reference() clears its target first.
    ("engine_variant_reference", "core/variant/variant.cpp", "block", r"^void Variant::reference\(", "bridge/src/gdnc_runtime_assign.h: assign() of an int, bool or a value held in place (trivial_type()); bridge/src/gdnc_runtime_conversions.h: float"),
    ("engine_variant_assign", "core/variant/variant.cpp", "block", r"^void Variant::operator=\(const Variant &p_variant\)", "bridge/src/gdnc_runtime_assign.h: assign() of a Transform2D, AABB, Basis, Transform3D or Projection; bridge/src/gdnc_runtime_assign.cpp: assign_counted()"),
    # A Callable or Signal of an object and a name built where the Variant holds it, its type written after.
    ("engine_variant_from_callable", "core/variant/variant.cpp", "block", r"^Variant::Variant\(const Callable &p_callable\)", "bridge/src/gdnc_runtime_calls.cpp: object_and_name()"),
    ("engine_variant_from_signal", "core/variant/variant.cpp", "block", r"^Variant::Variant\(const Signal &p_callable\)", "bridge/src/gdnc_runtime_calls.cpp: object_and_name()"),
    # `x as T` with x already a T copies it (cast_builtin()): each type's constructor from its own type, registered here.
    # Constructors made in place (ScriptEmitter::emit_construct()): vectors converted between float and int components, Color(c, alpha), and the choice of constructor for untyped components.
    ("engine_vector2_to_vector2i", "core/math/vector2.cpp", "block", r"^Vector2::operator Vector2i\(", "compiler/modules/gdnc/gdnc_emitter_operators.cpp: VECTOR_CONVERSIONS; bridge/src/gdnc_runtime_conversions.h: float_to_int32()"),
    ("engine_vector3_to_vector3i", "core/math/vector3.cpp", "block", r"^Vector3::operator Vector3i\(", "compiler/modules/gdnc/gdnc_emitter_operators.cpp: VECTOR_CONVERSIONS; bridge/src/gdnc_runtime_conversions.h: float_to_int32()"),
    ("engine_vector4_to_vector4i", "core/math/vector4.cpp", "block", r"^Vector4::operator Vector4i\(", "compiler/modules/gdnc/gdnc_emitter_operators.cpp: VECTOR_CONVERSIONS; bridge/src/gdnc_runtime_conversions.h: float_to_int32()"),
    ("engine_vector2i_to_vector2", "core/math/vector2i.cpp", "block", r"^Vector2i::operator Vector2\(", "compiler/modules/gdnc/gdnc_emitter_operators.cpp: VECTOR_CONVERSIONS"),
    ("engine_vector3i_to_vector3", "core/math/vector3i.cpp", "block", r"^Vector3i::operator Vector3\(", "compiler/modules/gdnc/gdnc_emitter_operators.cpp: VECTOR_CONVERSIONS"),
    ("engine_vector4i_to_vector4", "core/math/vector4i.cpp", "block", r"^Vector4i::operator Vector4\(", "compiler/modules/gdnc/gdnc_emitter_operators.cpp: VECTOR_CONVERSIONS"),
    ("engine_color_with_alpha", "core/math/color.h", "block", r"^\s+constexpr Color\(const Color &p_c, float p_a\)", "compiler/modules/gdnc/gdnc_emitter_operators.cpp: emit_construct()"),
    ("engine_variant_construct", "core/variant/variant_construct.cpp", "block", r"^void Variant::construct\(", "compiler/modules/gdnc/gdnc_emitter_operators.cpp: emit_construct(), untyped components"),
    # Untyped values (ScriptEmitter::emit_untyped_field(), property_argument()): a field read in place as Variant::get_named() reads a value type's member first; an int passed to a float setter as VariantCaster converts it.
    ("engine_variant_get_named", "core/variant/variant_setget.cpp", "block", r"^Variant Variant::get_named\(", "compiler/modules/gdnc/gdnc_emitter_members.cpp: emit_untyped_field()"),
    ("engine_variant_caster", "core/variant/variant_caster.h", "block", r"^struct VariantCaster \{", "compiler/modules/gdnc/gdnc_emitter_calls.cpp: property_argument(); bridge/src/gdnc_runtime_calls.cpp: without_freed()"),
    ("engine_variant_construct_registered", "core/variant/variant_construct.cpp", "block", r"^void Variant::_register_variant_constructors\(", "bridge/src/gdnc_runtime_types.cpp: cast_builtin(); bridge/src/gdnc_runtime_assign.cpp: construct_call()"),
    # An indexed engine property's accessor, called with its index first (gdnc::get/set_indexed_property()).
    ("engine_object_get_native", "core/object/object.cpp", "block", r"^bool Object::get_native\(", "bridge/src/gdnc_runtime_values.h: get_indexed_property(); compiler/modules/gdnc/gdnc_emitter_members.cpp: open_native_property(), emit_member_direct(); bridge/src/gdnc_script.cpp: is_engine_member()"),
    ("engine_object_set_native", "core/object/object.cpp", "block", r"^bool Object::set_native\(", "bridge/src/gdnc_runtime_values.h: set_indexed_property(); compiler/modules/gdnc/gdnc_emitter_members.cpp: open_native_property(), emit_member_direct(); bridge/src/gdnc_script.cpp: is_engine_member()"),
    # The interpreter's own message builders (static in gdscript_vm.cpp), which runtime messages copy.
    ("vm_get_var_type", "modules/gdscript/gdscript_vm.cpp", "block", r"^static String _get_var_type\(", "bridge/src/gdnc_runtime_errors.cpp: debug_type_name()"),
    ("vm_get_element_type", "modules/gdscript/gdscript_vm.cpp", "block", r"^static String _get_element_type\(", "bridge/src/gdnc_runtime_errors.cpp: element_type_name(); compiler/modules/gdnc/gdnc_emitter_operators.cpp: container_type_text()"),
    ("vm_get_call_error", "modules/gdscript/gdscript_vm.cpp", "block", r"^String GDScriptFunction::_get_call_error\(", "bridge/src/gdnc_runtime_errors.cpp: call_error_text()"),
    ("vm_get_callable_call_error", "modules/gdscript/gdscript_vm.cpp", "block", r"^String GDScriptFunction::_get_callable_call_error\(", "bridge/src/gdnc_runtime_errors.cpp: call_failure()"),
    ("engine_gdscriptlambdacallable_call", "modules/gdscript/gdscript_lambda_callable.cpp", "block", r"^void GDScriptLambdaCallable::call\(", "bridge/src/gdnc_callable.cpp: CompiledCallable::call()"),
    ("engine_gdscriptlambdaselfcallable_call", "modules/gdscript/gdscript_lambda_callable.cpp", "block", r"^void GDScriptLambdaSelfCallable::call\(", "bridge/src/gdnc_callable.cpp: CompiledCallable::call()"),
    # A lambda without `self` is valid without a lookup, as the interpreter's; a lambda with `self` keeps its owner's pointer, read only by call(), which Callable::callp() makes just after is_valid().
    ("engine_gdscriptlambdacallable_is_valid", "modules/gdscript/gdscript_lambda_callable.cpp", "block", r"^bool GDScriptLambdaCallable::is_valid\(", "bridge/src/gdnc_callable.cpp: CompiledCallable::is_valid()"),
    ("engine_callable_callp", "core/variant/callable.cpp", "block", r"^void Callable::callp\(", "bridge/src/gdnc_callable.cpp: CompiledCallable::owner, CompiledCallable::call()"),
    ("vm_assert", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_ASSERT\)", "compiler/modules/gdnc/gdnc_emitter_flow.cpp"),
    ("vm_assign_typed_builtin", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_ASSIGN_TYPED_BUILTIN\)", "bridge/src/gdnc_runtime_locals.h: converted_or(); bridge/src/gdnc_runtime_assign.h: assign(Conversion); compiler/modules/gdnc/gdnc_emitter.cpp: store_converted(), conversion_error()"),
    ("vm_assign_typed_script", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_ASSIGN_TYPED_SCRIPT\)", "bridge/src/gdnc_runtime_types.cpp"),
    ("vm_await", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_AWAIT\)", "bridge/src/gdnc_coroutine.cpp; bridge/src/gdnc_runtime_locals.h"),
    # Which locals the debugger lists at a line.
    ("gdscript_stack_member_state", "modules/gdscript/gdscript_function.cpp", "block", r"^void GDScriptFunction::debug_get_stack_member_state\(", "compiler/modules/gdnc/gdnc_emitter.cpp: debug_locals()"),
    ("gdscript_add_stack_identifier", "modules/gdscript/gdscript_byte_codegen.h", "block", r"^\tvoid add_stack_identifier\(", "compiler/modules/gdnc/gdnc_recorder.cpp: enter_scope()"),
    ("gdscript_push_stack_identifiers", "modules/gdscript/gdscript_byte_codegen.h", "block", r"^\tvoid push_stack_identifiers\(", "compiler/modules/gdnc/gdnc_recorder.cpp: start_block()"),
    ("gdscript_pop_stack_identifiers", "modules/gdscript/gdscript_byte_codegen.h", "block", r"^\tvoid pop_stack_identifiers\(", "compiler/modules/gdnc/gdnc_recorder.cpp: end_block()"),
    # Which temporaries are cleared at the end of a statement.
    ("gdscript_add_temporary", "modules/gdscript/gdscript_byte_codegen.cpp", "block", r"^uint32_t GDScriptByteCodeGenerator::add_temporary\(", "compiler/modules/gdnc/gdnc_recorder.cpp: in_cleared_slot()"),
    ("gdscript_pop_temporary", "modules/gdscript/gdscript_byte_codegen.cpp", "block", r"^void GDScriptByteCodeGenerator::pop_temporary\(", "compiler/modules/gdnc/gdnc_recorder.cpp: pop_temporary()"),
    ("gdscript_clear_temporaries", "modules/gdscript/gdscript_byte_codegen.cpp", "block", r"^void GDScriptByteCodeGenerator::clear_temporaries\(", "compiler/modules/gdnc/gdnc_recorder.cpp: clear_temporaries()"),
    ("vm_breakpoint", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_BREAKPOINT\)", "bridge/src/gdnc_debugger.cpp: breakpoint_statement(); bridge/src/gdnc_debugger.h: GDNC_BREAKPOINT"),
    ("vm_call", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CALL\)", "bridge/src/gdnc_runtime_calls.cpp: is_void_method(); bridge/src/gdnc_runtime_calls.h; bridge/src/gdnc_runtime_values.h; compiler/modules/gdnc/gdnc_emitter_calls.cpp; compiler/modules/gdnc/gdnc_emitter_operators.cpp"),
    ("vm_call_builtin_static", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CALL_BUILTIN_STATIC\)", "compiler/modules/gdnc/gdnc_emitter_calls.cpp"),
    ("vm_call_gdscript_utility", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CALL_GDSCRIPT_UTILITY\)", "bridge/src/gdnc_utility.cpp"),
    # `self` referenced while each run of a function lasts (a call, a resume), not while it is suspended.
    ("vm_call_self_reference", "modules/gdscript/gdscript_vm.cpp", "lines:7", r"^\tif \(p_instance\) \{$", "bridge/src/gdnc_runtime_instance.h: SelfReference; compiler/modules/gdnc/gdnc_emitter.cpp: self_reference()"),
    # A resumed coroutine emits `completed` before its stack is destroyed.
    ("vm_resumed_completed", "modules/gdscript/gdscript_vm.cpp", "lines:9", r"^\tif \(p_state && !awaited\) \{$", "bridge/src/gdnc_coroutine.cpp: GDNCFunctionState::resume()"),
    ("vm_await_stack_copy", "modules/gdscript/gdscript_vm.cpp", "lines:4", r"First `FIXED_ADDRESSES_MAX` stack addresses are special", "compiler/modules/gdnc/gdnc_emitter.cpp: self_reference() in coroutine bodies"),
    ("vm_call_method_bind", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CALL_METHOD_BIND\)", "bridge/src/gdnc_runtime_values.h: call_receiver(); bridge/src/gdnc_runtime_calls.cpp; compiler/modules/gdnc/gdnc_emitter_calls.cpp; compiler/modules/gdnc/gdnc_emitter_members.cpp"),
    ("vm_call_method_bind_validated_return", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CALL_METHOD_BIND_VALIDATED_RETURN\)", "bridge/src/gdnc_runtime_values.h: call_receiver(); bridge/src/gdnc_runtime_calls.cpp"),
    ("vm_call_native_static", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CALL_NATIVE_STATIC\)", "bridge/src/gdnc_runtime_calls.cpp"),
    ("vm_call_return", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CALL_RETURN\)", "compiler/modules/gdnc/gdnc_emitter_calls.cpp; compiler/modules/gdnc/gdnc_emitter_values.cpp"),
    ("vm_call_self_base", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CALL_SELF_BASE\)", "bridge/src/gdnc_runtime_calls.cpp; bridge/src/gdnc_runtime_calls.h; compiler/modules/gdnc/gdnc_emitter_calls.cpp"),
    ("vm_call_utility", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CALL_UTILITY\)", "bridge/src/gdnc_runtime_calls.cpp; bridge/src/gdnc_runtime_calls.h"),
    ("vm_cast_to_builtin", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CAST_TO_BUILTIN\)", "bridge/src/gdnc_runtime_types.h; compiler/modules/gdnc/gdnc_emitter_flow.cpp"),
    ("vm_cast_to_native", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CAST_TO_NATIVE\)", "bridge/src/gdnc_runtime_types.h"),
    ("vm_cast_to_script", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CAST_TO_SCRIPT\)", "bridge/src/gdnc_runtime_types.cpp: cast_script()"),
    # The order objects are freed in, which their scripts see: a function's stack from the first slot up, with a `for`'s list and counter in
    # slots after its variable; an instance's members (a Vector, engine_cowdata__unref); at exit the scripts and instances, last made first.
    ("vm_release_stack", "modules/gdscript/gdscript_vm.cpp", "lines:6", r"^\tstack\[ADDR_STACK_SELF\]\.~Variant\(\);", "compiler/modules/gdnc/gdnc_emitter.cpp: declare_variables(); bridge/src/gdnc_runtime_locals.h: ReleasedFirst"),
    ("codegen_start_for", "modules/gdscript/gdscript_byte_codegen.cpp", "block", r"^void GDScriptByteCodeGenerator::start_for\(", "compiler/modules/gdnc/gdnc_emitter.cpp: loop_slots()"),
    ("engine_script_list_add", "modules/gdscript/gdscript.cpp", "lines:1", r"script_list\.add\(&script_list\);", "bridge/src/gdnc_instance.cpp: detach_instances(); bridge/src/class_info.cpp: release_statics()"),
    ("engine_script_instances_add", "modules/gdscript/gdscript.cpp", "lines:1", r"instances\.add\(&instance->script_instance_list\);", "bridge/src/gdnc_instance.cpp: detach_instances()"),
    ("vm_construct", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CONSTRUCT\)", "bridge/src/gdnc_runtime_assign.h; bridge/src/gdnc_runtime_types.h; compiler/modules/gdnc/gdnc_emitter_operators.cpp"),
    ("vm_construct_array", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CONSTRUCT_ARRAY\)", "bridge/src/gdnc_runtime_assign.h"),
    ("vm_construct_typed_array", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_CONSTRUCT_TYPED_ARRAY\)", "bridge/src/gdnc_runtime_types.h; compiler/modules/gdnc/gdnc_emitter_flow.cpp: emit_construct_container()"),
    ("vm_get_indexed_validated", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_GET_INDEXED_VALIDATED\)", "bridge/src/gdnc_runtime_types.h"),
    ("vm_get_keyed_validated", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_GET_KEYED_VALIDATED\)", "compiler/modules/gdnc/gdnc_emitter_flow.cpp: emit_keyed()"),
    ("vm_get_keyed", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_GET_KEYED\)", "bridge/src/gdnc_runtime_errors.cpp; bridge/src/gdnc_runtime_types.h; compiler/modules/gdnc/gdnc_emitter_flow.cpp: emit_keyed()"),
    ("vm_call_depth", "modules/gdscript/gdscript_vm.cpp", "lines:20", r"^\tstatic thread_local int call_depth = 0;$", "compiler/modules/gdnc/gdnc_emitter.cpp: depth_check()"),
    ("vm_max_call_depth", "modules/gdscript/gdscript_function.h", "lines:1", r"^\tstatic constexpr int MAX_CALL_DEPTH = ", "bridge/src/gdnc_debugger.h: MAX_CALL_DEPTH"),
    ("vm_get_named", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_GET_NAMED\)", "bridge/src/gdnc_runtime_values.h"),
    ("vm_iterate_begin", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_ITERATE_BEGIN\) \{", "compiler/modules/gdnc/gdnc_emitter_flow.cpp: emit_loop_op()"),
    ("vm_iterate", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_ITERATE\) \{", "compiler/modules/gdnc/gdnc_emitter_flow.cpp: emit_loop_op()"),
    *[(f"vm_iterate_{stage}{kind.lower()}", "modules/gdscript/gdscript_vm.cpp", "block", rf"OPCODE\(OPCODE_ITERATE_{stage.upper()}{kind}\) \{{", "compiler/modules/gdnc/gdnc_emitter_flow.cpp: emit_loop_op() (Loop::bounded)")
      for stage in ("begin_", "") for kind in ("FLOAT", "VECTOR2", "VECTOR2I", "VECTOR3", "VECTOR3I", "STRING")],
    # The one ITERATE_BEGIN that leaves the counter's slot when there is nothing to iterate.
    ("vm_iterate_begin_dictionary", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_ITERATE_BEGIN_DICTIONARY\) \{", "compiler/modules/gdnc/gdnc_emitter.cpp: over_dictionary(); compiler/modules/gdnc/gdnc_emitter_flow.cpp: emit_loop_op()"),
    # Untyped constructor arguments (emit_construct()): the constructor
    # Variant::construct() picks, the copy constructor reading through
    # Variant::operator T(), and that operator's T(source) for the
    # sources in THROUGH_COPY.
    ("variant_construct", "core/variant/variant_construct.cpp", "block", r"^void Variant::construct\(Variant::Type p_type", "compiler/modules/gdnc/gdnc_emitter_operators.cpp: emit_construct()"),
    ("variant_constructor_class", "core/variant/variant_construct.h", "block", r"^class VariantConstructor \{", "compiler/modules/gdnc/gdnc_emitter_operators.cpp: emit_construct()"),
    *[(f"variant_operator_{name.lower()}", "core/variant/variant.cpp", "block", rf"^Variant::operator {name}\(\) const \{{", "compiler/modules/gdnc/gdnc_emitter_operators.cpp: emit_construct() THROUGH_COPY")
      for name in ("Vector2", "Vector2i", "Vector3", "Vector3i", "Vector4", "Vector4i", "Basis", "Quaternion", "Transform3D", "Projection")],
    ("vm_iterate_begin_packed", "modules/gdscript/gdscript_vm.cpp", "define", r"^#define OPCODE_ITERATE_BEGIN_PACKED_ARRAY\(", "compiler/modules/gdnc/gdnc_emitter_flow.cpp: emit_loop_op() (Loop::packed_container); bridge/src/gdnc_runtime_containers.cpp: packed_string_get()"),
    ("vm_iterate_packed", "modules/gdscript/gdscript_vm.cpp", "define", r"^#define OPCODE_ITERATE_PACKED_ARRAY\(", "compiler/modules/gdnc/gdnc_emitter_flow.cpp: emit_loop_op() (Loop::packed_container); bridge/src/gdnc_runtime_containers.cpp: packed_string_get()"),
    ("vm_jump_to_def_argument", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_JUMP_TO_DEF_ARGUMENT\)", "compiler/modules/gdnc/gdnc_emitter.cpp"),
    ("vm_line", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_LINE\)", "bridge/src/gdnc_debugger.cpp; bridge/src/gdnc_debugger.h"),
    # How often a poll reads the editor's messages (DEBUG_LINE_INTERVAL's
    # sum), and that the frame count changes just after the idle poll
    # (DebugFrame::enter() asks the breakpoints again on a new frame).
    ("engine_enginedebugger_line_poll", "core/debugger/engine_debugger.h", "block", r"^\tvoid line_poll\(\) \{", "bridge/src/gdnc_debugger.cpp: DEBUG_LINE_INTERVAL"),
    ("main_iteration_debugger", "main/main.cpp", "lines:5", r"EngineDebugger::get_singleton\(\)->iteration\(frame_time", "bridge/src/gdnc_debugger.cpp: DebugFrame::enter()"),
    ("vm_operator", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_OPERATOR\)", "bridge/src/gdnc_runtime_operators.h: evaluate_numbers(), evaluate_at(), compare_string_literal(); bridge/src/gdnc_runtime_operators.cpp: evaluate_at_place()"),
    ("vm_return_typed_native", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_RETURN_TYPED_NATIVE\)", "bridge/src/gdnc_runtime_types.cpp"),
    ("vm_return_typed_script", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_RETURN_TYPED_SCRIPT\)", "bridge/src/gdnc_runtime_types.cpp"),
    ("vm_set_indexed_validated", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_SET_INDEXED_VALIDATED\)", "bridge/src/gdnc_runtime_types.h"),
    ("vm_set_keyed", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_SET_KEYED\)", "bridge/src/gdnc_runtime_errors.cpp; bridge/src/gdnc_runtime_types.h"),
    ("vm_set_named", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_SET_NAMED\)", "bridge/src/gdnc_runtime_values.h"),
    ("vm_store_global", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_STORE_GLOBAL\)", "bridge/src/gdnc_runtime_constants.h"),
    ("vm_type_test_array", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_TYPE_TEST_ARRAY\)", "compiler/modules/gdnc/gdnc_emitter_operators.cpp"),
    ("vm_type_test_script", "modules/gdscript/gdscript_vm.cpp", "block", r"OPCODE\(OPCODE_TYPE_TEST_SCRIPT\)", "bridge/src/gdnc_runtime_types.cpp"),
    # A struct copied because the extension API leaves out a field.
    ("profiling_info", "core/object/script_language.h", "block", r"struct ProfilingInfo \{", "bridge/src/gdnc_language.cpp: EngineProfilingInfo"),
    # godot-cpp's renaming of engine identifiers that are C++ keywords (a path from thirdparty/godot).
    ("godot_cpp_escape_identifier", "../godot-cpp/binding_generator.py", "lines:21", r"^def escape_identifier\(",
     "compiler/modules/gdnc/gdnc_emitter.cpp: godot_cpp_identifier()"),
    # How godot-cpp makes an extension class's object, for a coroutine's state and a script.
    ("godot_cpp_wrapped_constructor", "../godot-cpp/src/classes/wrapped.cpp", "block", r"^Wrapped::Wrapped\(const StringName &p_godot_class\)", "bridge/src/gdnc_coroutine.cpp: GDNCFunctionState::make(); bridge/src/gdnc_script.cpp: GDNCScript()"),
    ("godot_cpp_wrapped_postinitialize", "../godot-cpp/src/classes/wrapped.cpp", "block", r"^void Wrapped::_postinitialize\(", "bridge/src/gdnc_coroutine.cpp: GDNCFunctionState::make()"),
    # What gives an object its signals' lock, which godot-cpp's constructor leaves out.
    ("engine_object__postinitialize", "core/object/object.cpp", "block", r"^void Object::_postinitialize\(\)", "bridge/src/gdnc_runtime_calls.cpp: construct_with_signal_lock()"),
    # Which engine classes Godot's export templates lack, by platform.
    *[(f"can_build_{module}", f"modules/{module}/config.py", f"lines:{lines}", r"^def can_build\(", "compiler/modules/gdnc/gdnc_compiler.cpp: platform_group()")
      for module, lines in (("openxr", 6), ("webxr", 6), ("lightmapper_rd", 2), ("texture_streaming", 2))],
    ("register_rendering_device_classes", "servers/register_server_types.cpp", "lines:30", r"^\tGDREGISTER_ABSTRACT_CLASS\(RenderingDevice\);", "compiler/modules/gdnc/gdnc_compiler.cpp: platform_group()"),
    ("register_rendering_device_textures", "scene/register_scene_types.cpp", "lines:8", r"^\tGDREGISTER_CLASS\(Texture2DRD\);", "compiler/modules/gdnc/gdnc_compiler.cpp: platform_group()"),
    # Whole files: vector, transform, AABB and colour maths computed with godot-cpp's copy (which must
    # still be the engine's code), and GDScript's own utility functions,
    # ported because extensions cannot call into the GDScript module.
    *[(f"file_{Path(path).name.replace('.', '_')}", path, "file", None, "thirdparty/godot-cpp's copy; tests/conformance/gdnc/inline_math.gd, float_maths_division.gd")
      for path in ("core/math/vector2.h", "core/math/vector2.cpp", "core/math/vector3.h", "core/math/vector3.cpp", "core/math/vector4.h",
                   "core/math/vector4.cpp", "core/math/vector2i.h", "core/math/vector3i.h", "core/math/vector4i.h", "core/math/transform_2d.h", "core/math/transform_3d.h",
                   "core/math/transform_3d.cpp", "core/math/basis.h", "core/math/basis.cpp", "core/math/aabb.h", "core/math/aabb.cpp",
                   "core/math/color.h", "core/math/color.cpp", "core/math/rect2.h", "core/math/rect2.cpp",
                   "core/math/quaternion.h", "core/math/quaternion.cpp")],
    ("engine_gdscriptutilityfunctions_len", "modules/gdscript/gdscript_utility_functions.cpp", "block", r"static inline void len\(", "bridge/src/gdnc_runtime_arrays.h: length_of()"),
    ("file_gdscript_utility_functions", "modules/gdscript/gdscript_utility_functions.cpp", "file", None, "bridge/src/gdnc_utility.cpp"),
    # Constants the analyser folds whose value depends on the machine: the reductions whose steps a fold's recipe
    # follows, which the device replays; the utility functions, `**` and constructors whose result comes from the
    # math library; rotation lerp() (slerp()).
    *[(f"fold_{name}", "modules/gdscript/gdscript_analyzer.cpp", "block", rf"^\S.* GDScriptAnalyzer::{name}\(", "compiler/modules/gdnc/gdnc_fold.cpp")
      for name in ("reduce_call", "reduce_binary_op", "reduce_unary_op", "reduce_ternary_op", "reduce_subscript", "reduce_cast",
                   "reduce_identifier_from_base", "update_const_expression_builtin_type", "make_expression_reduced_value",
                   "make_array_reduced_value", "make_dictionary_reduced_value", "make_subscript_reduced_value", "make_call_reduced_value",
                   "make_binary_op_reduced_value", "make_ternary_op_reduced_value", "make_cast_reduced_value", "resolve_class_member")],
    *[(f"fold_utility_{name}", "core/variant/variant_utility.cpp", "block", rf"^\S.* VariantUtilityFunctions::{name}\(",
       "compiler/modules/gdnc/gdnc_fold.cpp: uses_math_library(), lerp_uses_math_library()")
      for name in ("sin", "cos", "tan", "sinh", "cosh", "tanh", "asin", "acos", "atan", "atan2", "asinh", "acosh", "atanh", "exp", "log",
                   "pow", "ease", "linear_to_db", "db_to_linear", "lerp")],
    ("fold_operator_Pow", "core/variant/variant_op.h", "block", r"^class OperatorEvaluatorPow\b", "compiler/modules/gdnc/gdnc_fold.cpp: Builder::build_node()"),
    ("fold_transform2d_rotation", "core/math/transform_2d.cpp", "block", r"^Transform2D::Transform2D\(real_t p_rot, const Vector2 &p_pos\)",
     "compiler/modules/gdnc/gdnc_fold.cpp: constructor_uses_math_library()"),
    ("fold_transform2d_rotation_scale", "core/math/transform_2d.cpp", "block", r"^Transform2D::Transform2D\(real_t p_rot, const Size2 &p_scale",
     "compiler/modules/gdnc/gdnc_fold.cpp: constructor_uses_math_library()"),
    ("fold_quaternion_axis_angle", "core/math/quaternion.cpp", "block", r"^Quaternion::Quaternion\(const Vector3 &p_axis, real_t p_angle\)",
     "compiler/modules/gdnc/gdnc_fold.cpp: constructor_uses_math_library()"),
    # Shifts by 64 or more, Color's OKHSL and 8-bit members (and the list of Color's members).
    *[(f"fold_operator_{name}", "core/variant/variant_op.h", "block", rf"^class OperatorEvaluator{name}\b",
       "compiler/modules/gdnc/gdnc_fold.cpp: shifts_out_of_range()") for name in ("ShiftLeft", "ShiftRight")],
    *[(f"fold_color_get_ok_hsl_{part}", "core/math/color.cpp", "block", rf"^float Color::get_ok_hsl_{part}\(",
       "compiler/modules/gdnc/gdnc_fold.cpp: color_member_uses_math_library()") for part in ("h", "s", "l")],
    ("fold_color_8bit", "core/math/color.h", "lines:8", r"_FORCE_INLINE_ void set_r8\(", "compiler/modules/gdnc/gdnc_fold.cpp: cpu_dependent()"),
    ("fold_color_members", "core/variant/variant_setget.h", "lines:12", r"^SETGET_NUMBER_STRUCT_FUNC\(Color, int64_t, r8,",
     "compiler/modules/gdnc/gdnc_fold.cpp: color_member_uses_math_library(), cpu_dependent()"),
]

# Engine functions GDNC's sources name without reproducing them: called, or
# named for context. Every other engine function or interpreter opcode
# named in a comment must be watched above (cited()).
NOT_COPIES = {
    "EngineDebugger::iteration": "named as the idle poll before the frame count, watched as main_iteration_debugger",
    "GDScriptAnalyzer::class_exists": "hooked by engine patch 0006, not copied",
    "GDScript::noted_dependencies": "GDNC's own, added by engine patch 0008",
    "GDScriptAnalyzer::reduce_preload": "hooked by engine patch 0007, not copied",
    "LipO::create_file": "called",
    "ScriptExtension::get_class_static": "called",
    "GDScript::get_gdtype_static": "called",
    "ClassDB::instantiate_without_postinitialization_with_refcount": "named as why construct_object() calls the deprecated construct; nothing copied",
    "OS::get_ticks_usec": "named as the engine profiler's clock; GDNC reads its own monotonic clock",
    "ProjectSettings::get_project_data_path": "watched as engine_projectsettings_project_data_dir_name",
    "ResourceLoader::get_resource_type": "not offered to extensions: the editor's recorded type is used (gdnc_export_files.cpp)",
    "Array::size": "called",
    "VariantInternal::initialize": "named as how the interpreter makes a call's result; GDNC makes it with the engine's own constructor (construct_empty()) or as null data (ResultSlot)",
    "Object::cast_to": "called",
    "RefCounted::get_class_static": "called",
    "String::utf8": "called",
    "FileAccess::get_open_error": "called",
    "TLSOptions::client": "called",
    "Script::callp": "Script defines none: Object::callp, watched",
    "OPCODE_CALL_ASYNC": "shares OPCODE_CALL's handler, watched as vm_call",
    "ClassDB::get_method": "what OPCODE_CALL asks, watched as vm_call; not copied",
    "Variant::get_type_name": "called",
    "Script::get_path": "called (Resource::get_path())",
    "ScriptInstance::get_property_state": "the engine's default, which GDNC leaves to run (no callback)",
    "Script::is_script_valid": "named to say what an extension cannot ask (element_type_name())",
    "Object::validate_property": "the engine's caller of the script instance's validate_property_func, named for context",
}
# Engine functions watched under other names: entries starting with these.
WATCHED_AS = {
    "GDExtensionExportPlugin::_export_file": "gdextension_export_all_archs",
    "Math::abs": "math_abs_",
    "Math::sqrt": "math_sqrt_",
    "HashMap::_hash": "dictionary_hashmap_hash",
    "HashMap::_lookup_idx_unchecked": "dictionary_hashmap_lookup",
    "HashMap::_probe_length_cmp": "dictionary_hashmap_probe_length",
    "ContainerTypeValidate::validate": "dictionary_key_validate",
    "VariantIndexedSetGet_Array::set": "array_indexed_set",
    "VariantIndexedSetGet_String::set": "string_indexed_set",
    "VariantIndexedSetGet_String::get": "string_indexed_set",
    "VariantIndexedSetGet_Dictionary::get": "dictionary_indexed_get",
    "VariantKeyedSetGetDictionary::set": "dictionary_keyed_get",
}
# Engine errors GDNC reports itself, as the interpreter's code would:
# (engine file, pattern of the engine's error macro call, GDNC's file). An
# engine error has a code, the macro's ('Condition "..." is true.',
# "Method/function failed. Returning: ...") and a message; a desktop log
# prints one of them, a game's Logger and an iOS log both. GDNC's file must
# have a statement with the same macro call, or with the code as a string
# literal, and the message's first text. The MIRRORS entry of the code
# around each one watches the engine for changes.
ENGINE_ERRORS = [
    ("modules/gdscript/gdscript.cpp", r'ERR_FAIL_V_MSG\(nullptr, "Error constructing a GDScriptInstance: "', "bridge/src/gdnc_instance.cpp"),
    ("modules/gdscript/gdscript.cpp", r'ERR_FAIL_COND_MSG\(ret\.get_type\(\) != Variant::ARRAY, R"\*\(Wrong type for "_get_property_list\(\)", must be an array', "bridge/src/gdnc_instance.cpp"),
    ("modules/gdscript/gdscript.cpp", r'ERR_CONTINUE\(!d\.has\("name"\)\)', "bridge/src/gdnc_instance.cpp"),
    ("modules/gdscript/gdscript.cpp", r'ERR_CONTINUE\(!d\.has\("type"\)\)', "bridge/src/gdnc_instance.cpp"),
    ("modules/gdscript/gdscript.cpp", r"ERR_CONTINUE\(pinfo\.name\.is_empty\(\)", "bridge/src/gdnc_instance.cpp"),
    ("modules/gdscript/gdscript.cpp", r"ERR_CONTINUE\(pinfo\.type < 0", "bridge/src/gdnc_instance.cpp"),
    ("modules/gdscript/gdscript.cpp", r'ERR_FAIL_V_MSG\(String\(\), "Wrong type for " \+ CoreStringName\(_to_string\)', "bridge/src/gdnc_instance.cpp"),
    ("modules/gdscript/gdscript.cpp", r'ERR_FAIL_V_MSG\(ERR_ALREADY_IN_USE, "Cannot reload script while instances exist\.', "bridge/src/gdnc_script.cpp"),
    ("modules/gdscript/gdscript.cpp", r"ERR_FAIL_NULL_V_MSG\(o, Variant\(\), \"Class type: '\"", "bridge/src/gdnc_runtime_calls.cpp"),
    ("modules/gdscript/gdscript_function.cpp", r"ERR_FAIL_V_MSG\(.*after await, but class instance is gone", "bridge/src/gdnc_coroutine.cpp"),
    ("core/variant/variant_op.h", r"ERR_FAIL_MSG\(\"Invalid base object for 'in'\.", "bridge/src/gdnc_runtime_operators.cpp"),
    ("core/variant/variant_op.h", r'ERR_FAIL_MSG\(vformat\("String formatting error', "bridge/src/gdnc_runtime_operators.cpp"),
]
# Each macro's arguments before its message, and the code it gives
# (core/error/error_macros.h).
MACRO_CODES = {
    "ERR_FAIL_MSG": (0, lambda a: "Method/function failed."),
    "ERR_FAIL_V_MSG": (1, lambda a: f"Method/function failed. Returning: {a[0]}"),
    "ERR_FAIL_COND_MSG": (1, lambda a: f'Condition "{a[0]}" is true.'),
    "ERR_FAIL_COND_V_MSG": (2, lambda a: f'Condition "{a[0]}" is true. Returning: {a[1]}'),
    "ERR_FAIL_NULL_V_MSG": (2, lambda a: f'Parameter "{a[0]}" is null.'),
    "ERR_CONTINUE": (1, lambda a: f'Condition "{a[0]}" is true. Continuing.'),
}


def macro_call(text, start):
    """The macro name and arguments (source text) of the call at ``start`` in ``text``."""
    name = re.match(r"\w+", text[start:]).group(0)
    args, depth, i, arg_start = [], 0, start + len(name) + 1, start + len(name) + 1
    while True:
        raw = re.match(r'R"([^(]*)\(', text[i:])
        if raw:
            i = text.index(")" + raw.group(1) + '"', i + raw.end()) + len(raw.group(1)) + 2
            continue
        char = text[i]
        if char == '"':
            i += 1
            while text[i] != '"':
                i += 2 if text[i] == "\\" else 1
        elif char in "([{":
            depth += 1
        elif char in ")]}" and depth > 0:
            depth -= 1
        elif char in ",)" and depth == 0:
            args.append(text[arg_start:i].strip())
            arg_start = i + 1
            if char == ")":
                return name, args
        i += 1


def first_text(message):
    """The first string literal of the message ``message``, as written in C++ source (escaped)."""
    found = re.search(r'R"([^(]*)\((.*?)\)\1"|"((?:[^"\\]|\\.)*)"', message)
    if found is None:
        return ""
    return found.group(3) if found.group(3) is not None else found.group(2).replace("\\", "\\\\").replace('"', '\\"')


def engine_error_mismatches():
    """The ENGINE_ERRORS whose GDNC copy gives another code or message (or that the engine no longer has)."""
    wrong = []
    for path, pattern, copy in ENGINE_ERRORS:
        engine = (GODOT / path).read_text()
        found = re.search(pattern, engine)
        if found is None:
            wrong.append(f"{path}: no error matches {pattern}")
            continue
        name, args = macro_call(engine, found.start())
        count, code = MACRO_CODES[name]
        call = f"{name}({', '.join(args[:count])}" + (")" if count == len(args) else ",")
        literal = '"' + code(args).replace("\\", "\\\\").replace('"', '\\"') + '"'
        text = first_text(args[count]) if count < len(args) else ""
        statements = [" ".join(s.split()) for s in (REPO / copy).read_text().split(";")]
        if not any((call in s or literal in s) and text in s for s in statements):
            wrong.append(f"{copy}: no statement reports {name}({', '.join(args)}) from {path} with the code {literal} and the message's {text!r}")
    return wrong


GDNC_SOURCES = ("bridge/src", "compiler/modules/gdnc")
# The engine sources whose functions GDNC names.
ENGINE_SOURCES = ("core", "modules/gdscript", "scene/main", "editor/export")


def entry_key(name):
    """The name of the MIRRORS entry watching the engine function or opcode ``name``."""
    if name.startswith("OPCODE_"):
        return "vm_" + name[len("OPCODE_"):].lower()
    return "engine_" + name.replace("::", "_").lower()


CLASS = re.compile(r"^\s*(?:class|struct)\s+(?:\w+\s+)?([A-Z]\w*)\b[^;]*$", re.M)


def sources(roots, base):
    """The C++ files under ``roots`` (relative to ``base``)."""
    return [path for root in roots for path in sorted((base / root).rglob("*")) if path.suffix in (".h", ".cpp")]


def cited():
    """{name: [GDNC files]}: the engine functions (`Class::method()`, of a
    class the engine declares and GDNC does not) and interpreter opcodes
    (OPCODE_*) GDNC's sources name."""
    engine_classes = {name for path in sources(ENGINE_SOURCES, GODOT) for name in CLASS.findall(path.read_text(errors="ignore"))}
    own = sources(GDNC_SOURCES, REPO)
    engine_classes -= {name for path in own for name in CLASS.findall(path.read_text())}
    opcodes = set(re.findall(r"OPCODE\((OPCODE_\w+)\)", (GODOT / "modules/gdscript/gdscript_vm.cpp").read_text()))
    names = {}
    for path in own:
        text = path.read_text()
        for name in re.findall(r"\b([A-Z]\w*::[a-z_]\w*)\(\)", text) + re.findall(r"\b(OPCODE_\w+)\b", text):
            if name in opcodes or name.split("::")[0] in engine_classes:
                names.setdefault(name, []).append(str(path.relative_to(REPO)))
    return names


def unwatched():
    """The engine functions and opcodes GDNC names that are neither watched
    (an entry whose name or snippet's first line is theirs) nor NOT_COPIES."""
    keys = [entry[0] for entry in MIRRORS]
    first_lines = [(REVIEWED / f"{key}.txt").read_text().split("\n", 1)[0] for key in keys if (REVIEWED / f"{key}.txt").exists()]
    missing = []
    for name, files in sorted(cited().items()):
        if name in NOT_COPIES or name.endswith("::get_singleton"):
            continue
        prefix = WATCHED_AS.get(name, entry_key(name))
        if any(key.startswith(prefix) for key in keys) or any(name + "(" in line for line in first_lines):
            continue
        missing.append((name, sorted(set(files))))
    return missing


PLACE = re.compile(r"\b((?:bridge|compiler|tools|tests)/[\w./*?]+)")


def lost_places(entries):
    """The functions the ``entries``' notes on GDNC's copy (`<file>: name()`, a
    file may be a pattern) name that are not in that file: moved or renamed."""
    lost = []
    for name, _, _, _, copy in entries:
        parts = PLACE.split(copy)
        if len(parts) == 1:
            lost.append(f"{name}: no file in \"{copy}\"")
        for place, note in zip(parts[1::2], parts[2::2]):
            text = "\n".join(path.read_text() for path in REPO.glob(place.rstrip(".")) if path.is_file())
            if not text:
                lost.append(f"{name}: no file {place}")
            lost += [f"{name}: no {function}() in {place}" for function in re.findall(r"(\w+)\(\)", note) if text and not re.search(rf"\b{function}\b", text)]
    return lost


def extract(text, selector, pattern):
    """The snippet of ``text`` that ``selector`` and ``pattern`` select (see MIRRORS), or None if the pattern matches no line."""
    if selector == "file":
        return text
    lines = text.splitlines()
    start = next((i for i, line in enumerate(lines) if re.search(pattern, line)), None)
    if start is None:
        return None
    if selector.startswith("lines:"):
        return "\n".join(lines[start:start + int(selector.split(":")[1])]) + "\n"
    if selector == "define":
        end = start
        while lines[end].rstrip().endswith("\\") and end + 1 < len(lines):
            end += 1
        return "\n".join(lines[start:end + 1]) + "\n"
    depth = 0
    opened = False
    for end in range(start, len(lines)):
        code = re.sub(r"//.*", "", lines[end])
        for char in code:
            if char == "{":
                depth += 1
                opened = True
            elif char == "}":
                depth -= 1
        if opened and depth <= 0:
            return "\n".join(lines[start:end + 1]) + "\n"
        if not opened and code.rstrip().endswith(";"):
            return lines[start] + "\n"
    return None


def current(entry):
    name, path, selector, pattern, _ = entry
    file = GODOT / path
    return extract(file.read_text(), selector, pattern) if file.exists() else None


# Engine errors that exist only in debug builds: those inside `#ifdef MATH_CHECKS`
# or `#ifdef DEBUG_ENABLED` in core/ (every line of the macro call, as the
# compiler's __LINE__ may name any). The compiler (gdnc_fold.cpp) tells them
# from errors every build prints, by the file and line the engine reports.
DEBUG_CHECKS_HEADER = REPO / "compiler" / "modules" / "gdnc" / "gdnc_debug_checks.gen.h"
DEBUG_CONDITION = re.compile(r"#\s*(ifdef\s+(MATH_CHECKS|DEBUG_ENABLED)\b|if\s+defined\(?\s*(MATH_CHECKS|DEBUG_ENABLED)\b)")
ERROR_MACRO = re.compile(r"\b(ERR_\w+|WARN_\w+)\s*\(")


def debug_check_sites(godot=GODOT):
    """[(path, line)]: the lines of every error macro call in core/ that only debug builds compile."""
    sites = []
    for path in sorted(godot.glob("core/**/*")):
        if path.suffix not in (".h", ".cpp"):
            continue
        lines = path.read_text(errors="ignore").splitlines()
        debug = []  # Per open #if: whether its branch compiles only in debug builds.
        for n, line in enumerate(lines):
            text = line.strip()
            if text.startswith("#if"):
                debug.append(bool(DEBUG_CONDITION.match(text)))
            elif text.startswith("#el") and debug:
                debug[-1] = False
            elif text.startswith("#endif") and debug:
                debug.pop()
            elif any(debug) and not text.startswith("#") and ERROR_MACRO.search(text):
                end = n
                while not lines[end].rstrip().endswith(";") and end + 1 < len(lines) and end - n < 10:
                    end += 1
                sites.extend((str(path.relative_to(godot)), m + 1) for m in range(n, end + 1))
    return sites


# The engine's methods whose Array result is written by resizing the Array they
# are given (PtrToArgVectorFromArray): a null one, as gdnc::ResultSlot gives,
# crashes. ScriptEmitter::declare_heap_result() names each of them.
RESIZING_METHODS = {"Animation::method_track_get_params"}
# Bound methods named as one of the engine's own functions that return such a
# Vector, but returning a TypedArray, which is assigned (core/core_bind.h).
NOT_RESIZING = {"Geometry3D::build_box_planes", "Geometry3D::build_cylinder_planes", "Geometry3D::build_capsule_planes"}


def resizing_methods(godot=GODOT):
    """The methods bound for scripts (`&Class::method`) that return a Vector<Variant>, Vector<RID> or Vector<Plane>."""
    files = [path for root in ("core", "scene", "servers", "modules", "editor", "drivers", "platform", "main") for path in (godot / root).rglob("*") if path.suffix in (".h", ".cpp", ".mm")]
    texts = [path.read_text(errors="ignore") for path in files]
    returning = {name for text in texts for name in re.findall(r"\bVector<(?:Variant|RID|Plane)>\s+(?:\w+::)?(\w+)\(", text)}
    bound = {match for text in texts for match in re.findall(r"bind\w*\((?:D_METHOD\(|\").*?&(\w+::\w+)", text)}
    return {method for method in bound if method.split("::")[1] in returning} - NOT_RESIZING


def debug_checks_header():
    rows = "".join(f'\t{{ "{path}", {line} }},\n' for path, line in debug_check_sites())
    return ("// Generated by tools/mirror_check.py --update from the pinned Godot: the\n"
            "// engine's error macro calls that only debug builds compile (MATH_CHECKS,\n"
            "// DEBUG_ENABLED), by file and line. Do not edit.\n\n"
            "#pragma once\n\n"
            "struct GDNCDebugCheck {\n\tconst char *file;\n\tint line;\n};\n\n"
            "inline constexpr GDNCDebugCheck GDNC_DEBUG_CHECKS[] = {\n" + rows + "};\n")


def check():
    """Print every changed or missing snippet with its diff; return how many."""
    failures = 0
    if not DEBUG_CHECKS_HEADER.exists() or DEBUG_CHECKS_HEADER.read_text() != debug_checks_header():
        failures += 1
        print(f"CHANGED debug checks: {DEBUG_CHECKS_HEADER.relative_to(REPO)} differs from the pinned engine's debug-only errors; run --update and rebuild the compiler")
    for entry in MIRRORS:
        name, path, _, _, copy = entry
        reviewed_file = REVIEWED / f"{name}.txt"
        now = current(entry)
        reviewed = reviewed_file.read_text() if reviewed_file.exists() else None
        if now is not None and now == reviewed:
            continue
        failures += 1
        if now is None:
            print(f"MISSING {name}: not found in {path} (moved or renamed?). GDNC's copy: {copy}")
        elif reviewed is None:
            print(f"UNREVIEWED {name}: {path} has no reviewed copy; check GDNC's copy ({copy}), then --update {name}")
        else:
            print(f"CHANGED {name}: {path}. Bring GDNC's copy in line: {copy}")
            print("".join(difflib.unified_diff(reviewed.splitlines(True), now.splitlines(True), f"reviewed/{name}", f"pinned/{path}")))
    if resizing_methods() != RESIZING_METHODS:
        failures += 1
        print(f"CHANGED methods that resize the Array they are given: {sorted(resizing_methods())}, not {sorted(RESIZING_METHODS)}: correct ScriptEmitter::declare_heap_result(), then RESIZING_METHODS")
    print(f"{len(MIRRORS) - failures} of {len(MIRRORS)} mirrored engine snippets unchanged")
    for wrong in engine_error_mismatches():
        failures += 1
        print(f"ENGINE ERROR {wrong}")
    for lost in lost_places(MIRRORS):
        failures += 1
        print(f"LOST {lost} (moved or renamed? correct the entry)")
    for name, files in unwatched():
        failures += 1
        print(f"UNWATCHED {name}: named in {', '.join(files)}; add a MIRRORS entry for the engine code copied (or NOT_COPIES, saying why it is not a copy)")
    return failures


def update(names):
    """Record the pinned engine's text of the named snippets (all if none)."""
    unknown = set(names) - {entry[0] for entry in MIRRORS}
    if unknown:
        raise SystemExit(f"unknown snippets: {', '.join(sorted(unknown))}")
    REVIEWED.mkdir(parents=True, exist_ok=True)
    if not names:
        DEBUG_CHECKS_HEADER.write_text(debug_checks_header())
    for entry in MIRRORS:
        if names and entry[0] not in names:
            continue
        now = current(entry)
        if now is None:
            raise SystemExit(f"{entry[0]}: not found in {entry[1]}; fix its pattern first")
        (REVIEWED / f"{entry[0]}.txt").write_text(now)
    print(f"recorded {len(names) or len(MIRRORS)} snippets in {REVIEWED.relative_to(REPO)}")


def self_test():
    text = "int f(int a) {\n\tif (a) {\n\t\treturn 1; // }\n\t}\n\treturn 0;\n}\nint g();\n#define M(x) \\\n\t(x)\nafter\n"
    assert extract(text, "block", r"^int f\(") == "int f(int a) {\n\tif (a) {\n\t\treturn 1; // }\n\t}\n\treturn 0;\n}\n"
    assert extract(text, "block", r"^int g\(") == "int g();\n"
    assert extract(text, "define", r"^#define M") == "#define M(x) \\\n\t(x)\n"
    assert extract(text, "lines:2", r"^int g") == "int g();\n#define M(x) \\\n"
    assert extract(text, "block", r"^missing") is None
    assert len({entry[0] for entry in MIRRORS}) == len(MIRRORS), "duplicate names"
    for entry in MIRRORS:
        assert current(entry) is not None, f"{entry[0]}: not found in {entry[1]}"
    here = "tools/mirror_check.py"
    assert lost_places([("a", "", "", "", f"{here}: self_test(), main(); tools/mirror_*.py: check()")]) == []
    assert len(lost_places([("a", "", "", "", f"{here}: self_test(), no" + "_such()"), ("b", "", "", "", "tools/none.py: main()"), ("c", "", "", "", "main()")])) == 3
    assert macro_call('ERR_FAIL_V_MSG(f(a, b), R"*(x, "y")*" + g());', 0) == ("ERR_FAIL_V_MSG", ["f(a, b)", 'R"*(x, "y")*" + g()'])
    assert macro_call('ERR_CONTINUE(!d.has("n,"));', 0) == ("ERR_CONTINUE", ['!d.has("n,")'])
    assert first_text('R"*(x "y")*"') == 'x \\"y\\"' and first_text('vformat("a\\"b %s", c)') == 'a\\"b %s'
    assert engine_error_mismatches() == [], engine_error_mismatches()
    assert ("core/math/basis.cpp", next(n for n, line in enumerate((GODOT / "core/math/basis.cpp").read_text().splitlines(), 1)
                                        if "The axis Vector3" in line)) in debug_check_sites(), "the axis check not found"
    assert entry_key("OPCODE_AWAIT") == "vm_await" and entry_key("GDScript::_new") == "engine_gdscript__new"
    assert "GDScript::_new" in cited() and "OPCODE_AWAIT" in cited(), "citations not found"
    print("PASS self-test")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--update", nargs="*", metavar="NAME")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    # Two entries of one name share a snapshot file, so one would go unwatched.
    duplicates = sorted({entry[0] for entry in MIRRORS if sum(other[0] == entry[0] for other in MIRRORS) > 1})
    if duplicates:
        print("duplicate mirror names:", ", ".join(duplicates))
        return 1
    if args.self_test:
        self_test()
        return 0
    if args.update is not None:
        update(args.update)
        return 0
    return 1 if check() else 0


if __name__ == "__main__":
    sys.exit(main())
