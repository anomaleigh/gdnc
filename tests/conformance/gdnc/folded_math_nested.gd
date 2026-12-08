# A machine-dependent constant nested in a typed Dictionary of Arrays, the
# shape of a real game's table of props (each with how it sits in a bone).
const PLACE := Transform3D(Basis(Vector3.BACK, deg_to_rad(-25.0)), Vector3(0.0, 0.05, -0.15))
const PREFIX := "res://props/"
const WORN: Dictionary[StringName, Array] = {
	&"helmet": [[PREFIX + "helmet.fbx", "Head", Transform3D(Vector3(1, 0, 0), Vector3(0, 0.92, 0.39), Vector3(0, -0.39, 0.92), Vector3(0, 0.05, 0.005))]],
	&"archer": [[PREFIX + "quiver.fbx", "UpperChest", PLACE]],
	&"cape": [[PREFIX + "cape.fbx", "UpperChest", Transform3D.IDENTITY, "Cape_04"]],
}
const TYPED: Array[float] = [sin(0.48), 2]


func test() -> void:
	print(var_to_bytes(WORN).hex_encode())
	print(WORN.is_read_only(), " ", WORN[&"archer"].is_read_only(), " ", WORN[&"archer"][0].is_read_only())
	print(var_to_bytes(WORN.get(&"archer", [])).hex_encode())
	print(var_to_bytes(TYPED).hex_encode(), " ", TYPED.is_read_only(), " ", TYPED.get_typed_builtin())
