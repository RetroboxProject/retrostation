#ifdef __ANDROID__

#include "platform/android/AndroidBridge.h"

#include <android/log.h>
#include <jni.h>
#include <unistd.h>

#include <cstdio>
#include <string>
#include <thread>

namespace
{
	const char* const LOG_TAG = "RetroStation";

	// Must match android/app/src/main/java/org/retrobox/retrostation/Bridge.kt
	const char* const BRIDGE_CLASS = "org/retrobox/retrostation/Bridge";

	// Filled in by JNI_OnLoad. The class is looked up there because only that call is made with
	// the application's class loader: a thread started by C++ (a std::thread, say) would not find
	// the class by name later.
	JavaVM* sVm = nullptr;
	jclass sBridgeClass = nullptr; // global reference
	jmethodID sRunMethod = nullptr;
	jmethodID sListAppsMethod = nullptr;
	jmethodID sAppIconMethod = nullptr;
	jmethodID sAppsVersionMethod = nullptr;

	bool startsWith(const std::string& text, const char* prefix)
	{
		return text.rfind(prefix, 0) == 0;
	}

	// Gives the calling thread a JNIEnv, and lets go of it at the end if it had to be attached
	class ScopedEnv
	{
	public:
		ScopedEnv() : mEnv(nullptr), mAttached(false)
		{
			if (sVm == nullptr)
				return;

			const jint status = sVm->GetEnv(reinterpret_cast<void**>(&mEnv), JNI_VERSION_1_6);
			if (status == JNI_EDETACHED)
			{
				if (sVm->AttachCurrentThread(&mEnv, nullptr) == JNI_OK)
					mAttached = true;
				else
					mEnv = nullptr;
			}
			else if (status != JNI_OK)
				mEnv = nullptr;
		}

		~ScopedEnv()
		{
			if (mAttached)
				sVm->DetachCurrentThread();
		}

		ScopedEnv(const ScopedEnv&) = delete;
		ScopedEnv& operator=(const ScopedEnv&) = delete;

		JNIEnv* get() const { return mEnv; }

	private:
		JNIEnv* mEnv;
		bool mAttached;
	};

	bool isReady(JNIEnv* env)
	{
		return env != nullptr && sBridgeClass != nullptr && sRunMethod != nullptr && sListAppsMethod != nullptr &&
			sAppIconMethod != nullptr && sAppsVersionMethod != nullptr;
	}

	// True when the call threw: the exception is logged and cleared
	bool failed(JNIEnv* env)
	{
		if (!env->ExceptionCheck())
			return false;

		env->ExceptionDescribe();
		env->ExceptionClear();
		return true;
	}

	std::string toString(JNIEnv* env, jstring text)
	{
		if (text == nullptr)
			return std::string();

		const char* chars = env->GetStringUTFChars(text, nullptr);
		if (chars == nullptr)
			return std::string();

		std::string result(chars);
		env->ReleaseStringUTFChars(text, chars);
		return result;
	}

	jmethodID findStatic(JNIEnv* env, const char* name, const char* signature)
	{
		jmethodID method = env->GetStaticMethodID(sBridgeClass, name, signature);
		if (method == nullptr)
		{
			env->ExceptionClear();
			__android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "JNI_OnLoad: Bridge.%s%s not found", name, signature);
		}
		return method;
	}

	// Android drops what a process writes to stdout and stderr, and that is where the debug log
	// of EmulationStation goes (--debug). A pipe takes both and a thread passes them to logcat,
	// one line at a time, under the tag "ES".
	void forwardOutputToLogcat()
	{
		static int fds[2];
		if (pipe(fds) != 0)
			return;

		setvbuf(stdout, nullptr, _IOLBF, 0);
		setvbuf(stderr, nullptr, _IONBF, 0);
		dup2(fds[1], STDOUT_FILENO);
		dup2(fds[1], STDERR_FILENO);

		std::thread([]
		{
			char chunk[1024];
			std::string pending;
			ssize_t count;
			while ((count = read(fds[0], chunk, sizeof(chunk))) > 0)
			{
				pending.append(chunk, static_cast<size_t>(count));

				size_t end;
				while ((end = pending.find('\n')) != std::string::npos)
				{
					__android_log_write(ANDROID_LOG_INFO, "ES", pending.substr(0, end).c_str());
					pending.erase(0, end + 1);
				}
			}
		}).detach();
	}
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* /*reserved*/)
{
	sVm = vm;

	forwardOutputToLogcat();

	JNIEnv* env = nullptr;
	if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK)
		return JNI_ERR;

	jclass local = env->FindClass(BRIDGE_CLASS);
	if (local == nullptr)
	{
		env->ExceptionClear();
		__android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "JNI_OnLoad: class %s not found", BRIDGE_CLASS);
		return JNI_ERR;
	}

	sBridgeClass = static_cast<jclass>(env->NewGlobalRef(local));
	env->DeleteLocalRef(local);

	sRunMethod = findStatic(env, "run", "(Ljava/lang/String;)I");
	sListAppsMethod = findStatic(env, "listApps", "()[Ljava/lang/String;");
	sAppIconMethod = findStatic(env, "appIcon", "(Ljava/lang/String;I)[B");
	sAppsVersionMethod = findStatic(env, "appsVersion", "()I");

	return (sRunMethod && sListAppsMethod && sAppIconMethod && sAppsVersionMethod) ? JNI_VERSION_1_6 : JNI_ERR;
}

