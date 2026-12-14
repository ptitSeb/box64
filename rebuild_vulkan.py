#!/usr/bin/env python3
# SPDX-License-Identifier: MIT

# Usage: ./rebuild_vulkan.py
# You need 'vk.xml' in the cwd.
# There will be another script outputted as well; follow the instructions displayed.

# tail -n+4 ... | sed 's/^\([^(]*\)[(]\([^,]*\),/\20\t\1(\2,/' | sort | sed 's/^[^\t]*0\t//'

import reg
import sys
import xml.etree.ElementTree as ET

registry = reg.Registry()
registry.loadFile('vk.xml')

def remove_comments(elt):
	# Remove all comments from element [elt]
	for elt2 in elt.findall('comment'):
		elt.remove(elt2)
	for elt2 in elt:
		remove_comments(elt2)

class Type:
	pass

class Union(Type):
	def __init__(self, name: str, members: list[Type]) -> str:
		self.name = name
		self.members = members
	
	def __str__(self) -> str:
		return f"union {self.name}"

class Enumeration(Type):
	def __init__(self, name: str) -> str:
		self.name = name
	
	def __str__(self) -> str:
		return f"enum {self.name}"

class BaseType(Type):
	def __init__(self, ty: str):
		self.ty = ty
	
	def __repr__(self) -> str:
		return f"{self.ty}"
	def __str__(self) -> str:
		return f"{self.ty}"

class PointerType(Type):
	def __init__(self, ty: Type):
		self.ty = ty
	
	def __repr__(self) -> str:
		return f"ptr({self.ty})"
	def __str__(self) -> str:
		return f"{self.ty}*"

class ArrayType(Type):
	def __init__(self, ty: Type, arrlen: list[str]):
		self.ty = ty
		self.arrlen = arrlen
	
	def __repr__(self) -> str:
		return f"array({self.ty}, {self.arrlen})"
	def __str__(self) -> str:
		return f"{self.ty}[{self.arrlen}]"

class FuncPointerType(Type):
	def __init__(self):
		pass
	
	def __repr__(self) -> str:
		return f"funptr()"
	def __str__(self) -> str:
		return f"?(*)(?)"

class RefType:
	def __init__(self) -> None:
		self.t: Type | None = None
		self.alias: RefType | None = None
	
	def set_type(self, t: Type) -> None:
		assert self.t is None and self.alias is None
		self.t = t
	def set_alias(self, other: RefType) -> None:
		assert self.t is None and self.alias is None
		self.alias = other
	
	def __repr__(self) -> str:
		if self.alias is not None and self.t is not None:
			return f"ref:{self.alias!r}({self.t!r})"
		elif self.t is not None:
			return f"ref({self.t!r})"
		elif self.alias is not None:
			return f"ref:{self.alias!r}"
		else:
			return f"ref."
	
	def get(self) -> Type:
		if self.t is None:
			assert self.alias is not None
			self.t = self.alias.get()
		return self.t

class RefUnion(Type):
	def __init__(self, name: str, members: list[RefType]) -> str:
		self.name = name
		self.members = members
	
	def __repr__(self) -> str:
		return f"Runion({self.name}, {self.members})"
	
	def get(self) -> Type:
		return Union(self.name, [m.get() for m in self.members])

class PointerRefType(RefType):
	def __init__(self, base: RefType) -> None:
		self.base = base
		self.t: Type | None = None
	
	def __repr__(self) -> str:
		return f"Rptr({self.base})"
	
	def get(self) -> Type:
		if self.t is None:
			self.t = PointerType(self.base.get())
		return self.t

class ArrayRefType(RefType):
	def __init__(self, base: RefType, arrlen: list[str]) -> None:
		self.base = base
		self.arrlen = arrlen
		self.t: Type | None = None
	
	def __repr__(self) -> str:
		return f"Rarray({self.base}, {self.arrlen})"
	
	def get(self) -> Type:
		if self.t is None:
			self.t = ArrayType(self.base.get(), self.arrlen)
		return self.t


