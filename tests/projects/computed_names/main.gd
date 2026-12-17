# Each member below is found only by a name built at run time. The lines
# marked `# computed` do so; no other line may be reported (project.godot).
extends Node

var by_self := 1
var by_object := 2
var by_untyped := 3
var by_write := 4
var by_in := 5
var by_path := 6
var by_track := 7
var by_resource := Resource.new()


# Built so that no constant of the project holds a member's name.
func named(parts: Array) -> String:
	return "_".join(parts)


func _ready() -> void:
	var object: Object = self
	var untyped = self
	var key = named(["by", "untyped"])
	print("self[name] ", self[named(["by", "self"])]) # computed
	print("object[name] ", object[named(["by", "object"])]) # computed
	print("untyped[name] ", untyped[key]) # computed
	untyped[named(["by", "write"])] = 40 # computed
	print("written ", by_write)
	print("name in object ", named(["by", "in"]) in object) # computed
	print("name in untyped ", named(["by", "in"]) in untyped) # computed
	print("not in object ", named(["by", "nothing"]) in object) # computed

	rpc_config(named(["on", "configured"]), { "rpc_mode": MultiplayerAPI.RPC_MODE_ANY_PEER, "call_local": true }) # computed
	print("configured ", rpc(named(["on", "configured"])))
	# An @rpc annotation keeps its function's name.
	print("rpc ", rpc(named(["on", "rpc"])))
	print("rpc_id ", rpc_id(1, named(["on", "rpc"])))
	print("MultiplayerAPI.rpc ", multiplayer.rpc(1, self, named(["on", "rpc"])))
	print("has resource ", has_node_and_resource(NodePath(".:" + named(["by", "resource"]) + ":resource_name"))) # computed
	print("resource ", get_node_and_resource(NodePath(".:" + named(["by", "resource"]) + ":resource_name"))[1] == by_resource) # computed

	var animation := Animation.new()
	var track := animation.add_track(Animation.TYPE_VALUE)
	animation.track_set_path(track, NodePath(".:" + named(["by", "track"]))) # computed
	animation.track_insert_key(track, 0.0, 70)
	var calls := animation.add_track(Animation.TYPE_METHOD)
	animation.track_set_path(calls, ^".")
	animation.track_insert_key(calls, 0.0, { "method": named(["on", "track"]), "args": [] }) # computed
	var library := AnimationLibrary.new()
	library.add_animation(&"move", animation)
	var player := AnimationPlayer.new()
	add_child(player)
	player.callback_mode_method = AnimationMixer.ANIMATION_CALLBACK_MODE_METHOD_IMMEDIATE
	player.add_animation_library(&"", library)
	player.play(&"move")
	player.advance(0.0)
	print("track ", by_track)

	var transition := AnimationNodeStateMachineTransition.new()
	transition.advance_expression = named(["by", "self"]) # computed
	transition.set_advance_expression(named(["by", "self"])) # computed
	SceneReplicationConfig.new().add_property(NodePath(".:" + named(["by", "self"]))) # computed

	# None of these can name a member.
	var dictionary := { "by_key": 8 }
	var keys: Array[String] = [named(["by", "key"])]
	print("dictionary[name] ", dictionary[keys[0]], " ", keys[0] in dictionary, " ", keys[0] in "by_key")
	var numbers = [9]
	for i in 1:
		print("untyped[int] ", numbers[i])
	var index: int = keys.size() - 1
	print("untyped[int variable] ", numbers[index])
	get_tree().quit()


@rpc("any_peer", "call_local")
func on_rpc() -> void:
	print("called by rpc")


func on_configured() -> void:
	print("called by a configured rpc")


func on_track() -> void:
	print("called by a track")
