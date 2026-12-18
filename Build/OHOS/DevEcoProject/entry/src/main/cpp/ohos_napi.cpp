// Jolt Physics Samples - HarmonyOS NAPI bridge
// SPDX-License-Identifier: MIT
//
// Glues the ArkTS XComponent to the unmodified Jolt SamplesApp.
// SamplesApp.cpp and all physics tests are completely unchanged.
//
// Surface is provided via surfaceId (XComponentController.getXComponentSurfaceId),
// converted to OHNativeWindow through OH_NativeWindow_CreateNativeWindowFromSurfaceId.
// This avoids XComponent 'libraryname' (which conflicts with the NAPI import).

#include <Jolt/Jolt.h>
#include <napi/native_api.h>
#include <native_window/external_window.h>
#include <rawfile/raw_file_manager.h>
#include <rawfile/raw_dir.h>
#include <rawfile/raw_file.h>
#include <hilog/log.h>

#include <TestFramework.h>
#include <Window/ApplicationWindowOHOS.h>
#include <Utils/AssetStream.h>

#include <pthread.h>
#include <cstdlib>
#include <string>
#include <vector>
#include <atomic>
#include <filesystem>

#undef LOG_DOMAIN
#undef LOG_TAG
#define LOG_DOMAIN 0x3200
#define LOG_TAG "JoltSamples"

#define LOGI(...) OH_LOG_INFO(LOG_APP, __VA_ARGS__)

extern "C" void ohos_samples_main(const char *inCommandLine);

namespace fs = std::filesystem;

static std::atomic<bool> sStarted { false };
static std::atomic<bool> sAssetsExtracted { false };
static std::string sCommandLine;
static NativeResourceManager *sResMgr = nullptr;
static std::string sFilesDir;
static bool sSurfaceCreated = false;
static std::string sPendingScene;
static std::atomic<bool> sHasPendingScene { false };

static napi_value napiBool(napi_env env, bool inValue)
{
	napi_value result;
	napi_get_boolean(env, inValue, &result);
	return result;
}

static void sCopyRawDir(NativeResourceManager *mgr, const char *inRawDir, const fs::path &inDest)
{
	std::error_code ec;
	fs::create_directories(inDest, ec);

	RawDir *dir = OH_ResourceManager_OpenRawDir(mgr, inRawDir);
	if (dir == nullptr)
	{
		LOGI("CopyRawDir: cannot open '%{public}s'", inRawDir);
		return;
	}

	int count = OH_ResourceManager_GetRawFileCount(dir);
	LOGI("CopyRawDir '%{public}s': %{public}d entries", inRawDir, count);
	for (int i = 0; i < count; ++i)
	{
		const char *name = OH_ResourceManager_GetRawFileName(dir, i);
		if (name == nullptr)
			continue;
		std::string relative = std::string(inRawDir) + (inRawDir[0] == '\0' ? "" : "/") + name;

		// A directory can be opened as a RawDir. Try that first to distinguish
		// folders from files (GetRawFileSize does NOT reliably report folders).
		RawDir *sub = OH_ResourceManager_OpenRawDir(mgr, relative.c_str());
		if (sub != nullptr)
		{
			OH_ResourceManager_CloseRawDir(sub);
			sCopyRawDir(mgr, relative.c_str(), inDest / name);
			continue;
		}

		RawFile *file = OH_ResourceManager_OpenRawFile(mgr, relative.c_str());
		if (file == nullptr)
			continue;

		long size = OH_ResourceManager_GetRawFileSize(file);
		if (size < 0)
		{
			OH_ResourceManager_CloseRawFile(file);
			continue;
		}

		std::vector<char> buffer;
		buffer.resize(size_t(size));
		OH_ResourceManager_SeekRawFile(file, 0, 0);
		OH_ResourceManager_ReadRawFile(file, buffer.data(), size);
		OH_ResourceManager_CloseRawFile(file);

		fs::path out = inDest / name;
		fs::create_directories(out.parent_path(), ec);
		FILE *fp = fopen(out.c_str(), "wb");
		if (fp != nullptr)
		{
			fwrite(buffer.data(), 1, size_t(size), fp);
			fclose(fp);
		}
	}
	OH_ResourceManager_CloseRawDir(dir);
}

