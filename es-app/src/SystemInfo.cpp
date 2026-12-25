#include "SystemInfo.h"

#include "EmulationStation.h"
#include "LocaleES.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#ifndef WIN32
#include <dlfcn.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/utsname.h>
#include <unistd.h>
#endif

#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif

namespace
{
	std::string firstLine(const std::string& path)
	{
		// (what the device tree has ends in a zero)
		const std::string text = Utils::FileSystem::exists(path) ? Utils::FileSystem::readAllText(path) : "";
		return Utils::String::trim(text.substr(0, text.find_first_of(std::string("\n\0", 2))));
	}

	// "15.5 GB", "8 GB", "512 MB"
	std::string sizeText(uint64_t bytes)
	{
		const double mb = (double)bytes / (1024.0 * 1024.0);
		char text[32];
		snprintf(text, sizeof(text), "%.1f", mb / 1024.0);
		if (mb < 1024.0)
			return std::to_string((int)(mb + 0.5)) + " MB";

		return Utils::String::replace(text, ".0", "") + " GB";
	}

	// The names of the makers without what is not part of them: marks, what the driver adds, double spaces
	std::string cleanName(std::string name)
	{
		for (const char* junk : { "(R)", "(TM)", "(tm)", " CPU", " Processor" })
			name = Utils::String::replace(name, junk, "");

		// "Intel Core i3-2120T @ 2.60GHz", "AMD Ryzen 7 7840HS w/ Radeon 780M Graphics", "llvmpipe (LLVM 20.1.2, 256 bits)",
		// "NVIDIA GeForce RTX 4060/PCIe/SSE2", "NVIDIA Tegra X1/integrated"
		for (const char* tail : { " @", " w/", " with Radeon", " (", "/PCI", "/integrated" })
			name = name.substr(0, name.find(tail));

		if (Utils::String::startsWith(name, "Mesa "))
			name = name.substr(strlen("Mesa "));

		while (name.find("  ") != std::string::npos)
			name = Utils::String::replace(name, "  ", " ");

		return Utils::String::trim(name);
	}

#ifdef __ANDROID__
	std::string property(const char* name)
	{
		char value[PROP_VALUE_MAX] = "";
		__system_property_get(name, value);
		return value;
	}
#endif

#ifndef WIN32
	// ---------------------------------------------------------------------------------------------
	// processors

	// An ARM processor only says numbers: who made it and which one it is
	std::string armName(const std::string& implementer, const std::string& part)
	{
		static const std::map<std::string, std::string> names =
		{
			{ "0x41 0xc07", "Cortex-A7" }, { "0x41 0xc09", "Cortex-A9" }, { "0x41 0xc0f", "Cortex-A15" }, { "0x41 0xd03", "Cortex-A53" },
			{ "0x41 0xd04", "Cortex-A35" }, { "0x41 0xd05", "Cortex-A55" }, { "0x41 0xd07", "Cortex-A57" }, { "0x41 0xd08", "Cortex-A72" },
			{ "0x41 0xd09", "Cortex-A73" }, { "0x41 0xd0a", "Cortex-A75" }, { "0x41 0xd0b", "Cortex-A76" }, { "0x41 0xd0d", "Cortex-A77" },
			{ "0x41 0xd41", "Cortex-A78" }, { "0x41 0xd44", "Cortex-X1" }, { "0x41 0xd46", "Cortex-A510" }, { "0x41 0xd47", "Cortex-A710" },
			{ "0x41 0xd48", "Cortex-X2" }, { "0x41 0xd4d", "Cortex-A715" }, { "0x41 0xd4e", "Cortex-X3" }, { "0x41 0xd80", "Cortex-A520" },
			{ "0x41 0xd81", "Cortex-A720" }, { "0x41 0xd82", "Cortex-X4" }, { "0x51 0x800", "Kryo Gold" }, { "0x51 0x801", "Kryo Silver" },
			{ "0x51 0x802", "Kryo Gold" }, { "0x51 0x803", "Kryo Silver" }, { "0x51 0x804", "Kryo Gold" }, { "0x51 0x805", "Kryo Silver" },
			{ "0x61 0x022", "Apple Icestorm" }, { "0x61 0x023", "Apple Firestorm" }, { "0x61 0x032", "Apple Blizzard" },
			{ "0x61 0x033", "Apple Avalanche" }, { "0x4e 0x003", "NVIDIA Denver 2" }, { "0x4e 0x004", "NVIDIA Carmel" }
		};

		auto it = names.find(implementer + " " + part);
		return it != names.cend() ? it->second : "ARM " + part;
	}

