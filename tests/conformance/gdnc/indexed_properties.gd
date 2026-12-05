# Indexed engine properties (one getter and setter shared by several
# properties, which pass their index first: Light3D's light_energy is
# get_param(PARAM_ENERGY)) read and written through their accessors: float,
# bool and object values, an owner's own (self), a value of the wrong type
# (the lookup reports it), and a script with _get/_set.
extends Node


class OwnLight:
	extends OmniLight3D

	func brighten(p_by: float) -> float:
		light_energy += p_by
		omni_range = light_energy * 2.0
		return omni_range


class Hooked:
	extends OmniLight3D

	func _get(p_name):
		if p_name == &"light_energy":
			return -1.0
		return null

	func _set(p_name, p_value):
		if p_name == &"light_energy":
			print("set hooked ", p_value)
			return true
		return false


func test():
	var light := OmniLight3D.new()
	light.light_energy = 2.5
	light.light_indirect_energy = 0.25
	light.omni_range = 7.0
	light.shadow_enabled = true
	print(light.light_energy, " ", light.light_indirect_energy, " ", light.omni_range, " ", light.shadow_enabled)
	print(light.get_param(Light3D.PARAM_ENERGY), " ", light.get_param(Light3D.PARAM_RANGE))
	var energy: float = light.light_energy
	var untyped = light.light_energy
	light.light_energy += 1.0
	print(energy, " ", untyped, " ", typeof(untyped), " ", light.light_energy)

	var material := StandardMaterial3D.new()
	var texture := ImageTexture.create_from_image(Image.create_empty(2, 2, false, Image.FORMAT_RGBA8))
	material.albedo_texture = texture
	material.normal_texture = texture
	print(material.albedo_texture == texture, " ", material.normal_texture == texture, " ", material.roughness_texture, " ", texture.get_reference_count())
	material.albedo_texture = null
	print(material.albedo_texture, " ", texture.get_reference_count())

	var own := OwnLight.new()
	own.light_energy = 1.5
	print(own.brighten(0.5), " ", own.light_energy)

	var hooked := Hooked.new()
	hooked.light_energy = 3.0
	print(hooked.light_energy)

	set_wrong(light)
	print(light.light_energy)

	light.free()
	own.free()
	hooked.free()
	print("end")


func set_wrong(p_light: OmniLight3D):
	var text: Variant = "bright"
	p_light.light_energy = text # Runtime error: wrong type.
	print("not reached")
