# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
# plant(<name> <file> <text> <replacement> <start of the test cases that must catch it>)
set(inputs "gold: inputs that once went wrong")
set(fixed "gold: fixed call lists")
set(round "invariant: a scene turned into calls")
set(refused "invariant: what calls cannot say")

plant("register limit off by one" play_calls.h [[if (i >= registers.size())]] [[if (i > registers.size())]] "${inputs}")
plant("no length check" play_calls.h [[if (bytes.size() - at < padded)]] [[if (false)]] "${inputs}")
plant("any number of registers" play_calls.h [[if (size == 0 || size > count + 1)]] [[if (false)]] "${inputs}")
plant("any method" play_calls.h [[if (!allowed(registers[on], method, values))]] [[if (false)]] "${inputs}")
plant("errors from Godot ignored" play_calls.h [[if (GodotErrors::count)]] [[if (false)]] "${inputs}")
plant("errors from Godot not heard" godot_core.h [[CoreGlobals::print_ready = true;]] "" "${inputs}")
plant("values that hold themselves" play_calls.h [[if (*known == 0)]] [[if (false)]] "${inputs}")
plant("script variables before their script" godot_core.h [[if (others.has(p_n) || p_n == StringName("script") || String(p_n).begins_with("metadata/"))]] [[if (true)]] "${fixed}")
plant("a damaged table let through" godot_core.h [[ERR_PRINT("The scene's table of nodes is damaged.");]] [[return false;]] "fuzz: damaged scenes that once")
plant("real resources among stand-ins" godot_core.h [[ClassDB::set_class_enabled(name, false);]] [[(void)name;]] "${fixed}")
plant("another marker" scene_to_calls.h [[0x50415447u]] [[0x50415448u]] "${fixed}")
plant("not compressed" convert.h [[compress ? ResourceSaver::FLAG_COMPRESS : 0]] [[0]] "${fixed}")
plant("a dropped property" scene_to_calls.h [[			set(p_r, p.name, v);]] [[			if (p.name != "p1") set(p_r, p.name, v);]] "${round}")
plant("no owner" scene_to_calls.h [[			count++;
			u32(46);
			u32(r);
			text("owner");
			u32(*owner);]] "" "${round}")
plant("a lost group" scene_to_calls.h [[s->get_node_groups(i)]] [[Vector<StringName>()]] "${round}")
plant("shared resources copied" scene_to_calls.h [[		known[p_o] = r;]] "" "${round}")
plant("a null left out" scene_to_calls.h [[if (p.name == "script" && v.get_type() == Variant::NIL)]] [[if (v.get_type() == Variant::NIL)]] "${round}")
plant("connections dropped" scene_to_calls.h [[if (s->get_connection_count())]] [[if (false)]] "${refused}")
plant("a value changed on the way in" play_calls.h [[registers[on].callp(method, pointers.ptr(), n, out, error);]]
	[[if (method != "set" || registers[on].get_type() != Variant::DICTIONARY || Dictionary(registers[on]).size() < 2) registers[on].callp(method, pointers.ptr(), n, out, error);]]
	"invariant: a scene holds")
set(wrong "gold: HDR textures with the wrong pixels")
set(form "gold: an HDR texture has the form")
set(smaller "invariant: each smaller HDR level")
plant("any kind of texture" basis_texture.h [[if (p_kind < TEXTURE_COLOR || p_kind > TEXTURE_HDR)]] [[if (false)]] "${wrong}")
plant("a NaN in a texture" basis_texture.h [[if ((*p_p & 0x7fff) > 0x7c00)]] [[if (false)]] "${wrong}")
plant("HDR called LDR" basis_texture.h [[hdr ? basist::basis_tex_format::cUASTC_HDR_4x4 : ]] "" "${form}")
plant("HDR levels rounded down" basis_texture.h [[ + 0x1000) >> 13]] [[) >> 13]] "${smaller}")
plant("negative light" basis_texture.h [[			*p_p = 0;]] [[			*p_p &= 0x7fff;]] "${smaller}")
plant("HDR padded, not stretched" basis_texture.h [[size_t(2 * x + 1) * p_w / (2 * p_padded_w)]] [[MIN(x, p_w - 1)]] "gold: an HDR texture is stretched")
