// Linked into the --deps test: locks that run out, as on the Vita. There OpenSSL's
// locks are pthread_rwlocks of five kernel objects each, and a limited number of
// those exist. LOCK_LIMIT is how many locks may exist at a time.
#include <dlfcn.h>
#include <pthread.h>

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>

namespace
{
    std::atomic<int> s_Live{0}, s_Most{0}, s_Refused{0};

    int Limit()
    {
        static const int limit = getenv("LOCK_LIMIT") ? atoi(getenv("LOCK_LIMIT")) : 0;
        return limit;
    }

    struct Report
    {
        ~Report() { if (Limit()) fprintf(stderr, "[locks: most at once %d, refused %d]\n", (int)s_Most, (int)s_Refused); }
    } s_Report;
}

extern "C" int pthread_rwlock_init(pthread_rwlock_t* lock, const pthread_rwlockattr_t* attributes)
{
    static const auto real = (int (*)(pthread_rwlock_t*, const pthread_rwlockattr_t*))dlsym(RTLD_NEXT, "pthread_rwlock_init");
    if (Limit() && s_Live >= Limit()) { s_Refused++; return EAGAIN; }
    const int now = ++s_Live;
    if (now > s_Most) s_Most = now;
    return real(lock, attributes);
}

extern "C" int pthread_rwlock_destroy(pthread_rwlock_t* lock)
{
    static const auto real = (int (*)(pthread_rwlock_t*))dlsym(RTLD_NEXT, "pthread_rwlock_destroy");
    s_Live--;
    return real(lock);
}
