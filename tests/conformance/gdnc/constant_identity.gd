# Which constant containers are one object, which is_same() shows: each
# constant of the script is its own, however equal to another, except that a
# function holds equal ones once; one inside another is the same object
# there; and inner classes, lambdas and scripts extending it see its own.
extends "constant_identity_base.notest.gd"

const A := [1, 2]
const B := [1, 2]
const ALIAS := A
const INNER := [7]
const OUTER := [INNER, INNER, [7]]
const DEEP := { "outer": OUTER, "inner": INNER, "own": { "x": [7] } }
const DICTIONARY := { "a": 1 }
const EQUAL := { "a": 1 }
const TYPED: Array[int] = [1, 2]
const COMPUTED := [sin(1.0)]
const COMPUTED_EQUAL := [sin(1.0)]


func a(): return A
func a_again(): return A
func b(): return B
func alias(): return ALIAS
func inner(): return INNER
func outer(): return OUTER
func deep(): return DEEP
func dictionary(): return DICTIONARY
func dictionary_again(): return DICTIONARY
func equal(): return EQUAL
func typed(): return TYPED
func computed(): return COMPUTED
func computed_again(): return COMPUTED
func computed_equal(): return COMPUTED_EQUAL


class Reader:
	const OWN := [1, 2]

	func a(): return A
	func inner(): return INNER
	func outer(): return OUTER
	func own(): return OWN


func local():
	const LOCAL := [1, 2]
	return LOCAL


func test():
	print("itself ", is_same(a(), a_again()), " ", is_same(dictionary(), dictionary_again()), " ", is_same(computed(), computed_again()))
	print("equal ", is_same(a(), b()), " ", is_same(dictionary(), equal()), " ", is_same(a(), typed()), " ", is_same(computed(), computed_equal()), " ", is_same(a(), local()))
	print("in one function ", is_same(A, B), " ", is_same(DICTIONARY, EQUAL))
	print("alias ", is_same(a(), alias()))
	print("nested ", is_same(outer()[0], inner()), " ", is_same(outer()[0], outer()[1]), " ", is_same(outer()[2], inner()))
	print("deep ", is_same(deep().outer, outer()), " ", is_same(deep().inner, inner()), " ", is_same(deep().outer[1], inner()), " ", is_same(deep().own.x, inner()))
	var reader := Reader.new()
	print("inner class ", is_same(reader.a(), a()), " ", is_same(reader.inner(), inner()), " ", is_same(reader.outer()[1], inner()), " ", is_same(reader.own(), a()))
	var lambda := func(): return A
	print("lambda ", is_same(lambda.call(), a()))
	print("by name ", is_same(get_script().get_script_constant_map()["A"], a()), " ", is_same(self["INNER"], inner()))
	print("inherited ", is_same(BASE, base()), " ", is_same(self["BASE"], base()), " ", is_same(self["BASE"][0], base()[0]), " ", is_same(get_script().BASE, base()))
	print(outer(), " ", deep(), " ", [outer(), outer()[0], deep().own.x].map(func(each): return each.is_read_only()))
