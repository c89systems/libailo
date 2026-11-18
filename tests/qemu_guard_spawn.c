#include <pthread.h>

/* Keep a pthread_create call in a separate DSO: the QEMU preload must also
 * protect workers created by shared SDK libraries, not only executable code. */
int ailo_test_qemu_spawn(const pthread_attr_t *attr, void *(*function)(void *),
                         void *argument, void **result) {
  pthread_t thread;
  int rc = pthread_create(&thread, attr, function, argument);
  return rc ? rc : pthread_join(thread, result);
}