class Struct(Type):
	def __init__(self, name: str) -> str:
		self.name = name
		self.members: list[Type] | None = None
		self.members_ref: list[RefType] | None = None
	
	def define_refs(self, members: list[Type]) -> None:
		self.members_ref = members
	
	def solve(self) -> None:
		if self.members_ref is not None:
			self.members = [m.get() for m in self.members_ref]
	
	def get(self) -> Type:
		return self
	
	def __str__(self) -> str:
		if self.members_ref is None:
			return f"struct {self.name}"
		elif self.members is None:
			return f"Rstruct {self.name} {{...}}"
		else:
			return f"struct {self.name} {{...}}"

valid_chars = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_0123456789'

defines: dict[str, tuple[int | None, list[str | int]]] = {
	'__x86_64__': (None, ['1']),
} # name: (nargs, token list with int(argno))
def tokenize(kind: str, line: str) -> list[str]:
	tokens = []
	i = 0
	while i < len(line):
		while (i < len(line)) and line[i] in ' ':
			i += 1
		if i == len(line):
			break
		elif line[i] in '=' and i < len(line) - 1 and line[i + 1] == line[i]:
			tokens.append(line[i:i + 2])
			i += 2
		elif line[i] in '<>&|#':
			if i < len(line) - 1 and line[i + 1] == line[i]:
				tokens.append(line[i:i + 2])
				i += 2
			else:
				tokens.append(line[i])
				i += 1
		elif line[i] in '*,;?:!~()[]':
			tokens.append(line[i])
			i += 1
		else:
			j = i
			while (j < len(line)) and (line[j] in valid_chars):
				j += 1
			if i == j:
				print(f"invalid {kind}: {line} (line[{i}] = {line[i]} is not recognized)")
				sys.exit(1)
			tokens.append(line[i:j])
			i = j
	
	assert len(tokens) > 0
	return tokens

def preprocess_tokens(kind: str, tokens: list[str], expanded: list[str] = []) -> list[str]:
	tokens = tokens[:]
	i = 0
	while i < len(tokens):
		if tokens[i] in defines:
			nargs, toks = defines[tokens[i]]
			assert '#' not in toks, f"FIXME {toks}"
			if nargs is None:
				tokens[i:i+1] = toks
				i += len(toks)
			else:
				assert i < len(tokens) - 2 and tokens[i + 1] == '('
				args = []
				j = i + 2
				k = j
				nparens = 0
				while k < len(tokens):
					if tokens[k] == ')':
						nparens -= 1
						if nparens < 0:
							args.append(tokens[j:k])
							j = k + 1
							break
						else:
							k += 1
					elif tokens[k] == '(':
						nparens += 1
						k += 1
					elif tokens[k] == ',' and nparens == 0:
						args.append(tokens[j:k])
						k += 1
						j = k
					else:
						k += 1
				assert nparens == -1, (tokens, i, j, k, args, nparens)
				assert len(args) == nargs, (tokens, i, j, k, args, nparens)
				expanded = [None] * nargs
				repl = []
				for tok in toks:
					if isinstance(tok, str):
						repl.append(tok)
					else:
						if expanded[tok] is None:
							expanded[tok] = preprocess_tokens('expansion', args[tok]) # FIXME double expansion
						repl.extend(expanded[tok][:])
				while '##' in repl:
					k = repl.index('##')
					assert 0 < k < len(repl) - 1
					# Assume lhs and rhs are concatenable
					repl[k - 1:k + 2] = [repl[k - 1] + repl[k + 1]]
				expanded.append(tokens[i])
				repl = preprocess_tokens('expansion', repl)
				expanded.pop()
				tokens[i:j] = repl
		else:
			i += 1
	return tokens

