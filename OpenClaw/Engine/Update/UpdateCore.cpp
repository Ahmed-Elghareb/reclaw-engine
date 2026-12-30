#include "UpdateCore.h"

#if defined(RECLAW_UPDATER)

#include <curl/curl.h>
#include <openssl/evp.h>
#ifdef RECLAW_UPDATE_OWN_TRUST
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#endif

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <memory>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace UpdateCore
{
namespace
{
    const char* kHeader = "captain-claw-update 1";
    const char* kProgram = "eboot.bin";
    const long long kMaxFile = 100LL * 1024 * 1024;
    const size_t kMaxManifest = 64 * 1024;

    // A plain name or folders and a name: nothing that leaves the app's
    // folder, and not its icon and title (those need a new installation).
    bool IsSafePath(const std::string& path, bool folders)
    {
        if (path.empty() || path.size() > 120 || path[0] == '/' || path.back() == '/') return false;
        for (char c : path)
        {
            const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                               c == '.' || c == '_' || c == '-';
            if (!plain && !(folders && c == '/')) return false;
        }
        std::istringstream parts(path);
        for (std::string part; std::getline(parts, part, '/');)
            if (part.empty() || part[0] == '.') return false;
        return path.compare(0, 8, "sce_sys/") != 0;
    }

    bool IsSha256(const std::string& s)
    {
        return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == std::string::npos;
    }

    struct Sha256
    {
        EVP_MD_CTX* ctx = EVP_MD_CTX_new();
        Sha256() { EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr); }
        ~Sha256() { EVP_MD_CTX_free(ctx); }
        void Add(const void* data, size_t size) { EVP_DigestUpdate(ctx, data, size); }
        std::string Hex()
        {
            unsigned char sum[EVP_MAX_MD_SIZE];
            unsigned int size = 0;
            EVP_DigestFinal_ex(ctx, sum, &size);
            std::string out;
            char two[3];
            for (unsigned int i = 0; i < size; ++i)
            {
                snprintf(two, sizeof(two), "%02x", sum[i]);
                out += two;
            }
            return out;
        }
    };

    bool Exists(const std::string& path)
    {
        struct stat st;
        return stat(path.c_str(), &st) == 0;
    }

    void MakeFolders(const std::string& filePath)
    {
        for (size_t at = filePath.find('/'); at != std::string::npos; at = filePath.find('/', at + 1))
        {
            const std::string folder = filePath.substr(0, at);
            if (!folder.empty() && folder.back() != ':') mkdir(folder.c_str(), 0777);
        }
    }

    bool ReadText(const std::string& path, std::string& out)
    {
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) return false;
        char buffer[4096];
        out.clear();
        for (size_t n; (n = fread(buffer, 1, sizeof(buffer), f)) > 0 && out.size() <= kMaxManifest;) out.append(buffer, n);
        fclose(f);
        return true;
    }

    // Whole or not at all: written beside it, then renamed
    bool WriteText(const std::string& path, const std::string& text)
    {
        const std::string part = path + ".part";
        FILE* f = fopen(part.c_str(), "wb");
        if (!f) return false;
        bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
        ok = fclose(f) == 0 && ok;
        remove(path.c_str());
        return ok && rename(part.c_str(), path.c_str()) == 0;
    }

    bool CopyFile(const std::string& from, const std::string& to)
    {
        FILE* in = fopen(from.c_str(), "rb");
        if (!in) return false;
        FILE* out = fopen(to.c_str(), "wb");
        if (!out) { fclose(in); return false; }
        std::unique_ptr<char[]> buffer(new char[128 * 1024]);
        bool ok = true;
        for (size_t n; ok && (n = fread(buffer.get(), 1, 128 * 1024, in)) > 0;) ok = fwrite(buffer.get(), 1, n, out) == n;
        ok = !ferror(in) && ok;
        fclose(in);
        return fclose(out) == 0 && ok;
    }

    struct Transfer
    {
        Progress* progress = nullptr;
        long long before = 0;        // bytes of the files already done
        long long limit = 0;
        long long received = 0;
        std::string* text = nullptr; // into memory, or
        FILE* file = nullptr;        // to a file
        Sha256 sum;
        bool tooBig = false, writeFailed = false;
    };

    size_t OnData(char* data, size_t, size_t size, void* user)
    {
        Transfer& t = *(Transfer*)user;
        t.received += (long long)size;
        if (t.received > t.limit) { t.tooBig = true; return 0; }
        if (t.text) t.text->append(data, size);
        else if (fwrite(data, 1, size, t.file) != size) { t.writeFailed = true; return 0; }
        t.sum.Add(data, size);
        t.progress->done = t.before + t.received;
        return size;
    }

    int OnProgress(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
    {
        return ((Transfer*)user)->progress->cancel ? 1 : 0;
    }

#ifdef RECLAW_UPDATE_OWN_TRUST
    // The trusted certificates are read one at a time when the server has sent
    // its own, and only those that signed one of them are kept. OpenSSL makes
    // several locks for each certificate and a lock is five kernel objects on
    // the Vita: with the whole list (over 100) they ran out. curl then gave up
    // with error 77, or 27 when the list did fit but nothing after it.
    // (tests/update/locks.cpp: the same on a computer)
    struct Trust
    {
        const std::string* pem = nullptr;
        int read = 0, kept = 0, refused = 0;
        unsigned long error = 0;   // OpenSSL's, of the first one refused
    };

    int CheckServer(X509_STORE_CTX* check, void* user)
    {
        static const std::string kBegin = "-----BEGIN CERTIFICATE-----", kEnd = "-----END CERTIFICATE-----";
        Trust& t = *(Trust*)user;
        t.read = t.kept = t.refused = 0;
        t.error = 0;
        STACK_OF(X509)* sent = X509_STORE_CTX_get0_untrusted(check);
        for (size_t from = 0; (from = t.pem->find(kBegin, from)) != std::string::npos;)
        {
            size_t to = t.pem->find(kEnd, from);
            if (to == std::string::npos) break;
            to += kEnd.size();
            ERR_clear_error();
            const std::string one = t.pem->substr(from, to - from) + "\n";
            from = to;
            BIO* bio = BIO_new_mem_buf(one.data(), (int)one.size());
            X509* certificate = bio ? PEM_read_bio_X509(bio, nullptr, nullptr, nullptr) : nullptr;
            BIO_free(bio);
            if (!certificate)
            {
                if (t.refused++ == 0) t.error = ERR_peek_error();
                continue;
            }
            t.read++;
            bool wanted = false;
            for (int i = 0; i < sk_X509_num(sent) && !wanted; ++i)
                wanted = X509_NAME_cmp(X509_get_issuer_name(sk_X509_value(sent, i)), X509_get_subject_name(certificate)) == 0;
            if (wanted && X509_STORE_add_cert(X509_STORE_CTX_get0_store(check), certificate) == 1) t.kept++;
            X509_free(certificate);
        }
        ERR_clear_error();
        return X509_verify_cert(check);   // (the whole check is still OpenSSL's)
    }

    CURLcode SetCheck(CURL*, void* context, void* user)
    {
        SSL_CTX_set_cert_verify_callback((SSL_CTX*)context, CheckServer, user);
        return CURLE_OK;
    }
#endif

    Error Get(const Config& config, const std::string& url, Transfer& t, std::string& detail)
    {
        CURL* curl = curl_easy_init();
        if (!curl) { detail = "curl_easy_init"; return Error::Network; }
        char message[CURL_ERROR_SIZE] = { 0 };
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "captain-claw-vita");
        curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, message);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
        // GitHub sends a release's files from another address
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
        curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, config.protocols.c_str());
        curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, config.protocols.c_str());
        // What is downloaded here becomes the program: only from GitHub itself
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
        curl_easy_setopt(curl, CURLOPT_SSLVERSION, (long)CURL_SSLVERSION_TLSv1_2);
