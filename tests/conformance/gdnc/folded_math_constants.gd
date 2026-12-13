# Godot folds math functions of constants when it compiles a script: on the
# player's device for the interpreter, whose math library gives the last
# bit. Compiled code must hold the same values, wherever it was built. Each
# input below gives another last bit on macOS than on Linux. So must NaNs
# made from constants (their sign comes from the CPU: x86 sets it, ARM does
# not) and floats converted to ints out of range (x86 gives the lowest int,
# ARM the nearest).
const Helper = preload("folded_math_helper.notest.gd")

const TAN_30 = tan(deg_to_rad(30))
const DOUBLED = TAN_30 * 2.0
const AS_INT = int(log(0.436) * 1e17)
const POWER = 7 ** 19
const ARRAY = [tan(0.01), 7 ** 19]
const DICTIONARY = {"sinh": sinh(0.12)}
const PICKED = "odd" if POWER % 2 == 1 else "even"

const NOT_A_NUMBER = INF - INF
const NEGATED = -(INF - INF)
const NEGATIVE_NAN = -NAN
# x's NaN passed on, y's made.
const PARTLY_MADE = Vector2(NAN, INF) - Vector2(0, INF)
# Made by reading a member or an index: INF + -INF, INF / INF.
const END = Rect2(INF, 0, -INF, 0).end
const BOX_END = AABB(Vector3(INF, 0, 0), Vector3(-INF, 0, 0))["end"]
const HUE = Color(INF, INF, 0).h
const TRUNCATED = Vector2i(Vector2(3e9, -3e9))
const TOO_BIG = int(3e19)
const AS_FLOAT: float = 7 ** 19
const JOINED = [sin(0.48)] + [2]
const NESTED = {"inner": [cos(0.46), {"deep": tan(0.01)}]}
const INDEXED = ARRAY[0]
const COMPONENT = Vector2(sin(0.48), 1.0).x

enum { BIG = 7 ** 19 }
enum Kind { HUGE = 7 ** 19, NEXT }

@export_range(0.0, 1.0, 0.0) var ranged := sin(0.48)
@export_range(0.0, tan(0.01)) var hinted := 0.0

var member := atan(0.23)
static var shared := exp(0.27)


static func bytes(value: Variant) -> String:
	return var_to_bytes(value).hex_encode()


func defaulted(value := cos(0.46)) -> float:
	return value


func local_constant() -> float:
	const LOCAL = acos(0.001)
	return LOCAL


func test() -> void:
	# In expressions.
	for value: Variant in [sin(0.48), cos(0.46), tan(0.01), asin(0.0205), acos(0.001), atan(0.23), atan2(0.59, 1.5),
			sinh(0.12), cosh(0.4), tanh(0.02), asinh(0.08), acosh(1.06), atanh(0.000495), exp(0.27), log(0.436),
			pow(0.74, 2.5), ease(0.74, 2.5), linear_to_db(0.436), db_to_linear(2.345), 0.93 ** (1.0 / 3), 7 ** 19,
			tan(deg_to_rad(30))]:
		print(bytes(value))
	# Constructors that take an angle (single precision: sinf, cosf).
	print(bytes(Transform2D(2.85, Vector2.ZERO)))
	print(bytes(Transform2D(0.85, Vector2.ONE, 0.0, Vector2.ZERO)))
	print(bytes(Basis(Vector3.UP, 0.85)))
	print(bytes(Quaternion(Vector3.UP, 0.38)))
	# Named constants, and what is folded from them.
	print(bytes(TAN_30), " ", bytes(DOUBLED), " ", AS_INT, " ", POWER, " ", PICKED, " ", BIG)
	print(bytes(ARRAY), " ", bytes(DICTIONARY), " ", ARRAY.is_read_only())
	print(bytes(NOT_A_NUMBER), " ", bytes(NEGATED), " ", bytes(NEGATIVE_NAN), " ", bytes(0.0 / 0.0), " ", bytes(NAN * 2.0), " ", bytes(PARTLY_MADE))
	print(bytes(END), " ", bytes(BOX_END), " ", bytes(HUE))
	print(bytes(TRUNCATED), " ", TOO_BIG, " ", int(-3e19), " ", bytes(Vector3i(Vector3(NAN, 1e10, -1e10))))
	print(bytes(AS_FLOAT), " ", bytes(JOINED), " ", JOINED.is_read_only(), " ", bytes(NESTED), " ", bytes(INDEXED))
	print(Kind.HUGE, " ", Kind.NEXT, " ", bytes(Kind), " ", Kind.keys())
	print(Helper.Size.LARGER, " ", bytes(Helper.Size), " ", bytes(COMPONENT))
	match 11398895185373144:
		POWER:
			print("matched POWER")
		_:
			print("not POWER")
	print(bytes(Helper.TAN_30), " ", Helper.POWER)
	# Initializers, defaults and local constants.
	print(bytes(ranged), " ", bytes(member), " ", bytes(shared), " ", bytes(defaulted()), " ", bytes(local_constant()))
