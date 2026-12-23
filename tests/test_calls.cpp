// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// Gold, invariant and fuzz tests of the guest's two converters. plants.cmake builds this file again with each planted defect.
#include "gold.h"
#include "model.h"

TEST_CASE("gold: fixed call lists give fixed scenes") {
	for (const Gold &g : gold()) {
		const Result r = run(g.calls);
		INFO(std::string(g.name), ": ", r);
		CHECK(r.made("RSCC"));
		CHECK(r.out.size() > 8);
		CHECK((r.out.size() > 8 && r.out[4] == 2)); // Zstandard
		if (const char *to = getenv("GOLD_WRITE")) {
			for (const auto &[end, data] : { std::pair<const char *, const Data *>{ ".gdcalls", &g.calls }, { ".scn", &r.out } }) {
				FILE *f = fopen((std::string(to) + "/" + g.name + end).c_str(), "wb");
				fwrite(data->data(), 1, data->size(), f);
				fclose(f);
			}
			continue;
		}
		CHECK(load(folder() + "/gold/" + g.name + ".gdcalls") == g.calls);
		CHECK(load(folder() + "/gold/" + g.name + ".scn") == r.out);
		const Result back = run(r.out);
		INFO("back: ", back);
		CHECK(back.made("GTAP"));
		const Result again = run(back.out);
		INFO("again: ", again);
		CHECK(again.out == r.out);
	}
}

TEST_CASE("gold: a scene too large to compress is saved plain, with the same contents") {
	for (const Gold &g : gold()) {
		const Result small = run(g.calls);
		const uint64_t usual = COMPRESSED_MAX;
		COMPRESSED_MAX = 100;
		const Result large = run(g.calls);
		COMPRESSED_MAX = usual;
		INFO(std::string(g.name), ": ", large);
		CHECK(large.made("RSRC"));
		CHECK(run(large.out).out == run(small.out).out);
	}
}
TEST_CASE("gold: inputs that once went wrong are refused") {
	const auto refused = [](const char *p_what, const Data &p_d, const char *p_message) { const Result r = run(p_d); INFO(std::string(p_what), ": ", r); CHECK(r.refused()); CHECK(r.message.find(p_message) != std::string::npos); CHECK(r.memory < 400 * 1024); };
	CallList l;
	const Data good = l.finish(l.node("Node", "Root"));
	REQUIRE(run(good).made("RSCC"));
	const auto patched = [&](size_t p_at, uint32_t p_v) { Data d = good; memcpy(d.data() + p_at, &p_v, 4); return d; };
	refused("no registers", patched(12, 0), "wrong number of registers");
	refused("too many registers", patched(12, 0xffffffff), "wrong number of registers");
	refused("too many instructions", patched(8, 0xffffffff), "it ends early");
	refused("one instruction too few", patched(8, l.count - 1), "");
	refused("another marker", patched(0, 0x50415448), "this is no call list");
	refused("another version", patched(4, 2), "this is no call list");
	refused("nothing", {}, "it ends early");
	refused("a name longer than the file", patched(28, 0xfffffff0), "it ends early");
	{
		Data d = good;
		d.resize(d.size() + 4);
		refused("something after the end", d, "something follows");
	}
	{
		Data d = good;
		d.resize(d.size() - 4);
		refused("cut off", d, "it ends early");
	}
	{
		CallList a;
		const uint32_t r = a.node("Node", "R"), x = a.value(Array());
		a.call(x, "push_back", { x });
		a.set(r, "p", x);
		refused("an array in itself", a.finish(r), "a value holds itself");
	}
	{
		CallList a;
		const uint32_t r = a.node("Node", "R"), x = a.create(1, "Kind");
		a.set(x, "p", x);
		a.set(r, "p", x);
		refused("a resource in itself", a.finish(r), "a value holds itself");
	}
	{
		CallList a;
		const uint32_t r = a.node("Node", "R");
		uint32_t x = a.value(Array());
		for (int i = 0; i < 200; i++) {
			const uint32_t y = a.value(Array());
			a.call(y, "push_back", { x });
			x = y;
		}
		a.set(r, "p", x);
		refused("200 arrays deep", a.finish(r), "too deep");
	}
	{
		CallList a;
		const uint32_t r = a.node("Node", "R");
		uint32_t p = r;
		for (int i = 0; i < 5000; i++) {
			const uint32_t n = a.node("Node", "N");
			a.add(p, n, r);
			p = n;
		}
		refused("5,000 nodes deep", a.finish(r), "too deep");
	}
	{
		CallList a;
		const uint32_t r = a.node("Node", "R"), n = a.node("Node", "N");
		a.add(r, n, r);
		a.call(r, "add_child", { n });
		refused("a child twice", a.finish(r), "Godot refused it");
	}
	{
		CallList a;
		const uint32_t r = a.node("Node", "R"), n = a.node("Node", "N");
		a.set(n, "owner", r);
		refused("an owner that is no ancestor", a.finish(r), "Godot refused it");
	}
	{
		CallList a;
		const uint32_t r = a.node("Node", "R");
		a.call(r, "free", {});
		refused("another method", a.finish(r), "refused call free");
	}
	{
		CallList a;
		const uint32_t r = a.node("Node", "R");
		a.set(r, "p", a.registers + 1);
		refused("a register past the end", a.finish(r), "no such register");
	}
	{
		CallList a;
		const uint32_t r = a.node("Node", "R");
		a.set(r, "p", a.registers + 2);
		refused("the first register past the end", a.finish(r), "no such register");
	}
	{
		CallList a;
		a.node("Node", "R");
		refused("no scene", a.done(), "register 0 holds no scene");
	}
	{
		CallList a;
		const uint32_t r = a.node("Node", "R");
		a.get(r, "nothing");
		refused("an unknown property", a.finish(r), "unknown property");
	}
}

