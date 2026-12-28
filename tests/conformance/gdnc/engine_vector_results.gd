# An engine method that writes its Array result into the one it is given,
# rather than assigning one over it (Vector<Variant>): the whole result, an
# empty one, and one dropped.
func test():
	var animation := Animation.new()
	var track := animation.add_track(Animation.TYPE_METHOD)
	animation.track_insert_key(track, 0.0, {"method": &"hit", "args": [1, "two"]})
	animation.track_insert_key(track, 1.0, {"method": &"miss", "args": []})
	print(animation.method_track_get_params(track, 0))
	var params := animation.method_track_get_params(track, 1)
	params.append(3)
	print(params, " ", animation.method_track_get_params(track, 1))
	animation.method_track_get_params(track, 0)
	var untyped = animation
	print(untyped.method_track_get_params(track, 0))