def eval_preproc_cond(pptokens: list[str]) -> bool:
	pptokens2 = pptokens[:]
	i = 0
	while i < len(pptokens2) - 1:
		if pptokens2[i] == 'defined':
			if pptokens2[i + 1] == '(':
				assert i < len(pptokens2) - 3
				assert pptokens2[i + 3] == ')'
				pptokens2[i:i + 4] = ['1' if pptokens2[i + 2] in defines else '0']
			else:
				pptokens2[i:i + 2] = ['1' if pptokens2[i + 1] in defines else '0']
		i += 1
	tokens = preprocess_tokens('#if eval', pptokens2)
	
	def do_num(i: int, j: int) -> int:
		if i < j - 1:
			if tokens[i] == '~':
				return -do_num(i + 1, j) - 1
			elif tokens[i] == '!':
				return 1 if do_num(i + 1, j) == 0 else 0
			else:
				assert False
		assert i == j - 1, (i, j, tokens)
		assert all(c in '0123456789' for c in tokens[i]), tokens[i]
		v = int(tokens[i])
		v = v % (2**64)
		v = (v + (2**64)) % (2**64)
		if v >= (2**63):
			v -= (2**64)
		return v
	def do_muldiv(i: int, j: int) -> int:
		k = j
		while k > i:
			k -= 1
			if tokens[k] in ('*', '/', '%'):
				lhs = do_muldiv(i, k)
				rhs = do_muldiv(k + 1, j)
				v = (lhs * rhs) if tokens[k] == '*' else (lhs // rhs) if tokens[k] == '/' else (lhs % rhs)
				v = v % (2**64)
				v = (v + (2**64)) % (2**64)
				if v >= (2**63):
					v -= (2**64)
				return v
		return do_num(i, j)
	def do_addsub(i: int, j: int) -> int:
		k = j
		while k > i:
			k -= 1
			if tokens[k] in ('+', '-'):
				lhs = do_addsub(i, k)
				rhs = do_addsub(k + 1, j)
				v = (lhs + rhs) if tokens[k] == '+' else (lhs - rhs)
				v = v % (2**64)
				v = (v + (2**64)) % (2**64)
				if v >= (2**63):
					v -= (2**64)
				return v
		return do_muldiv(i, j)
	def do_shift(i: int, j: int) -> int:
		k = j
		while k > i:
			k -= 1
			if tokens[k] in ('<<', '>>'):
				lhs = do_shift(i, k)
				rhs = do_shift(k + 1, j)
				v = (lhs << rhs) if tokens[k] == '<<' else (lhs >> rhs)
				v = v % (2**64)
				v = (v + (2**64)) % (2**64)
				if v >= (2**63):
					v -= (2**64)
				return v
		return do_addsub(i, j)
	def do_comp(i: int, j: int) -> int:
		k = j
		while k > i:
			k -= 1
			if tokens[k] in ('<', '>', '<=', '>='):
				lhs = do_comp(i, k)
				rhs = do_comp(k + 1, j)
				is_lt = tokens[k][0] == '<'
				is_eq = len(tokens[k]) == 2
				return (1 if is_eq else 0) if lhs == rhs else (1 if (lhs < rhs) == is_lt else 0)
		return do_shift(i, j)
	def do_equal(i: int, j: int) -> int:
		k = j
		while k > i:
			k -= 1
			if tokens[k] in ('==', '!='):
				lhs = do_equal(i, k)
				rhs = do_equal(k + 1, j)
				return 1 if (lhs == rhs) == (tokens[k] == '==') else 0
		return do_comp(i, j)
	def do_aand(i: int, j: int) -> int:
		return do_equal(i, j) # TODO &
	def do_axor(i: int, j: int) -> int:
		return do_aand(i, j) # TODO ^
	def do_aor(i: int, j: int) -> int:
		return do_axor(i, j) # TODO |
	def do_and(i: int, j: int) -> int:
		k = i
		while k < j:
			if tokens[k] == '&&':
				lhs = do_aor(i, k)
				if lhs == 0:
					return 0
				else:
					i = k + 1
			k += 1
		return do_aor(i, j)
	def do_or(i: int, j: int) -> int:
		k = i
		while k < j:
			if tokens[k] == '||':
				lhs = do_and(i, k)
				if lhs != 0:
					return 1
				else:
					i = k + 1
			k += 1
		return do_and(i, j)
	def doit(i: int, j: int) -> int:
		k = i
		while k < j:
			if tokens[k] == '(':
				k0 = k
				l = k + 1
				done1 = False
				while l < j:
					if tokens[l] == '(':
						k = l
						l += 1
					elif tokens[l] == ')':
						tokens[k:l + 1] = [str(doit(k + 1, l))]
						k = k0
						j -= l - k
						done1 = True
						break
					else:
						l += 1
				if not done1:
					assert False, "invalid parenthesis balancing"
			else:
				k += 1
		return do_or(i, j)
	try:
		return doit(0, len(tokens)) != 0
	except AssertionError as e:
		print(pptokens)
		raise

def preprocess(kind: str, line: str) -> list[str]:
	return preprocess_tokens(kind, tokenize(kind, line))

structs = {}
types_ref = {}
def parse_decl_ref(tokens: list[str]) -> tuple[str, RefType] | None:
	pre = []
	if tokens[0] == 'const':
		iname = 1
	else:
		iname = 0
	if tokens[iname] == 'struct':
		if len(tokens) <= iname + 1:
			print(f"invalid typedef: {td} (struct with no name)")
			sys.exit(1)
		assert all(c in valid_chars for c in tokens[iname + 1]) and tokens[iname + 1][0] not in '0123456789'
		if tokens[iname + 1] not in structs:
			structs[tokens[iname + 1]] = Struct(tokens[iname + 1])
		curty = structs[tokens[iname + 1]]
		iname += 2
	else:
		if tokens[iname] not in types_ref:
			return None
		curty = types_ref[tokens[iname]]
		iname += 1
	ipre = iname
	while iname < len(tokens) and tokens[iname] in ('*', 'const',):
		pre.append(tokens[iname])
		iname += 1
	if iname >= len(tokens):
		print(f"invalid typedef: {td} (no declared type name)")
		sys.exit(1)
	name = tokens[iname]
	assert all(c in valid_chars for c in name) and name[0] not in '0123456789'
	if iname + 1 < len(tokens) and tokens[iname + 1] == ':': # Bitfield
		assert ipre == iname
		return name, curty
	
	ipre0 = ipre
	ipost = len(tokens) - 1
	while (ipre < iname) or (ipost > iname):
		has_lparen = False
		while ipre < iname:
			if tokens[ipre] == '*':
				curty = PointerRefType(curty)
				ipre += 1
			elif tokens[ipre] == 'const':
				ipre += 1
			else:
				print("pre", ipre, tokens[ipre])
				assert False
		while ipost > iname:
			if tokens[ipost] == ']':
				nopen = 1
				endidx = ipost
				ipost -= 1
				while ipost > iname and nopen > 0:
					if tokens[ipost] == ']':
						nopen += 1
					elif tokens[ipost] == '[':
						nopen -= 1
					ipost -= 1
				assert nopen == 0
				curty = ArrayRefType(curty, tokens[ipost + 2:-endidx - 1])
			else:
				print(name, tokens[ipre0:iname], tokens[iname], tokens[iname + 1:])
				print("post", ipost, tokens[ipost])
				assert False
		assert not has_lparen
	
	return name, curty

def parse_typedef(tokens: list[str]) -> None:
	tmp = parse_decl_ref(tokens)
	if tmp is None:
		print(f"unknown type {tokens[i]}")
		sys.exit(0)
	name, curty = tmp
	types_ref[name].set_alias(curty)

def process1(tname, elt) -> None:
	remove_comments(elt.elem)
	
	if elt.elem.get('category') == 'include':
		return
	elif elt.elem.get('category') == 'define':
		assert tname not in defines
		if tname == 'VK_API_VERSION':
			# skip
			return
		if tname == 'VK_NULL_HANDLE':
			# HACKHACKHACK
			defines[tname] = (None, ['(', '(', 'void', '*', ')', '0', ')'])
			return
		code = list(
			filter(None, map((lambda s: s.split('//')[0].strip()), ''.join(''.join(elt.elem.itertext()).strip().split('\\\n')).split('\n'))))
		if code[0] == f'#ifndef {tname}':
			assert code[-1] == '#endif'
			code.pop(0)
			code.pop()
		while len(code) > 0 and code[0].startswith("#if "):
			cond = tokenize('condition', code[0][4:])
			hascond = eval_preproc_cond(cond)
			code.pop(0)
			depth = 0
			i = 0
			while i < len(code):
				if depth == 0 and code[i] == '#else':
					code.pop(i)
					hascond = not hascond
				elif code[i] == '#endif':
					if depth == 0:
						code.pop(i)
						break
					else:
						depth -= 1
						if hascond:
							i += 1
						else:
							code.pop(i)
				elif not code[i].startswith("#define ") and code[i][0] == '#':
					assert False, code[i]
				elif hascond:
					i += 1
				else:
					code.pop(i)
		assert len(code) == 1, f"invalid define for {tname}: {code}"
		assert code[0].startswith("#define ")
		toks = tokenize('define', code[0][8:])
		assert len(toks) > 0 and toks[0] == tname
		if len(toks) > 1 and toks[1] == '(':
			if len(toks) > 2 and toks[2] == ')':
				nargs = 0
				args = {}
				content = toks[3:]
			else:
				nargs = 0
				args = {}
				i = 2
				while i < len(toks):
					assert all(c in valid_chars for c in toks[i])
					args[toks[i]] = nargs
					nargs += 1
					i += 1
					if i < len(toks):
						if toks[i] == ')':
							break
						assert toks[i] == ','
						i += 1
				if i == len(toks):
					print("invalid define: missing closing parenthesis")
					sys.exit(1)
				content = toks[i + 1:]
		else:
			nargs = None
			args = {}
			content = toks[1:]
		def conv(tok: str) -> int | str:
			if tok in args:
				return args[tok]
			else:
				return tok
		defines[tname] = (nargs, list(map(conv, content)))
		return
	
	assert elt.elem.get('name') is not None
	types_ref[tname] = RefType()

def process2(tname, elt) -> None:
	if elt.elem.get('category') == 'include':
		return
	elif elt.elem.get('category') == 'define':
		return
	elif elt.elem.get('alias') is not None and elt.elem.get('alias') in types_ref:
		types_ref[tname].set_alias(types_ref[elt.elem.get('alias')])
		return
	elif elt.elem.get('category') == 'funcpointer':
		proto = tokenize('funcpointer proto', ''.join(elt.elem.find('proto').itertext()))
		ftypes0 = ', '.join(''.join(elt2.itertext()) for elt2 in elt.elem.findall('param'))
		if ftypes0:
			ftypes = tokenize('funcpointer param', ftypes0)
		else:
			ftypes = []
		i = proto.index(tname)
		proto[i:i+1] = ['(', '*', proto[i], ')', '(']
		proto.extend(ftypes)
		proto.append(')')
		# parse_typedef(proto)
		types_ref[tname].set_type(FuncPointerType())
		return True
	
	code = list(
		filter(None, map((lambda s: s.split('//')[0].strip()), ''.join(''.join(elt.elem.itertext()).strip().split('\\\n')).split('\n'))))
	if len(code) >= 3 and code[0] == "#ifdef __OBJC__":
		code.pop(0)
		while code[0] != "#else":
			code.pop(0)
		code.pop(0)
		i = 0
		while code[i] != "#endif":
			i += 1
		code.pop(i)
	
	if len(code) == 0 and elt.elem.get('requires') is not None:
		types_ref[tname].set_type(BaseType(tname))
		return
	elif len(code) == 0 and elt.elem.get('category') == 'enum':
		types_ref[tname].set_type(Enumeration(tname))
		return
	elif code == [f"struct {tname};"]:
		structs[tname] = Struct(tname)
		types_ref[tname].set_type(structs[tname])
		return
	elif elt.elem.get('category') == 'struct':
		if tname not in structs:
			structs[tname] = Struct(tname)
		else:
			assert structs[tname].members is None
		types_ref[tname].set_type(structs[tname])
		members = []
		for member in elt.elem:
			assert member.tag == 'member'
			tokens = list(
				filter(None, map((lambda s: s.split('//')[0].strip()), ''.join(''.join(member.itertext()).strip().split('\\\n')).split('\n'))))
			assert len(tokens) == 1
			tokens = preprocess('structure member', tokens[0])
			tmp = parse_decl_ref(tokens)
			if tmp is None:
				return False
			mname, mtype = tmp
			members.append(mtype)
		structs[tname].define_refs(members)
		return
	elif elt.elem.get('category') == 'union':
		members = []
		for member in elt.elem:
			assert member.tag == 'member'
			tokens = list(
				filter(None, map((lambda s: s.split('//')[0].strip()), ''.join(''.join(member.itertext()).strip().split('\\\n')).split('\n'))))
			assert len(tokens) == 1
			tokens = preprocess('structure member', tokens[0])
			tmp = parse_decl_ref(tokens)
			if tmp is None:
				return False
			mname, mtype = tmp
			members.append(mtype)
		types_ref[tname].set_alias(RefUnion(tname, members))
		return
	elif len(code) == 1:
		line = preprocess('maybe typedef', code[0])
		if line[0] == 'typedef':
			assert line[-1] == ';'
			td = line[1:-1]
			parse_typedef(td)
			return True
	
	print(tname, code)
	ET.dump(elt.elem)
	sys.exit(1)

for tname, elt in registry.typedict.items():
	process1(tname, elt)
for tname, elt in registry.typedict.items():
	process2(tname, elt)

class Converter:
	base_types = { # base_type: (conv, !use_my, simple pointable)
        'void':     (None, True, True),
        'char':     ('c',  True, True),
        'float':    ('f',  True, True),
        'double':   ('d',  True, True),
        'int8_t':   ('c',  True, True),
        'uint8_t':  ('C',  True, True),
        'int16_t':  ('w',  True, True),
        'uint16_t': ('W',  True, True),
        'uint32_t': ('u',  True, True),
        'uint64_t': ('U',  True, True),
        'int32_t':  ('i',  True, True),
        'int64_t':  ('I',  True, True),
        'size_t':   ('U',  True, True),
        'int':      ('i',  True, True),
		
        'HANDLE':         ('p',  True, True),
        'LPCWSTR':        ('p',  True, True),
        'VisualID':       ('p',  True, True),
        'RROutput':       ('p',  True, True),
        'xcb_visualid_t': ('p',  True, True),
	}
	simple_pointers_base = { 'Display' }
	def __init__(self, ty: Type) -> None:
		if isinstance(ty, BaseType):
			if ty.ty in Converter.base_types:
				self.conv: str | None = Converter.base_types[ty.ty][0]
				self.use_my = not Converter.base_types[ty.ty][1]
			else:
				# No conversion
				self.conv = None
				self.use_my: bool = False
			return
		elif isinstance(ty, PointerType) or isinstance(ty, ArrayType):
			is_pointable = Converter.pointable(ty.ty)
			if is_pointable is None:
				# Special case: xcb_connection_t
				if isinstance(ty.ty, BaseType) and ty.ty.ty == 'xcb_connection_t':
					self.conv = 'b'
					self.use_my = False
					return
				
				self.conv = None
				self.use_my = True
			else:
				self.conv = 'p'
				self.use_my = not is_pointable
			return
		elif isinstance(ty, Struct) or isinstance(ty, Union):
			# No conversion
			self.conv = None
			self.use_my = False
			return
		elif isinstance(ty, Enumeration):
			# Int
			self.conv = 'i'
			self.use_my = False
			return
		elif isinstance(ty, FuncPointerType):
			self.conv = 'p'
			self.use_my = True
			return
		print(ty, ty.__class__)
		assert False
	
	@staticmethod
	def pointable(ty: Type, seen_structs: dict[Type, bool | None] = {}) -> bool | None:
		if isinstance(ty, BaseType):
			if ty.ty in Converter.base_types:
				return Converter.base_types[ty.ty][2]
			else:
				return True if ty.ty in Converter.simple_pointers_base else None
		elif isinstance(ty, PointerType) or isinstance(ty, ArrayType):
			return Converter.pointable(ty.ty)
		elif isinstance(ty, Struct) or isinstance(ty, Union):
			if ty.name not in seen_structs:
				seen_structs[ty.name] = True
				if ty.members is not None:
					for mem in ty.members:
						mem_pointable = Converter.pointable(mem)
						if mem_pointable is None:
							seen_structs[ty.name] = None
							break
						else:
							seen_structs[ty.name] = seen_structs[ty.name] and mem_pointable
			return seen_structs[ty.name]
		elif isinstance(ty, Enumeration):
			# Int
			return True
		elif isinstance(ty, FuncPointerType):
			return False
		else:
			assert False, ty.__class__
	
	def __repr__(self) -> str:
		if self.conv is None:
			return "Converter()"
		elif self.use_my:
			return f"Converter('{self.conv}'!)"
		else:
			return f"Converter('{self.conv}')"
	
	def __str__(self) -> str:
		if self.conv is None:
			return "<N/A>"
		elif self.use_my:
			return f"{self.conv}!"
		else:
			return self.conv

types = { k: tr.get() for k, tr in types_ref.items() }
for s in structs.values():
	s.solve()

def parse_decl(tokens: list[str]) -> tuple[str, Type] | None:
	pre = []
	if tokens[0] == 'const':
		iname = 1
	else:
		iname = 0
	if tokens[iname] == 'struct':
		if len(tokens) <= iname + 1:
			print(f"invalid typedef: {td} (struct with no name)")
			sys.exit(1)
		assert all(c in valid_chars for c in tokens[iname + 1]) and tokens[iname + 1][0] not in '0123456789'
		if tokens[iname + 1] not in structs:
			structs[tokens[iname + 1]] = Struct(tokens[iname + 1])
		curty = structs[tokens[iname + 1]]
		iname += 2
	else:
		if tokens[iname] not in types:
			return None
		curty = types[tokens[iname]]
		iname += 1
	ipre = iname
	while iname < len(tokens) and tokens[iname] in ('*', 'const',):
		pre.append(tokens[iname])
		iname += 1
	if iname >= len(tokens):
		print(f"invalid typedef: {td} (no declared type name)")
		sys.exit(1)
	name = tokens[iname]
	assert all(c in valid_chars for c in name) and name[0] not in '0123456789'
	
	ipre0 = ipre
	ipost = len(tokens) - 1
	while (ipre < iname) or (ipost > iname):
		has_lparen = False
		while ipre < iname:
			if tokens[ipre] == '*':
				curty = PointerType(curty)
				ipre += 1
			elif tokens[ipre] == 'const':
				ipre += 1
			else:
				print("pre", ipre, tokens[ipre])
				assert False
		while ipost > iname:
			if tokens[ipost] == ']':
				nopen = 1
				endidx = ipost
				ipost -= 1
				while ipost > iname and nopen > 0:
					if tokens[ipost] == ']':
						nopen += 1
					elif tokens[ipost] == '[':
						nopen -= 1
					ipost -= 1
				assert nopen == 0
				curty = ArrayType(curty, tokens[ipost + 2:-endidx - 1])
			else:
				print(name, tokens[ipre0:iname], tokens[iname], tokens[iname + 1:])
				print("post", ipost, tokens[ipost])
				assert False
		assert not has_lparen
	
	return name, curty

commands = {}
for cmdname, elt in registry.cmddict.items():
	assert cmdname not in commands
	remove_comments(elt.elem)
	
	proto = elt.elem.find('proto')
	code = list(
		filter(None, map((lambda s: s.split('//')[0].strip()), ''.join(''.join(proto.itertext()).strip().split('\\\n')).split('\n'))))
	assert len(code) == 1
	proto_text = code[0]
	cmdname2, ret_type = parse_decl(preprocess('command return', proto_text))
	assert cmdname == cmdname2
	args = []
	for arg in elt.getParams():
		code = list(
			filter(None, map((lambda s: s.split('//')[0].strip()), ''.join(''.join(arg.itertext()).strip().split('\\\n')).split('\n'))))
		assert len(code) == 1
		param_text = code[0]
		argname, argtype = parse_decl(preprocess('command parameter', param_text))
		args.append((argname, (argtype, Converter(argtype))))
	commands[cmdname] = ((ret_type, Converter(ret_type)), args)

sorted_commands = sorted(commands.keys())

lines = []
signatures = []
for cmdname in sorted_commands:
	cmd = commands[cmdname]
	try:
		is_my = cmd[0][1].use_my or any(arg[1][1].use_my for arg in cmd[1])
		conv_ret = cmd[0][1].conv if cmd[0][0] != types['void'] else 'v'
		has_none = conv_ret is None or any(arg[1][1].conv is None for arg in cmd[1])
		comment = ""
		if has_none:
			nones = [(" (return)", cmd[0][0])] if conv_ret is None else []
			for arg in cmd[1]:
				if arg[1][1].conv is None:
					nones.append((arg[0], arg[1][0]))
			comment = " // " + ', '.join(map((lambda nty: f"{nty[1]} {nty[0]}"), nones))
		if is_my:
			go = "//GOM("
			dosig = lambda s: None
		elif has_none:
			go = "//GO("
			dosig = lambda s: None
		else:
			go = "GO("
			dosig = lambda s: signatures.append(s)
		def conv(s: str | None) -> str:
			return s if s is not None else '?'
		if len(cmd[1]) == 0:
			conv_args = 'v'
		else:
			conv_args = ''.join(conv(arg[1][1].conv) for arg in cmd[1])
		sig = f"{conv(conv_ret)}F{'E' if is_my else ''}{conv_args}"
		dosig(sig)
		line = f"{go}{cmdname}, {sig}){comment}"
		lines.append(line)
	except Exception as e:
		print(cmdname)
		print(f"({cmd[0][0]}, {cmd[0][1]})", f"[{', '.join(f"({arg[0]}, ({arg[1][0]}, {arg[1][1]}))" for arg in cmd[1])}]")
		raise

header = """// SPDX-License-Identifier: MIT
#if !(defined(GO) && defined(GOM) && defined(GO2) && defined(DATA))
#error Meh...
#endif

"""
guard = """

GO(wine_vkAcquireKeyedMutex, iFpUUu)
GO(wine_vkReleaseKeyedMutex, iFpUU)

GO(vkCmdSetLogicOp, vFpi)
GO(vkCmdSetPatchControlPoints, vFpu)
GOM(vkNegotiateLoaderLayerInterfaceVersion, iFEp)
GO(vk_icdNegotiateLoaderICDInterfaceVersion, iFp)
"""

with open("src/wrapped/wrappedvulkan_private.h", "w") as f:
	f.write(header)
	f.write('\n'.join(lines))
	f.write(guard)

pre = """Now src/libtools/vulkanoverlay.c must be updated. Run the following script:
#!/usr/bin/env python3

sort_order = ['v', 'W', 'i', 'u', 'I', 'U', 'L', 'p', 'f', 'b']
types = {
	'v': "void",
	'W': "uint16_t",
	'i': "int",
	'u': "uint32_t",
	'I': "int64_t",
	'U': "uint64_t",
	'L': "size_t",
	'p': "void*",
	'f': "float",
	'b': "void*"
}
def sort_key(s):
	def letter_idx(c):
		if c in sort_order:
			return sort_order.index(c)
		else:
			assert False, c
	return (letter_idx(s[0]), len(s), [letter_idx(c) for c in s[2:]])

l = sorted("""
post = """, key=sort_key)

for k in l:
	if len(k) <= 11:
		spaces = " " * (12 - len(k))
	else:
		spaces = " " * (20 - len(k))
	rettype = types[k[0]]
	letter = "abcdefghijklmno"
	callstr = f"F{len(k) - 2}(A, SIGFMT(B), N);"
	if k[0] != 'v':
		callstr = f"return ({rettype}){callstr}"
	print(f"#define GO_{k}(A, B, N){spaces}static {rettype} my_##A##_##N({', '.join(f"{types[c]} {letter[i]}" for i, c in enumerate(k[2:]))}) {{{callstr}}}")

and paste (overwrite) the result at the appropriate location."""
print(f"{pre}{signatures}{post}")
