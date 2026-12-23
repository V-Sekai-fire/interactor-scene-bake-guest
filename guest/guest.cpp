// Godot's object core as a guest: reads a tape of create, set, get and call, plays it, and writes a .scn.
#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/marshalls.h"
#include "core/io/missing_resource.h"
#include "core/io/resource_saver.h"
#include "core/object/class_db.h"
#include "core/object/script_instance.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "core/io/ip.h"
#include "core/register_core_types.h"
#include "drivers/unix/os_unix.h"
#include "scene/main/missing_node.h"
#include "scene/resources/packed_scene.h"
#include "servers/rendering/rendering_server.h"
#include "basis_texture.h"
#include <sys/mman.h>
#include <unistd.h>


class GuestFile : public FileAccess {
	GDSOFTCLASS(GuestFile, FileAccess);
	mutable uint64_t at = 0;
public:
	static inline LocalVector<uint8_t> bytes;
	virtual BitField<UnixPermissionFlags> _get_unix_permissions(const String &) override { return 0; }
	virtual Error _set_unix_permissions(const String &, BitField<UnixPermissionFlags>) override { return OK; }
	virtual bool _get_hidden_attribute(const String &) override { return false; }
	virtual Error _set_hidden_attribute(const String &, bool) override { return OK; }
	virtual bool _get_read_only_attribute(const String &) override { return false; }
	virtual Error _set_read_only_attribute(const String &, bool) override { return OK; }
	virtual Error open_internal(const String &, int p_mode) override { if (!(p_mode & WRITE)) return ERR_FILE_NOT_FOUND; bytes.clear(); at = 0; return OK; }
	virtual uint64_t _get_modified_time(const String &) override { return 0; }
	virtual uint64_t _get_access_time(const String &) override { return 0; }
	virtual int64_t _get_size(const String &) override { return bytes.size(); }
	virtual bool is_open() const override { return true; }
	virtual void seek(uint64_t p) override { at = p; }
	virtual void seek_end(int64_t p) override { at = bytes.size() + p; }
	virtual uint64_t get_position() const override { return at; }
	virtual uint64_t get_length() const override { return bytes.size(); }
	virtual bool eof_reached() const override { return at > bytes.size(); }
	virtual uint64_t get_buffer(uint8_t *d, uint64_t n) const override { n = MIN(n, bytes.size() - at); memcpy(d, bytes.ptr() + at, n); at += n; return n; }
	virtual Error get_error() const override { return OK; }
	virtual Error resize(int64_t n) override { bytes.resize(n); return OK; }
	virtual void flush() override {}
	virtual bool store_buffer(const uint8_t *s, uint64_t n) override { if (at + n > bytes.size()) bytes.resize(at + n); memcpy(bytes.ptr() + at, s, n); at += n; return true; }
	virtual void close() override {}
	virtual bool file_exists(const String &) override { return false; }
};
struct NoNetwork : public IP { static void install() { _create = []() -> IP * { return nullptr; }; } };
class GuestOS : public OS_Unix {
	virtual void initialize() override {}
	virtual void initialize_joypads() override {}
	virtual void set_main_loop(MainLoop *) override {}
	virtual void delete_main_loop() override {}
	virtual void finalize() override {}
	virtual bool _check_internal_feature_support(const String &) override { return false; }
	virtual MainLoop *get_main_loop() const override { return nullptr; }
	virtual String get_name() const override { return "Guest"; }
	virtual Error get_entropy(uint8_t *b, int n) override { memset(b, 0, n); return OK; } // Nothing here is secret, and files must repeat.
};

