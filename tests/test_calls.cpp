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
	const auto refused = [](const char *what, const Data &d, const char *message) { const Result r = run(d); INFO(std::string(what), ": ", r); CHECK(r.refused()); CHECK(r.message.find(message) != std::string::npos); CHECK(r.memory < 400 * 1024); };
	CallList l;
	const Data good = l.finish(l.node("Node", "Root"));
	REQUIRE(run(good).made("RSCC"));
	const auto patched = [&](size_t at, uint32_t v) { Data d = good; memcpy(d.data() + at, &v, 4); return d; };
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
static Data half_floats(const std::vector<uint16_t> &v) {
	return Data((const uint8_t *)v.data(), (const uint8_t *)(v.data() + v.size()));
}
static Result texture(const Data &pixels, int w, int h, int kind) {
	CallList a;
	const uint32_t r = a.node("Node", "R");
	PackedByteArray p;
	p.resize(pixels.size());
	if (!pixels.empty()) {
		memcpy(p.ptrw(), pixels.data(), pixels.size());
	}
	a.set(r, "p", a.call(UINT32_MAX, "basis_texture", { a.value(p), a.value(w), a.value(h), a.value(kind) }));
	return run(a.finish(r));
}
TEST_CASE("gold: HDR textures with the wrong pixels are refused") {
	const auto refused = [](const char *what, const Result &r, const char *message) { INFO(std::string(what), ": ", r); CHECK(r.refused()); CHECK(r.message.find(std::string(message) + " at instruction ") != std::string::npos); };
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
static uint16_t slow_crc(const uint8_t *p, size_t n) { // CRC-16 with the polynomial 0x1021, one bit at a time.
	uint16_t crc = 0xffff;
	for (; n; --n, ++p) {
		crc ^= *p << 8;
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
static double half_value(uint16_t h) {
	return h < 1024 ? ldexp(h, -24) : ldexp(1024 + (h & 1023), (h >> 10) - 25);
}
static Picture picture(witness::RNG &g, const witness::Level &) {
	Picture x{ uint32_t(g.int_range(1, 9)), uint32_t(g.int_range(1, 9)), {} };
	for (uint32_t i = 0; i < x.w * x.h * 3; i++) {
		x.p.push_back(g.int_range(0, 9) ? g.int_range(0, 0x7bff) : g.int_range(0, 1) ? 0x7c00
																					 : 0x8000 + g.int_range(0, 0x7c00));
	}
	return x;
}
static void show_picture(std::ostream &o, const Picture &x) {
	o << x.w << " x " << x.h << ":";
	for (uint16_t v : x.p) {
		o << " " << v;
	}
}
TEST_CASE("invariant: each smaller HDR level is the mean of the larger one, to the nearest half float") {
	HOLDS(search<Picture>("HDR levels", picture, [](const Picture &x) {
		LocalVector<uint16_t> a, b;
		a.resize(x.p.size());
		for (size_t i = 0; i < x.p.size(); i++){ a[i] = x.p[i];
}
		if (!clean_hdr(a.ptr(), a.size())){ return false;
}
		for (size_t i = 0; i < x.p.size(); i++){ if (a[i] != (x.p[i] >= 0x8000 ? 0 : MIN(x.p[i], uint16_t(0x7bff)))){ return false;
}}
		const uint32_t W = MAX(1u, x.w / 2), H = MAX(1u, x.h / 2);
		halve_hdr(a, x.w, x.h, b, W, H);
		for (uint32_t i = 0; i < W * H * 3; i++) {
			const uint32_t X = i / 3 % W * 2, Y = i / 3 / W * 2;
			double mean = 0;
			for (int k = 0; k < 4; k++){ mean += half_value(a[(MIN(Y + k / 2, x.h - 1) * x.w + MIN(X + k % 2, x.w - 1)) * 3 + i % 3]) / 4;
}
			const double here = fabs(half_value(b[i]) - mean), slack = mean * 1e-6;
			if (b[i] > 0x7bff || (b[i] < 0x7bff && fabs(half_value(b[i] + 1) - mean) + slack < here) || (b[i] > 0 && fabs(half_value(b[i] - 1) - mean) + slack < here)){ return false;
}
		}
		return true; }, show_picture, 200));
}

TEST_CASE("invariant: a scene holds everything its calls ask for") {
	HOLDS(search<Model>("holds", model, [](const Model &m) { const Result r = run(calls(m)); return r.made("RSCC") && holds(m, r.out).code == 0; }, show, 100, smaller));
}
TEST_CASE("invariant: a scene turned into calls and back is the same bytes") {
	HOLDS(search<Model>("round trip", model, [](const Model &m) {
		const Result scene = run(calls(m)), back = run(scene.out), again = run(back.out), twice = run(again.out);
		return scene.made("RSCC") && back.made("GTAP") && again.out == scene.out && twice.out == back.out; }, show, 100, smaller));
}
TEST_CASE("invariant: what calls cannot say is refused") {
	// Scenes made by the guest's own Godot rather than by calls.
	const auto scene = [](int kind) {
		return child([&](const auto &give) {
			MissingNode *root = memnew(MissingNode), *inner = memnew(MissingNode);
			for (MissingNode *n : { root, inner }) {
				n->set_original_class("Node");
				n->set_recording_properties(true);
			}
			root->set_name("Root");
			inner->set_name("Inner");
			root->add_child(inner);
			inner->set_owner(root);
			if (kind == 1) {
				root->set("p", Callable());
			}
			if (kind == 2) {
				Ref<PackedScene> other;
				other.instantiate();
				root->set("p", other);
			}
			if (kind == 3) {
				root->connect("renamed", Callable(inner, "queue_free"), Object::CONNECT_PERSIST);
			}
			if (kind == 4) {
				root->set("p", RID::from_uint64(5));
			}
			Ref<PackedScene> packed;
			packed.instantiate();
			packed->pack(root);
			ResourceSaver::save(packed, "res://x.scn", ResourceSaver::FLAG_COMPRESS);
			give(GuestFile::bytes.ptr(), GuestFile::bytes.size());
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
static bool orderly(const Data &d) {
	const Result r = run(d);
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
static void hex(std::ostream &o, const Data &d) {
	o << run(d) << "\ninput " << d.size() << " bytes ";
	const char *digits = "0123456789abcdef";
	for (size_t i = 0; i < d.size() && i < 6000; i++) {
		o << digits[d[i] >> 4] << digits[d[i] & 15];
	}
}
static std::vector<Data> shorter(const Data &d) {
	std::vector<Data> out;
	for (size_t part = d.size() / 2; part >= 4 && out.size() < 24; part /= 2) {
		out.push_back(Data(d.begin(), d.end() - part));
	}
	return out;
}
static Data harm(witness::RNG &g, Data d, const Data &other) {
	for (int i = g.int_range(1, 4); i > 0 && d.size() > 24; i--) {
		const size_t at = g.uint_range(0, d.size() - 5);
		switch (g.int_range(0, 7)) {
			case 0:
				d[at] ^= 1 << g.int_range(0, 7);
				break;
			case 1:
				d[at] = g.int_range(0, 255);
				break;
			case 2: {
				const uint32_t odd[] = { 0, 1, 0x7fffffff, 0x80000000, 0xffffffff, 0xfffffffd, uint32_t(d.size()), 65536 };
				memcpy(d.data() + (at & ~size_t(3)), &odd[g.int_range(0, 7)], 4);
			} break;
			case 3:
				d.resize(at);
				break;
			case 4:
				d.erase(d.begin() + (at & ~size_t(3)), d.begin() + MIN(d.size(), (at & ~size_t(3)) + 4 * g.int_range(1, 8)));
				break;
			case 5: {
				const size_t from = g.uint_range(0, d.size() - 5) & ~size_t(3), n = MIN(d.size() - from, size_t(4 * g.int_range(1, 16)));
				const Data piece(d.begin() + from, d.begin() + from + n);
				d.insert(d.begin() + (at & ~size_t(3)), piece.begin(), piece.end());
			} break;
			case 6:
				if (other.size() > 24) {
					const size_t from = g.uint_range(0, other.size() - 5) & ~size_t(3);
					d.resize(at & ~size_t(3));
					d.insert(d.end(), other.begin() + from, other.end());
				}
				break;
			default: {
				uint32_t v;
				memcpy(&v, d.data() + (at & ~size_t(3)), 4);
				v += g.int_range(-2, 2);
				memcpy(d.data() + (at & ~size_t(3)), &v, 4);
			}
		}
	}
	return d;
}
static Data odd_calls(witness::RNG &g, const witness::Level &level) { // Right in form, and random in what it asks for.
	CallList l;
	const auto any = [&]() -> uint32_t { return g.int_range(0, 30) ? g.uint_range(0, l.registers - 1) : g.uint_range(0, l.registers + 2); };
	const char *types[] = { "Node", "Kind", "GDScript", "PackedScene", "" }, *names[] = { "name", "owner", "script", "p", "metadata/x", "script/source", "resource_name", "unique_name_in_owner", "_bundled", "resource_local_to_scene", "groups", "" };
	const char *methods[] = { "push_back", "set", "add_child", "add_to_group", "pack", "free", "clear", "mesh_surface", "basis_texture", "queue_free", "instantiate" };
	const uint32_t root = l.node("Node", "Root");
	for (int i = g.int_range(1, level.fin_bound * 3); i > 0; i--) {
		switch (g.int_range(0, 5)) {
			case 0:
				l.value(plain(g));
				break;
			case 1:
				l.value(g.int_range(0, 1) ? Variant(Array()) : Variant(Dictionary()));
				break;
			case 2:
				l.create(g.int_range(0, 1), types[g.int_range(0, 4)]);
				break;
			case 3:
				l.set(any(), names[g.int_range(0, 11)], any());
				break;
			case 4:
				l.get(any(), names[g.int_range(0, 11)]);
				break;
			default: {
				std::vector<uint32_t> a;
				for (int k = g.int_range(0, 4); k > 0; k--) {
					a.push_back(any());
				}
				l.call(g.int_range(0, 9) ? any() : UINT32_MAX, methods[g.int_range(0, 10)], a);
			}
		}
	}
	return l.finish(root);
}
static Data noise(witness::RNG &g, const witness::Level &level) {
	Data d(g.uint_range(0, level.fin_bound * 40));
	for (uint8_t &b : d) {
		b = g.int_range(0, 255);
	}
	const char *starts[] = { "GTAP\1\0\0\0", "RSRC\0\0\0\0", "RSCC\2\0\0\0" };
	if (const int s = g.int_range(0, 3); s < 3 && d.size() > 8) {
		memcpy(d.data(), starts[s], 8);
	}
	return d;
}
static Data harmed_calls(witness::RNG &g, const witness::Level &level) {
	return harm(g, calls(model(g, level)), calls(model(g, level)));
}
// A compressed scene is one block to Zstandard, which refuses nearly any change, so most cases change a plain one.
static Data scene_of(const Model &m, bool compressed) {
	if (compressed) {
		return run(calls(m)).out;
	}
	const Data d = calls(m);
	return child([&](const auto &give) {
		Bytes b;
		b.resize(d.size());
		memcpy(b.ptr(), d.data(), d.size());
		const Ref<PackedScene> s = CallsToScene(b).play();
		ResourceSaver::save(s, "res://x.scn");
		give(GuestFile::bytes.ptr(), GuestFile::bytes.size());
	}).out;
}
static Data harmed_scene(witness::RNG &g, const witness::Level &level) {
	const bool c = g.int_range(0, 4) == 0;
	return harm(g, scene_of(model(g, level), c), scene_of(model(g, level), c));
}

static void reaches_both(witness::Generator<Data> generator) {
	REACHED(search<Data>("never accepted", generator, [](const Data &d) { return run(d).code != 0; }, hex, 1000));
	REACHED(search<Data>("never refused", generator, [](const Data &d) { return !run(d).refused(); }, hex, 1000));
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
		const auto never = [&](const Data &d) { return run(d).message.find(message) == std::string::npos; };
		INFO(std::string(message));
		const witness::Generator<Data> either = [](witness::RNG &g, const witness::Level &level) { return g.int_range(0, 1) ? odd_calls(g, level) : harmed_calls(g, level); };
		REACHED(search<Data>(message, either, never, nullptr, 4000));
	}
}

int main(int argc, char **argv) {
	return run_tests(argc, argv);
}
