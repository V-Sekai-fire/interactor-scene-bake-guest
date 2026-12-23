#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-FileCopyrightText: 2014-present Godot Engine contributors
// SPDX-FileCopyrightText: 2007-2014 Juan Linietsky, Ariel Manzur
// SPDX-License-Identifier: MIT
// The parts of Godot the guest runs on: files in memory, no network, and the one class it cannot do without.
#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/core_globals.h"
#include "core/error/error_macros.h"
#include "core/io/file_access.h"
#include "core/io/file_access_compressed.h"
#include "core/io/image.h"
#include "core/io/ip.h"
#include "core/io/marshalls.h"
#include "core/io/missing_resource.h"
#include "core/io/resource_format_binary.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_db.h"
#include "core/object/script_instance.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "core/register_core_types.h"
#include "drivers/unix/os_unix.h"
#include "scene/main/missing_node.h"
#include "scene/resources/packed_scene.h"

#include <unistd.h>

using Bytes = LocalVector<uint8_t, uint64_t>; // A scene can be larger than 2 GB.

// A damaged scene can name billions of entries, and Godot's loader would make room for them and look for each. So while
// a scene is read, the first error, a read past its end, or an allocation far beyond its size stops the guest.
struct Reading {
	static inline bool strict = false;
	static inline size_t largest = SIZE_MAX;
	[[noreturn]] static void stop() {
		static const char message[] = "scene: it cannot be read\n"; // No allocation: this can be called from one.
		[[maybe_unused]] const ssize_t n = write(2, message, sizeof(message) - 1);
		_exit(65);
	}
};
// The linker sends every malloc and realloc here (-Wl,--wrap).
extern "C" {
void *__real_malloc(size_t);
void *__real_realloc(void *, size_t);
void *__wrap_malloc(size_t p_n) {
	if (p_n > Reading::largest) {
		Reading::stop();
	}
	return __real_malloc(p_n);
}
void *__wrap_realloc(void *p_p, size_t p_n) {
	if (p_n > Reading::largest) {
		Reading::stop();
	}
	return __real_realloc(p_p, p_n);
}
}

