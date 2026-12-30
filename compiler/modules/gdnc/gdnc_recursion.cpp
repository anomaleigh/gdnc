// Which functions may, through any calls, call themselves.
//
// Godot stops a script at GDScriptFunction::MAX_CALL_DEPTH calls within each
// other: a function calling itself without end gives an empty value there, and
// the game goes on. Counting calls costs a little at each, so release builds
// count those of the functions found here only (gdnc::CallDepth); debug builds
// count every one, on the frames they keep.
//
// Found by name, over the whole project, and so too many rather than too few:
// a function is taken to call every function that has a name its code mentions
// (as a call, a String, one in a constant list too, a property with a setter
// or getter). One that calls
// the engine, or a Callable, may reach every function the engine or a Callable
// may call: those starting with an underscore, lambdas, and those named other
// than in a call.
// shortcut: a function reached only through a connection made in a scene file
// and named without an underscore, or through an engine property set in code,
// is not known to be; widen `engine` if such a recursion turns up.

#include "gdnc_recursion.h"

namespace gdnc {

using Address = GDScriptCodeGenerator::Address;

namespace {

const char *const ENGINE = "<engine>";

struct Graph {
	HashMap<String, int> nodes;
	LocalVector<HashSet<int>> calls;

	int node(const String &p_name) {
		if (const int *found = nodes.getptr(p_name)) {
			return *found;
		}
		const int n = calls.size();
		nodes.insert(p_name, n);
		calls.push_back(HashSet<int>());
		return n;
	}
};

// Tarjan's strongly connected components, without recursion: each node's, as
// one of its nodes. A call lies on a cycle if both its ends have the same.
LocalVector<int> components(const LocalVector<HashSet<int>> &p_calls) {
	struct Visit {
		int node = 0;
		HashSet<int>::Iterator next;
	};
	const int count = p_calls.size();
	LocalVector<bool> open;
	LocalVector<int> result, order, low, stack;
	LocalVector<Visit> visits;
	result.resize(count);
	open.resize(count);
	order.resize(count);
	low.resize(count);
	for (int i = 0; i < count; i++) {
		open[i] = false;
		order[i] = -1;
	}
	int visited = 0;
	const auto enter = [&](int p_node) {
		order[p_node] = low[p_node] = visited++;
		open[p_node] = true;
		stack.push_back(p_node);
		visits.push_back({ p_node, p_calls[p_node].begin() });
	};
	for (int root = 0; root < count; root++) {
		if (order[root] >= 0) {
			continue;
		}
		enter(root);
		while (!visits.is_empty()) {
			Visit &visit = visits[visits.size() - 1];
			const int node = visit.node;
			if (visit.next) {
				const int called = *visit.next;
				++visit.next;
				if (order[called] < 0) {
					enter(called);
				} else if (open[called]) {
					low[node] = MIN(low[node], order[called]);
				}
				continue;
			}
			visits.resize(visits.size() - 1);
			if (!visits.is_empty()) {
				const int caller = visits[visits.size() - 1].node;
				low[caller] = MIN(low[caller], low[node]);
			}
			if (low[node] == order[node]) {
				int member;
				do {
					member = stack[stack.size() - 1];
					stack.resize(stack.size() - 1);
					open[member] = false;
					result[member] = node;
				} while (member != node);
			}
		}
	}
	return result;
}

// The strings in the constant `p_value` and the methods of its Callables,
// those in its containers too.
template <typename F>
void for_each_name(const Variant &p_value, const F &p_call) {
	if (p_value.is_string()) {
		p_call(p_value);
	} else if (p_value.get_type() == Variant::CALLABLE) {
		p_call(Callable(p_value).get_method());
	} else if (p_value.get_type() == Variant::PACKED_STRING_ARRAY) {
		for (const String &text : PackedStringArray(p_value)) {
			p_call(text);
		}
	} else if (p_value.get_type() == Variant::ARRAY) {
		for (const Variant &element : Array(p_value)) {
			for_each_name(element, p_call);
		}
	} else if (p_value.get_type() == Variant::DICTIONARY) {
		for (const KeyValue<Variant, Variant> &entry : Dictionary(p_value)) {
			for_each_name(entry.key, p_call);
			for_each_name(entry.value, p_call);
		}
	}
}

// Whether `p_op` runs code the names in it do not tell.
bool calls_engine(const IROp &p_op) {
	const String op = p_op.op;
	if (op == "await") {
		return true;
	}
	if (!op.begins_with("call") || op.begins_with("call_utility") || op.begins_with("call_gdscript_utility") || op.begins_with("call_self")) {
		return false;
	}
	if (op.begins_with("call_builtin_type")) {
		for (const IRField &field : p_op.fields) {
			if (field.text.begins_with("Callable") || field.text.begins_with("Signal") || field.text.begins_with("Array")) {
				return true;
			}
			if (field.kind == IRField::ADDRESS && (field.address.type.builtin_type == Variant::CALLABLE || field.address.type.builtin_type == Variant::SIGNAL || field.address.type.builtin_type == Variant::ARRAY)) {
				return true;
			}
		}
		return false;
	}
	return true;
}

// A function's id is unique in its script file only.
String unique_id(const IRFunction &p_function, const String &p_id) {
	return p_function.script_path + "#" + p_id;
}
String unique_id(const IRFunction &p_function) {
	return unique_id(p_function, itos(p_function.id));
}

// The name code calls `p_function` by; a lambda's own.
String call_name(const IRFunction &p_function) {
	return p_function.name == StringName() || String(p_function.name).begins_with("<") ? "<lambda " + unique_id(p_function) + ">" : String(p_function.name);
}

} // namespace

void find_recursive_functions(Project &r_project) {
	Graph graph;
	HashSet<String> functions;
	HashMap<String, String> by_id; // Each function's, for the lambdas.
	HashMap<String, Vector<String>> accessors; // Of the properties with this name.
	for (const IRClass &ir_class : r_project.classes) {
		for (const IRFunction &function : ir_class.functions) {
			functions.insert(call_name(function));
			by_id.insert(unique_id(function), call_name(function));
		}
		for (const Vector<IRMember> *members : { &ir_class.members, &ir_class.statics }) {
			for (const IRMember &member : *members) {
				for (const StringName &accessor : { member.setter, member.getter }) {
					if (accessor != StringName()) {
						accessors[member.name].push_back(accessor);
					}
				}
			}
		}
	}
	HashMap<String, HashSet<int>> own_calls; // Each function's, by unique_id(): others may have its name.
	const int engine = graph.node(ENGINE);
	for (const String &name : functions) {
		if (name.begins_with("_") || name.begins_with("<")) {
			const int reached = graph.node(name); // First: it may move `calls`.
			graph.calls[engine].insert(reached);
		}
	}
	for (const IRClass &ir_class : r_project.classes) {
		for (const IRFunction &function : ir_class.functions) {
			const int caller = graph.node(call_name(function));
			HashSet<int> &own = own_calls[unique_id(function)];
			const auto call = [&](int p_called) {
				graph.calls[caller].insert(p_called);
				own.insert(p_called);
			};
			const auto mention = [&](const String &p_name, bool p_called) {
				if (functions.has(p_name)) {
					const int called = graph.node(p_name);
					call(called);
					if (!p_called) {
						graph.calls[engine].insert(called);
					}
				}
				if (const Vector<String> *found = accessors.getptr(p_name)) {
					for (const String &accessor : *found) {
						call(graph.node(accessor));
					}
				}
			};
			for (const IROp &op : function.ops) {
				const bool calls = String(op.op).begins_with("call");
				for (const IRField &field : op.fields) {
					if (!field.text.is_empty()) {
						const String name = field.text.get_slicec('.', field.text.get_slice_count(".") - 1);
						if (op.op != StringName("super_call") || name != call_name(function)) { // `super()`: a base's, not itself.
							mention(name, calls);
						}
						if (name == "new") {
							mention("_init", true);
							mention("@implicit_new", true);
						}
					}
					field.for_each_address([&](const IRAddress &p_address) {
						if (p_address.mode == Address::CONSTANT) {
							for_each_name(p_address.constant, [&](const String &p_text) { mention(p_text, false); });
						}
					});
				}
				if (op.op == StringName("lambda")) {
					mention(by_id[unique_id(function, find_field(op, "function_id")->text)], false);
				}
				if (calls_engine(op)) {
					call(engine);
				}
			}
		}
	}
	const LocalVector<int> component = components(graph.calls);
	for (IRClass &ir_class : r_project.classes) {
		for (int i = 0; i < ir_class.functions.size(); i++) {
			IRFunction &function = ir_class.functions.write[i];
			const int node = graph.nodes[call_name(function)];
			for (const int called : own_calls[unique_id(function)]) {
				function.may_call_itself = function.may_call_itself || component[called] == component[node];
			}
		}
	}
}

} // namespace gdnc
