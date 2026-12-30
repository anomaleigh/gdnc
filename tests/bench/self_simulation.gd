# Entities moving in a box, kept in packed arrays of the script and always
# reached through `self.`, as some games write every member: a step of the
# movement, then their transforms packed as a MultiMesh takes them. Run by
# bench.gd as self_simulation.
extends RefCounted

var entity_count: int = 0
var world_bounds: float = 50.0
var positions: PackedFloat32Array = PackedFloat32Array()
var velocities: PackedFloat32Array = PackedFloat32Array()
var transforms: PackedFloat32Array = PackedFloat32Array()


func setup(count: int, bounds: float) -> void:
	self.entity_count = count
	self.world_bounds = bounds
	self.positions.resize(count * 3)
	self.velocities.resize(count * 3)
	self.transforms.resize(count * 12)

	# A fixed random sequence, so every build starts from the same state.
	var seed_val: int = 1234567
	for i: int in range(count):
		var base3: int = i * 3

		seed_val = (seed_val * 1103515245 + 12345) % 2147483647
		var rx: float = (float(seed_val) / 2147483647.0) * 2.0 - 1.0
		seed_val = (seed_val * 1103515245 + 12345) % 2147483647
		var ry: float = (float(seed_val) / 2147483647.0) * 2.0 - 1.0
		seed_val = (seed_val * 1103515245 + 12345) % 2147483647
		var rz: float = (float(seed_val) / 2147483647.0) * 2.0 - 1.0

		self.positions[base3 + 0] = rx * bounds
		self.positions[base3 + 1] = ry * bounds
		self.positions[base3 + 2] = rz * bounds

		seed_val = (seed_val * 1103515245 + 12345) % 2147483647
		var vx: float = ((float(seed_val) / 2147483647.0) * 2.0 - 1.0) * 15.0
		seed_val = (seed_val * 1103515245 + 12345) % 2147483647
		var vy: float = ((float(seed_val) / 2147483647.0) * 2.0 - 1.0) * 15.0
		seed_val = (seed_val * 1103515245 + 12345) % 2147483647
		var vz: float = ((float(seed_val) / 2147483647.0) * 2.0 - 1.0) * 15.0

		self.velocities[base3 + 0] = vx
		self.velocities[base3 + 1] = vy
		self.velocities[base3 + 2] = vz


func step(dt: float) -> void:
	var n: int = self.entity_count
	var b: float = self.world_bounds
	for i: int in range(n):
		var base3: int = i * 3

		var px: float = self.positions[base3 + 0] + self.velocities[base3 + 0] * dt
		var py: float = self.positions[base3 + 1] + self.velocities[base3 + 1] * dt
		var pz: float = self.positions[base3 + 2] + self.velocities[base3 + 2] * dt

		if px > b:
			px = b
			self.velocities[base3 + 0] = -self.velocities[base3 + 0]
		elif px < -b:
			px = -b
			self.velocities[base3 + 0] = -self.velocities[base3 + 0]

		if py > b:
			py = b
			self.velocities[base3 + 1] = -self.velocities[base3 + 1]
		elif py < -b:
			py = -b
			self.velocities[base3 + 1] = -self.velocities[base3 + 1]

		if pz > b:
			pz = b
			self.velocities[base3 + 2] = -self.velocities[base3 + 2]
		elif pz < -b:
			pz = -b
			self.velocities[base3 + 2] = -self.velocities[base3 + 2]

		self.positions[base3 + 0] = px
		self.positions[base3 + 1] = py
		self.positions[base3 + 2] = pz


func pack_transforms() -> void:
	var n: int = self.entity_count
	for i: int in range(n):
		var base3: int = i * 3
		var base12: int = i * 12

		self.transforms[base12 + 0] = 1.0
		self.transforms[base12 + 1] = 0.0
		self.transforms[base12 + 2] = 0.0
		self.transforms[base12 + 3] = self.positions[base3 + 0]

		self.transforms[base12 + 4] = 0.0
		self.transforms[base12 + 5] = 1.0
		self.transforms[base12 + 6] = 0.0
		self.transforms[base12 + 7] = self.positions[base3 + 1]

		self.transforms[base12 + 8] = 0.0
		self.transforms[base12 + 9] = 0.0
		self.transforms[base12 + 10] = 1.0
		self.transforms[base12 + 11] = self.positions[base3 + 2]


func checksum() -> float:
	var total: float = 0.0
	var count: int = self.entity_count * 12
	for i: int in range(count):
		total += self.transforms[i]
	return total