class GuestFile : public FileAccess {
	GDSOFTCLASS(GuestFile, FileAccess);
	mutable uint64_t at = 0;

public:
	static inline Bytes bytes; // The scene, whether it is written or read.
	static inline bool measuring = false; // Then writing only counts.
	static inline uint64_t measured = 0;
	static inline uint64_t start = 0; // Where position 0 is. A compressed scene counts from behind its marker.
	virtual BitField<UnixPermissionFlags> _get_unix_permissions(const String &) override { return 0; }
	virtual Error _set_unix_permissions(const String &, BitField<UnixPermissionFlags>) override { return OK; }
	virtual bool _get_hidden_attribute(const String &) override { return false; }
	virtual Error _set_hidden_attribute(const String &, bool) override { return OK; }
	virtual bool _get_read_only_attribute(const String &) override { return false; }
	virtual Error _set_read_only_attribute(const String &, bool) override { return OK; }
	virtual Error open_internal(const String &, int p_mode) override {
		if (p_mode & WRITE) {
			bytes.clear();
		} else if (bytes.is_empty()) {
			return ERR_FILE_NOT_FOUND;
		}
		at = 0;
		return OK;
	}
	virtual uint64_t _get_modified_time(const String &) override { return 0; }
	virtual uint64_t _get_access_time(const String &) override { return 0; }
	virtual int64_t _get_size(const String &) override { return bytes.size(); }
	virtual bool is_open() const override { return true; }
	virtual void seek(uint64_t p_p) override { at = start + p_p; }
	virtual void seek_end(int64_t p_p) override { at = bytes.size() + p_p; }
	virtual uint64_t get_position() const override { return at - start; }
	virtual uint64_t get_length() const override { return bytes.size() - start; }
	virtual bool eof_reached() const override { return at > bytes.size(); }
	virtual uint64_t get_buffer(uint8_t *p_d, uint64_t p_n) const override {
		if (Reading::strict && (at > bytes.size() || p_n > bytes.size() - at)) {
			Reading::stop();
		}
		p_n = at < bytes.size() ? MIN(p_n, bytes.size() - at) : 0;
		memcpy(p_d, bytes.ptr() + at, p_n);
		at += p_n;
		return p_n;
	}
	virtual Error get_error() const override { return OK; }
	virtual Error resize(int64_t p_n) override {
		bytes.resize(p_n);
		return OK;
	}
	virtual void flush() override {}
	virtual bool store_buffer(const uint8_t *p_s, uint64_t p_n) override {
		if (measuring) {
			at += p_n;
			measured = MAX(measured, at);
			return true;
		}
		if (at + p_n > bytes.size()) {
			bytes.resize(at + p_n);
		}
		memcpy(bytes.ptr() + at, p_s, p_n);
		at += p_n;
		return true;
	}
	virtual void close() override {}
	virtual bool file_exists(const String &) override { return false; }
};
struct NoNetwork : public IP {
	static void install() {
		_create = []() -> IP * { return nullptr; };
	}
};
class GuestOS : public OS_Unix {
public:
	GuestOS() { _set_logger(memnew(CompositeLogger(Vector<Logger *>()))); } // GodotErrors prints what matters.

private:
	virtual void initialize() override {}
	virtual void initialize_joypads() override {}
	virtual void set_main_loop(MainLoop *) override {}
	virtual void delete_main_loop() override {}
	virtual void finalize() override {}
	virtual bool _check_internal_feature_support(const String &) override { return false; }
	virtual MainLoop *get_main_loop() const override { return nullptr; }
	virtual String get_name() const override { return "Guest"; }
	virtual Error get_entropy(uint8_t *p_b, int p_n) override {
		memset(p_b, 0, p_n);
		return OK;
	} // Nothing here is secret, and files must repeat.
};