// The tests have no GPU, so these cover all of an HDR texture but the choice of its blocks.
static Data half_floats(const std::vector<uint16_t> &p_v) {
	return Data((const uint8_t *)p_v.data(), (const uint8_t *)(p_v.data() + p_v.size()));
}
static Result texture(const Data &p_pixels, int p_w, int p_h, int p_kind) {
	CallList a;
	const uint32_t r = a.node("Node", "R");
	PackedByteArray p;
	p.resize(p_pixels.size());
	if (!p_pixels.empty()) {
		memcpy(p.ptrw(), p_pixels.data(), p_pixels.size());
	}
	a.set(r, "p", a.call(UINT32_MAX, "basis_texture", { a.value(p), a.value(p_w), a.value(p_h), a.value(p_kind) }));
	return run(a.finish(r));
}
TEST_CASE("gold: HDR textures with the wrong pixels are refused") {
	const auto refused = [](const char *p_what, const Result &p_r, const char *p_message) { INFO(std::string(p_what), ": ", p_r); CHECK(p_r.refused()); CHECK(p_r.message.find(std::string(p_message) + " at instruction ") != std::string::npos); };
	const Data one = half_floats({ 0x4900, 0x3c00, 0x0001 });
	refused("a NaN", texture(half_floats({ 0x3c00, 0x7e00, 0x3c00 }), 1, 1, 4), "texture pixels");
	refused("a negative NaN in the last place", texture(half_floats({ 0, 0, 0, 0, 0, 0xfc01 }), 2, 1, 4), "texture pixels");
	refused("too few pixels", texture(one, 2, 1, 4), "texture size");
	refused("too many pixels", texture(half_floats({ 0, 0, 0, 0 }), 1, 1, 4), "texture size");
	refused("no width", texture({}, 0, 1, 4), "texture size");
	refused("the kind after the last", texture(one, 1, 1, 5), "texture kind");
	refused("a kind below the first", texture(one, 1, 1, -1), "texture kind");
	// The control: right pixels get as far as the GPU, which is missing here.
	refused("right pixels without a GPU", texture(one, 1, 1, 4), "texture shader");
}
static uint16_t slow_crc(const uint8_t *p_p, size_t p_n) { // CRC-16 with the polynomial 0x1021, one bit at a time.
	uint16_t crc = 0xffff;
	for (; p_n; --p_n, ++p_p) {
		crc ^= *p_p << 8;
		for (int i = 0; i < 8; i++) {
			crc = crc & 0x8000 ? crc << 1 ^ 0x1021 : crc << 1;
		}
	}
	return ~crc;
}
TEST_CASE("gold: an HDR texture has the form that Godot reads") {
	LocalVector<Level> levels;
	for (uint32_t w = 12, h = 8;; w = MAX(1u, w / 2), h = MAX(1u, h / 2)) {
		levels.push_back({ w, h, (w + 3) / 4, (h + 3) / 4, {} });
		Level &l = levels[levels.size() - 1];
		l.blocks.resize(l.bw * l.bh * 16);
		for (uint32_t i = 0; i < l.blocks.size(); i++) {
			l.blocks[i] = i * 7 + w;
		}
		if (w == 1 && h == 1) {
			break;
		}
	}
	PackedByteArray out;
	basis_file(levels, 10, 5, TEXTURE_HDR, out);
	uint32_t front[6];
	memcpy(front, out.ptr(), 24);
	CHECK(front[0] == 2); // COMPRESSION_MODE_BASIS_UNIVERSAL
	CHECK(front[1] == uint32_t(Image::FORMAT_RGBH));
	CHECK(front[2] == 4);
	CHECK(front[3] == 10);
	CHECK(front[4] == 5);
	CHECK(front[5] == 5); // BASIS_DECOMPRESS_HDR_RGB in Godot's modules/basis_universal
	const uint8_t *file = out.ptr() + 24;
	const basist::basis_file_header *head = (const basist::basis_file_header *)file;
	const basist::basis_slice_desc *slice = (const basist::basis_slice_desc *)(file + sizeof(*head));
	CHECK(int(head->m_tex_format) == 2); // cUASTC_HDR_4x4
	CHECK(int(head->m_flags) == 0);
	CHECK(int(head->m_total_slices) == 4);
	const size_t rest = out.size() - 24 - sizeof(*head);
	CHECK(uint32_t(head->m_data_size) == rest);
	CHECK(uint32_t(head->m_data_crc16) == slow_crc(file + sizeof(*head), rest));
	CHECK(uint32_t(head->m_header_crc16) == slow_crc(file + 8, sizeof(*head) - 8));
	size_t at = sizeof(*head) + 4 * sizeof(*slice);
	for (uint32_t i = 0; i < 4; i++) {
		CHECK(uint32_t(slice[i].m_level_index) == i);
		CHECK(uint32_t(slice[i].m_orig_width) == MAX(1u, 12u >> i));
		CHECK(uint32_t(slice[i].m_file_ofs) == at);
		CHECK(uint32_t(slice[i].m_file_size) == levels[i].blocks.size());
		CHECK(memcmp(file + at, levels[i].blocks.ptr(), levels[i].blocks.size()) == 0);
		at += levels[i].blocks.size();
	}
	CHECK(at == out.size() - 24);
}
TEST_CASE("gold: an HDR texture is stretched to a multiple of 4") {
	const std::vector<uint16_t> five = { 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 5 };
	LocalVector<uint16_t> out;
	stretch_hdr((const uint8_t *)five.data(), 5, 1, out, 8, 4);
	CHECK(out.size() == 8 * 4 * 3 + 1);
	const int want[8] = { 1, 1, 2, 3, 3, 4, 5, 5 };
	for (int i = 0; i < 32; i++) {
		CHECK(int(out[i * 3 + i % 3]) == want[i % 8]);
	}
}
struct Picture {
	uint32_t w, h;
	std::vector<uint16_t> p;
};
static double half_value(uint16_t p_h) {
	return p_h < 1024 ? ldexp(p_h, -24) : ldexp(1024 + (p_h & 1023), (p_h >> 10) - 25);
}
static Picture picture(witness::RNG &p_g, const witness::Level &) {
	Picture x{ uint32_t(p_g.int_range(1, 9)), uint32_t(p_g.int_range(1, 9)), {} };
	for (uint32_t i = 0; i < x.w * x.h * 3; i++) {
		x.p.push_back(p_g.int_range(0, 9) ? p_g.int_range(0, 0x7bff) : p_g.int_range(0, 1) ? 0x7c00
																						   : 0x8000 + p_g.int_range(0, 0x7c00));
	}
	return x;
}
static void show_picture(std::ostream &p_o, const Picture &p_x) {
	p_o << p_x.w << " x " << p_x.h << ":";
	for (uint16_t v : p_x.p) {
		p_o << " " << v;
	}
}
TEST_CASE("invariant: each smaller HDR level is the mean of the larger one, to the nearest half float") {
	HOLDS(search<Picture>("HDR levels", picture, [](const Picture &p_x) {
		LocalVector<uint16_t> a, b;
		a.resize(p_x.p.size());
		for (size_t i = 0; i < p_x.p.size(); i++){ a[i] = p_x.p[i];
}
		if (!clean_hdr(a.ptr(), a.size())){ return false;
}
		for (size_t i = 0; i < p_x.p.size(); i++){ if (a[i] != (p_x.p[i] >= 0x8000 ? 0 : MIN(p_x.p[i], uint16_t(0x7bff)))){ return false;
}}
		const uint32_t W = MAX(1u, p_x.w / 2), H = MAX(1u, p_x.h / 2);
		halve_hdr(a, p_x.w, p_x.h, b, W, H);
		for (uint32_t i = 0; i < W * H * 3; i++) {
			const uint32_t X = i / 3 % W * 2, Y = i / 3 / W * 2;
			double mean = 0;
			for (int k = 0; k < 4; k++){ mean += half_value(a[(MIN(Y + k / 2, p_x.h - 1) * p_x.w + MIN(X + k % 2, p_x.w - 1)) * 3 + i % 3]) / 4;
}
			const double here = fabs(half_value(b[i]) - mean), slack = mean * 1e-6;
			if (b[i] > 0x7bff || (b[i] < 0x7bff && fabs(half_value(b[i] + 1) - mean) + slack < here) || (b[i] > 0 && fabs(half_value(b[i] - 1) - mean) + slack < here)){ return false;
}
		}
		return true; }, show_picture, 200));
}

