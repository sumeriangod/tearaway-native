/* PS4 rwlocks behind the pointer-to-handle ABI. A registry bucket protects
   lifetime and ownership, while waits use the lock's own condition variable. */
#define _GNU_SOURCE
#include "runtime.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <errno.h>
#include <limits.h>
typedef struct Holder {
    pthread_t thread;
    unsigned readers, writer, pending;
    struct Holder *next;
} Holder;
/* The lock itself is ours, with FreeBSD's rules (the PS4's libthr): a writer waiting keeps new readers
 * out, except a thread that already holds a read lock, which games take again while holding one. A host
 * rwlock queues that reader behind the writer, which waits for the reader: a deadlock (winpthreads). */
typedef struct Rwlock {
    pthread_mutex_t gate;
    pthread_cond_t changed;
    unsigned readers, writers_waiting;
    int writer;
    Holder *holders;
    unsigned inflight;
    struct Rwlock *next;
} Rwlock;
typedef struct { int64_t seconds, nanoseconds; } GuestTime;
typedef struct {
    pthread_mutex_t mutex;
    Rwlock *head;
    size_t created, reads, writes, unlocks;
} RegistryBucket;
enum { REGISTRY_BUCKETS = 64 };
static RegistryBucket registry[REGISTRY_BUCKETS];
static pthread_once_t registry_once = PTHREAD_ONCE_INIT;
static pthread_mutex_t static_init = PTHREAD_MUTEX_INITIALIZER;
/* Read locks this thread holds, over all guest rwlocks (libthr's rdlock_count). */
static __thread unsigned read_locks_held;
static int32_t error(int e) {
    if (!e) return 0;
    unsigned code;
    switch(e) {
    case EPERM: code=1; break;
    case EDEADLK: code=11; break;
    case ENOMEM: code=12; break;
    case EBUSY: code=16; break;
    case EINVAL: code=22; break;
    case EAGAIN: code=35; break;
    case ETIMEDOUT: code=60; break;
    default: fprintf(stderr,"STOP: unmapped rwlock error %d\n",e); runtime_stop(21);
    }
    return (int32_t)(UINT32_C(0x80020000)|code);
}
static void init_registry(void) {
    for (size_t i=0; i<REGISTRY_BUCKETS; ++i) {
        int e=pthread_mutex_init(&registry[i].mutex,NULL);
        if (e) {
            fprintf(stderr,"STOP: rwlock registry mutex init error %d\n",e);
            runtime_stop(21);
        }
    }
}
/* Hash the handle as in MediEvil Dan's Revival's rwlock registry. Independent
   buckets let different locks update ownership without a process-wide mutex. */
