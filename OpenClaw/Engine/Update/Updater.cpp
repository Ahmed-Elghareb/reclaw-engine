#include "Updater.h"

#if defined(RECLAW_UPDATER)

#include "UpdateCore.h"

#include <SDL2/SDL.h>
#include <curl/curl.h>
#include <psp2/appmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>

#include <atomic>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>

#include "../Logger/Logger.h"
#include "../Platform/Platform.h"
#include "../Race/RaceUi.h"
#include "../UserInterface/Lang.h"

using UpdateCore::Error;

namespace
{
    UpdateCore::Config MakeConfig()
    {
        UpdateCore::Config c;
        c.releases = RECLAW_UPDATE_RELEASES;
        c.installDir = "ux0:app/" RECLAW_TITLE_ID "/";
        c.stageDir = Platform::RootDir() + "update/";
        return c;
    }

    void Restart()
    {
        Platform::FlushLog();
        const int rc = sceAppMgrLoadExec("app0:eboot.bin", NULL, NULL);
        LOG_ERROR("Update: could not start the game again: " + std::to_string(rc));
    }

    // Sockets (once), and is the console connected
    bool Online()
    {
        static bool s_Started = false;
        if (!s_Started)
        {
            sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
            const int size = 1024 * 1024;
            void* memory = malloc(size);
            SceNetInitParam param;
            param.memory = memory;
            param.size = size;
            param.flags = 0;
            const int rc = sceNetInit(&param);
            if (rc < 0)
            {
                free(memory);
                if (rc != (int)0x80410110 /* already on: the race mode */)
                {
                    LOG_ERROR("Update: sceNetInit " + std::to_string(rc));
                    return false;
                }
            }
            sceNetCtlInit();
            curl_global_init(CURL_GLOBAL_DEFAULT);
            s_Started = true;
        }
        int state = 0;
        return sceNetCtlInetGetState(&state) >= 0 && state == SCE_NETCTL_STATE_CONNECTED;
    }

    struct Job
    {
        std::function<void()> work;
        std::atomic<bool> finished{ false };
    };

    int RunJob(void* user)
    {
        Job* job = (Job*)user;
        job->work();
        job->finished = true;
        return 0;
    }

    // Runs `work` on its own thread behind a screen with a Cancel entry.
    // `line` gives the text under it.
    void RunBehindScreen(SDL_Renderer* r, const std::string& title, UpdateCore::Progress& progress,
                         const std::function<std::string()>& line, const std::function<void()>& work)
    {
        Job job;
        job.work = work;
        SDL_Thread* thread = SDL_CreateThreadWithStackSize(RunJob, "update", 512 * 1024, &job);
        if (!thread)
        {
            work();
            return;
        }
        RaceUi::ListScreen s;
        s.title = title;
        s.items.push_back(Lang::Tr("Anuluj", "Cancel"));
        s.tick = [&](RaceUi::ListScreen& screen) -> int
        {
            // (the console would go to sleep during a long download)
            sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
            screen.footer.assign(1, line());
            return job.finished ? 1 : -2;
        };
        RaceUi::Run(r, s);
        if (!job.finished) progress.cancel = true;
        SDL_WaitThread(thread, NULL);
    }

    std::string Megabytes(long long bytes)
    {
        const long long tenths = (bytes * 10 + 524288) / 1048576;
        return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " MB";
    }

    void ShowError(SDL_Renderer* r, const std::string& title, Error e, const std::string& detail)
    {
        if (e == Error::Cancelled) return;
        LOG_ERROR("Update: " + detail);
        std::vector<std::string> lines;
        switch (e)
        {
        case Error::Certificate:
            lines.push_back(Lang::Tr("Nie można potwierdzić, że to GitHub.", "Could not confirm that this is GitHub."));
            lines.push_back(Lang::Tr("Sprawdź datę i godzinę w ustawieniach konsoli.", "Check the date and time in the console's settings."));
            break;
        case Error::TrustList:
            lines.push_back(Lang::Tr("Gra nie może odczytać swojej listy certyfikatów.", "The game could not read its own list of certificates."));
            lines.push_back(Lang::Tr("Zainstaluj nową wersję z pliku .vpk.", "Install the new version from the .vpk file."));
            break;
        case Error::NoRelease:
            lines.push_back(Lang::Tr("Nie ma jeszcze żadnej wersji do pobrania.", "There is no version to download yet."));
            break;
        case Error::Damaged:
            lines.push_back(Lang::Tr("Pobrane pliki są uszkodzone. Nic nie zmieniono.", "The downloaded files are damaged. Nothing was changed."));
            lines.push_back(Lang::Tr("Spróbuj ponownie za chwilę.", "Try again in a moment."));
            break;
        case Error::Storage:
            lines.push_back(Lang::Tr("Nie można zapisać na karcie pamięci. Nic nie zmieniono.", "Could not write to the memory card. Nothing was changed."));
            lines.push_back(Lang::Tr("Sprawdź wolne miejsce.", "Check the free space."));
            break;
        default:
            lines.push_back(Lang::Tr("Brak połączenia z GitHubem. Nic nie zmieniono.", "No connection to GitHub. Nothing was changed."));
            lines.push_back(Lang::Tr("Sprawdź Wi-Fi i spróbuj ponownie.", "Check the Wi-Fi and try again."));
            break;
        }
        RaceUi::ShowMessage(r, title, lines);
    }
}

