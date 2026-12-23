#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// The few compute steps the guest needs, on Vulkan. The loader is opened at run
// time, so a computer without Vulkan gets a clear message instead of a crash.
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#define GPU_INSTANCE_CALLS(X) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) X(vkGetPhysicalDeviceQueueFamilyProperties) \
		X(vkGetPhysicalDeviceMemoryProperties) X(vkCreateDevice) X(vkGetDeviceQueue) X(vkCreateBuffer) X(vkGetBufferMemoryRequirements) \
				X(vkAllocateMemory) X(vkBindBufferMemory) X(vkMapMemory) X(vkUnmapMemory) X(vkDestroyBuffer) X(vkFreeMemory) X(vkCreateShaderModule) \
						X(vkDestroyShaderModule) X(vkCreateDescriptorSetLayout) X(vkCreatePipelineLayout) X(vkCreatePipelineCache) X(vkGetPipelineCacheData) \
								X(vkCreateComputePipelines) X(vkCreateDescriptorPool) X(vkResetDescriptorPool) X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) \
										X(vkCreateCommandPool) X(vkAllocateCommandBuffers) X(vkBeginCommandBuffer) X(vkEndCommandBuffer) X(vkCmdBindPipeline) \
												X(vkCmdBindDescriptorSets) X(vkCmdDispatch) X(vkCmdCopyBuffer) X(vkCmdPipelineBarrier) X(vkQueueSubmit) X(vkQueueWaitIdle)

class Gpu {
	static constexpr uint32_t BINDINGS = 3;
	struct Buffer {
		VkBuffer handle;
		VkDeviceMemory memory;
		VkDeviceSize size;
	};
#define X(name) PFN_##name name = nullptr;
	GPU_INSTANCE_CALLS(X)
#undef X
	VkPhysicalDevice physical = VK_NULL_HANDLE;
	VkDevice device = VK_NULL_HANDLE;
	VkQueue queue = VK_NULL_HANDLE;
	VkCommandBuffer commands = VK_NULL_HANDLE;
	VkDescriptorSetLayout layout = VK_NULL_HANDLE;
	VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
	VkPipelineCache cache = VK_NULL_HANDLE;
	VkDescriptorPool pool = VK_NULL_HANDLE;
	VkPhysicalDeviceMemoryProperties memory{};
	std::string device_name, cache_path;
	std::map<uint32_t, Buffer> buffers;
	std::vector<VkPipeline> pipelines;
	uint32_t next = 1;

