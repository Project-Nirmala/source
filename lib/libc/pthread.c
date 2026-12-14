#include <pthread.h>
#include <errno.h>
#include <unistd.h>

#define KEYS_MAX 64

static void *key_vals[KEYS_MAX];
static unsigned char key_used[KEYS_MAX];

pthread_t pthread_self(void)
{
    return 1;
}

int pthread_equal(pthread_t a, pthread_t b)
{
    return a == b;
}

int pthread_mutex_init(pthread_mutex_t *m, const pthread_mutexattr_t *a)
{
    m->locked = 0;
    m->type = a ? a->type : 0;
    return 0;
}

int pthread_mutex_destroy(pthread_mutex_t *m)
{
    (void)m;
    return 0;
}

int pthread_mutex_lock(pthread_mutex_t *m)
{
    if (m->locked && m->type != PTHREAD_MUTEX_RECURSIVE)
        return m->type == PTHREAD_MUTEX_ERRORCHECK ? EDEADLK : 0;
    m->locked++;
    return 0;
}

int pthread_mutex_trylock(pthread_mutex_t *m)
{
    if (m->locked && m->type != PTHREAD_MUTEX_RECURSIVE)
        return EBUSY;
    m->locked++;
    return 0;
}

int pthread_mutex_unlock(pthread_mutex_t *m)
{
    if (m->locked > 0)
        m->locked--;
    return 0;
}

int pthread_mutexattr_init(pthread_mutexattr_t *a)
{
    a->type = 0;
    return 0;
}

int pthread_mutexattr_destroy(pthread_mutexattr_t *a)
{
    (void)a;
    return 0;
}

int pthread_mutexattr_settype(pthread_mutexattr_t *a, int type)
{
    a->type = type;
    return 0;
}

int pthread_cond_init(pthread_cond_t *c, const pthread_condattr_t *a)
{
    (void)a;
    c->seq = 0;
    return 0;
}

int pthread_cond_destroy(pthread_cond_t *c)
{
    (void)c;
    return 0;
}

int pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m)
{
    (void)c;
    (void)m;
    sched_yield();
    return 0;
}

int pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *t)
{
    (void)c;
    (void)m;
    (void)t;
    sched_yield();
    return ETIMEDOUT;
}

int pthread_cond_signal(pthread_cond_t *c)
{
    c->seq++;
    return 0;
}

int pthread_cond_broadcast(pthread_cond_t *c)
{
    c->seq++;
    return 0;
}

int pthread_once(pthread_once_t *o, void (*fn)(void))
{
    if (!*o) {
        *o = 1;
        fn();
    }
    return 0;
}

int pthread_key_create(pthread_key_t *k, void (*dtor)(void *))
{
    unsigned i;

    (void)dtor;
    for (i = 0; i < KEYS_MAX; i++) {
        if (!key_used[i]) {
            key_used[i] = 1;
            key_vals[i] = 0;
            *k = i;
            return 0;
        }
    }
    return EAGAIN;
}

int pthread_key_delete(pthread_key_t k)
{
    if (k >= KEYS_MAX)
        return EINVAL;
    key_used[k] = 0;
    return 0;
}

void *pthread_getspecific(pthread_key_t k)
{
    return k < KEYS_MAX ? key_vals[k] : 0;
}

int pthread_setspecific(pthread_key_t k, const void *v)
{
    if (k >= KEYS_MAX || !key_used[k])
        return EINVAL;
    key_vals[k] = (void *)v;
    return 0;
}