// The one real class: Godot refuses a MissingResource as a script. It also stands in for scripts of other languages.
class GDScript : public Script {
	GDCLASS(GDScript, Script);
	String code;

protected:
	HashMap<StringName, Variant> properties; // Of another class.
	// What is set after the script is taken for the script's variables. Godot stores them after the script too: a
	// variable that a file sets before its script is lost on loading.
	struct Instance : public ScriptInstance {
		Ref<GDScript> script;
		HashSet<StringName> others;
		HashMap<StringName, Variant> variables;
		bool set(const StringName &p_n, const Variant &p_v) override {
			if (others.has(p_n) || p_n == StringName("script") || String(p_n).begins_with("metadata/")) {
				return false;
			}
			variables[p_n] = p_v;
			return true;
		}
		bool get(const StringName &p_n, Variant &p_r) const override {
			const Variant *v = variables.getptr(p_n);
			if (v) {
				p_r = *v;
			}
			return v;
		}
		void get_property_list(List<PropertyInfo> *p_l) const override {
			for (const KeyValue<StringName, Variant> &v : variables) {
				p_l->push_back(PropertyInfo(v.value.get_type(), v.key));
			}
		}
		Variant::Type get_property_type(const StringName &, bool *p_v) const override {
			if (p_v) {
				*p_v = false;
			}
			return Variant::NIL;
		}
		void validate_property(PropertyInfo &) const override {}
		bool property_can_revert(const StringName &) const override { return false; }
		bool property_get_revert(const StringName &, Variant &) const override { return false; }
		void get_method_list(List<MethodInfo> *) const override {}
		bool has_method(const StringName &) const override { return false; }
		Variant callp(const StringName &, const Variant **, int, Callable::CallError &p_e) override {
			p_e.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
			return Variant();
		}
		void notification(int, bool) override {}
		Script *get_script() const override { return const_cast<GDScript *>(script.ptr()); }
		ScriptLanguage *get_language() override { return nullptr; }
	};

public:
	// This sees a scene's table of nodes before Godot does.
	struct SceneCheck : public Instance {
		// Godot reads a scene's table without checking it, and uses each number in it as an index.
		static bool whole(const Dictionary &p_d) {
			// A node is 6 numbers, the last of which counts pairs, and then counted groups. A connection is 6 numbers, the last of
			// which counts values, and one more since version 3.
			const int64_t rows = p_d.get("node_count", 0), links = p_d.get("conn_count", 0);
			const bool unbinds = int(p_d.get("version", 1)) >= 3;
			const Vector<int> nodes = p_d.get("nodes", Variant()), conns = p_d.get("conns", Variant());
			if (!fits(nodes, rows, 6, 2, 2) || !fits(conns, links, 6, 1, unbinds)) {
				return false;
			}
			const int64_t names = Vector<String>(p_d.get("names", Variant())).size(), values = Array(p_d.get("variants", Variant())).size(), paths = Array(p_d.get("node_paths", Variant())).size();
			const auto in = [](int64_t p_i, int64_t p_size) { return p_i >= 0 && p_i < p_size; };
			const auto node = [&](int p_i, int64_t p_before) { return p_i >= 0 && (p_i & SceneState::FLAG_ID_IS_PATH ? in(p_i & SceneState::FLAG_MASK, paths) : in(p_i, p_before)); };
			const int *at = nodes.ptr();
			for (int64_t i = 0; i < rows; i++) {
				if ((at[0] >= 0 && !node(at[0], i)) || (at[1] >= 0 && !node(at[1], i)) || (at[2] != SceneState::TYPE_INSTANTIATED && !in(at[2], names)) || !in(at[3] & NAME, names) || (at[4] >= 0 && !in(at[4] & SceneState::FLAG_MASK, values))) {
					return false;
				}
				int n = at[5];
				for (at += 6; n; n--, at += 2) {
					if (at[0] < 0 || !in(at[0] & SceneState::FLAG_PROP_NAME_MASK, names) || !in(at[1], values)) {
						return false;
					}
				}
				for (n = *at++; n; n--, at++) {
					if (!in(*at, names)) {
						return false;
					}
				}
			}
			at = conns.ptr();
			for (int64_t i = 0; i < links; i++) {
				if (!node(at[0], rows) || !node(at[1], rows) || !in(at[2], names) || !in(at[3], names)) {
					return false;
				}
				int n = at[5];
				for (at += 6; n; n--, at++) {
					if (!in(*at, values)) {
						return false;
					}
				}
				at += unbinds;
			}
			return int64_t(p_d.get("base_scene", -1)) < values;
		}
		static constexpr int NAME = (1 << 18) - 1; // The rest of the number is the place among the children.
		static bool fits(const Vector<int> &p_table, int64_t p_rows, int p_head, int p_each, int p_tail) {
			const int64_t size = p_table.size();
			int64_t at = 0;
			for (int64_t i = 0; i < p_rows; i++) {
				if (size - at < p_head) {
					return false;
				}
				const int64_t n = p_table[at + p_head - 1];
				at += p_head;
				if (n < 0 || n > (size - at) / p_each) {
					return false;
				}
				at += n * p_each;
				if (!p_tail) {
					continue;
				}
				if (at >= size) {
					return false;
				}
				const int64_t more = p_tail == 1 ? 0 : p_table[at];
				at++;
				if (more < 0 || more > size - at) {
					return false;
				}
				at += more;
			}
			return p_rows >= 0;
		}
		bool set(const StringName &p_n, const Variant &p_v) override {
			if (p_n != StringName("_bundled")) {
				return false;
			}
			if (whole(p_v)) {
				return false;
			}
			ERR_PRINT("The scene's table of nodes is damaged.");
			return true;
		}
	};

protected:
	const GDType *other = nullptr; // Of an OtherScript.
	bool _set(const StringName &p_n, const Variant &p_v) {
		if (other) {
			properties[p_n] = p_v;
			return true;
		}
		if (p_n == StringName("script/source")) {
			code = p_v;
			return true;
		}
		return false;
	}
	bool _get(const StringName &p_n, Variant &p_r) const {
		if (const Variant *v = properties.getptr(p_n)) {
			p_r = *v;
			return true;
		}
		if (other) {
			return false;
		}
		if (p_n == StringName("script/source")) {
			p_r = code;
			return true;
		}
		return false;
	}
	void _get_property_list(List<PropertyInfo> *p_l) const {
		if (other) {
			for (const KeyValue<StringName, Variant> &v : properties) {
				p_l->push_back(PropertyInfo(v.value.get_type(), v.key));
			}
			return;
		}
		p_l->push_back(PropertyInfo(Variant::STRING, "script/source", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL));
	}
	static void _bind_methods() {}

public:
	virtual String get_save_class() const override { return "GDScript"; }
	bool can_instantiate() const override { return true; }
	Ref<Script> get_base_script() const override { return Ref<Script>(); }
	StringName get_global_name() const override { return StringName(); }
	bool inherits_script(const Ref<Script> &) const override { return false; }
	StringName get_instance_base_type() const override { return "Node"; }
	ScriptInstance *instance_create(Object *p_on) override {
		Instance *i = memnew(Instance);
		i->script = Ref<GDScript>(this);
		List<PropertyInfo> list;
		p_on->get_property_list(&list);
		for (const PropertyInfo &p : list) {
			i->others.insert(p.name);
		}
		i->others.insert("owner");
		return i;
	}
	bool has_source_code() const override { return true; }
	String get_source_code() const override { return code; }
	void set_source_code(const String &p_c) override { code = p_c; }
	Error reload(bool) override { return OK; }
	bool has_method(const StringName &) const override { return false; }
	MethodInfo get_method_info(const StringName &) const override { return MethodInfo(); }
	bool is_tool() const override { return false; }
	bool is_script_valid() const override { return true; }
	bool is_abstract() const override { return false; }
	ScriptLanguage *get_language() const override { return nullptr; }
	static inline Object *(*unchecked_scene)(bool) = nullptr;
	static Object *checked_scene(bool p_notify) {
		Object *scene = unchecked_scene(p_notify);
		scene->set_script_instance(memnew(SceneCheck));
		return scene;
	}
	bool has_script_signal(const StringName &) const override { return false; }
	void get_script_signal_list(List<MethodInfo> *) const override {}
	bool get_property_default_value(const StringName &, Variant &) const override { return false; }
	void get_script_method_list(List<MethodInfo> *) const override {}
	void get_script_property_list(List<PropertyInfo> *) const override {}
	const Variant get_rpc_config() const override { return Variant(); }
};

