// Text formatting for the GDNC IR (`gdnc dump`, tests/ir/ golden files).
// See gdnc_ir.h for the data model.

#include "gdnc_ir.h"

#include "core/io/resource.h"
#include "core/object/script_language.h"
#include "core/variant/variant_parser.h"

#include "modules/gdscript/gdscript.h"

namespace gdnc {

String script_name(const Script *p_script) {
	if (p_script == nullptr) {
		return "<script>";
	}
	if (!p_script->get_path().is_empty()) {
		return p_script->get_path();
	}
	const GDScript *gdscript = Object::cast_to<GDScript>(p_script);
	return gdscript ? gdscript->get_fully_qualified_name() : String("<script>");
}

String constant_to_text(const Variant &p_value) {
	if (p_value.get_type() == Variant::OBJECT) {
		const Object *object = p_value.get_validated_object();
		const Resource *resource = Object::cast_to<Resource>(object);
		// VariantWriter would dump objects without a file property by
		// property, over many lines; a short reference is enough to read.
		if (object != nullptr && (resource == nullptr || resource->get_path().is_empty())) {
			const Script *script = Object::cast_to<Script>(object);
			return script ? vformat("<%s %s>", object->get_class(), script_name(script)) : vformat("<%s>", object->get_class());
		}
	}
	String text;
	VariantWriter::write_to_string(p_value, text);
	// VariantWriter keeps raw line breaks inside strings, but the IR is
	// line-based, so escape every character that tools treat as a line break.
	String escaped;
	for (int i = 0; i < text.length(); i++) {
		const char32_t c = text[i];
		if (c == '\n') {
			escaped += "\\n";
		} else if (c == '\r') {
			escaped += "\\r";
		} else if (c < 0x20 && c != '\t') {
			escaped += vformat("\\u%04x", (int)c);
		} else if (c == 0x85 || c == 0x2028 || c == 0x2029) {
			escaped += vformat("\\u%04x", (int)c);
		} else {
			escaped += c;
		}
	}
	return escaped;
}

String type_to_text(const GDScriptDataType &p_type) {
	switch (p_type.kind) {
		case GDScriptDataType::VARIANT:
			return "Variant";
		case GDScriptDataType::BUILTIN: {
			if (p_type.builtin_type == Variant::NIL) {
				return "void"; // A typed NIL only appears as the return type of a void function.
			}
			String name = Variant::get_type_name(p_type.builtin_type);
			if (p_type.has_container_element_types()) {
				Vector<String> elements;
				for (const GDScriptDataType &element : p_type.container_element_types) {
					elements.push_back(type_to_text(element));
				}
				name += "[" + String(", ").join(elements) + "]";
			}
			return name;
		}
		case GDScriptDataType::NATIVE:
			return p_type.native_type;
		case GDScriptDataType::SCRIPT:
		case GDScriptDataType::GDSCRIPT:
			return script_name(p_type.script_type);
	}
	return "<unknown>";
}

const IRField *find_field(const IROp &p_op, const char *p_key) {
	for (const IRField &field : p_op.fields) {
		if (strcmp(field.key, p_key) == 0) {
			return &field;
		}
	}
	return nullptr;
}

String address_to_text(const IRAddress &p_address) {
	using Address = GDScriptCodeGenerator::Address;
	String text;
	switch (p_address.mode) {
		case Address::SELF:
			text = "self";
			break;
		case Address::CLASS:
			text = "class";
			break;
		case Address::MEMBER:
			text = vformat("member[%d]", p_address.slot);
			break;
		case Address::CONSTANT:
			text = vformat("const[%d]=%s", p_address.slot, constant_to_text(p_address.constant));
			if (p_address.fold.is_valid()) {
				text += " folded=" + fold_to_text(p_address.fold);
			}
			break;
		case Address::LOCAL_VARIABLE:
			text = vformat("local[%d]", p_address.slot);
			break;
		case Address::FUNCTION_PARAMETER:
			text = vformat("param[%d]", p_address.slot);
			break;
		case Address::TEMPORARY:
			text = vformat("temp[%d]", p_address.slot);
			break;
		case Address::NIL:
			text = "nil";
			break;
	}
	return text + ":" + type_to_text(p_address.type);
}

static String field_to_text(const IRField &p_field) {
	String value;
	switch (p_field.kind) {
		case IRField::ADDRESS:
			value = address_to_text(p_field.address);
			break;
		case IRField::ADDRESS_LIST: {
			Vector<String> parts;
			for (const IRAddress &address : p_field.list) {
				parts.push_back(address_to_text(address));
			}
			value = "[" + String(", ").join(parts) + "]";
			break;
		}
		case IRField::NAME:
		case IRField::TEXT:
			value = p_field.text;
			break;
	}
	return String(p_field.key) + "=" + value;
}

String to_text(const IRClass &p_class) {
	String text = vformat("class %s extends %s\n", p_class.path, p_class.base);
	for (const IRMember &member : p_class.members) {
		text += vformat("member[%d] %s: %s%s\n", member.index, member.name, type_to_text(member.type), member.exported ? " exported" : "");
	}
	for (const IRFunction &function : p_class.functions) {
		Vector<String> params;
		for (const IRVariable &param : function.params) {
			params.push_back(vformat("%s: %s", param.name, type_to_text(param.type)));
		}
		text += vformat("func %s(%s) -> %s%s\n", function.name, String(", ").join(params), type_to_text(function.return_type), function.is_static ? " static" : "");
		for (const IRVariable &local : function.locals) {
			text += vformat("  local[%d] %s: %s\n", local.slot, local.name, type_to_text(local.type));
		}
		for (const IROp &op : function.ops) {
			text += vformat("  L%d %s", op.line, op.op);
			for (const IRField &field : op.fields) {
				text += " " + field_to_text(field);
			}
			text += "\n";
		}
	}
	return text;
}

} // namespace gdnc