static void sExtractAssetsOnce()
{
	if (sAssetsExtracted.exchange(true))
		return;

	LOGI("ExtractAssets: resMgr=%{public}d filesDir=%{public}s", sResMgr != nullptr, sFilesDir.c_str());
	if (sResMgr != nullptr && !sFilesDir.empty())
	{
		fs::path base(sFilesDir);
		LOGI("ExtractAssets: copying Assets...");
		sCopyRawDir(sResMgr, "Assets", base);
		LOGI("ExtractAssets: copying Jolt...");
		sCopyRawDir(sResMgr, "Jolt", base / "Jolt");
		LOGI("ExtractAssets: setting base path...");
		JPH_OHOS_SetAssetsBasePath((base / "").string().c_str());
		LOGI("Assets: setter done");
		LOGI("Assets extracted to %{public}s", base.c_str());
	}
	else if (!sFilesDir.empty())
	{
		JPH_OHOS_SetAssetsBasePath((fs::path(sFilesDir) / "").string().c_str());
	}
}

static void sLaunchRenderThread(const std::string &inCmd);

static void *sRenderThread(void *inArg)
{
	std::string cmd = *static_cast<std::string *>(inArg);
	delete static_cast<std::string *>(inArg);
	LOGI("Starting Samples render thread: %{public}s", cmd.c_str());
	ohos_samples_main(cmd.c_str());
	LOGI("Samples render thread finished");
	sStarted = false;

	// If a scene switch was requested while we were running, launch it now
	// (the old Application/window has been fully destroyed at this point).
	if (sHasPendingScene.exchange(false))
	{
		std::string next = sPendingScene;
		LOGI("Switching to pending scene: %{public}s", next.c_str());
		sLaunchRenderThread(next);
	}
	return nullptr;
}

static void sLaunchRenderThread(const std::string &inCmd)
{
	if (!sStarted.exchange(true))
	{
		std::string *cmd = new std::string(inCmd);
		pthread_t thread;
		int rc = pthread_create(&thread, nullptr, sRenderThread, cmd);
		LOGI("sLaunchRenderThread: pthread_create rc=%{public}d cmd=%{public}s", rc, inCmd.c_str());
		pthread_detach(thread);
	}
}

// NAPI: nativeConfigure(resourceMgr, filesDir, surfaceId)
static napi_value NativeConfigure(napi_env env, napi_callback_info info)
{
	size_t argc = 3;
	napi_value args[3] = { nullptr };
	napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);

	if (argc > 0)
		sResMgr = OH_ResourceManager_InitNativeResourceManager(env, args[0]);

	if (argc > 1)
	{
		size_t len = 0;
		napi_get_value_string_utf8(env, args[1], nullptr, 0, &len);
		sFilesDir.resize(len + 1);
		napi_get_value_string_utf8(env, args[1], &sFilesDir[0], len + 1, &len);
		sFilesDir.resize(len);
	}

	// surfaceId (string) -> OHNativeWindow
	if (argc > 2)
	{
		size_t len = 0;
		napi_get_value_string_utf8(env, args[2], nullptr, 0, &len);
		std::string sid(len + 1, '\0');
		napi_get_value_string_utf8(env, args[2], &sid[0], len + 1, &len);
		sid.resize(len);
		uint64_t surfaceId = strtoull(sid.c_str(), nullptr, 10);
		OHNativeWindow *window = nullptr;
		int rc = OH_NativeWindow_CreateNativeWindowFromSurfaceId(surfaceId, &window);
		LOGI("CreateNativeWindowFromSurfaceId(%{public}s) rc=%{public}d", sid.c_str(), rc);
		if (rc == 0 && window != nullptr)
		{
			ApplicationWindowOHOS::sOnSurfaceCreated(window, 0, 0);
			sSurfaceCreated = true;
		}
	}

	return napiBool(env, true);
}


// NAPI: nativeZoom(delta) - two finger pinch zoom (positive = zoom in)
static napi_value NativeZoom(napi_env env, napi_callback_info info)
{
	size_t argc = 1;
	napi_value args[1] = { nullptr };
	napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
	double delta = 0;
	if (argc > 0) napi_get_value_double(env, args[0], &delta);
	ApplicationWindowOHOS::sOnZoom(float(delta));
	return napiBool(env, true);
}

// NAPI: nativeKey(keyCode, pressed)
// keyCode is the EKey enum value. Injects a key press/release into the window
// so mobile UI buttons can drive PC-only shortcuts (P pause, O step, ...).
static napi_value NativeKey(napi_env env, napi_callback_info info)
{
	size_t argc = 2;
	napi_value args[2] = { nullptr };
	napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
	double key = 0;
	bool pressed = false;
	if (argc > 0) napi_get_value_double(env, args[0], &key);
	if (argc > 1) napi_get_value_bool(env, args[1], &pressed);
	ApplicationWindowOHOS::sOnKey(int(key), pressed);
	return napiBool(env, true);
}

