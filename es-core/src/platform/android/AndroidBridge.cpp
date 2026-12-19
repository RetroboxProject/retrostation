#ifdef __ANDROID__

#include "platform/android/AndroidBridge.h"

#include <android/log.h>
#include <jni.h>

namespace
{
	const char* const LOG_TAG = "RetroStation";

	// Must match android/app/src/main/java/org/retrobox/retrostation/Bridge.kt
	const char* const BRIDGE_CLASS = "org/retrobox/retrostation/Bridge";
	const char* const RUN_METHOD = "run";
	const char* const RUN_SIGNATURE = "(Ljava/lang/String;)I";

	// Filled in by JNI_OnLoad. The class is looked up there because only that call is made with
	// the application's class loader: a thread started by C++ (a std::thread, say) would not find
	// the class by name later.
	JavaVM* sVm = nullptr;
	jclass sBridgeClass = nullptr; // global reference
	jmethodID sRunMethod = nullptr;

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
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* /*reserved*/)
{
	sVm = vm;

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

	sRunMethod = env->GetStaticMethodID(sBridgeClass, RUN_METHOD, RUN_SIGNATURE);
	if (sRunMethod == nullptr)
	{
		env->ExceptionClear();
		__android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "JNI_OnLoad: %s%s not found", RUN_METHOD, RUN_SIGNATURE);
		return JNI_ERR;
	}

	return JNI_VERSION_1_6;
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
		if (env == nullptr || sBridgeClass == nullptr || sRunMethod == nullptr)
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

		if (env->ExceptionCheck())
		{
			env->ExceptionDescribe();
			env->ExceptionClear();
			return 1;
		}

		return static_cast<int>(result);
	}
}

#endif // __ANDROID__