// A script of another language. All of its properties are kept, as those of any stand-in.
class OtherScript : public GDScript {
	GDSOFTCLASS(OtherScript, GDScript);

public:
	explicit OtherScript(const StringName &p_class) {
		static HashMap<StringName, GDType *> types;
		if (!types.has(p_class)) {
			types[p_class] = memnew(GDType(&Script::get_gdtype_static(), p_class));
			types[p_class]->initialize();
		}
		other = types[p_class];
	}
	// The class is not known, so its name has to do. A resource that only sounds like a script loses nothing.
	static bool is_one(const String &p_class) { return p_class.ends_with("Script") && p_class != "GDScript"; }
	virtual const GDType &_get_typev() const override { return *other; }
	virtual String get_save_class() const override { return other->get_name(); }
	void set_source_code(const String &p_v) override {
		GDScript::set_source_code(p_v);
		properties["source_code"] = p_v; // Godot does not save the property of this name that every script has.
	}
};

// Another file. Whether it exists is not known here, so its path, its class and its UID are kept.
class OtherFiles : public ResourceFormatLoader {
	GDSOFTCLASS(OtherFiles, ResourceFormatLoader);
	mutable String type;

public:
	static inline HashMap<String, ResourceUID::ID> uids;
	static Ref<Resource> make(const String &p_class) {
		if (p_class == "GDScript") {
			return memnew(GDScript);
		}
		if (p_class == "PackedScene") {
			return memnew(PackedScene);
		}
		if (OtherScript::is_one(p_class)) {
			return memnew(OtherScript(p_class));
		}
		Ref<MissingResource> resource;
		resource.instantiate();
		resource->set_original_class(p_class);
		resource->set_recording_properties(true);
		return resource;
	}
	static String place(const String &p_path) { return ProjectSettings::get_singleton()->localize_path(p_path); }
	static ResourceUID::ID uid(const String &p_path, bool) {
		const ResourceUID::ID *known = uids.getptr(place(p_path));
		return known ? *known : ResourceUID::ID(ResourceUID::INVALID_ID);
	}
	static void install() {
		ResourceLoader::add_resource_format_loader(memnew(OtherFiles), true);
		ResourceSaver::set_get_resource_id_for_path(uid);
	}
	bool recognize_path(const String &, const String &p_type) const override {
		type = p_type;
		return true;
	}
	Ref<Resource> load(const String &, const String &, Error *r_error, bool, float *, CacheMode) override {
		if (r_error) {
			*r_error = OK;
		}
		return make(type);
	}
};

