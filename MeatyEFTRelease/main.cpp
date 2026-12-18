#include "UI/includes.h"
#include "UI/globals.h"
#include "UI/render.h"
#include "UI/config.h"
#include "Web/TarkovDev/TarkovDevClient.h"
#include "Tarkov/GameWorld/MainGame.h"
#include "Web/MeatyAPI/DogTagAPI.h"
#include "memory/Memory.h"
#include "Core/Offsets/EftOffsetService.h"
#include "Core/Offsets/UnityOffsetService.h"
#include "Core/Dependencies/RuntimeDependencies.h"

#include "UI/SplashWindow.h"
#include "UI/resource.h"

#include <atomic>
#include <exception>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

#include "UI/FileUpdater.h"

// This shouldnt be changed unless your using your own manifest 
static constexpr const char* kManifestUrl = 
"https://www.dropbox.com/scl/fi/"
"mdn2wgndbvem5k2oc36xv/manifest.json"
"?rlkey=udsndylxalu2yov5mofhjzmjw"
"&st=55ltnlam"
"&dl=1";

// If you don't want to check files on load set to false !
static bool enableFileUpdater = true;

static std::filesystem::path GetApplicationDirectory()
{
    std::wstring path;
    path.resize(32768);

    const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));

    if (length == 0 || length >= path.size())
        throw std::runtime_error("无法获取应用程序目录");

    path.resize(length);

    return std::filesystem::path(path).parent_path();
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PSTR pCmdLine, int nShowCmd)
{
    ::ShowWindow(::GetConsoleWindow(), SW_HIDE);

    LOGS.logInfo("[MAIN] 正在加载应用程序");
    LOGS.logNotice(NoticeColour::GREEN, "应用程序已加载，等待连接…");

    SplashWindow splash;

    if (!splash.Create(hInstance, IDR_MEATY_LOGO, 520, 600))
    {
        std::wstring message = L"无法创建加载窗口。";

        if (!splash.GetLastErrorMessage().empty())
        {
            message += L"\n\n";
            message += splash.GetLastErrorMessage();
        }

        MessageBoxW(
            nullptr,
            message.c_str(),
            L"MeatyEFT",
            MB_OK | MB_ICONERROR
        );

        return 1;
    }

    std::atomic_bool startupFinished = false;
    std::atomic_bool startupSuccessful = false;
    std::jthread mainGameThread;

    std::exception_ptr startupException;

    std::mutex startupErrorMutex;
    std::wstring startupError;

    ConfigManager configManager("config.json", "lootFilters.json");

    std::thread startupThread([&]()
        {
            try
            {
                const std::filesystem::path applicationDirectory = GetApplicationDirectory();

                splash.SetStatus(L"正在检查应用程序文件…");

                if (enableFileUpdater)
                {
                    splash.SetStatus(L"正在检查应用程序文件…");

                    FileUpdater updater;

                    const UpdateResult updateResult =
                        updater.Synchronise(
                            applicationDirectory,
                            kManifestUrl,
                            [&](const std::wstring& message)
                            {
                                splash.SetStatus(message);
                            }
                        );

                    for (const std::string& warning :
                        updateResult.warnings)
                    {
                        LOGS.logWarn("[MAIN][UPDATER] " + warning);
                    }

                    if (!updateResult.success)
                    {
                        const RuntimeDependencies::ValidationResult dependencyValidation = RuntimeDependencies::Validate(applicationDirectory);
                        if (!dependencyValidation.success)
                            throw std::runtime_error(dependencyValidation.message + "\n\nAutomatic repair also failed: " + updateResult.error);
                        throw std::runtime_error("检查文件更新失败：" + updateResult.error);
                    }

                    globals::latestAppVersion = updateResult.appVersion;
                    globals::showVersionMismatchWarning = !globals::latestAppVersion.empty() && globals::latestAppVersion != globals::appVersion;

                    if (!globals::latestAppVersion.empty())
                    {
                        LOGS.logInfo(
                            "[MAIN][VERSION] Installed: " +
                            globals::appVersion +
                            ", latest: " +
                            globals::latestAppVersion
                        );

                        if (globals::showVersionMismatchWarning)
                            LOGS.logWarn("[MAIN][VERSION] Application version mismatch");
                    }

                    LOGS.logInfo(
                        "[MAIN][UPDATER] Checked: " +
                        std::to_string(
                            updateResult.filesChecked
                        ) +
                        ", updated: " +
                        std::to_string(
                            updateResult.filesUpdated
                        ) +
                        ", skipped: " +
                        std::to_string(
                            updateResult.filesSkipped
                        ) +
                        ", failed: " +
                        std::to_string(
                            updateResult.filesFailed
                        )
                    );

                    if (updateResult.filesUpdated > 0)
                    {
                        splash.SetStatus(L"Updated " + std::to_wstring(updateResult.filesUpdated) + L" application file(s)");

                        Sleep(500);
                    }
                }
                else
                {
                    LOGS.logInfo("[MAIN][UPDATER] 文件更新器已禁用");

                    splash.SetStatus(L"Skipping application file check...");
                }

                splash.SetStatus(L"正在验证原生依赖项…");
                const RuntimeDependencies::ValidationResult dependencyValidation = RuntimeDependencies::Validate(applicationDirectory);
                if (!dependencyValidation.success)
                    throw std::runtime_error(dependencyValidation.message);

                std::string dependencyLoadError;
                if (!RuntimeDependencies::Load(applicationDirectory, dependencyLoadError))
                    throw std::runtime_error(dependencyLoadError);

                LOGS.logInfo(std::string("[MAIN][DEPENDENCIES] ") + dependencyValidation.message);

                splash.SetStatus(L"正在加载配置…");

                if (!configManager.LoadConfig())
                {
                    LOGS.logWarn("[MAIN][CONFIG] 加载 config.json 失败");

                    if (!configManager.RecoverConfigAfterLoadFailure())
                    {
                        LOGS.logWarn("[MAIN][CONFIG] 保存 config.json 失败");
                    }
                }

                if (!configManager.LoadLootFilterConfig())
                {
                    LOGS.logWarn("[MAIN][CONFIG] 加载 lootFilters.json 失败");
                }

                splash.SetStatus(L"正在加载 EFT 偏移量…");
                if (!EftOffsetService::Instance().Load())
                    throw std::runtime_error("无法加载 configs/offsets.json：" + EftOffsetService::Instance().LastError());
                if (!UnityOffsetService::Instance().Load())
                    throw std::runtime_error("无法加载已验证的 Unity 偏移量：" + UnityOffsetService::Instance().LastError());

                splash.SetStatus(L"Configuring services...");

                g_DogTagAPI.setApiKey(globals::dogTagAPIKey);

                splash.SetStatus(L"正在加载 Tarkov.dev 数据…");

                constexpr bool forceTarkovDevJsonRefresh = false;
                constexpr bool pauseTarkovDevRefresh = false;

                if (!tarkovDev.Initialize(forceTarkovDevJsonRefresh, pauseTarkovDevRefresh))
                    LOGS.logWarn("[MAIN][TARKOV.DEV] 一个或多个启动数据集加载失败");

                splash.SetStatus(L"正在启动应用程序线程…");

                mainGameThread = std::jthread(
                    [](std::stop_token stopToken)
                    {
                        mainGame.mainThread(stopToken);
                    });

                splash.SetStatus(L"就绪");

                startupSuccessful.store(true, std::memory_order_release);
            }
            catch (const std::exception& exception)
            {
                LOGS.logError(std::string("[MAIN][STARTUP] ") + exception.what());

                {
                    std::lock_guard<std::mutex> lock(startupErrorMutex);

                    startupError.assign(exception.what(), exception.what() + std::strlen(exception.what()));
                }

                startupException = std::current_exception();
            }
            catch (...)
            {
                LOGS.logError("[MAIN][STARTUP] 未知启动异常");

                {
                    std::lock_guard<std::mutex> lock(startupErrorMutex);

                    startupError = L"发生未知的启动错误。";
                }

                startupException = std::current_exception();
            }

            startupFinished.store(true, std::memory_order_release);
        });

    while (!startupFinished.load(std::memory_order_acquire))
    {
        if (!splash.PumpMessages())
            break;

        Sleep(10);
    }

    if (startupThread.joinable())
        startupThread.join();

    if (!startupSuccessful.load(std::memory_order_acquire))
    {
        splash.SetStatus(L"应用程序初始化失败"
        );

        const DWORD failureStart = GetTickCount();

        while (GetTickCount() - failureStart < 1000)
        {
            splash.PumpMessages();
            Sleep(10);
        }

        splash.FadeOut();
        splash.Close();

        std::wstring error;

        {
            std::lock_guard<std::mutex> lock(startupErrorMutex);

            error = startupError;
        }

        if (error.empty())
            error = L"应用程序初始化失败。";

        MessageBoxW(
            nullptr,
            error.c_str(),
            L"MeatyEFT 启动错误",
            MB_OK | MB_ICONERROR
        );

        return 1;
    }

    const DWORD readyStart = GetTickCount();

    while (GetTickCount() - readyStart < 300)
    {
        splash.PumpMessages();
        Sleep(10);
    }

    splash.FadeOut();
    splash.Close();

    for (;;)
    {
        try
        {
            renderThread();
            break;
        }
        catch (const std::exception& exception)
        {
            LOGS.logError(std::string("[MAIN][RENDER] ") + exception.what());

            Sleep(1000);
        }
        catch (...)
        {
            LOGS.logError("[MAIN][RENDER] 未知渲染异常");

            Sleep(1000);
        }
    }

    appGlobals::runThreads.store(false, std::memory_order_release);
    appGlobals::runRadar.store(false, std::memory_order_release);

    if (mainGameThread.joinable())
    {
        mainGameThread.request_stop();
        mainGameThread.join();
    }

    mem.doDMADisconnect();
    while (mem.IsInitRunning())
        Sleep(10);

    return 0;
}

