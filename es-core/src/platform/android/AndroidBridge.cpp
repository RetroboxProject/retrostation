#ifdef __ANDROID__

#include "platform/android/AndroidBridge.h"

#include "Settings.h"

#include <android/log.h>
#include <jni.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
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
	jmethodID sWidgetProvidersMethod = nullptr;
	jmethodID sWidgetPreviewMethod = nullptr;
	jmethodID sWidgetAddStartMethod = nullptr;
	jmethodID sWidgetAddStateMethod = nullptr;
	jmethodID sWidgetAddResultMethod = nullptr;
	jmethodID sWidgetAddResetMethod = nullptr;
	jmethodID sWidgetShowMethod = nullptr;
	jmethodID sWidgetVersionMethod = nullptr;
	jmethodID sWidgetPixelsMethod = nullptr;
	jmethodID sWidgetTouchMethod = nullptr;
	jmethodID sWidgetReleaseMethod = nullptr;
	jmethodID sWidgetHideMethod = nullptr;
	jmethodID sTextFieldShowMethod = nullptr;
	jmethodID sTextFieldPlaceMethod = nullptr;
	jmethodID sTextFieldStateMethod = nullptr;
	jmethodID sTextFieldTextMethod = nullptr;
	jmethodID sTextFieldHideMethod = nullptr;
	jmethodID sSystemWallpaperMethod = nullptr;
	jmethodID sUsageHasAccessMethod = nullptr;
	jmethodID sUsageEventsMethod = nullptr;
	jmethodID sLastPackageMethod = nullptr;
	jmethodID sMediaReadyMethod = nullptr;
	jmethodID sStatusBarMethod = nullptr;
	jmethodID sAnimationsOffMethod = nullptr;
	jmethodID sNetworkStrengthMethod = nullptr;
	jmethodID sPickStartMethod = nullptr;
	jmethodID sPickStateMethod = nullptr;
	jmethodID sPickResultMethod = nullptr;
	jmethodID sUpdateProgressMethod = nullptr;
	jmethodID sUpdateDetailMethod = nullptr;
	jmethodID sSetInstallQuestionMethod = nullptr;
	jmethodID sTaskProgressMethod = nullptr;
	jmethodID sTaskEndMethod = nullptr;
	jmethodID sNoticeMethod = nullptr;
	jmethodID sPickResetMethod = nullptr;
	jmethodID sHttpStartMethod = nullptr;
	jmethodID sHttpPollMethod = nullptr;
	jmethodID sHttpErrorMethod = nullptr;
	jmethodID sHttpHeadersMethod = nullptr;
	jmethodID sHttpBodyMethod = nullptr;
	jmethodID sHttpReleaseMethod = nullptr;
	jmethodID sHttpResetCookiesMethod = nullptr;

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

	bool isHttpReady(JNIEnv* env)
	{
		return env != nullptr && sBridgeClass != nullptr && sHttpStartMethod != nullptr && sHttpPollMethod != nullptr &&
			sHttpErrorMethod != nullptr && sHttpHeadersMethod != nullptr && sHttpBodyMethod != nullptr &&
			sHttpReleaseMethod != nullptr && sHttpResetCookiesMethod != nullptr;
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

	// A text as UTF-8 bytes (the strings of JNI have another encoding for some characters)
	jbyteArray toBytes(JNIEnv* env, const std::string& text)
	{
		jbyteArray bytes = env->NewByteArray((jsize)text.size());
		if (bytes != nullptr)
			env->SetByteArrayRegion(bytes, 0, (jsize)text.size(), reinterpret_cast<const jbyte*>(text.data()));

		return bytes;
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

	void callWithText(jmethodID method, const std::string& text)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return;

		jbyteArray jtext = toBytes(env, text);
		if (jtext != nullptr)
			env->CallStaticVoidMethod(sBridgeClass, method, jtext);

		failed(env);
		env->DeleteLocalRef(jtext);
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
	sWidgetProvidersMethod = findStatic(env, "widgetProviders", "()[Ljava/lang/String;");
	sWidgetPreviewMethod = findStatic(env, "widgetPreview", "(Ljava/lang/String;I)[B");
	sWidgetAddStartMethod = findStatic(env, "widgetAddStart", "(Ljava/lang/String;)Z");
	sWidgetAddStateMethod = findStatic(env, "widgetAddState", "()I");
	sWidgetAddResultMethod = findStatic(env, "widgetAddResult", "()I");
	sWidgetAddResetMethod = findStatic(env, "widgetAddReset", "()V");
	sWidgetShowMethod = findStatic(env, "widgetShow", "(III)Z");
	sWidgetVersionMethod = findStatic(env, "widgetVersion", "(I)I");
	sWidgetPixelsMethod = findStatic(env, "widgetPixels", "(I)[B");
	sWidgetTouchMethod = findStatic(env, "widgetTouch", "(IIFF)V");
	sWidgetReleaseMethod = findStatic(env, "widgetRelease", "(I)V");
	sWidgetHideMethod = findStatic(env, "widgetHide", "(I)V");
	sTextFieldShowMethod = findStatic(env, "textFieldShow", "([BZLjava/lang/String;I)V");
	sTextFieldPlaceMethod = findStatic(env, "textFieldPlace", "(FFFFF)V");
	sTextFieldStateMethod = findStatic(env, "textFieldState", "()I");
	sTextFieldTextMethod = findStatic(env, "textFieldText", "()[B");
	sTextFieldHideMethod = findStatic(env, "textFieldHide", "()V");
	sSystemWallpaperMethod = findStatic(env, "systemWallpaper", "(Ljava/lang/String;)Ljava/lang/String;");
	sUsageHasAccessMethod = findStatic(env, "usageHasAccess", "()Z");
	sUsageEventsMethod = findStatic(env, "usageEvents", "(Ljava/lang/String;J)[J");
	sLastPackageMethod = findStatic(env, "lastLaunchedPackage", "()Ljava/lang/String;");
	sMediaReadyMethod = findStatic(env, "mediaReady", "(Ljava/lang/String;)Z");
	sStatusBarMethod = findStatic(env, "statusBar", "(ZZ)I");
	sAnimationsOffMethod = findStatic(env, "animationsOff", "()Z");
	sNetworkStrengthMethod = findStatic(env, "networkStrength", "()I");
	sPickStartMethod = findStatic(env, "pickStart", "(Z)Z");
	sPickStateMethod = findStatic(env, "pickState", "()I");
	sPickResultMethod = findStatic(env, "pickResult", "()Ljava/lang/String;");
	sUpdateProgressMethod = findStatic(env, "updateProgress", "()I");
	sUpdateDetailMethod = findStatic(env, "updateDetail", "()Ljava/lang/String;");
	sPickResetMethod = findStatic(env, "pickReset", "()V");
	sSetInstallQuestionMethod = findStatic(env, "setInstallQuestion", "([B)V");
	sTaskProgressMethod = findStatic(env, "taskProgress", "(I[B[BI)V");
	sTaskEndMethod = findStatic(env, "taskEnd", "(I)V");
	sNoticeMethod = findStatic(env, "notice", "([B)V");

	sHttpStartMethod = findStatic(env, "httpStart", "(Ljava/lang/String;[B[Ljava/lang/String;Ljava/lang/String;IZLjava/lang/String;)I");
	sHttpPollMethod = findStatic(env, "httpPoll", "(I)[J");
	sHttpErrorMethod = findStatic(env, "httpError", "(I)Ljava/lang/String;");
	sHttpHeadersMethod = findStatic(env, "httpHeaders", "(I)[Ljava/lang/String;");
	sHttpBodyMethod = findStatic(env, "httpBody", "(I)[B");
	sHttpReleaseMethod = findStatic(env, "httpRelease", "(I)V");
	sHttpResetCookiesMethod = findStatic(env, "httpResetCookies", "()V");

	const bool http = sHttpStartMethod && sHttpPollMethod && sHttpErrorMethod && sHttpHeadersMethod && sHttpBodyMethod &&
		sHttpReleaseMethod && sHttpResetCookiesMethod;

	return (sRunMethod && sUpdateProgressMethod && sUpdateDetailMethod && sListAppsMethod && sAppIconMethod && sAppsVersionMethod && sSystemWallpaperMethod && sUsageHasAccessMethod && sUsageEventsMethod && sLastPackageMethod && sMediaReadyMethod && sStatusBarMethod && sAnimationsOffMethod && sNetworkStrengthMethod && sPickStartMethod && sPickStateMethod && sPickResultMethod && sPickResetMethod && sWidgetProvidersMethod && sWidgetPreviewMethod && sWidgetAddStartMethod && sWidgetAddStateMethod && sWidgetAddResultMethod && sWidgetAddResetMethod && sWidgetShowMethod && sWidgetVersionMethod && sWidgetPixelsMethod && sWidgetTouchMethod && sWidgetReleaseMethod && sWidgetHideMethod && sTextFieldShowMethod && sTextFieldPlaceMethod && sTextFieldStateMethod && sTextFieldTextMethod && sTextFieldHideMethod && sSetInstallQuestionMethod && sTaskProgressMethod && sTaskEndMethod && sNoticeMethod && http) ? JNI_VERSION_1_6 : JNI_ERR;
}

namespace AndroidBridge
{
	bool isAndroidCommand(const std::string& command)
	{
		return startsWith(command, "android-update ") || startsWith(command, "android-launch ") || startsWith(command, "android-am ") ||
			startsWith(command, "android-resume ") || startsWith(command, "android-kill ") ||
			startsWith(command, "android-alive ") || command == "android-root-test";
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

	int updateProgress()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return -1;

		const jint progress = env->CallStaticIntMethod(sBridgeClass, sUpdateProgressMethod);
		return failed(env) ? -1 : static_cast<int>(progress);
	}

	std::string updateDetail()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return "";

		jstring detail = static_cast<jstring>(env->CallStaticObjectMethod(sBridgeClass, sUpdateDetailMethod));
		if (failed(env) || detail == nullptr)
			return "";

		const std::string text = toString(env, detail);
		env->DeleteLocalRef(detail);
		return text;
	}

	void setInstallQuestion(const std::string& text)
	{
		callWithText(sSetInstallQuestionMethod, text);
	}

	bool noticesOn()
	{
		return Settings::getInstance()->getBool("AndroidNotifications") && run("android-permission notifications") == 0;
	}

	int newTaskId()
	{
		static std::atomic<int> last{ 0 };
		return ++last;
	}

	void taskProgress(int id, const std::string& title, const std::string& text, int percent)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return;

		jbyteArray jtitle = toBytes(env, title);
		jbyteArray jtext = toBytes(env, text);
		if (jtitle != nullptr && jtext != nullptr)
			env->CallStaticVoidMethod(sBridgeClass, sTaskProgressMethod, (jint)id, jtitle, jtext, (jint)percent);

		failed(env);
		env->DeleteLocalRef(jtitle);
		env->DeleteLocalRef(jtext);
	}

	void taskEnd(int id)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return;

		env->CallStaticVoidMethod(sBridgeClass, sTaskEndMethod, (jint)id);
		failed(env);
	}

	void notice(const std::string& message)
	{
		callWithText(sNoticeMethod, message);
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

	std::vector<WidgetProvider> widgetProviders()
	{
		std::vector<WidgetProvider> providers;

		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return providers;

		jobjectArray lines = static_cast<jobjectArray>(env->CallStaticObjectMethod(sBridgeClass, sWidgetProvidersMethod));
		if (failed(env) || lines == nullptr)
			return providers;

		const jsize count = env->GetArrayLength(lines);
		for (jsize i = 0; i < count; i++)
		{
			jstring line = static_cast<jstring>(env->GetObjectArrayElement(lines, i));
			const std::string text = toString(env, line);
			env->DeleteLocalRef(line);

			// "component<TAB>label<TAB>min width<TAB>min height<TAB>setup"
			std::vector<std::string> fields;
			size_t start = 0;
			for (;;)
			{
				const size_t tab = text.find('\t', start);
				fields.push_back(text.substr(start, tab == std::string::npos ? std::string::npos : tab - start));
				if (tab == std::string::npos)
					break;
				start = tab + 1;
			}
			if (fields.size() < 5)
				continue;

			WidgetProvider provider;
			provider.component = fields[0];
			provider.label = fields[1];
			provider.minWidth = atoi(fields[2].c_str());
			provider.minHeight = atoi(fields[3].c_str());
			provider.needsSetup = fields[4] == "1";
			providers.push_back(provider);
		}

		env->DeleteLocalRef(lines);
		return providers;
	}

	bool widgetPreview(const std::string& component, int size, std::vector<unsigned char>& rgba)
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

		jbyteArray pixels = static_cast<jbyteArray>(env->CallStaticObjectMethod(sBridgeClass, sWidgetPreviewMethod, jcomponent, static_cast<jint>(size)));
		env->DeleteLocalRef(jcomponent);
		if (failed(env) || pixels == nullptr)
			return false;

		const jsize length = env->GetArrayLength(pixels);
		rgba.resize(static_cast<size_t>(length));
		env->GetByteArrayRegion(pixels, 0, length, reinterpret_cast<jbyte*>(rgba.data()));
		env->DeleteLocalRef(pixels);

		return length == size * size * 4;
	}

	bool widgetAddStart(const std::string& component)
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

		const jboolean started = env->CallStaticBooleanMethod(sBridgeClass, sWidgetAddStartMethod, jcomponent);
		env->DeleteLocalRef(jcomponent);
		return !failed(env) && started;
	}

	int widgetAddState()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return 3;

		const jint state = env->CallStaticIntMethod(sBridgeClass, sWidgetAddStateMethod);
		return failed(env) ? 3 : static_cast<int>(state);
	}

	int widgetAddResult()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return -1;

		const jint id = env->CallStaticIntMethod(sBridgeClass, sWidgetAddResultMethod);
		return failed(env) ? -1 : static_cast<int>(id);
	}

	void widgetAddReset()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return;

		env->CallStaticVoidMethod(sBridgeClass, sWidgetAddResetMethod);
		failed(env);
	}

	bool widgetShow(int id, int width, int height)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return false;

		const jboolean shown = env->CallStaticBooleanMethod(sBridgeClass, sWidgetShowMethod, static_cast<jint>(id), static_cast<jint>(width), static_cast<jint>(height));
		return !failed(env) && shown;
	}

	int widgetVersion(int id)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return 0;

		const jint version = env->CallStaticIntMethod(sBridgeClass, sWidgetVersionMethod, static_cast<jint>(id));
		return failed(env) ? 0 : static_cast<int>(version);
	}

	bool widgetPixels(int id, int width, int height, std::vector<unsigned char>& rgba)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return false;

		jbyteArray pixels = static_cast<jbyteArray>(env->CallStaticObjectMethod(sBridgeClass, sWidgetPixelsMethod, static_cast<jint>(id)));
		if (failed(env) || pixels == nullptr)
			return false;

		const jsize length = env->GetArrayLength(pixels);
		rgba.resize(static_cast<size_t>(length));
		env->GetByteArrayRegion(pixels, 0, length, reinterpret_cast<jbyte*>(rgba.data()));
		env->DeleteLocalRef(pixels);

		return (size_t)length == (size_t)width * (size_t)height * 4;
	}

	void widgetTouch(int id, int action, float x, float y)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return;

		env->CallStaticVoidMethod(sBridgeClass, sWidgetTouchMethod, static_cast<jint>(id), static_cast<jint>(action), x, y);
		failed(env);
	}

	void widgetRelease(int id)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return;

		env->CallStaticVoidMethod(sBridgeClass, sWidgetReleaseMethod, static_cast<jint>(id));
		failed(env);
	}

	void widgetHide(int id)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return;

		env->CallStaticVoidMethod(sBridgeClass, sWidgetHideMethod, static_cast<jint>(id));
		failed(env);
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

	std::string systemWallpaper(const std::string& directory)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return "";

		jstring jdirectory = env->NewStringUTF(directory.c_str());
		jstring result = static_cast<jstring>(env->CallStaticObjectMethod(sBridgeClass, sSystemWallpaperMethod, jdirectory));
		env->DeleteLocalRef(jdirectory);

		if (failed(env) || result == nullptr)
			return "";

		const std::string path = toString(env, result);
		env->DeleteLocalRef(result);
		return path;
	}

	bool mediaReady(const std::string& path)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return true;

		jstring jpath = env->NewStringUTF(path.c_str());
		const jboolean answer = env->CallStaticBooleanMethod(sBridgeClass, sMediaReadyMethod, jpath);
		env->DeleteLocalRef(jpath);
		return failed(env) || answer;
	}

	bool hasUsageAccess()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return false;

		const jboolean answer = env->CallStaticBooleanMethod(sBridgeClass, sUsageHasAccessMethod);
		return !failed(env) && answer;
	}

	std::vector<long long> usageEvents(const std::string& packageName, long long sinceMillis)
	{
		std::vector<long long> events;

		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return events;

		jstring jpackage = env->NewStringUTF(packageName.c_str());
		jlongArray values = static_cast<jlongArray>(env->CallStaticObjectMethod(sBridgeClass, sUsageEventsMethod, jpackage, static_cast<jlong>(sinceMillis)));
		env->DeleteLocalRef(jpackage);

		if (failed(env) || values == nullptr)
			return events;

		const jsize count = env->GetArrayLength(values);
		std::vector<jlong> raw(static_cast<size_t>(count));
		if (count > 0)
			env->GetLongArrayRegion(values, 0, count, raw.data());
		env->DeleteLocalRef(values);

		events.assign(raw.begin(), raw.end());
		return events;
	}

	std::string lastLaunchedPackage()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return "";

		jstring result = static_cast<jstring>(env->CallStaticObjectMethod(sBridgeClass, sLastPackageMethod));
		if (failed(env) || result == nullptr)
			return "";

		const std::string name = toString(env, result);
		env->DeleteLocalRef(result);
		return name;
	}

	void textFieldShow(const std::string& text, bool multiline, const std::string& font, unsigned int color)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return;

		jbyteArray jtext = toBytes(env, text);
		jstring jfont = env->NewStringUTF(font.c_str());
		if (jtext != nullptr && jfont != nullptr)
		{
			env->CallStaticVoidMethod(sBridgeClass, sTextFieldShowMethod, jtext, multiline ? JNI_TRUE : JNI_FALSE, jfont, (jint)((color >> 8) | (color << 24)));
		}

		failed(env);
		env->DeleteLocalRef(jtext);
		env->DeleteLocalRef(jfont);
	}

	void textFieldPlace(float x, float y, float width, float height, float letters)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return;

		env->CallStaticVoidMethod(sBridgeClass, sTextFieldPlaceMethod, x, y, width, height, letters);
		failed(env);
	}

	int textFieldState()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return TEXT_FIELD_CLOSED;

		const jint state = env->CallStaticIntMethod(sBridgeClass, sTextFieldStateMethod);
		return failed(env) ? TEXT_FIELD_CLOSED : static_cast<int>(state);
	}

	std::string textFieldText()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return "";

		jbyteArray bytes = static_cast<jbyteArray>(env->CallStaticObjectMethod(sBridgeClass, sTextFieldTextMethod));
		if (failed(env) || bytes == nullptr)
			return "";

		std::string text((size_t)env->GetArrayLength(bytes), '\0');
		env->GetByteArrayRegion(bytes, 0, (jsize)text.size(), reinterpret_cast<jbyte*>(&text[0]));
		env->DeleteLocalRef(bytes);
		return text;
	}

	void textFieldHide()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return;

		env->CallStaticVoidMethod(sBridgeClass, sTextFieldHideMethod);
		failed(env);
	}

	int statusBar(bool visible, bool darkIcons)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return -1;

		const jint height = env->CallStaticIntMethod(sBridgeClass, sStatusBarMethod, visible ? JNI_TRUE : JNI_FALSE, darkIcons ? JNI_TRUE : JNI_FALSE);
		return failed(env) ? -1 : static_cast<int>(height);
	}

	int networkStrength()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return NETWORK_NONE;

		const jint strength = env->CallStaticIntMethod(sBridgeClass, sNetworkStrengthMethod);
		return failed(env) ? NETWORK_NONE : static_cast<int>(strength);
	}

	bool animationsOff()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return false;

		const jboolean off = env->CallStaticBooleanMethod(sBridgeClass, sAnimationsOffMethod);
		return !failed(env) && off;
	}

	bool pickStart(bool picture)
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return false;

		const jboolean started = env->CallStaticBooleanMethod(sBridgeClass, sPickStartMethod, (jboolean) picture);
		return !failed(env) && started;
	}

	int pickState()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return 3;

		const jint state = env->CallStaticIntMethod(sBridgeClass, sPickStateMethod);
		return failed(env) ? 3 : static_cast<int>(state);
	}

	std::string pickResult()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return "";

		jstring result = static_cast<jstring>(env->CallStaticObjectMethod(sBridgeClass, sPickResultMethod));
		if (failed(env) || result == nullptr)
			return "";

		const std::string text = toString(env, result);
		env->DeleteLocalRef(result);
		return text;
	}

	void pickReset()
	{
		ScopedEnv scoped;
		JNIEnv* env = scoped.get();
		if (!isReady(env))
			return;

		env->CallStaticVoidMethod(sBridgeClass, sPickResetMethod);
		failed(env);
	}

	namespace Http
	{
		int start(const Request& request)
		{
			ScopedEnv scoped;
			JNIEnv* env = scoped.get();
			if (!isHttpReady(env))
				return -1;

			jstring url = env->NewStringUTF(request.url.c_str());
			jstring agent = env->NewStringUTF(request.userAgent.c_str());
			jstring output = env->NewStringUTF(request.outputPath.c_str());

			jbyteArray post = nullptr;
			if (!request.postData.empty())
			{
				post = env->NewByteArray(static_cast<jsize>(request.postData.size()));
				env->SetByteArrayRegion(post, 0, static_cast<jsize>(request.postData.size()), reinterpret_cast<const jbyte*>(request.postData.data()));
			}

			jclass stringClass = env->FindClass("java/lang/String");
			jobjectArray headers = env->NewObjectArray(static_cast<jsize>(request.headers.size()), stringClass, nullptr);
			for (size_t i = 0; i < request.headers.size(); i++)
			{
				jstring header = env->NewStringUTF(request.headers[i].c_str());
				env->SetObjectArrayElement(headers, static_cast<jsize>(i), header);
				env->DeleteLocalRef(header);
			}

			jint id = -1;
			if (url != nullptr && agent != nullptr && output != nullptr && headers != nullptr)
				id = env->CallStaticIntMethod(sBridgeClass, sHttpStartMethod, url, post, headers, agent,
					static_cast<jint>(request.connectTimeoutMs), static_cast<jboolean>(request.verifySsl), output);

			const bool threw = failed(env);

			if (url != nullptr) env->DeleteLocalRef(url);
			if (agent != nullptr) env->DeleteLocalRef(agent);
			if (output != nullptr) env->DeleteLocalRef(output);
			if (post != nullptr) env->DeleteLocalRef(post);
			if (headers != nullptr) env->DeleteLocalRef(headers);
			env->DeleteLocalRef(stringClass);

			return threw ? -1 : static_cast<int>(id);
		}

		bool poll(int id, Progress& progress)
		{
			ScopedEnv scoped;
			JNIEnv* env = scoped.get();
			if (!isHttpReady(env))
				return false;

			jlongArray values = static_cast<jlongArray>(env->CallStaticObjectMethod(sBridgeClass, sHttpPollMethod, static_cast<jint>(id)));
			if (failed(env) || values == nullptr)
				return false;

			jlong data[4] = { FAILED, 0, 0, -1 };
			if (env->GetArrayLength(values) >= 4)
				env->GetLongArrayRegion(values, 0, 4, data);
			env->DeleteLocalRef(values);

			progress.state = static_cast<int>(data[0]);
			progress.status = static_cast<int>(data[1]);
			progress.position = data[2];
			progress.total = data[3];
			return true;
		}

		std::string error(int id)
		{
			ScopedEnv scoped;
			JNIEnv* env = scoped.get();
			if (!isHttpReady(env))
				return "the bridge is not ready";

			jstring text = static_cast<jstring>(env->CallStaticObjectMethod(sBridgeClass, sHttpErrorMethod, static_cast<jint>(id)));
			if (failed(env))
				return "";

			const std::string result = toString(env, text);
			if (text != nullptr)
				env->DeleteLocalRef(text);
			return result;
		}

		std::vector<std::pair<std::string, std::string>> headers(int id)
		{
			std::vector<std::pair<std::string, std::string>> result;

			ScopedEnv scoped;
			JNIEnv* env = scoped.get();
			if (!isHttpReady(env))
				return result;

			jobjectArray lines = static_cast<jobjectArray>(env->CallStaticObjectMethod(sBridgeClass, sHttpHeadersMethod, static_cast<jint>(id)));
			if (failed(env) || lines == nullptr)
				return result;

			const jsize count = env->GetArrayLength(lines);
			for (jsize i = 0; i < count; i++)
			{
				jstring line = static_cast<jstring>(env->GetObjectArrayElement(lines, i));
				const std::string text = toString(env, line);
				env->DeleteLocalRef(line);

				const size_t tab = text.find('\t');
				if (tab != std::string::npos)
					result.push_back(std::make_pair(text.substr(0, tab), text.substr(tab + 1)));
			}

			env->DeleteLocalRef(lines);
			return result;
		}

		bool body(int id, std::string& content)
		{
			content.clear();

			ScopedEnv scoped;
			JNIEnv* env = scoped.get();
			if (!isHttpReady(env))
				return false;

			jbyteArray bytes = static_cast<jbyteArray>(env->CallStaticObjectMethod(sBridgeClass, sHttpBodyMethod, static_cast<jint>(id)));
			if (failed(env) || bytes == nullptr)
				return false;

			const jsize length = env->GetArrayLength(bytes);
			content.resize(static_cast<size_t>(length));
			if (length > 0)
				env->GetByteArrayRegion(bytes, 0, length, reinterpret_cast<jbyte*>(&content[0]));
			env->DeleteLocalRef(bytes);
			return true;
		}

		void release(int id)
		{
			ScopedEnv scoped;
			JNIEnv* env = scoped.get();
			if (!isHttpReady(env))
				return;

			env->CallStaticVoidMethod(sBridgeClass, sHttpReleaseMethod, static_cast<jint>(id));
			failed(env);
		}

		void resetCookies()
		{
			ScopedEnv scoped;
			JNIEnv* env = scoped.get();
			if (!isHttpReady(env))
				return;

			env->CallStaticVoidMethod(sBridgeClass, sHttpResetCookiesMethod);
			failed(env);
		}
	}
}

#endif // __ANDROID__