// The one real class: Godot refuses a MissingResource as a script.
class GDScript : public Script {
	GDCLASS(GDScript, Script);
	String code;
	struct Instance : public ScriptInstance {
		Ref<GDScript> script;
		bool set(const StringName &, const Variant &) override { return false; }
		bool get(const StringName &, Variant &) const override { return false; }
		void get_property_list(List<PropertyInfo> *) const override {}
		Variant::Type get_property_type(const StringName &, bool *v) const override { if (v) *v = false; return Variant::NIL; }
		void validate_property(PropertyInfo &) const override {}
		bool property_can_revert(const StringName &) const override { return false; }
		bool property_get_revert(const StringName &, Variant &) const override { return false; }
		void get_method_list(List<MethodInfo> *) const override {}
		bool has_method(const StringName &) const override { return false; }
		Variant callp(const StringName &, const Variant **, int, Callable::CallError &e) override { e.error = Callable::CallError::CALL_ERROR_INVALID_METHOD; return Variant(); }
		void notification(int, bool) override {}
		Script *get_script() const override { return const_cast<GDScript *>(script.ptr()); }
		ScriptLanguage *get_language() override { return nullptr; }
	};
protected:
	bool _set(const StringName &n, const Variant &v) { if (n == StringName("script/source")) { code = v; return true; } return false; }
	bool _get(const StringName &n, Variant &r) const { if (n == StringName("script/source")) { r = code; return true; } return false; }
	void _get_property_list(List<PropertyInfo> *l) const { l->push_back(PropertyInfo(Variant::STRING, "script/source", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL)); }
	static void _bind_methods() {}
public:
	virtual String get_save_class() const override { return "GDScript"; }
	bool can_instantiate() const override { return true; }
	Ref<Script> get_base_script() const override { return Ref<Script>(); }
	StringName get_global_name() const override { return StringName(); }
	bool inherits_script(const Ref<Script> &) const override { return false; }
	StringName get_instance_base_type() const override { return "Node"; }
	ScriptInstance *instance_create(Object *) override { Instance *i = memnew(Instance); i->script = Ref<GDScript>(this); return i; }
	bool has_source_code() const override { return true; }
	String get_source_code() const override { return code; }
	void set_source_code(const String &c) override { code = c; }
	Error reload(bool) override { return OK; }
	bool has_method(const StringName &) const override { return false; }
	MethodInfo get_method_info(const StringName &) const override { return MethodInfo(); }
	bool is_tool() const override { return false; }
	bool is_script_valid() const override { return true; }
	bool is_abstract() const override { return false; }
	ScriptLanguage *get_language() const override { return nullptr; }
	bool has_script_signal(const StringName &) const override { return false; }
	void get_script_signal_list(List<MethodInfo> *) const override {}
	bool get_property_default_value(const StringName &, Variant &) const override { return false; }
	void get_script_method_list(List<MethodInfo> *) const override {}
	void get_script_property_list(List<PropertyInfo> *) const override {}
	const Variant get_rpc_config() const override { return Variant(); }
};

[[noreturn]] static void fail(const char *what, int op) { fprintf(stderr, "tape: %s at instruction %d\n", what, op); _exit(65); }