	// One text for each processor of the machine: its name and its threads ("AMD Ryzen 7 7435HS x16"). One that has cores of
	// several kinds has them all ("Cortex-A76 x2, Cortex-A55 x6")
	std::vector<std::string> processors()
	{
		typedef std::vector<std::pair<std::string, int>> Cores; // in the order they are found
		std::map<std::string, Cores> sockets;

		int threads = 0;
		std::map<std::string, std::string> fields;
		auto endOfThread = [&]
		{
			if (fields.count("processor") != 0)
			{
				const std::string model = cleanName(fields["model name"]);
				const std::string name = !fields["CPU part"].empty() ? armName(fields["CPU implementer"], fields["CPU part"]) : model.empty() ? "CPU" : model;

				Cores& cores = sockets[fields["physical id"]];
				auto it = std::find_if(cores.begin(), cores.end(), [&name](const std::pair<std::string, int>& core) { return core.first == name; });
				if (it != cores.end())
					it->second++;
				else
					cores.push_back(std::make_pair(name, 1));

				threads++;
			}

			fields.clear();
		};

		for (const std::string& line : Utils::String::split(Utils::FileSystem::readAllText("/proc/cpuinfo") + "\n\n", '\n'))
		{
			const size_t colon = line.find(':');
			if (Utils::String::trim(line).empty())
				endOfThread();
			else if (colon != std::string::npos)
				fields[Utils::String::trim(line.substr(0, colon))] = Utils::String::trim(line.substr(colon + 1));
		}

		// (a phone turns off the cores that it does not need, and they are not in the list)
		const int all = (int)sysconf(_SC_NPROCESSORS_CONF);
		if (sockets.size() == 1 && sockets.begin()->second.size() == 1 && all > threads)
			sockets.begin()->second.front().second = all;

		std::vector<std::string> texts;
		for (const auto& socket : sockets)
		{
			std::string text;
			for (const auto& core : socket.second)
				text += (text.empty() ? "" : ", ") + core.first + " x" + std::to_string(core.second);
			texts.push_back(text);
		}

		return texts;
	}

	// The machine, or "" when its maker did not write it down
	std::string deviceName()
	{
#ifdef __ANDROID__
		return Utils::String::trim(property("ro.product.manufacturer") + " " + property("ro.product.model"));
#else
		const std::string tree = firstLine("/proc/device-tree/model");
		if (!tree.empty())
			return tree;

		const std::string vendor = firstLine("/sys/class/dmi/id/sys_vendor"), product = firstLine("/sys/class/dmi/id/product_name");
		for (const std::string& name : { vendor, product })
			if (name.empty() || Utils::String::containsIgnoreCase(name, "to be filled") || Utils::String::containsIgnoreCase(name, "system manufacturer") ||
				Utils::String::containsIgnoreCase(name, "system product") || Utils::String::containsIgnoreCase(name, "default string"))
				return "";

		return Utils::String::startsWith(product, vendor) ? product : vendor + " " + product;
#endif
	}

	std::string operatingSystem()
	{
#ifdef __ANDROID__
		return "Android " + property("ro.build.version.release") + " (API " + property("ro.build.version.sdk") + ")";
#else
		for (const std::string& line : Utils::String::split(Utils::FileSystem::readAllText("/etc/os-release"), '\n'))
			if (Utils::String::startsWith(line, "PRETTY_NAME="))
				return Utils::String::replace(line.substr(strlen("PRETTY_NAME=")), "\"", "");

		return "Linux";
#endif
	}

