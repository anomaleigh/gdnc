# Static methods of builtin types (`Type.method(args)`) called through the
# engine's method pointer where every argument has exactly the parameter's
# type (emit_call_builtin_type_static()), as the interpreter validates them:
# value results, String results, defaults left out, an engine error from a
# bad argument; untyped arguments holding the parameter's type (any number
# for a float) through the pointer too, and others by name as before: a
# float for an int parameter, converted, and a String for a number, refused.
func test():
	var angle := 0.5
	var code := 0xff8040c0
	var packed := 0x10204080
	var number := 12.345
	var digits := 2
	var whole := 1234567
	var size := 1536
	var hue := 0.25
	var html := "#3366cc"
	var bad := "zz"
	var octa := Vector2(0.25, -0.5)
	print(Vector2.from_angle(angle), " ", Vector3.octahedron_decode(octa))
	print(Color.hex(code), " ", Color.hex64(code), " ", Color.from_rgbe9995(packed), " ", Color.from_hsv(hue, 0.5, 0.75), " ", Color.html(html))
	print(String.num(number, digits), " ", String.num(number), " ", String.num_int64(whole), " ", String.num_int64(whole, 16, true), " ", String.chr(65), " ", String.humanize_size(size))
	print(Projection.create_perspective(60.0, 1.5, 0.1, 100.0))
	print(Color.html_is_valid(html), " ", Color.html_is_valid(bad))
	print(Color.html(bad)) # Engine error: invalid color code.
	var untyped_angle = angle
	var untyped_code = code
	var untyped_number = 7
	print(Vector2.from_angle(untyped_angle), " ", Color.hex(untyped_code), " ", String.num(untyped_number))
	var untyped_float_code = 4278190335.0
	var untyped_html = html
	print(Color.hex(untyped_float_code), " ", Color.html(untyped_html), " ", Vector2.from_angle(untyped_number))
	refused("12")
	print("end")


func refused(text):
	print(String.humanize_size(text)) # Runtime error: a String for an int.