	static void check(VkResult p_result, const char *p_step) {
		if (p_result != VK_SUCCESS) {
			throw std::runtime_error(std::string("The graphics device failed to ") + p_step + " (" + std::to_string(p_result) + ").");
		}
	}
	static PFN_vkGetInstanceProcAddr loader() {
#ifdef _WIN32
		HMODULE library = LoadLibraryA("vulkan-1.dll");
		return library ? PFN_vkGetInstanceProcAddr(reinterpret_cast<void *>(GetProcAddress(library, "vkGetInstanceProcAddr"))) : nullptr;
#else
		for (const char *path : { "libvulkan.so.1", "libvulkan.dylib", "libMoltenVK.dylib" }) {
			if (void *library = dlopen(path, RTLD_NOW)) {
				return PFN_vkGetInstanceProcAddr(dlsym(library, "vkGetInstanceProcAddr"));
			}
		}
		return nullptr;
#endif
	}
	Buffer allocate(VkDeviceSize p_size, VkBufferUsageFlags p_usage, VkMemoryPropertyFlags p_flags) {
		Buffer out{ VK_NULL_HANDLE, VK_NULL_HANDLE, p_size };
		VkBufferCreateInfo info{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
		info.size = p_size;
		info.usage = p_usage;
		check(vkCreateBuffer(device, &info, nullptr, &out.handle), "create a buffer");
		VkMemoryRequirements need;
		vkGetBufferMemoryRequirements(device, out.handle, &need);
		uint32_t type = 0;
		while (type < memory.memoryTypeCount && !(need.memoryTypeBits >> type & 1 && (memory.memoryTypes[type].propertyFlags & p_flags) == p_flags)) {
			type++;
		}
		if (type == memory.memoryTypeCount) {
			check(VK_ERROR_OUT_OF_DEVICE_MEMORY, "find memory");
		}
		VkMemoryAllocateInfo want{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
		want.allocationSize = need.size;
		want.memoryTypeIndex = type;
		check(vkAllocateMemory(device, &want, nullptr, &out.memory), "allocate memory");
		check(vkBindBufferMemory(device, out.handle, out.memory, 0), "bind memory");
		return out;
	}
	void release(const Buffer &p_buffer) {
		vkDestroyBuffer(device, p_buffer.handle, nullptr);
		vkFreeMemory(device, p_buffer.memory, nullptr);
	}
	Buffer staging(VkDeviceSize p_size, VkBufferUsageFlags p_usage) { return allocate(p_size, p_usage, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT); }
	void begin() {
		VkCommandBufferBeginInfo info{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
		info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
		check(vkBeginCommandBuffer(commands, &info), "record commands");
	}
	void barrier() {
		VkMemoryBarrier all{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
		all.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
		all.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_HOST_READ_BIT;
		vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT | VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &all, 0, nullptr, 0, nullptr);
	}
	void finish() {
		barrier();
		check(vkEndCommandBuffer(commands), "record commands");
		VkSubmitInfo submit{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
		submit.commandBufferCount = 1;
		submit.pCommandBuffers = &commands;
		check(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE), "start its work");
		check(vkQueueWaitIdle(queue), "finish its work");
	}
	const Buffer &find(uint32_t p_id) const {
		const auto entry = buffers.find(p_id);
		if (entry == buffers.end()) {
			throw std::runtime_error("the guest named a buffer that does not exist");
		}
		return entry->second;
	}

public:
	const std::string &name() const { return device_name; }
	void open(const std::string &p_cache) {
		cache_path = p_cache;
		const char *missing = "Godot scene export needs a graphics card with Vulkan, and this computer did not offer one.";
		const PFN_vkGetInstanceProcAddr get = loader();
		if (!get) {
			throw std::runtime_error(missing);
		}
		VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO };
		app.apiVersion = VK_API_VERSION_1_1;
		VkInstanceCreateInfo info{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
		info.pApplicationInfo = &app;
		VkInstance instance;
		if (PFN_vkCreateInstance(get(nullptr, "vkCreateInstance"))(&info, nullptr, &instance) != VK_SUCCESS) {
			throw std::runtime_error(missing);
		}
#define X(name) \
	if (!(name = PFN_##name(get(instance, #name)))) \
		throw std::runtime_error(missing);
		GPU_INSTANCE_CALLS(X)
#undef X
		uint32_t count = 0;
		vkEnumeratePhysicalDevices(instance, &count, nullptr);
		std::vector<VkPhysicalDevice> devices(count);
		vkEnumeratePhysicalDevices(instance, &count, devices.data());
		uint32_t family = 0;
		int best = 0;
		for (VkPhysicalDevice candidate : devices) {
			VkPhysicalDeviceProperties properties;
			vkGetPhysicalDeviceProperties(candidate, &properties);
			// A processor pretending to be a graphics card does not count.
			const int score = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2
																																								  : 0;
			uint32_t n = 0;
			vkGetPhysicalDeviceQueueFamilyProperties(candidate, &n, nullptr);
			std::vector<VkQueueFamilyProperties> families(n);
			vkGetPhysicalDeviceQueueFamilyProperties(candidate, &n, families.data());
			for (uint32_t i = 0; i < n && score > best; i++) {
				if (families[i].queueFlags & VK_QUEUE_COMPUTE_BIT) {
					best = score;
					physical = candidate;
					family = i;
					device_name = properties.deviceName;
				}
			}
		}
		if (!best) {
			throw std::runtime_error(missing);
		}
		vkGetPhysicalDeviceMemoryProperties(physical, &memory);
		const float priority = 1;
		VkDeviceQueueCreateInfo queues{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
		queues.queueFamilyIndex = family;
		queues.queueCount = 1;
		queues.pQueuePriorities = &priority;
		VkDeviceCreateInfo create{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
		create.queueCreateInfoCount = 1;
		create.pQueueCreateInfos = &queues;
		check(vkCreateDevice(physical, &create, nullptr, &device), "start");
		vkGetDeviceQueue(device, family, 0, &queue);
		VkCommandPoolCreateInfo command_pool{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
		command_pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
		command_pool.queueFamilyIndex = family;
		VkCommandBufferAllocateInfo buffer{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
		check(vkCreateCommandPool(device, &command_pool, nullptr, &buffer.commandPool), "start");
		buffer.commandBufferCount = 1;
		check(vkAllocateCommandBuffers(device, &buffer, &commands), "start");
		VkDescriptorSetLayoutBinding bindings[BINDINGS]{};
		for (uint32_t i = 0; i < BINDINGS; i++) {
			bindings[i] = { i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
		}
		VkDescriptorSetLayoutCreateInfo set{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
		set.bindingCount = BINDINGS;
		set.pBindings = bindings;
		check(vkCreateDescriptorSetLayout(device, &set, nullptr, &layout), "start");
		VkPipelineLayoutCreateInfo sets{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
		sets.setLayoutCount = 1;
		sets.pSetLayouts = &layout;
		check(vkCreatePipelineLayout(device, &sets, nullptr, &pipeline_layout), "start");
		const VkDescriptorPoolSize size{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BINDINGS };
		VkDescriptorPoolCreateInfo descriptors{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
		descriptors.maxSets = 1;
		descriptors.poolSizeCount = 1;
		descriptors.pPoolSizes = &size;
		check(vkCreateDescriptorPool(device, &descriptors, nullptr, &pool), "start");
		std::vector<char> saved;
		if (!cache_path.empty()) {
			std::ifstream file(cache_path, std::ios::binary);
			saved.assign(std::istreambuf_iterator<char>(file), {});
		}
		VkPipelineCacheCreateInfo caches{ VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO };
		caches.initialDataSize = saved.size();
		caches.pInitialData = saved.data();
		check(vkCreatePipelineCache(device, &caches, nullptr, &cache), "start");
	}
	// Compiling the encoder takes seconds the first time, so the driver's result is kept.
	void save_cache() {
		if (cache_path.empty() || pipelines.empty()) {
			return;
		}
		size_t size = 0;
		if (vkGetPipelineCacheData(device, cache, &size, nullptr) != VK_SUCCESS) {
			return;
		}
		std::vector<char> data(size);
		if (vkGetPipelineCacheData(device, cache, &size, data.data()) == VK_SUCCESS) {
			std::ofstream(cache_path, std::ios::binary).write(data.data(), size);
		}
	}
	uint32_t shader_create(const std::vector<uint8_t> &p_spirv) {
		VkShaderModuleCreateInfo info{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
		std::vector<uint32_t> words((p_spirv.size() + 3) / 4);
		memcpy(words.data(), p_spirv.data(), p_spirv.size());
		info.codeSize = p_spirv.size();
		info.pCode = words.data();
		VkShaderModule module;
		check(vkCreateShaderModule(device, &info, nullptr, &module), "read a shader");
		VkComputePipelineCreateInfo create{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
		create.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, module, "main", nullptr };
		create.layout = pipeline_layout;
		pipelines.push_back(VK_NULL_HANDLE);
		check(vkCreateComputePipelines(device, cache, 1, &create, nullptr, &pipelines.back()), "build a shader");
		vkDestroyShaderModule(device, module, nullptr);
		return pipelines.size();
	}
	uint32_t storage_buffer_create(uint64_t p_size, const std::vector<uint8_t> &p_data) {
		const Buffer buffer = allocate(p_size, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
		if (!p_data.empty()) {
			const Buffer from = staging(p_size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
			void *mapped;
			check(vkMapMemory(device, from.memory, 0, p_size, 0, &mapped), "map memory");
			memcpy(mapped, p_data.data(), p_data.size());
			vkUnmapMemory(device, from.memory);
			const VkBufferCopy all{ 0, 0, p_size };
			begin();
			vkCmdCopyBuffer(commands, from.handle, buffer.handle, 1, &all);
			finish();
			release(from);
		}
		buffers[next] = buffer;
		return next++;
	}
	void dispatch(uint32_t p_shader, const std::vector<uint32_t> &p_ids, uint32_t p_x, uint32_t p_y, uint32_t p_z) {
		if (p_shader == 0 || p_shader > pipelines.size() || p_ids.size() != BINDINGS) {
			throw std::runtime_error("the guest dispatched a shader that does not exist");
		}
		vkResetDescriptorPool(device, pool, 0);
		VkDescriptorSetAllocateInfo info{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
		info.descriptorPool = pool;
		info.descriptorSetCount = 1;
		info.pSetLayouts = &layout;
		VkDescriptorSet set;
		check(vkAllocateDescriptorSets(device, &info, &set), "bind buffers");
		VkDescriptorBufferInfo views[BINDINGS];
		VkWriteDescriptorSet writes[BINDINGS]{};
		for (uint32_t i = 0; i < BINDINGS; i++) {
			views[i] = { find(p_ids[i]).handle, 0, VK_WHOLE_SIZE };
			writes[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, i, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &views[i], nullptr };
		}
		vkUpdateDescriptorSets(device, BINDINGS, writes, 0, nullptr);
		begin();
		vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, pipelines[p_shader - 1]);
		vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_layout, 0, 1, &set, 0, nullptr);
		vkCmdDispatch(commands, p_x, p_y, p_z);
		finish();
	}
	std::vector<uint8_t> buffer_get_data(uint32_t p_id) {
		const Buffer &buffer = find(p_id);
		const Buffer to = staging(buffer.size, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
		const VkBufferCopy all{ 0, 0, buffer.size };
		begin();
		vkCmdCopyBuffer(commands, buffer.handle, to.handle, 1, &all);
		finish();
		void *mapped;
		check(vkMapMemory(device, to.memory, 0, buffer.size, 0, &mapped), "map memory");
		std::vector<uint8_t> out(static_cast<uint8_t *>(mapped), static_cast<uint8_t *>(mapped) + buffer.size);
		vkUnmapMemory(device, to.memory);
		release(to);
		return out;
	}
	void free_rid(uint32_t p_id) {
		release(find(p_id));
		buffers.erase(p_id);
	}
};