	// ---------------------------------------------------------------------------------------------
	// graphics cards

	struct Gpu
	{
		std::string name;
		std::string opengl;
		std::string gles;
		std::string vulkan;
		std::string driver;
		uint64_t memory = 0;  // its own (0: it uses the one of the system, or it is not known)
		uint32_t vendor = 0;  // the numbers of the PCI bus, to know which card of Vulkan is which of OpenGL
		uint32_t device = 0;
		bool software = false;
	};

	// The names of what draws with the processor. Also asked of a real card: Mesa falls back to it when its driver does not work
	bool drawsBySoftware(const std::string& renderer)
	{
		for (const char* name : { "llvmpipe", "softpipe", "swrast", "SwiftShader" })
			if (Utils::String::containsIgnoreCase(renderer, name))
				return true;

		return false;
	}

	// "4.6 (Core Profile) Mesa 25.2.8" is the version 4.6 of the driver "Mesa 25.2.8"; "OpenGL ES 3.2 V@0502.0 (GIT...)", the 3.2 of "V@0502.0"
	void readVersion(std::string text, std::string& version, std::string& driver)
	{
		if (Utils::String::startsWith(text, "OpenGL ES "))
			text = text.substr(strlen("OpenGL ES "));

		const size_t space = text.find(' ');
		std::vector<std::string> numbers = Utils::String::split(text.substr(0, space), '.');
		if (numbers.size() < 2)
			return;

		version = numbers[0] + "." + numbers[1];

		std::string rest = space == std::string::npos ? "" : Utils::String::trim(text.substr(space));
		if (!rest.empty() && rest[0] == '(')
			rest = Utils::String::trim(rest.substr(std::min(rest.size(), rest.find(')') + 1)));

		rest = rest.substr(0, rest.find(" ("));
		if (!rest.empty())
			driver = rest;
	}

	// The part of Vulkan that is asked here (its headers are not among what is needed to build this). The structures are the ones
	// of the standard, up to where they are read
	namespace Vulkan
	{
		struct InstanceInfo { uint32_t type; const void* next; uint32_t flags; const void* application; uint32_t layers; const char* const* layerNames; uint32_t extensions; const char* const* extensionNames; };
		struct Properties { uint32_t api, driver, vendor, device, type; char name[256]; char rest[2048]; };
		struct MemoryType { uint32_t flags, heap; };
		struct MemoryHeap { uint64_t size; uint32_t flags; };
		struct Memory { uint32_t typeCount; MemoryType types[32]; uint32_t heapCount; MemoryHeap heaps[16]; };

		typedef void* (*GetProc)(void* instance, const char* name);
		typedef int32_t (*CreateInstance)(const InstanceInfo*, const void*, void**);
		typedef void (*DestroyInstance)(void*, const void*);
		typedef int32_t (*EnumerateDevices)(void*, uint32_t*, void**);
		typedef void (*GetProperties)(void*, Properties*);
		typedef void (*GetMemory)(void*, Memory*);

		const uint32_t INSTANCE_INFO = 1;             // VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO
		const uint32_t DISCRETE = 2, SOFTWARE = 4;    // VkPhysicalDeviceType
		const uint32_t DEVICE_LOCAL = 1;              // VK_MEMORY_HEAP_DEVICE_LOCAL_BIT

		std::vector<Gpu> cards()
		{
			std::vector<Gpu> gpus;

			// (it is not closed: some drivers do not take being unloaded well)
			void* library = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
			if (library == nullptr)
				library = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);

			auto get = library == nullptr ? nullptr : (GetProc)dlsym(library, "vkGetInstanceProcAddr");
			auto create = get == nullptr ? nullptr : (CreateInstance)get(nullptr, "vkCreateInstance");
			if (create == nullptr)
				return gpus;