namespace Updater
{
    void FinishPending()
    {
        std::string detail;
        switch (UpdateCore::Apply(MakeConfig(), detail))
        {
        case UpdateCore::Applied::Done:
            LOG_WARNING("Update: new files in place, starting again");
            Restart();
            break;
        case UpdateCore::Applied::Failed:
            LOG_ERROR("Update: not finished: " + detail);
            break;
        default:
            LOG_WARNING("Captain Claw build " + std::to_string(RECLAW_BUILD));
            break;
        }
    }

    void RunMenu(SDL_Renderer* r)
    {
        const std::string title = Lang::Tr("Aktualizacje", "Updates");
        if (!Online())
        {
            RaceUi::ShowMessage(r, title, { Lang::Tr("Konsola nie jest połączona z internetem.", "The console is not connected to the internet."),
                                            Lang::Tr("Włącz Wi-Fi i spróbuj ponownie.", "Turn on Wi-Fi and try again.") });
            return;
        }
        UpdateCore::Config config = MakeConfig();
        {
            std::ifstream ca(Platform::BundlePath("cacert.pem"), std::ios::binary);
            config.caPem.assign((std::istreambuf_iterator<char>(ca)), std::istreambuf_iterator<char>());
        }

        UpdateCore::Manifest manifest;
        std::vector<UpdateCore::File> files;
        std::string text, detail;
        Error error = Error::Cancelled;
        long long total = 0;
        {
            UpdateCore::Progress progress;
            RunBehindScreen(r, title, progress,
                [] { return std::string(Lang::Tr("Szukam nowej wersji...", "Looking for a new version...")); },
                [&] {
                    error = UpdateCore::FetchManifest(config, progress, manifest, text, detail);
                    if (error == Error::None && manifest.build > RECLAW_BUILD) files = UpdateCore::Changed(config, manifest);
                    if (progress.cancel) error = Error::Cancelled;
                });
        }
        if (error != Error::None)
        {
            ShowError(r, title, error, detail);
            return;
        }
        LOG_WARNING("Update: this is build " + std::to_string(RECLAW_BUILD) + ", the newest is " + std::to_string(manifest.build));
        if (files.empty())
        {
            RaceUi::ShowMessage(r, title, { Lang::Tr("Masz najnowszą wersję.", "You have the newest version."),
                                            Lang::Tr("Wersja ", "Build ") + std::to_string(RECLAW_BUILD) });
            return;
        }

        for (const UpdateCore::File& f : files) total += f.size;
        RaceUi::ListScreen ask;
        ask.title = title;
        ask.items = { Lang::Tr("Aktualizuj teraz", "Update now"), Lang::Tr("Później", "Later") };
        ask.footer = { Lang::Tr("Jest nowa wersja: ", "There is a new build: ") + std::to_string(manifest.build) +
                           Lang::Tr(" (masz ", " (you have ") + std::to_string(RECLAW_BUILD) + ")",
                       Lang::Tr("Do pobrania: ", "To download: ") + Megabytes(total),
                       Lang::Tr("Zapisy gry zostają.", "Your saves stay.") };
        if (RaceUi::Run(r, ask) != 0) return;

        error = Error::Cancelled;
        {
            UpdateCore::Progress progress;
            RunBehindScreen(r, title, progress,
                [&] {
                    // (in steps: every new text is a new picture)
                    const int percent = (int)(progress.done * 100 / total) / 5 * 5;
                    return Lang::Tr("Pobieram: ", "Downloading: ") + std::to_string(percent) + "%";
                },
                [&] { error = UpdateCore::Download(config, progress, manifest, text, files, detail); });
        }
        if (error != Error::None)
        {
            ShowError(r, title, error, detail);
            return;
        }
        LOG_WARNING("Update: build " + std::to_string(manifest.build) + " downloaded, starting again");
        Restart();
        // (only when that failed)
        RaceUi::ShowMessage(r, title, { Lang::Tr("Pobrano. Zamknij grę i uruchom ją ponownie.", "Downloaded. Close the game and start it again.") });
    }
}

#endif
