# A script on an engine object reading and setting its own property whose
# getter returns a Variant (JSON's data): through ClassDB, as the
# interpreter's GET_MEMBER and SET_MEMBER are.
extends JSON


func test():
	print(parse('{"a": [1, 2.5, "x"]}'))
	print(data)
	print(typeof(data))
	data = {"b": true}
	print(data, " ", get_data())
	data = 3
	print(data + 1, " ", typeof(data))
	data = null
	print(data == null)
