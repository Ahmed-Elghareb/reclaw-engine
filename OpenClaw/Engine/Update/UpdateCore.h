#pragma once

// Options > Check for updates: the part without screens (Updater.h has them).
//
// Every build on GitHub is a release with the files of the package next to
// each other and update.txt, the list of them (scripts/make_update.py):
//     captain-claw-update 1
//     build 12
//     file <sha-256> <bytes> <path in the app's folder> <name in the release>
//     end
// Only the files that differ from the installed ones are downloaded, to
// ux0:data/reclaw/update/. They are put in the app's folder on the next start,
// before the game opens any of them.
//
// Nothing here uses SDL or the engine: tests/update builds it on a computer.

#if defined(RECLAW_UPDATER)

#include <atomic>
#include <string>
#include <vector>

namespace UpdateCore
{
    struct File
    {
        std::string sha256;
        long long size = 0;
        std::string path;    // "music/soundfont.sf3"
        std::string asset;   // "music_soundfont.sf3"
    };

    struct Manifest
    {
        int build = 0;
        std::vector<File> files;
    };

    struct Config
    {
        std::string releases;     // https://github.com/<user>/<project>/releases/
        std::string installDir;   // the app's folder, ends with '/'
        std::string stageDir;     // downloaded files, ends with '/'
        std::string caPem;        // trusted certificates (the file's contents)
        std::string protocols = "https";   // (the tests: http too)
    };

    // Shared with the screen while a worker thread runs
    struct Progress
    {
        std::atomic<bool> cancel{ false };
        std::atomic<long long> done{ 0 };
    };

    enum class Error
    {
        None,
        Cancelled,
        Network,       // no answer, or the connection broke
        Certificate,   // not GitHub's certificate, or the console's date is wrong
        TrustList,     // our own list of trusted certificates could not be used
        NoRelease,     // nothing published yet
        Damaged,       // the list or a file is not what it should be
        Storage,       // memory card full or not writable
    };

    enum class Applied { Nothing, Done, Failed };

    bool ParseManifest(const std::string& text, Manifest& out);
    std::string Sha256File(const std::string& path);   // empty: cannot read it

    // The newest release's list (`text`: as downloaded)
    Error FetchManifest(const Config& config, Progress& progress, Manifest& out, std::string& text, std::string& detail);
    // The files that differ from the installed ones
    std::vector<File> Changed(const Config& config, const Manifest& manifest);
    // Downloads and checks them all; ready to be put in place only after that
    Error Download(const Config& config, Progress& progress, const Manifest& manifest, const std::string& text,
                   const std::vector<File>& files, std::string& detail);
    // On start: puts downloaded files in place. Done: start the game again.
    Applied Apply(const Config& config, std::string& detail);
}

#endif
