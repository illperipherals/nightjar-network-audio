// SPDX-License-Identifier: GPL-2.0-or-later
// Counts what a real-time thread must not do: allocate, free, take a lock, wait or write. macOS only: a
// library that a test links, whose replacements the loader also puts into the system's own libraries.
#include <atomic>
#include <execinfo.h>
#include <os/lock.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

static std::atomic<pthread_t> gInside[16];   // the threads in real-time code. No thread_local: that allocates
static std::atomic<int> gCount{0};
static void *gWhere[24]; static std::atomic<int> gDepth{0};

extern "C" void guardEnter() { for (auto &t : gInside) { pthread_t none = nullptr; if (t.compare_exchange_strong(none, pthread_self())) return; } abort(); }
extern "C" void guardLeave() { for (auto &t : gInside) if (t.load() == pthread_self()) { t.store(nullptr); return; } }
extern "C" int guardCount() { return gCount.load(); }
extern "C" void guardReset() { gCount = 0; gDepth = 0; }
extern "C" void guardPrint() { if (gDepth > 0) backtrace_symbols_fd(gWhere, gDepth, 1); }

static void note()
{
    const pthread_t self = pthread_self();
    for (auto &t : gInside)
        if (t.load(std::memory_order_relaxed) == self) {
            t.store(nullptr);   // backtrace() may allocate
            if (gCount.fetch_add(1) == 0) gDepth = backtrace(gWhere, 24);
            t.store(self); return;
        }
}
#define REPLACE(result, name, args, call) \
    static result my_##name args { note(); return name call; } \
    __attribute__((used, section("__DATA,__interpose"))) static const struct { const void *mine, *theirs; } swap_##name = {reinterpret_cast<const void *>(&my_##name), reinterpret_cast<const void *>(&name)};
REPLACE(void *, malloc, (size_t n), (n))
REPLACE(void *, calloc, (size_t n, size_t s), (n, s))
REPLACE(void *, realloc, (void *p, size_t n), (p, n))
REPLACE(void, free, (void *p), (p))
REPLACE(int, pthread_mutex_lock, (pthread_mutex_t *m), (m))
REPLACE(int, pthread_cond_wait, (pthread_cond_t *c, pthread_mutex_t *m), (c, m))
REPLACE(int, pthread_rwlock_rdlock, (pthread_rwlock_t *l), (l))
REPLACE(int, pthread_rwlock_wrlock, (pthread_rwlock_t *l), (l))
REPLACE(void, os_unfair_lock_lock, (os_unfair_lock_t l), (l))
REPLACE(int, nanosleep, (const timespec *a, timespec *b), (a, b))
REPLACE(ssize_t, write, (int f, const void *p, size_t n), (f, p, n))