#ifdef RECLAW_UPDATE_OWN_TRUST
        Trust trust;
        trust.pem = &config.caPem;
        // (only ours, not the list curl was built with)
        curl_easy_setopt(curl, CURLOPT_CAINFO, NULL);
        curl_easy_setopt(curl, CURLOPT_CAPATH, NULL);
        curl_easy_setopt(curl, CURLOPT_SSL_CTX_FUNCTION, SetCheck);
        curl_easy_setopt(curl, CURLOPT_SSL_CTX_DATA, &trust);
#else
        curl_blob ca = { (void*)config.caPem.data(), config.caPem.size(), CURL_BLOB_NOCOPY };
        curl_easy_setopt(curl, CURLOPT_CAINFO_BLOB, &ca);
#endif
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 100L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 30L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, OnData);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &t);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, OnProgress);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &t);
        const CURLcode rc = curl_easy_perform(curl);
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        curl_easy_cleanup(curl);
        if (rc == CURLE_OK) return Error::None;
        if (t.progress->cancel) return Error::Cancelled;
        detail = std::to_string((int)rc) + " " + (message[0] ? message : curl_easy_strerror(rc)) + " - " + url;
        if (t.tooBig) return Error::Damaged;
        if (t.writeFailed) return Error::Storage;
        const bool notTrusted = rc == CURLE_PEER_FAILED_VERIFICATION || rc == CURLE_SSL_CACERT_BADFILE;
        bool listUnusable = rc == CURLE_SSL_CACERT_BADFILE;
        // (what a report needs: the list as it was read, and the console's clock)
        detail += " (list " + std::to_string(config.caPem.size()) + " bytes";
