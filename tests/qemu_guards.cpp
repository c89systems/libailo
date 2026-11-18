#include "worker_stack.hpp"
#include <cerrno>
#include <cstdio>
#include <sys/mman.h>
#include <thread>

extern "C" int ailo_test_qemu_spawn(const pthread_attr_t *, void *(*)(void *),
                                    void *, void **);
namespace {
void require(bool value) {
  if (!value)
    throw std::runtime_error("QEMU pthread guard contract failed");
}
struct job {
  std::exception_ptr failure;
  bool zero_guard = false;
  void *owned_stack = nullptr;
};
void *worker(void *argument) {
  auto &value = *static_cast<job *>(argument);
  try {
    if (!value.zero_guard)
      ailo_test::verify_stack(ailo_test::worker_stack_bytes);
    else {
      pthread_attr_t attr;
      void *base = nullptr;
      size_t bytes = 0, guard = 0;
      ailo_test::thread_check(pthread_getattr_np(pthread_self(), &attr));
      ailo_test::thread_check(pthread_attr_getstack(&attr, &base, &bytes));
      ailo_test::thread_check(pthread_attr_getguardsize(&attr, &guard));
      ailo_test::thread_check(pthread_attr_destroy(&attr));
      require(bytes == ailo_test::worker_stack_bytes && !guard &&
              (!value.owned_stack || base == value.owned_stack));
      if (value.owned_stack) {
        // Pthreads reports no guard for caller-owned stacks. Verify our
        // external PROT_NONE guard without asking the preload to add one.
        const pid_t child = fork();
        require(child >= 0);
        if (!child) {
          const volatile unsigned char byte =
              *(static_cast<unsigned char *>(base) - 1);
          (void)byte;
          _exit(0);
        }
        int status = 0;
        require(waitpid(child, &status, 0) == child && WIFSIGNALED(status) &&
                WTERMSIG(status) == SIGSEGV);
      }
    }
  } catch (...) {
    value.failure = std::current_exception();
  }
  return argument;
}
void shared_worker(const pthread_attr_t *attr, job &value) {
  void *result = nullptr;
  errno = EDOM;
  ailo_test::thread_check(ailo_test_qemu_spawn(attr, worker, &value, &result));
  require(errno == EDOM);
  require(result == &value);
  if (value.failure)
    std::rethrow_exception(value.failure);
}
void exercise() {
  job value;
  // Both std::thread and a separate DSO must reach the guard installation.
  std::thread nested(worker, &value);
  nested.join();
  if (value.failure)
    std::rethrow_exception(value.failure);
  shared_worker(nullptr, value);
  pthread_attr_t attr;
  ailo_test::thread_check(pthread_attr_init(&attr));
  ailo_test::thread_check(
      pthread_attr_setstacksize(&attr, ailo_test::worker_stack_bytes));
  ailo_test::thread_check(pthread_attr_setguardsize(&attr, 0));
  value.zero_guard = true;
  shared_worker(&attr, value);
  const size_t page = static_cast<size_t>(sysconf(_SC_PAGESIZE));
  const size_t bytes = ailo_test::worker_stack_bytes + 2 * page;
  void *mapping =
      mmap(nullptr, bytes, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  require(mapping != MAP_FAILED);
  value.owned_stack = static_cast<unsigned char *>(mapping) + page;
  require(!mprotect(value.owned_stack, ailo_test::worker_stack_bytes,
                    PROT_READ | PROT_WRITE));
  ailo_test::thread_check(pthread_attr_setstack(&attr, value.owned_stack,
                                                ailo_test::worker_stack_bytes));
  shared_worker(&attr, value);
  require(!munmap(mapping, bytes));
  ailo_test::thread_check(pthread_attr_destroy(&attr));
}
} // namespace
int main() {
  try {
    ailo_test::on_small_worker(exercise);
    return 0;
  } catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
  }
}