TEST_CASE("invariant: a scene holds everything its calls ask for") {
	HOLDS(search<Model>("holds", model, [](const Model &p_m) { const Result r = run(calls(p_m)); return r.made("RSCC") && holds(p_m, r.out).code == 0; }, show, 100, smaller));
}
TEST_CASE("invariant: a scene turned into calls and back is the same bytes") {
	HOLDS(search<Model>("round trip", model, [](const Model &p_m) {
		const Result scene = run(calls(p_m)), back = run(scene.out), again = run(back.out), twice = run(again.out);
		return scene.made("RSCC") && back.made("GTAP") && again.out == scene.out && twice.out == back.out; }, show, 100, smaller));
}
TEST_CASE("invariant: what calls cannot say is refused") {
	// Scenes made by the guest's own Godot rather than by calls.
	const auto scene = [](int p_kind) {
		return child([&](const auto &p_give) {
			MissingNode *root = memnew(MissingNode), *inner = memnew(MissingNode);
			for (MissingNode *n : { root, inner }) {
				n->set_original_class("Node");
				n->set_recording_properties(true);
			}
			root->set_name("Root");
			inner->set_name("Inner");
			root->add_child(inner);
			inner->set_owner(root);
			if (p_kind == 1) {
				root->set("p", Callable());
			}
			if (p_kind == 2) {
				Ref<PackedScene> other;
				other.instantiate();
				root->set("p", other);
			}
			if (p_kind == 3) {
				root->connect("renamed", Callable(inner, "queue_free"), Object::CONNECT_PERSIST);
			}
			if (p_kind == 4) {
				root->set("p", RID::from_uint64(5));
			}
			Ref<PackedScene> packed;
			packed.instantiate();
			packed->pack(root);
			ResourceSaver::save(packed, "res://x.scn", ResourceSaver::FLAG_COMPRESS);
			p_give(GuestFile::bytes.ptr(), GuestFile::bytes.size());
		});
	};
	const Result usual = run(scene(0).out);
	INFO(usual);
	CHECK(usual.made("GTAP"));
	for (int kind : { 2, 3 }) {
		const Result r = run(scene(kind).out);
		INFO(kind, ": ", r);
		CHECK(r.refused());
	}
}