#ifdef RECLAW_UPDATE_OWN_TRUST
        detail += ", " + std::to_string(trust.read) + " read, " + std::to_string(trust.kept) + " kept, " + std::to_string(trust.refused) + " refused";
        if (trust.refused)
        {
            char reason[160] = { 0 };
            ERR_error_string_n(trust.error, reason, sizeof(reason));
            detail += std::string(", first: ") + reason;
        }
        listUnusable = trust.read == 0;
#endif
        detail += ", clock " + std::to_string((long long)time(NULL)) + ")";
        if (notTrusted) return listUnusable ? Error::TrustList : Error::Certificate;
        if (rc == CURLE_HTTP_RETURNED_ERROR && status == 404) return Error::NoRelease;
        return Error::Network;
    }

    // `from` takes the place of `to`. The old file is kept beside it until the
    // new one is there.
    bool Replace(const std::string& from, const std::string& to, const std::string& sha256)
    {
        MakeFolders(to);
        const std::string old = to + ".old";
        const bool had = Exists(to);
        if (had)
        {
            remove(old.c_str());
            if (rename(to.c_str(), old.c_str()) != 0)
                // (in use, cannot be moved: written over)
                return CopyFile(from, to) && Sha256File(to) == sha256;
        }
        if (rename(from.c_str(), to.c_str()) == 0 || (CopyFile(from, to) && Sha256File(to) == sha256))
        {
            if (had) remove(old.c_str());
            return true;
        }
        remove(to.c_str());
        if (had) rename(old.c_str(), to.c_str());
        return false;
    }
}

bool ParseManifest(const std::string& text, Manifest& out)
{
    out = Manifest();
    if (text.size() > kMaxManifest) return false;
    std::istringstream lines(text);
    std::string line;
    if (!std::getline(lines, line) || line != kHeader) return false;
    bool program = false;
    while (std::getline(lines, line))
    {
        std::istringstream words(line);
        std::string word, more;
        words >> word;
        // (the last line: without it the list was cut off)
        if (word == "end") return out.build > 0 && program;
        if (word == "build")
        {
            if (!(words >> out.build) || out.build <= 0) return false;
        }
        else if (word == "file")
        {
            File f;
            if (!(words >> f.sha256 >> f.size >> f.path >> f.asset) || (words >> more)) return false;
            if (!IsSha256(f.sha256) || f.size <= 0 || f.size > kMaxFile) return false;
            if (!IsSafePath(f.path, true) || !IsSafePath(f.asset, false)) return false;
            if (f.path == kProgram) program = true;
            out.files.push_back(f);
        }
        else return false;
    }
    return false;
}