static RegistryBucket *lock_bucket(Rwlock *value) {
    pthread_once(&registry_once,init_registry);
    uintptr_t address=(uintptr_t)value;
    RegistryBucket *bucket=&registry[((address >> 4) ^ (address >> 12)) & (REGISTRY_BUCKETS-1)];
    pthread_mutex_lock(&bucket->mutex);
    return bucket;
}
static Rwlock *load_handle(Rwlock **handle) {
    return __atomic_load_n(handle,__ATOMIC_ACQUIRE);
}
static Rwlock *find_locked(RegistryBucket *bucket, Rwlock **handle, Rwlock *value) {
    if (load_handle(handle)!=value) return NULL;
    for (Rwlock *r=bucket->head; r; r=r->next) if (r==value) return r;
    return NULL;
}
static int create(Rwlock **out) {
    Rwlock *r=calloc(1,sizeof(*r));
    if (!r) return ENOMEM;
    int e=pthread_mutex_init(&r->gate,NULL);
    if (e) { free(r); return e; }
    e=pthread_cond_init(&r->changed,NULL);
    if (e) { pthread_mutex_destroy(&r->gate); free(r); return e; }
    RegistryBucket *bucket=lock_bucket(r);
    r->next=bucket->head;
    bucket->head=r;
    __atomic_store_n(out,r,__ATOMIC_RELEASE);
    ++bucket->created;
    pthread_mutex_unlock(&bucket->mutex);
    return 0;
}
static ABI int32_t rw_init(Rwlock **out, void *const *attr, const char *name) {
    (void)name;
    if (!out || (attr && !*attr)) return error(EINVAL);
    if (attr) { fputs("STOP: non-default PS4 rwlock attributes are not implemented\n",stderr); runtime_stop(21); }
    /* POSIX allows uninitialized storage, so never read *out during init. */
    pthread_mutex_lock(&static_init);
    int e=create(out);
    pthread_mutex_unlock(&static_init);
    return error(e);
}
static void prune_locked(Rwlock *r, Holder *h) {
    if (h->readers || h->writer || h->pending) return;
    Holder **link=&r->holders;
    while (*link!=h) link=&(*link)->next;
    *link=h->next; free(h);
}
enum Operation { READ, WRITE, TRY_READ, TRY_WRITE, TIMED_READ, TIMED_WRITE };
enum Wait { WAIT, TRY, UNTIL };
static int native_acquire(Rwlock *r, int writer, enum Wait wait, const struct timespec *deadline) {
    int e=0, timed_out=0;
    pthread_mutex_lock(&r->gate);
    if (writer) ++r->writers_waiting;
    for (;;) {
        const int busy=writer ? (r->writer || r->readers) : (r->writer || (r->writers_waiting && !read_locks_held));
        if (!busy) break;
        if (wait==TRY || timed_out) { e=wait==TRY ? EBUSY : ETIMEDOUT; break; }
        if (wait==UNTIL) timed_out=pthread_cond_timedwait(&r->changed,&r->gate,deadline)==ETIMEDOUT;
        else pthread_cond_wait(&r->changed,&r->gate);
    }
    if (writer) {
        --r->writers_waiting;
        /* A writer that gave up no longer holds back readers. */
        if (e && !r->writers_waiting) pthread_cond_broadcast(&r->changed);
    }
    if (!e) { if (writer) r->writer=1; else ++r->readers; }
    pthread_mutex_unlock(&r->gate);
    return e;
}
static void native_release(Rwlock *r, int writer) {
    pthread_mutex_lock(&r->gate);
    if (writer) r->writer=0; else --r->readers;
    if (writer || !r->readers) pthread_cond_broadcast(&r->changed);
    pthread_mutex_unlock(&r->gate);
}
static int32_t acquire(Rwlock **handle, enum Operation op, const GuestTime *time) {
    if (!handle) return error(EINVAL);
    int writer=op==WRITE || op==TRY_WRITE || op==TIMED_WRITE;
    int attempt=op==TRY_READ || op==TRY_WRITE;
    int timed=op==TIMED_READ || op==TIMED_WRITE;
    Rwlock *value=load_handle(handle);
    int e=0;
    if (!value) {
        pthread_mutex_lock(&static_init);
        if (!load_handle(handle)) e=create(handle);
        value=load_handle(handle);
        pthread_mutex_unlock(&static_init);
        if (e) return error(e);
    }
    RegistryBucket *bucket=lock_bucket(value);
    Rwlock *r=find_locked(bucket,handle,value);
    if (!r) { pthread_mutex_unlock(&bucket->mutex); return error(EINVAL); }
    Holder *h=r->holders;
    while (h && !pthread_equal(h->thread,pthread_self())) h=h->next;
    if (h && (h->writer || (writer && h->readers))) {
        pthread_mutex_unlock(&bucket->mutex); return error(attempt ? EBUSY : EDEADLK);
    }
    if (h && h->readers==UINT_MAX) { pthread_mutex_unlock(&bucket->mutex); return error(EAGAIN); }
    if (!h) {
        h=calloc(1,sizeof(*h));
        if (!h) { pthread_mutex_unlock(&bucket->mutex); return error(ENOMEM); }
        h->thread=pthread_self(); h->next=r->holders; r->holders=h;
    }
    ++r->inflight; ++h->pending;
    pthread_mutex_unlock(&bucket->mutex);
    /* Timed operations first try the lock, matching POSIX timeout validation. */
    e=native_acquire(r,writer,attempt || timed ? TRY : WAIT,NULL);
    if (timed && e==EBUSY) {
        if (!time || time->nanoseconds<0 || time->nanoseconds>=1000000000) e=EINVAL;
        else {
            struct timespec deadline={.tv_sec=(time_t)time->seconds,.tv_nsec=(long)time->nanoseconds};
            e=native_acquire(r,writer,UNTIL,&deadline);
        }
    }
    pthread_mutex_lock(&bucket->mutex);
    --r->inflight; --h->pending;
    if (!e) {
        if (writer) {
            h->writer=1;
            ++bucket->writes;
        } else {
            ++h->readers;
            ++read_locks_held;
            ++bucket->reads;
        }
    }
    prune_locked(r,h);
    pthread_mutex_unlock(&bucket->mutex); return error(e);
}
static ABI int32_t rw_read(Rwlock **r) { return acquire(r,READ,NULL); }
static ABI int32_t rw_write(Rwlock **r) { return acquire(r,WRITE,NULL); }
static ABI int32_t rw_tryread(Rwlock **r) { return acquire(r,TRY_READ,NULL); }
static ABI int32_t rw_trywrite(Rwlock **r) { return acquire(r,TRY_WRITE,NULL); }
static ABI int32_t rw_timedread(Rwlock **r,const GuestTime *t) { return acquire(r,TIMED_READ,t); }
static ABI int32_t rw_timedwrite(Rwlock **r,const GuestTime *t) { return acquire(r,TIMED_WRITE,t); }
static ABI int32_t rw_unlock(Rwlock **handle) {
    if (!handle) return error(EINVAL);
    Rwlock *value=load_handle(handle);
    if (!value) return error(EINVAL);
    RegistryBucket *bucket=lock_bucket(value);
    Rwlock *r=find_locked(bucket,handle,value);
    if (!r) { pthread_mutex_unlock(&bucket->mutex); return error(EINVAL); }
    Holder *h=r->holders;
    while (h && !pthread_equal(h->thread,pthread_self())) h=h->next;
    if (!h || (!h->readers && !h->writer)) { pthread_mutex_unlock(&bucket->mutex); return error(EPERM); }
    const int writer=h->writer;
    native_release(r,writer);
    if (writer) h->writer=0;
    else { --h->readers; --read_locks_held; }
    ++bucket->unlocks;
    prune_locked(r,h);
    pthread_mutex_unlock(&bucket->mutex); return 0;
}
static ABI int32_t rw_destroy(Rwlock **handle) {
    if (!handle) return error(EINVAL);
    Rwlock *value=load_handle(handle);
    if (!value) return 0;
    RegistryBucket *bucket=lock_bucket(value);
    Rwlock *r=find_locked(bucket,handle,value);
    if (!r) { pthread_mutex_unlock(&bucket->mutex); return error(EINVAL); }
    if (r->inflight || r->holders) { pthread_mutex_unlock(&bucket->mutex); return error(EBUSY); }
    int e=pthread_cond_destroy(&r->changed);
    if (!e) e=pthread_mutex_destroy(&r->gate);
    if (!e) {
        Rwlock **link=&bucket->head;
        while (*link!=r) link=&(*link)->next;
        *link=r->next;
        __atomic_store_n(handle,(Rwlock *)(uintptr_t)1,__ATOMIC_RELEASE);
        free(r);
    }
    pthread_mutex_unlock(&bucket->mutex); return error(e);
}
uintptr_t runtime_rwlock_resolve(const char *name) {
    if (!strcmp(name,"6ULAa0fq4jA#libkernel")) return (uintptr_t)rw_init;
    if (!strcmp(name,"BB+kb08Tl9A#libkernel")) return (uintptr_t)rw_destroy;
    if (!strcmp(name,"Ox9i0c7L5w0#libkernel")) return (uintptr_t)rw_read;
    if (!strcmp(name,"mqdNorrB+gI#libkernel")) return (uintptr_t)rw_write;
    if (!strcmp(name,"XD3mDeybCnk#libkernel")) return (uintptr_t)rw_tryread;
    if (!strcmp(name,"bIHoZCTomsI#libkernel")) return (uintptr_t)rw_trywrite;
    if (!strcmp(name,"+L98PIbGttk#libkernel")) return (uintptr_t)rw_unlock;
    if (!strcmp(name,"iPtZRWICjrM#libkernel")) return (uintptr_t)rw_timedread;
    if (!strcmp(name,"adh--6nIqTk#libkernel")) return (uintptr_t)rw_timedwrite;
    return 0;
}
void runtime_rwlock_report(void) {
    size_t created=0, reads=0, writes=0, unlocks=0;
    pthread_once(&registry_once,init_registry);
    for (size_t i=0; i<REGISTRY_BUCKETS; ++i) {
        RegistryBucket *bucket=&registry[i];
        pthread_mutex_lock(&bucket->mutex);
        created+=bucket->created;
        reads+=bucket->reads;
        writes+=bucket->writes;
        unlocks+=bucket->unlocks;
        pthread_mutex_unlock(&bucket->mutex);
    }
    printf("Runtime: rwlocks created=%zu, reads=%zu, writes=%zu, unlocks=%zu\n",created,reads,writes,unlocks);
}