// NAPI: nativeResize(width, height)
static napi_value NativeResize(napi_env env, napi_callback_info info)
{
	size_t argc = 2;
	napi_value args[2] = { nullptr };
	napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
	double w = 0, h = 0;
	if (argc > 0) napi_get_value_double(env, args[0], &w);
	if (argc > 1) napi_get_value_double(env, args[1], &h);
	if (w > 0 && h > 0)
		ApplicationWindowOHOS::sOnSurfaceChanged(int(w), int(h));
	return napiBool(env, true);
}

// NAPI: nativeTouch(action, id, x, y)  action: 0=down 1=up 2=move 3=cancel
static napi_value NativeTouch(napi_env env, napi_callback_info info)
{
	size_t argc = 4;
	napi_value args[4] = { nullptr };
	napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
	double action = 2, id = 0, x = 0, y = 0;
	if (argc > 0) napi_get_value_double(env, args[0], &action);
	if (argc > 1) napi_get_value_double(env, args[1], &id);
	if (argc > 2) napi_get_value_double(env, args[2], &x);
	if (argc > 3) napi_get_value_double(env, args[3], &y);
	ApplicationWindowOHOS::sOnTouch(int(action), int(id), float(x), float(y));
	return napiBool(env, true);
}

// NAPI: nativeStart(sceneName)
static napi_value NativeStart(napi_env env, napi_callback_info info)
{
	size_t argc = 1;
	napi_value args[1] = { nullptr };
	napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);

	std::string testName;
	if (argc > 0)
	{
		size_t len = 0;
		napi_get_value_string_utf8(env, args[0], nullptr, 0, &len);
		if (len > 0)
		{
			testName.resize(len + 1);
			napi_get_value_string_utf8(env, args[0], &testName[0], len + 1, &len);
			testName.resize(len);
		}
	}

	std::string cleaned;
	for (char c : testName)
		if (c != ' ' && c != '\r' && c != '\n' && c != '\t')
			cleaned += c;
	sCommandLine = cleaned.empty()? "Samples" : "Samples " + cleaned;
	LOGI("nativeStart: cmd=%{public}s surface=%{public}d", sCommandLine.c_str(), sSurfaceCreated);

	sExtractAssetsOnce();
	LOGI("nativeStart: assets done");

	if (!sSurfaceCreated)
	{
		LOGI("nativeStart: no surface yet, ignoring");
		return napiBool(env, false);
	}

	if (sStarted.load())
	{
		// Already running: request quit and remember the new scene. The render
		// thread will automatically restart with it once the old app is gone.
		sPendingScene = sCommandLine;
		sHasPendingScene = true;
		ApplicationWindowOHOS::sRequestQuit();
		LOGI("nativeStart: switching scene to %{public}s (quit requested)", sCommandLine.c_str());
	}
	else
	{
		sLaunchRenderThread(sCommandLine);
		LOGI("nativeStart: launched %{public}s", sCommandLine.c_str());
	}

	return napiBool(env, true);
}

static napi_value NativeQuit(napi_env env, napi_callback_info info)
{
	(void)info;
	ApplicationWindowOHOS::sRequestQuit();
	return napiBool(env, true);
}

EXTERN_C_START
static napi_value Init(napi_env env, napi_value exports)
{
	napi_property_descriptor desc[] = {
		{ "nativeConfigure", nullptr, NativeConfigure, nullptr, nullptr, nullptr, napi_default, nullptr },
		{ "nativeKey", nullptr, NativeKey, nullptr, nullptr, nullptr, napi_default, nullptr },
		{ "nativeZoom", nullptr, NativeZoom, nullptr, nullptr, nullptr, napi_default, nullptr },
		{ "nativeResize", nullptr, NativeResize, nullptr, nullptr, nullptr, napi_default, nullptr },
		{ "nativeTouch", nullptr, NativeTouch, nullptr, nullptr, nullptr, napi_default, nullptr },
		{ "nativeStart", nullptr, NativeStart, nullptr, nullptr, nullptr, napi_default, nullptr },
		{ "nativeQuit", nullptr, NativeQuit, nullptr, nullptr, nullptr, napi_default, nullptr },
	};
	napi_define_properties(env, exports, sizeof(desc) / sizeof(desc[0]), desc);
	LOGI("NAPI module 'samples' initialized");
	return exports;
}
EXTERN_C_END

static napi_module samplesModule = {
	.nm_version = 1,
	.nm_flags = 0,
	.nm_filename = nullptr,
	.nm_register_func = Init,
	.nm_modname = "samples",
	.nm_priv = ((void *)0),
	.reserved = { 0 },
};

extern "C" __attribute__((constructor)) void RegisterSamplesModule(void)
{
	napi_module_register(&samplesModule);
}
