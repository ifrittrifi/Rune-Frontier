// thread_local pada objek clang (-femulated-tls). TPIDR_EL0 tidak dipakai di Switch.
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef struct { size_t size, align; uintptr_t index; void *templ; } Control;
static pthread_key_t key;
static pthread_once_t once = PTHREAD_ONCE_INIT;
static uintptr_t next_index;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
typedef struct { uintptr_t n; void *p[]; } Block;
static void make_key(void) { pthread_key_create(&key, NULL); }
void *__emutls_get_address(Control *c) {
    pthread_once(&once, make_key);
    uintptr_t i = __atomic_load_n(&c->index, __ATOMIC_ACQUIRE);
    if (!i) {
        pthread_mutex_lock(&lock);
        i = c->index;
        if (!i) { i = ++next_index; __atomic_store_n(&c->index, i, __ATOMIC_RELEASE); }
        pthread_mutex_unlock(&lock);
    }
    Block *b = pthread_getspecific(key);
    if (!b || b->n < i) {
        uintptr_t n = i + 32, old = b ? b->n : 0;
        b = realloc(b, sizeof(Block) + n * sizeof(void *));
        if (!b) abort();
        memset(b->p + old, 0, (n - old) * sizeof(void *));
        b->n = n;
        pthread_setspecific(key, b);
    }
    if (!b->p[i - 1]) {
        size_t a = c->align < 16 ? 16 : c->align;
        void *m = aligned_alloc(a, (c->size + a - 1) / a * a);
        if (!m) abort();
        if (c->templ) memcpy(m, c->templ, c->size); else memset(m, 0, c->size);
        b->p[i - 1] = m;
    }
    return b->p[i - 1];
}