// A resource can have a script of a class that Godot's core does not know, and Godot refuses a stand-in there. Such a
// scene is read twice: the first time finds the classes, and the second has them.
struct OtherScripts {
	static inline HashSet<String> met;
	static inline bool refused = false;
	static constexpr int MOST = 8;
	static inline StringName names[MOST];
	static inline int count = 0;
	template <int N>
	static Object *make(bool) {
		OtherScript *script = new (DefaultAllocator{}) OtherScript(names[N]); // As ClassDB does: memnew would count a reference.
		postinitialize_handler(script);
		return script;
	}
	static bool add() { // Whether there were any new ones.
		static constexpr Object *(*MAKERS[MOST])(bool) = { make<0>, make<1>, make<2>, make<3>, make<4>, make<5>, make<6>, make<7> };
		bool any = false;
		for (const String &name : met) {
			if (count == MOST || ClassDB::classes.has(name)) {
				continue;
			}
			ClassDB::ClassInfo info = *ClassDB::classes.getptr("GDScript");
			info.creation_func = MAKERS[count];
			names[count++] = name;
			ClassDB::classes[name] = info;
			any = true;
		}
		return any;
	}
};

// Counts what Godot reports as an error. It carries on after many of them.
struct GodotErrors {
	static inline int count = 0;
	static void clear() { count = 0; }
	static void report(void *, const char *, const char *, int, const char *p_error, const char *p_message, bool, ErrorHandlerType p_type) {
		const char *what = p_message && *p_message ? p_message : p_error;
		// The guest has none of the scene's classes, so it stands in for each.
		if (!strncmp(what, "Cannot get class", 16) || (!strncmp(what, "Class '", 7) && strstr(what, "' is disabled."))) {
			const String name = String::utf8(what).get_slicec('\'', 1);
			if (OtherScript::is_one(name)) {
				OtherScripts::met.insert(name);
			}
			return;
		}
		if (Reading::strict && OtherScripts::met.size() && !strncmp(what, "Cannot set object script. Parameter", 35)) {
			OtherScripts::refused = true;
			return;
		}
		if (count < 8) {
			fprintf(stderr, "Godot: %s\n", what);
		}
		if (p_type == ERR_HANDLER_WARNING) {
			return;
		}
		count++;
		if (Reading::strict) {
			Reading::stop();
		}
	}
	static void install() {
		static ErrorHandlerList handler;
		handler.errfunc = report;
		add_error_handler(&handler);
		CoreGlobals::print_ready = true; // Until then Godot calls no handler.
	}
};