			InstanceInfo info = {};
			info.type = INSTANCE_INFO;
			void* instance = nullptr;
			if (create(&info, nullptr, &instance) != 0 || instance == nullptr)
				return gpus;

			auto enumerate = (EnumerateDevices)get(instance, "vkEnumeratePhysicalDevices");
			auto properties = (GetProperties)get(instance, "vkGetPhysicalDeviceProperties");
			auto memory = (GetMemory)get(instance, "vkGetPhysicalDeviceMemoryProperties");
			auto destroy = (DestroyInstance)get(instance, "vkDestroyInstance");

			uint32_t count = 0;
			if (enumerate != nullptr && properties != nullptr && memory != nullptr && enumerate(instance, &count, nullptr) == 0 && count > 0)
			{
				std::vector<void*> devices(count);
				if (enumerate(instance, &count, devices.data()) >= 0)
					for (uint32_t i = 0; i < count; i++)
					{
						Properties found = {};
						properties(devices[i], &found);

						Gpu gpu;
						gpu.name = cleanName(found.name);
						gpu.vulkan = std::to_string(found.api >> 22 & 0x7F) + "." + std::to_string(found.api >> 12 & 0x3FF);
						gpu.vendor = found.vendor;
						gpu.device = found.device;
						gpu.software = found.type == SOFTWARE || drawsBySoftware(found.name);

						Memory heaps = {};
						memory(devices[i], &heaps);
						if (found.type == DISCRETE)
							for (uint32_t h = 0; h < std::min(heaps.heapCount, 16u); h++)
								if (heaps.heaps[h].flags & DEVICE_LOCAL)
									gpu.memory = std::max(gpu.memory, heaps.heaps[h].size);

						gpus.push_back(gpu);
					}
			}

			if (destroy != nullptr)
				destroy(instance, nullptr);

			return gpus;
		}
	}