// Fuzzing: a result is a file that can be read again, or a refusal. Never a crash, a hang or a flood of memory.
TEST_CASE("fuzz: a scene that names billions of entries is refused at once") {
	const Result r = run(load(folder() + "/bad/endless.scn"));
	INFO(r);
	CHECK(r.refused());
	CHECK(r.message.size() < 1000);
}
TEST_CASE("fuzz: damaged scenes that once crashed are refused") {
	for (const char *name : { "changed-class", "changed-table" }) {
		const Result r = run(load(folder() + "/bad/" + name + ".scn"));
		INFO(std::string(name), ": ", r);
		CHECK(r.refused());
	}
}
static bool orderly(const Data &p_d) {
	const Result r = run(p_d);
	if (r.memory > 600 * 1024) {
		return false;
	}
	if (r.refused()) {
		return true;
	}
	if (!r.made("RSCC") && !r.made("GTAP")) {
		return false;
	}
	const Result next = run(r.out);
	return next.refused() || next.made("RSCC") || next.made("GTAP");
}
static void hex(std::ostream &p_o, const Data &p_d) {
	p_o << run(p_d) << "\ninput " << p_d.size() << " bytes ";
	const char *digits = "0123456789abcdef";
	for (size_t i = 0; i < p_d.size() && i < 6000; i++) {
		p_o << digits[p_d[i] >> 4] << digits[p_d[i] & 15];
	}
}
static std::vector<Data> shorter(const Data &p_d) {
	std::vector<Data> out;
	for (size_t part = p_d.size() / 2; part >= 4 && out.size() < 24; part /= 2) {
		out.push_back(Data(p_d.begin(), p_d.end() - part));
	}
	return out;
}
static Data harm(witness::RNG &p_g, Data p_d, const Data &p_other) {
	for (int i = p_g.int_range(1, 4); i > 0 && p_d.size() > 24; i--) {
		const size_t at = p_g.uint_range(0, p_d.size() - 5);
		switch (p_g.int_range(0, 7)) {
			case 0:
				p_d[at] ^= 1 << p_g.int_range(0, 7);
				break;
			case 1:
				p_d[at] = p_g.int_range(0, 255);
				break;
			case 2: {
				const uint32_t odd[] = { 0, 1, 0x7fffffff, 0x80000000, 0xffffffff, 0xfffffffd, uint32_t(p_d.size()), 65536 };
				memcpy(p_d.data() + (at & ~size_t(3)), &odd[p_g.int_range(0, 7)], 4);
			} break;
			case 3:
				p_d.resize(at);
				break;
			case 4:
				p_d.erase(p_d.begin() + (at & ~size_t(3)), p_d.begin() + MIN(p_d.size(), (at & ~size_t(3)) + 4 * p_g.int_range(1, 8)));
				break;
			case 5: {
				const size_t from = p_g.uint_range(0, p_d.size() - 5) & ~size_t(3), n = MIN(p_d.size() - from, size_t(4 * p_g.int_range(1, 16)));
				const Data piece(p_d.begin() + from, p_d.begin() + from + n);
				p_d.insert(p_d.begin() + (at & ~size_t(3)), piece.begin(), piece.end());
			} break;
			case 6:
				if (p_other.size() > 24) {
					const size_t from = p_g.uint_range(0, p_other.size() - 5) & ~size_t(3);
					p_d.resize(at & ~size_t(3));
					p_d.insert(p_d.end(), p_other.begin() + from, p_other.end());
				}
				break;
			default: {
				uint32_t v;
				memcpy(&v, p_d.data() + (at & ~size_t(3)), 4);
				v += p_g.int_range(-2, 2);
				memcpy(p_d.data() + (at & ~size_t(3)), &v, 4);
			}
		}
	}
	return p_d;
}
static Data odd_calls(witness::RNG &p_g, const witness::Level &p_level) { // Right in form, and random in what it asks for.
	CallList l;
	const auto any = [&]() -> uint32_t { return p_g.int_range(0, 30) ? p_g.uint_range(0, l.registers - 1) : p_g.uint_range(0, l.registers + 2); };
	const char *types[] = { "Node", "Kind", "GDScript", "PackedScene", "" }, *names[] = { "name", "owner", "script", "p", "metadata/x", "script/source", "resource_name", "unique_name_in_owner", "_bundled", "resource_local_to_scene", "groups", "" };
	const char *methods[] = { "push_back", "set", "add_child", "add_to_group", "pack", "free", "clear", "mesh_surface", "basis_texture", "queue_free", "instantiate" };
	const uint32_t root = l.node("Node", "Root");
	for (int i = p_g.int_range(1, p_level.fin_bound * 3); i > 0; i--) {
		switch (p_g.int_range(0, 5)) {
			case 0:
				l.value(plain(p_g));
				break;
			case 1:
				l.value(p_g.int_range(0, 1) ? Variant(Array()) : Variant(Dictionary()));
				break;
			case 2:
				l.create(p_g.int_range(0, 1), types[p_g.int_range(0, 4)]);
				break;
			case 3:
				l.set(any(), names[p_g.int_range(0, 11)], any());
				break;
			case 4:
				l.get(any(), names[p_g.int_range(0, 11)]);
				break;
			default: {
				std::vector<uint32_t> a;
				for (int k = p_g.int_range(0, 4); k > 0; k--) {
					a.push_back(any());
				}
				l.call(p_g.int_range(0, 9) ? any() : UINT32_MAX, methods[p_g.int_range(0, 10)], a);
			}
		}
	}
	return l.finish(root);
}
static Data noise(witness::RNG &p_g, const witness::Level &p_level) {
	Data d(p_g.uint_range(0, p_level.fin_bound * 40));
	for (uint8_t &b : d) {
		b = p_g.int_range(0, 255);
	}
	const char *starts[] = { "GTAP\1\0\0\0", "RSRC\0\0\0\0", "RSCC\2\0\0\0" };
	if (const int s = p_g.int_range(0, 3); s < 3 && d.size() > 8) {
		memcpy(d.data(), starts[s], 8);
	}
	return d;
}
static Data harmed_calls(witness::RNG &p_g, const witness::Level &p_level) {
	return harm(p_g, calls(model(p_g, p_level)), calls(model(p_g, p_level)));
}
// A compressed scene is one block to Zstandard, which refuses nearly any change, so most cases change a plain one.
static Data scene_of(const Model &p_m, bool p_compressed) {
	if (p_compressed) {
		return run(calls(p_m)).out;
	}
	const Data d = calls(p_m);
	return child([&](const auto &p_give) {
		Bytes b;
		b.resize(d.size());
		memcpy(b.ptr(), d.data(), d.size());
		const Ref<PackedScene> s = CallsToScene(b).play();
		ResourceSaver::save(s, "res://x.scn");
		p_give(GuestFile::bytes.ptr(), GuestFile::bytes.size());
	}).out;
}
static Data harmed_scene(witness::RNG &p_g, const witness::Level &p_level) {
	const bool c = p_g.int_range(0, 4) == 0;
	return harm(p_g, scene_of(model(p_g, p_level), c), scene_of(model(p_g, p_level), c));
}