std::string Sha256File(const std::string& path)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return std::string();
    Sha256 sum;
    std::unique_ptr<char[]> buffer(new char[128 * 1024]);
    for (size_t n; (n = fread(buffer.get(), 1, 128 * 1024, f)) > 0;) sum.Add(buffer.get(), n);
    const bool ok = !ferror(f);
    fclose(f);
    return ok ? sum.Hex() : std::string();
}

Error FetchManifest(const Config& config, Progress& progress, Manifest& out, std::string& text, std::string& detail)
{
    text.clear();
    Transfer t;
    t.progress = &progress;
    t.limit = (long long)kMaxManifest;
    t.text = &text;
    const Error e = Get(config, config.releases + "latest/download/update.txt", t, detail);
    if (e != Error::None) return e;
    if (ParseManifest(text, out)) return Error::None;
    detail = "update.txt is not a list of files";
    return Error::Damaged;
}

std::vector<File> Changed(const Config& config, const Manifest& manifest)
{
    std::vector<File> out;
    for (const File& f : manifest.files)
        if (Sha256File(config.installDir + f.path) != f.sha256) out.push_back(f);
    return out;
}

Error Download(const Config& config, Progress& progress, const Manifest& manifest, const std::string& text,
               const std::vector<File>& files, std::string& detail)
{
    const std::string ready = config.stageDir + "ready.txt";
    MakeFolders(ready);
    remove(ready.c_str());
    // From this build's own release, not "latest": a newer one can appear
    // while the files are coming
    const std::string from = config.releases + "download/build-" + std::to_string(manifest.build) + "/";
    long long before = 0;
    for (const File& f : files)
    {
        const std::string to = config.stageDir + f.asset;
        if (Sha256File(to) != f.sha256)   // (else: from an earlier try)
        {
            Transfer t;
            t.progress = &progress;
            t.before = before;
            t.limit = f.size;
            t.file = fopen(to.c_str(), "wb");
            if (!t.file) { detail = "cannot write " + to; return Error::Storage; }
            Error e = Get(config, from + f.asset, t, detail);
            if (fclose(t.file) != 0 && e == Error::None) { detail = "cannot write " + to; e = Error::Storage; }
            if (e == Error::None && (t.received != f.size || t.sum.Hex() != f.sha256))
            {
                detail = f.asset + " is not the file in the list";
                e = Error::Damaged;
            }
            // (read back: the memory card may have lost some of it)
            if (e == Error::None && Sha256File(to) != f.sha256) { detail = to + " was not written whole"; e = Error::Storage; }
            if (e != Error::None) { remove(to.c_str()); return e; }
        }
        before += f.size;
        progress.done = before;
    }
    if (progress.cancel) return Error::Cancelled;
    if (!WriteText(ready, text)) { detail = "cannot write " + ready; return Error::Storage; }
    return Error::None;
}

Applied Apply(const Config& config, std::string& detail)
{
    const std::string ready = config.stageDir + "ready.txt";
    std::string text;
    if (!ReadText(ready, text)) return Applied::Nothing;

    Manifest manifest;
    std::vector<File> files;
    bool ok = ParseManifest(text, manifest);
    if (!ok) detail = "ready.txt is damaged";
    else files = Changed(config, manifest);
    for (const File& f : files)
    {
        if (!ok || Sha256File(config.stageDir + f.asset) == f.sha256) continue;
        detail = f.asset + " is missing or damaged";
        ok = false;
    }
    // The program last: until then the old one starts and goes on from here
    std::stable_sort(files.begin(), files.end(), [](const File& a, const File& b) { return (a.path == kProgram) < (b.path == kProgram); });
    for (const File& f : files)
    {
        if (!ok) break;
        ok = Replace(config.stageDir + f.asset, config.installDir + f.path, f.sha256);
        if (!ok) detail = "cannot replace " + f.path;
    }
    // Whatever happened, not again on the next start
    remove(ready.c_str());
    for (const File& f : manifest.files) remove((config.stageDir + f.asset).c_str());
    rmdir(config.stageDir.substr(0, config.stageDir.size() - 1).c_str());
    if (!ok) return Applied::Failed;
    return files.empty() ? Applied::Nothing : Applied::Done;
}
}

#endif
