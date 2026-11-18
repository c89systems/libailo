#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#ifndef __GLIBC__
#error This test preload is for glibc under QEMU only
#endif

typedef int (*create_function)(pthread_t *, const pthread_attr_t *,
                               void *(*)(void *), void *);
static create_function real_create;
static pthread_once_t resolve_once = PTHREAD_ONCE_INIT;
struct start {
  void *(*function)(void *);
  void *argument;
};
static void fail(const char *operation, int error) {
  fprintf(stderr, "QEMU glibc guard fallback: %s: %s\n", operation,
          strerror(error));
  abort();
}
static void resolve_create(void) {
  void *symbol = dlsym(RTLD_NEXT, "pthread_create");
  if (!symbol || sizeof(symbol) != sizeof(real_create))
    fail("resolve pthread_create", ENOSYS);
  memcpy(&real_create, &symbol, sizeof(real_create));
}
static void protect_guard(void) {
  pthread_attr_t attr;
  void *base = NULL;
  size_t bytes = 0, guard = 0;
  long page;
  int rc = pthread_getattr_np(pthread_self(), &attr);
  if (rc)
    fail("get worker attributes", rc);
  rc = pthread_attr_getstack(&attr, &base, &bytes);
  if (!rc)
    rc = pthread_attr_getguardsize(&attr, &guard);
  pthread_attr_destroy(&attr);
  if (rc)
    fail("get worker stack/guard", rc);
  /* Caller-owned stacks and explicitly disabled guards report zero. Their
   * allocation/protection remains the caller's responsibility. */
  if (!guard)
    return;
  page = sysconf(_SC_PAGESIZE);
  if (page <= 0 || (uintptr_t)base % (size_t)page || guard % (size_t)page ||
      (uintptr_t)base < guard)
    fail("unaligned worker guard", EINVAL);
  /* Linux glibc's downward-growing stack excludes its guard from BASE/BYTES.
   * QEMU acknowledges MADV_GUARD_INSTALL without enforcing it. Protect the
   * reported reserved guard below BASE before any application worker runs.
   * Glibc may reserve more than it reports; no usable stack bytes are changed.
   * Pthreads still owns the allocation, thread teardown and guard lifetime.
   * This library is preloaded ONLY by our QEMU glibc test launchers. */
  if (mprotect((void *)((uintptr_t)base - guard), guard, PROT_NONE))
    fail("protect worker guard", errno);
}
static void *start_worker(void *argument) {
  const int saved_errno = errno;
  const struct start saved = *(struct start *)argument;
  free(argument);
  protect_guard();
  errno = saved_errno;
  return saved.function(saved.argument);
}
int pthread_create(pthread_t *thread, const pthread_attr_t *attr,
                   void *(*function)(void *), void *argument) {
  struct start *state;
  const int saved_errno = errno;
  int rc = pthread_once(&resolve_once, resolve_create);
  if (rc) {
    errno = saved_errno;
    return rc;
  }
  state = malloc(sizeof(*state));
  if (!state) {
    errno = saved_errno;
    return ENOMEM;
  }
  state->function = function;
  state->argument = argument;
  rc = real_create(thread, attr, start_worker, state);
  if (rc)
    free(state);
  errno = saved_errno;
  return rc;
}