#ifndef __ANDROID__
	// The same with EGL, which can make a context in every card, not only in the one that draws
	namespace Egl
	{
		typedef void* (*GetProc)(const char*);
		typedef const char* (*QueryString)(void* display, int32_t name);
		typedef uint32_t (*QueryDevices)(int32_t max, void** devices, int32_t* count);
		typedef const char* (*QueryDeviceString)(void* device, int32_t name);
		typedef void* (*GetPlatformDisplay)(uint32_t platform, void* native, const int32_t* attributes);
		typedef uint32_t (*Initialize)(void* display, int32_t* major, int32_t* minor);
		typedef uint32_t (*Terminate)(void* display);
		typedef uint32_t (*ReleaseThread)();
		typedef uint32_t (*BindApi)(uint32_t api);
		typedef uint32_t (*ChooseConfig)(void* display, const int32_t* attributes, void** configs, int32_t size, int32_t* count);
		typedef void* (*CreateContext)(void* display, void* config, void* share, const int32_t* attributes);
		typedef uint32_t (*DestroyContext)(void* display, void* context);
		typedef void* (*CreatePbuffer)(void* display, void* config, const int32_t* attributes);
		typedef uint32_t (*DestroySurface)(void* display, void* surface);
		typedef uint32_t (*MakeCurrent)(void* display, void* draw, void* read, void* context);
		typedef const unsigned char* (*GetString)(uint32_t name);

		const int32_t NONE = 0x3038, EXTENSIONS = 0x3055, DRM_FILE = 0x3233;
		const uint32_t PLATFORM_DEVICE = 0x313F, API_OPENGL = 0x30A2, API_GLES = 0x30A0;
		const int32_t SURFACE_TYPE = 0x3033, PBUFFER_BIT = 1, RENDERABLE_TYPE = 0x3040, OPENGL_BIT = 8, GLES2_BIT = 4;
		const int32_t WIDTH = 0x3057, HEIGHT = 0x3056;
		const int32_t MAJOR = 0x3098, MINOR = 0x30FB, PROFILE = 0x30FD, CORE = 1;
		const uint32_t GL_RENDERER_NAME = 0x1F01, GL_VERSION_NAME = 0x1F02;

		class Library
		{
		public:
			bool open()
			{
				void* library = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL); // (not closed either)
				if (library == nullptr)
					return false;

				getProc = (GetProc)dlsym(library, "eglGetProcAddress");
				queryString = (QueryString)dlsym(library, "eglQueryString");
				initialize = (Initialize)dlsym(library, "eglInitialize");
				terminate = (Terminate)dlsym(library, "eglTerminate");
				releaseThread = (ReleaseThread)dlsym(library, "eglReleaseThread");
				bindApi = (BindApi)dlsym(library, "eglBindAPI");
				chooseConfig = (ChooseConfig)dlsym(library, "eglChooseConfig");
				createContext = (CreateContext)dlsym(library, "eglCreateContext");
				destroyContext = (DestroyContext)dlsym(library, "eglDestroyContext");
				createPbuffer = (CreatePbuffer)dlsym(library, "eglCreatePbufferSurface");
				destroySurface = (DestroySurface)dlsym(library, "eglDestroySurface");
				makeCurrent = (MakeCurrent)dlsym(library, "eglMakeCurrent");

				if (!getProc || !queryString || !initialize || !terminate || !releaseThread || !bindApi || !chooseConfig || !createContext ||
					!destroyContext || !createPbuffer || !destroySurface || !makeCurrent)
					return false;

				const char* extensions = queryString(nullptr, EXTENSIONS);
				if (extensions == nullptr || strstr(extensions, "EGL_EXT_platform_device") == nullptr)
					return false;

				queryDevices = (QueryDevices)getProc("eglQueryDevicesEXT");
				queryDeviceString = (QueryDeviceString)getProc("eglQueryDeviceStringEXT");
				getPlatformDisplay = (GetPlatformDisplay)getProc("eglGetPlatformDisplayEXT");
				getString = (GetString)getProc("glGetString");
				return queryDevices && queryDeviceString && getPlatformDisplay && getString;
			}

			// The highest version of an API in a display, and who draws there
			void version(void* display, uint32_t api, std::string& version, std::string& driver, std::string& renderer)
			{
				const int32_t wanted[] = { SURFACE_TYPE, PBUFFER_BIT, RENDERABLE_TYPE, api == API_OPENGL ? OPENGL_BIT : GLES2_BIT, NONE };
				void* config = nullptr;
				int32_t count = 0;
				if (!bindApi(api) || !chooseConfig(display, wanted, &config, 1, &count) || count < 1)
					return;

				// (what is asked for is the least; without a core profile the old cards only tell the version of the other one)
				const int32_t core[] = { MAJOR, 3, MINOR, 2, PROFILE, CORE, NONE };
				const int32_t gles3[] = { MAJOR, 3, NONE }, gles2[] = { MAJOR, 2, NONE }, any[] = { NONE };
				void* context = createContext(display, config, nullptr, api == API_OPENGL ? core : gles3);
				if (context == nullptr)
					context = createContext(display, config, nullptr, api == API_OPENGL ? any : gles2);
				if (context == nullptr)
					return;

				const int32_t size[] = { WIDTH, 1, HEIGHT, 1, NONE };
				void* surface = createPbuffer(display, config, size);
				if (surface != nullptr && makeCurrent(display, surface, surface, context))
				{
					const char* text = (const char*)getString(GL_VERSION_NAME);
					const char* name = (const char*)getString(GL_RENDERER_NAME);
					if (text != nullptr)
						readVersion(text, version, driver);
					if (name != nullptr)
						renderer = name;

					makeCurrent(display, nullptr, nullptr, nullptr);
				}

				if (surface != nullptr)
					destroySurface(display, surface);
				destroyContext(display, context);
			}

			std::vector<Gpu> cards()
			{
				std::vector<Gpu> gpus;
				void* devices[16];
				int32_t count = 0;
				if (!queryDevices(16, devices, &count))
					return gpus;

				for (int32_t i = 0; i < count; i++)
				{
					void* display = getPlatformDisplay(PLATFORM_DEVICE, devices[i], nullptr);
					if (display == nullptr || !initialize(display, nullptr, nullptr))
						continue;

					Gpu gpu;
					std::string renderer;
					version(display, API_OPENGL, gpu.opengl, gpu.driver, renderer);
					version(display, API_GLES, gpu.gles, gpu.driver, renderer);
					terminate(display);

					const char* extensions = queryDeviceString(devices[i], EXTENSIONS);
					gpu.software = drawsBySoftware(renderer) || (extensions != nullptr && strstr(extensions, "EGL_MESA_device_software") != nullptr);
					gpu.name = cleanName(renderer);

					const char* file = queryDeviceString(devices[i], DRM_FILE);
					if (file != nullptr)
					{
						const std::string device = "/sys/class/drm/" + Utils::FileSystem::getFileName(file) + "/device/";
						gpu.vendor = (uint32_t)strtoul(firstLine(device + "vendor").c_str(), nullptr, 16);
						gpu.device = (uint32_t)strtoul(firstLine(device + "device").c_str(), nullptr, 16);
					}

					if (!gpu.name.empty())
						gpus.push_back(gpu);
				}

				releaseThread();
				return gpus;
			}

		private:
			GetProc getProc; QueryString queryString; Initialize initialize; Terminate terminate; ReleaseThread releaseThread; BindApi bindApi;
			ChooseConfig chooseConfig; CreateContext createContext; DestroyContext destroyContext; CreatePbuffer createPbuffer;
			DestroySurface destroySurface; MakeCurrent makeCurrent; QueryDevices queryDevices; QueryDeviceString queryDeviceString;
			GetPlatformDisplay getPlatformDisplay; GetString getString;
		};
	}