// Godot's own mesh packing, in the form ArrayMesh saves (scene/resources/mesh.cpp, _get_surfaces).
static Variant mesh_surface(const Array &a, const Array &shapes, const Variant &material, uint64_t flags, int op) {
	RenderingServerTypes::SurfaceData s;
	static RenderingServer *rs = (RenderingServer *)mmap(nullptr, 1 << 16, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); // The packer must read no members: one that does crashes here.
	if (rs->RenderingServer::mesh_create_surface_data_from_arrays(&s, RSE::PRIMITIVE_TRIANGLES, a, shapes, Dictionary(), flags) != OK) fail("mesh packing", op);
	Dictionary d; d["format"] = s.format; d["primitive"] = s.primitive; d["vertex_data"] = s.vertex_data; d["vertex_count"] = s.vertex_count;
	if (s.skin_data.size()) d["skin_data"] = s.skin_data;
	if (s.attribute_data.size()) d["attribute_data"] = s.attribute_data;
	d["aabb"] = s.aabb; d["uv_scale"] = s.uv_scale;
	if (s.index_count) { d["index_data"] = s.index_data; d["index_count"] = s.index_count; }
	Array b; for (const AABB &x : s.bone_aabbs) b.push_back(x);
	if (b.size()) d["bone_aabbs"] = b;
	if (s.blend_shape_data.size()) d["blend_shapes"] = s.blend_shape_data;
	if (material.get_type() == Variant::OBJECT) d["material"] = material;
	return d;
}
enum { VCREATE = 17, NODE_CREATE = 32, VCALL = 1, OBJ_PROP_GET = 45, OBJ_PROP_SET = 46 }; // Offsets of godot-sandbox's calls.
int main() {
	static GuestOS os; memnew(Engine);
	NoNetwork::install();
	register_core_types();
	register_early_core_singletons(); memnew(ProjectSettings); register_core_settings();
	register_core_singletons();
	FileAccess::make_default<GuestFile>(FileAccess::ACCESS_RESOURCES); FileAccess::make_default<GuestFile>(FileAccess::ACCESS_FILESYSTEM);
	GDREGISTER_CLASS(Node); GDREGISTER_CLASS(MissingNode); GDREGISTER_CLASS(SceneState); GDREGISTER_CLASS(PackedScene); GDREGISTER_CLASS(GDScript);
	LocalVector<uint8_t> t; { size_t n = 0; for (;;) { if (t.size() < n + (1 << 20)) t.resize(MAX(n * 2, size_t(1) << 21)); ssize_t k = read(0, t.ptr() + n, MIN(t.size() - n, size_t(8) << 20)); if (k < 0) fail("the tape cannot be read", -1); if (k == 0) break; n += k; } t.resize(n); }
	size_t p = 0; int op = -1;
	auto u = [&]() -> uint32_t { if (p + 4 > t.size()) fail("the tape ends early", op); uint32_t v; memcpy(&v, t.ptr() + p, 4); p += 4; return v; };
	auto str = [&]() -> String { uint32_t n = u(); if (p + n > t.size()) fail("the tape ends early", op); String s = String::utf8((const char *)t.ptr() + p, n); p += (n + 3) & ~3u; return s; };
	if (u() != 0x50415447 || u() != 1) fail("not a tape", 0);
	uint32_t ops = u(), regs = u(); LocalVector<Variant> r; r.resize(regs);
	auto reg = [&]() -> Variant & { uint32_t i = u(); if (i >= regs) fail("no such register", op); return r[i]; };
	for (op = 0; op < (int)ops; op++) switch (u()) {
		case VCREATE: { Variant &d = reg(); uint32_t n = u(); if (p + n > t.size() || decode_variant(d, t.ptr() + p, n) != OK) fail("bad constant", op); p += (n + 3) & ~3u; } break;
		case NODE_CREATE: {
			Variant &d = reg(); uint32_t kind = u(); String c = str();
			if (kind == 0) { MissingNode *n = memnew(MissingNode); n->set_original_class(c); n->set_recording_properties(true); d = n; }
			else if (c == "GDScript") d = Ref<GDScript>(memnew(GDScript));
			else if (c == "PackedScene") d = Ref<PackedScene>(memnew(PackedScene));
			else { Ref<MissingResource> m; m.instantiate(); m->set_original_class(c); m->set_recording_properties(true); d = m; }
		} break;
		case OBJ_PROP_SET: { Object *o = reg(); String n = str(); Variant &v = reg(); bool ok = false; if (!o) fail("set on nothing", op); o->set(n, v, &ok); if (!ok) fail("refused property", op); } break;
		case OBJ_PROP_GET: { Variant &d = reg(); Object *o = reg(); String n = str(); bool ok = false; if (!o) fail("get on nothing", op); d = o->get(n, &ok); if (!ok) fail("unknown property", op); } break;
		case VCALL: {
			Variant &d = reg(); uint32_t on = u(); String m = str(); uint32_t n = u(); LocalVector<Variant> a; LocalVector<const Variant *> q; a.resize(n); q.resize(n); for (uint32_t i = 0; i < n; i++) { a[i] = reg(); q[i] = &a[i]; }
			if (on == UINT32_MAX) { if (m == "mesh_surface" && (n == 3 || n == 4)) d = mesh_surface(a[0], a[1], a[2], n == 4 ? uint64_t(a[3]) : 0, op); else if (m == "basis_texture" && n == 4) { PackedByteArray out; if (const char *error = basis_texture(a[0], a[1], a[2], TextureKind(int(a[3])), out)) fail(error, op); d = out; } else fail("no such maker", op); break; }
			if (on >= regs) fail("no such register", op);
			Callable::CallError e; Variant out; r[on].callp(m, q.ptr(), n, out, e); if (e.error != Callable::CallError::CALL_OK) fail(("refused call " + m).utf8().get_data(), op); d = out;
		} break;
		default: fail("unknown instruction", op);
	}
	Ref<PackedScene> scene = r[0]; if (scene.is_null()) fail("register 0 holds no scene", op);
	if (ResourceSaver::save(scene, "res://performer.scn") != OK) fail("saving", op);
	for (size_t n = 0; n < GuestFile::bytes.size();) { ssize_t k = write(1, GuestFile::bytes.ptr() + n, GuestFile::bytes.size() - n); if (k <= 0) _exit(74); n += k; }
	_exit(0);
}