static void reaches_both(witness::Generator<Data> p_generator) {
	REACHED(search<Data>("never accepted", p_generator, [](const Data &p_d) { return run(p_d).code != 0; }, hex, 1000));
	REACHED(search<Data>("never refused", p_generator, [](const Data &p_d) { return !run(p_d).refused(); }, hex, 1000));
}
TEST_CASE("fuzz: changed call lists") {
	HOLDS(search<Data>("changed call lists", harmed_calls, orderly, hex, 200, shorter));
}
TEST_CASE("fuzz: changed call lists are sometimes accepted and sometimes refused") {
	reaches_both(harmed_calls);
}
TEST_CASE("fuzz: odd call lists") {
	HOLDS(search<Data>("odd call lists", odd_calls, orderly, hex, 200, shorter));
}
TEST_CASE("fuzz: odd call lists are sometimes accepted and sometimes refused") {
	reaches_both(odd_calls);
}
TEST_CASE("fuzz: changed scenes") {
	HOLDS(search<Data>("changed scenes", harmed_scene, orderly, hex, 200, shorter));
}
TEST_CASE("fuzz: changed scenes are sometimes accepted and sometimes refused") {
	reaches_both(harmed_scene);
}
TEST_CASE("fuzz: noise") {
	HOLDS(search<Data>("noise", noise, orderly, hex, 100, shorter));
}

// Every message the player can stop with has an input that reaches it.
TEST_CASE("fuzz: every refusal is reached") {
	for (const char *message : { "it ends early", "no such register", "a register holds no object", "refused property", "unknown property", "refused call", "unknown instruction", "bad value", "bad object", "Godot refused it", "a value holds itself", "no such maker" }) {
		const auto never = [&](const Data &p_d) { return run(p_d).message.find(message) == std::string::npos; };
		INFO(std::string(message));
		const witness::Generator<Data> either = [](witness::RNG &p_g, const witness::Level &p_level) { return p_g.int_range(0, 1) ? odd_calls(p_g, p_level) : harmed_calls(p_g, p_level); };
		REACHED(search<Data>(message, either, never, nullptr, 4000));
	}
}

int main(int argc, char **argv) {
	return run_tests(argc, argv);
}