#endif

	// Every card once, with what Vulkan and OpenGL say of it
	std::vector<Gpu> graphicsCards(const SystemInfo::Driver& driver)
	{
		std::vector<Gpu> gpus, others;
		const auto same = [](const Gpu& a, const Gpu& b) { return a.software == b.software && a.vendor == b.vendor && a.device == b.device; };

		// (a card with two drivers installed is twice in the list: the first one is what the games take)
		for (const Gpu& gpu : Vulkan::cards())
			if (std::none_of(gpus.cbegin(), gpus.cend(), [&](const Gpu& other) { return same(gpu, other); }))
				gpus.push_back(gpu);

#ifndef __ANDROID__
		Egl::Library egl;
		if (egl.open())
			others = egl.cards();
#endif

		// without that (Android, an old EGL): the card that draws, which is all that OpenGL knows
		if (others.empty())
		{
			Gpu current;
			for (const auto& row : driver)
			{
				if (row.first == "RENDERER")
				{
					current.name = cleanName(row.second);
					current.software = drawsBySoftware(row.second);
				}
				else if (row.first == "VERSION")
					readVersion(row.second, Utils::String::startsWith(row.second, "OpenGL ES") ? current.gles : current.opengl, current.driver);
			}
			if (!current.name.empty())
				others.push_back(current);
		}

		// the card is the one with the same numbers; one that has none (it is not in a PCI bus) is the only one there is
		for (const Gpu& other : others)
		{
			auto it = std::find_if(gpus.begin(), gpus.end(), [&](const Gpu& gpu) { return same(gpu, other) || (other.device == 0 && gpu.software == other.software); });
			if (it == gpus.end())
				gpus.push_back(other);
			else if (it->driver.empty())
			{
				it->opengl = other.opengl;
				it->gles = other.gles;
				it->driver = other.driver;
			}
		}

		// what draws with the processor only shows when there is nothing else (a virtual machine)
		if (std::any_of(gpus.cbegin(), gpus.cend(), [](const Gpu& gpu) { return !gpu.software; }))
			gpus.erase(std::remove_if(gpus.begin(), gpus.end(), [](const Gpu& gpu) { return gpu.software; }), gpus.end());

		return gpus;
	}
