# A body that lives 30 physics frames and uses signals, lambdas, coroutines, physics queries,
# a tween and static variables, all still in use when it is freed.
class_name SoakBody extends RigidBody3D

class Hit extends RefCounted:
	var at: Vector3
	var who: Node
	func _init(p_at: Vector3, p_who: Node) -> void:
		at = p_at
		who = p_who

signal struck(hit: Hit)
signal never
static var made := 0
static var struck_count := 0
static var shared_shapes: Array[Shape3D] = []
static var by_id: Dictionary[int, SoakBody] = {}
const DEFAULT_SHAPE := preload("res://box.tres")
var hits: Array[Hit] = []
var life := 30

func _ready() -> void:
	made += 1
	by_id[get_instance_id()] = self
	if shared_shapes.size() < 8:
		var box := BoxShape3D.new()
		box.size = DEFAULT_SHAPE.size * made
		shared_shapes.append(box)
	$Shape.shape = shared_shapes[made % shared_shapes.size()]
	body_entered.connect(_on_hit)
	$Area.body_entered.connect(func(other: Node3D) -> void: hits.append(Hit.new(other.position, other)))
	struck.connect(func(hit: Hit) -> void: hits.append(hit))
	watch()
	wait_long()

func _on_hit(other: Node) -> void:
	struck_count += 1
	struck.emit(Hit.new(position, other))

func watch() -> void:
	while life > 0:
		await get_tree().physics_frame
		apply_central_impulse(Vector3(randf() - 0.5, 1, randf() - 0.5))

func wait_long() -> void:
	await never
	print("never")

func _physics_process(_delta: float) -> void:
	life -= 1
	var query := PhysicsRayQueryParameters3D.create(position, position + Vector3.DOWN * 5, 0xFFFFFFFF, [get_rid()])
	var result := get_world_3d().direct_space_state.intersect_ray(query)
	if result:
		var normal: Vector3 = result.normal
		apply_central_force(normal)
	var shape := PhysicsShapeQueryParameters3D.new()
	shape.shape = DEFAULT_SHAPE
	shape.transform = transform
	for found in get_world_3d().direct_space_state.intersect_shape(shape, 4):
		if found.collider is SoakBody:
			hits.append(Hit.new(position, found.collider))
	if life == 20:
		var tween := create_tween()
		tween.tween_property(self, "scale", Vector3.ONE * 2, 50.0)
		tween.tween_callback(func() -> void: life = 0)
	if life <= 0:
		by_id.erase(get_instance_id())
		queue_free()
