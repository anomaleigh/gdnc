# Typed Arrays of compiled script classes, which ask the object's script
# whether it inherits the element script (Script::inherits_script()) at every
# write: the class itself and a subclass are taken; a base class, an
# unrelated script and a plain object are refused with the engine's error.
func test():
	var bases: Array[TypedArrayScriptsBase] = []
	bases.append(TypedArrayScriptsBase.new())
	bases.append(TypedArrayScriptsChild.new())
	var children: Array[TypedArrayScriptsChild] = []
	children.append(TypedArrayScriptsChild.new())
	var loose: Array = [TypedArrayScriptsBase.new(), TypedArrayScriptsOther.new(), RefCounted.new()]
	for value in loose:
		children.append(value)
		bases.append(value)
	print(bases.size(), " ", children.size())
	var assigned: Array[TypedArrayScriptsBase] = []
	assigned.assign([TypedArrayScriptsChild.new(), TypedArrayScriptsChild.new()])
	print(assigned.size())