#endif // WIN32
}

#ifndef WIN32
// The address of each network interface that is up, but the ones that are only of this machine (the loopback, virtual machines)
static std::vector<std::pair<std::string, std::string>> networkAddresses()
{
	std::vector<std::pair<std::string, std::string>> addresses;

	ifaddrs* interfaces = nullptr;
	if (getifaddrs(&interfaces) != 0)
		return addresses;

	for (const ifaddrs* it = interfaces; it != nullptr; it = it->ifa_next)
	{
		const std::string name = it->ifa_name;
		const auto is = [&name](const char* prefix) { return Utils::String::startsWith(name, prefix); };
		if (it->ifa_addr == nullptr || it->ifa_addr->sa_family != AF_INET || !(it->ifa_flags & IFF_UP) || (it->ifa_flags & IFF_LOOPBACK) ||
			is("virbr") || is("docker") || is("br-") || is("veth"))
			continue;

		char text[INET_ADDRSTRLEN];
		if (inet_ntop(AF_INET, &reinterpret_cast<const sockaddr_in*>(it->ifa_addr)->sin_addr, text, sizeof(text)) != nullptr)
			addresses.push_back(std::make_pair((is("wl") ? _("WI-FI") + " " : is("e") ? _("ETHERNET") + " " : std::string()) + "(" + name + ")", text));
	}

	freeifaddrs(interfaces);
	return addresses;
}
#endif

std::string SystemInfo::retroboxVersion()
{
	const char* root = getenv("RETROBOX_ROOTDIR");
	const std::string version = firstLine((root != nullptr && *root != '\0' ? std::string(root) : "/opt/retrobox") + "/VERSION");
	return Utils::String::startsWith(version, "v") ? version.substr(1) : version;
}

std::vector<SystemInfo::Group> SystemInfo::read(const Driver& driver)
{
	std::vector<Group> groups;
	auto add = [&groups](const std::string& label, const std::string& value)
	{
		if (!value.empty())
			groups.back().rows.push_back(std::make_pair(label, value));
	};

	groups.push_back({ "SOFTWARE", {} });
	add("RETROSTATION", PROGRAM_VERSION_STRING);

#ifndef WIN32
	add("RETROBOX-CORE", retroboxVersion());
	add(_("OPERATING SYSTEM"), operatingSystem());

	struct utsname kernel;
	if (uname(&kernel) == 0)
		add("KERNEL", std::string(kernel.sysname) + " " + kernel.release + " (" + kernel.machine + ")");
	add(_("ICONS"), "Remix Icon");

	groups.push_back({ "HARDWARE", {} });
	add(_("DEVICE"), deviceName());
#ifdef __ANDROID__
	add("CHIP", Utils::String::trim(property("ro.soc.manufacturer") + " " + property("ro.soc.model")));
#endif

	const std::vector<std::string> cpus = processors();
	for (size_t i = 0; i < cpus.size(); i++)
		add(cpus.size() == 1 ? "CPU" : "CPU " + std::to_string(i + 1), cpus[i]);

	add("RAM", sizeText((uint64_t)sysconf(_SC_PHYS_PAGES) * (uint64_t)sysconf(_SC_PAGESIZE)));

	int number = 1;
	for (const Gpu& gpu : graphicsCards(driver))
	{
		groups.push_back({ "GPU " + std::to_string(number++), {} });
		add(_("NAME"), gpu.name);
		add("VRAM", gpu.memory > 0 ? sizeText(gpu.memory) : "");
		add("OPENGL", gpu.opengl);
		add("OPENGL ES", gpu.gles);
		add("VULKAN", gpu.vulkan);
		add(_("DRIVER"), gpu.driver);
	}

	const auto addresses = networkAddresses();
	if (!addresses.empty())
		groups.push_back({ _("NETWORK"), addresses });
#endif

	return groups;
}