namespace AndroidBridge
{
	bool isAndroidCommand(const std::string& command)
	{
		return startsWith(command, "android-launch ") || startsWith(command, "android-am ");
	}

	int run(const std::string& command)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
		{
			__android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "The bridge is not ready, cannot run: %s", command.c_str());
			return 1;
		}

		// NewStringUTF wants modified UTF-8: a path with characters outside the basic plane
		// (an emoji in a file name) is not valid for it. Rare enough not to convert here.
		jstring jcommand = env->NewStringUTF(command.c_str());
		if (jcommand == nullptr)
		{
			env->ExceptionClear();
			return 1;
		}

		const jint result = env->CallStaticIntMethod(sBridgeClass, sRunMethod, jcommand);
		env->DeleteLocalRef(jcommand);

		return failed(env) ? 1 : static_cast<int>(result);
	}

	std::vector<AppInfo> listApps()
	{
		std::vector<AppInfo> apps;

		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return apps;

		jobjectArray lines = static_cast<jobjectArray>(env->CallStaticObjectMethod(sBridgeClass, sListAppsMethod));
		if (failed(env) || lines == nullptr)
			return apps;

		const jsize count = env->GetArrayLength(lines);
		apps.reserve(count);

		for (jsize i = 0; i < count; i++)
		{
			// Each line is deleted as soon as it is read: a long list would fill the table of local references
			jstring line = static_cast<jstring>(env->GetObjectArrayElement(lines, i));
			const std::string text = toString(env, line);
			env->DeleteLocalRef(line);

			// "component<TAB>stamp<TAB>label"
			const size_t tab = text.find('\t');
			const size_t tab2 = tab == std::string::npos ? std::string::npos : text.find('\t', tab + 1);
			if (tab2 == std::string::npos)
				continue;

			AppInfo app;
			app.component = text.substr(0, tab);
			app.stamp = text.substr(tab + 1, tab2 - tab - 1);
			app.label = text.substr(tab2 + 1);
			apps.push_back(app);
		}

		env->DeleteLocalRef(lines);
		return apps;
	}

	bool loadAppIcon(const std::string& component, int size, std::vector<unsigned char>& rgba)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return false;

		jstring jcomponent = env->NewStringUTF(component.c_str());
		if (jcomponent == nullptr)
		{
			env->ExceptionClear();
			return false;
		}

		jbyteArray pixels = static_cast<jbyteArray>(env->CallStaticObjectMethod(sBridgeClass, sAppIconMethod, jcomponent, static_cast<jint>(size)));
		env->DeleteLocalRef(jcomponent);
		if (failed(env) || pixels == nullptr)
			return false;

		const jsize length = env->GetArrayLength(pixels);
		rgba.resize(static_cast<size_t>(length));
		env->GetByteArrayRegion(pixels, 0, length, reinterpret_cast<jbyte*>(rgba.data()));
		env->DeleteLocalRef(pixels);

		return length == size * size * 4;
	}

	int appsVersion()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return -1;

		const jint version = env->CallStaticIntMethod(sBridgeClass, sAppsVersionMethod);
		return failed(env) ? -1 : static_cast<int>(version);
	}
}

#endif // __ANDROID__
