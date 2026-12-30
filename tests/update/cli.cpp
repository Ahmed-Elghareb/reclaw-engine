// UpdateCore from the command line, for run.py:
//   cli check|download|apply <build> <releases> <install/> <stage/> <certificates> <protocols> [cancel after bytes]
#include "../../OpenClaw/Engine/Update/UpdateCore.h"

#include <curl/curl.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <thread>

using namespace UpdateCore;

int main(int argc, char** argv)
{
    if (argc < 8) return 2;
    static const char* kErrors[] = { "None", "Cancelled", "Network", "Certificate", "TrustList", "NoRelease", "Damaged", "Storage" };
    const std::string command = argv[1];
    const int build = atoi(argv[2]);
    Config c;
    c.releases = argv[3];
    c.installDir = argv[4];
    c.stageDir = argv[5];
    std::ifstream ca(argv[6], std::ios::binary);
    c.caPem.assign((std::istreambuf_iterator<char>(ca)), std::istreambuf_iterator<char>());
    c.protocols = argv[7];
    std::string detail, text;
    if (command == "apply")
    {
        const Applied a = Apply(c, detail);
        printf("%s\n", a == Applied::Done ? "Done" : a == Applied::Failed ? "Failed" : "Nothing");
        fprintf(stderr, "%s\n", detail.c_str());
        return 0;
    }
    curl_global_init(CURL_GLOBAL_DEFAULT);
    Progress progress;
    Manifest m;
    Error e = FetchManifest(c, progress, m, text, detail);
    std::vector<File> files;
    if (e == Error::None && m.build > build) files = Changed(c, m);
    if (e == Error::None && command == "download" && !files.empty())
    {
        progress.done = 0;
        std::atomic<bool> over{ false };
        const long long cancelAfter = argc > 8 ? atoll(argv[8]) : -1;
        std::thread watcher([&] {
            while (!over)
            {
                if (cancelAfter >= 0 && progress.done >= cancelAfter) progress.cancel = true;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        });
        e = Download(c, progress, m, text, files, detail);
        over = true;
        watcher.join();
    }
    printf("%s", kErrors[(int)e]);
    for (const File& f : files) printf(" %s", f.path.c_str());
    printf("\n");
    fprintf(stderr, "%s\n", detail.c_str());
    return 0;
}