inline void start_godot() {
	static GuestOS os;
	memnew(Engine);
	NoNetwork::install();
	register_core_types();
	register_early_core_singletons();
	memnew(ProjectSettings);
	register_core_settings();
	register_core_singletons();
	for (int place = 0; place < FileAccess::ACCESS_MAX; place++) {
		FileAccess::make_default<GuestFile>(FileAccess::AccessType(place));
	}
	GDREGISTER_CLASS(Node);
	GDREGISTER_CLASS(MissingNode);
	GDREGISTER_CLASS(SceneState);
	GDREGISTER_CLASS(PackedScene);
	GDREGISTER_CLASS(GDScript);
	SWAP(GDScript::unchecked_scene, ClassDB::classes.getptr("PackedScene")->creation_func);
	ClassDB::classes.getptr("PackedScene")->creation_func = GDScript::checked_scene;
	ResourceLoader::set_create_missing_resources_if_class_unavailable(true);
	// Godot drops a stand-in that is set on a real resource, so every resource is a stand-in, those of the core too.
	LocalVector<StringName> resources;
	ClassDB::get_inheriters_from_class("Resource", resources);
	resources.push_back("Resource");
	for (const StringName &name : resources) {
		if (name != StringName("PackedScene") && name != StringName("GDScript") && name != StringName("MissingResource")) {
			ClassDB::set_class_enabled(name, false);
		}
	}
	OtherFiles::install();
	GodotErrors::install();
}

// The scene in GuestFile::bytes, through Godot's own loader.
inline Ref<PackedScene> read_scene() {
	GodotErrors::clear();
	Reading::strict = true;
	if (GuestFile::bytes.size() > 4 && !memcmp(GuestFile::bytes.ptr(), "RSCC", 4)) { // All of it first, so that its end is known.
		const Ref<FileAccess> file = FileAccess::open("res://performer.scn", FileAccess::READ);
		file->get_32();
		Ref<FileAccessCompressed> compressed;
		compressed.instantiate();
		if (compressed->open_after_magic(file) != OK) {
			Reading::stop();
		}
		Bytes plain;
		for (const char c : { 'R', 'S', 'R', 'C' }) {
			plain.push_back(c);
		}
		for (uint64_t left = compressed->get_length(); left;) {
			const uint64_t n = MIN(left, uint64_t(1) << 20), at = plain.size();
			plain.resize(at + n);
			if (compressed->get_buffer(plain.ptr() + at, n) != n) {
				Reading::stop();
			}
			left -= n;
		}
		SWAP(GuestFile::bytes, plain);
		GuestFile::start = 4;
	}
	// The shortest array item takes 4 bytes in the file and 24 in memory, in a room of up to twice the size.
	Reading::largest = GuestFile::bytes.size() * 16 + (64 << 20);
	Ref<ResourceFormatLoaderBinary> loader;
	loader.instantiate();
	Error error = OK;
	List<String> others; // "uid://...::::path" for each other file that has a UID.
	loader->get_dependencies("res://performer.scn", &others);
	HashSet<ResourceUID::ID> shared; // A copied file can have the UID of the first, and then only the path tells them apart.
	for (const String &other : others) {
		if (!other.begins_with("uid://")) {
			continue;
		}
		const int end = other.find("::");
		const ResourceUID::ID uid = ResourceUID::get_singleton()->text_to_id(other.left(end));
		const String path = other.substr(end + 4);
		OtherFiles::uids[OtherFiles::place(path)] = uid;
		if (ResourceUID::get_singleton()->has_id(uid)) {
			ResourceUID::get_singleton()->remove_id(uid);
			shared.insert(uid);
		} else if (!shared.has(uid)) {
			ResourceUID::get_singleton()->add_id(uid, path);
		}
	}
	Ref<PackedScene> scene = loader->load("res://performer.scn", "", &error);
	while (OtherScripts::refused) {
		OtherScripts::refused = false;
		scene.unref();
		if (!OtherScripts::add()) {
			Reading::stop();
		}
		scene = loader->load("res://performer.scn", "", &error);
	}
	if (error != OK || scene.is_null()) {
		Reading::stop();
	}
	GuestFile::start = 0;
	// It stays strict: a damaged scene can load and still name nodes that are not there.
	Reading::largest = SIZE_MAX;
	return scene;
}
