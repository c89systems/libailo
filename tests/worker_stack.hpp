#ifndef AILO_TEST_WORKER_STACK_HPP
#define AILO_TEST_WORKER_STACK_HPP

#include <csignal>
#include <cstdint>
#include <exception>
#include <functional>
#include <pthread.h>
#include <stdexcept>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

namespace ailo_test {
constexpr size_t worker_stack_bytes = 128 * 1024;
inline void thread_check(int rc) {
  if (rc)
    throw std::runtime_error("Worker-stack test operation failed: " +
                             std::to_string(rc));
}
inline void verify_stack(size_t expected) {
  pthread_attr_t attr;
  thread_check(pthread_getattr_np(pthread_self(), &attr));
  void *base = nullptr;
  size_t size = 0, guard = 0;
  thread_check(pthread_attr_getstack(&attr, &base, &size));
  thread_check(pthread_attr_getguardsize(&attr, &guard));
  thread_check(pthread_attr_destroy(&attr));
  // musl rounds the stack/TLS/TSD mapping to pages, then reports the usable
  // remainder. This can exceed the requested stack by less than one page.
  const long page = sysconf(_SC_PAGESIZE);
  if (page <= 0 || size < expected || size - expected >= size_t(page) || !guard)
    throw std::runtime_error(
        "Unexpected worker stack/guard: " + std::to_string(size) + "/" +
        std::to_string(guard));
  const pid_t child = fork();
  if (child < 0)
    throw std::runtime_error("Cannot fork stack-guard probe");
  if (!child) {
    const auto address = reinterpret_cast<uintptr_t>(base) - 1;
    const volatile unsigned char byte =
        *reinterpret_cast<const volatile unsigned char *>(address);
    (void)byte;
    _exit(0);
  }
  int status = 0;
  if (waitpid(child, &status, 0) != child || !WIFSIGNALED(status) ||
      WTERMSIG(status) != SIGSEGV)
    throw std::runtime_error("Worker stack guard did not fault");
}
inline void worker_call(const std::function<void()> &work,
                        const pthread_attr_t *attr = nullptr) {
  struct job {
    const std::function<void()> &work;
    std::exception_ptr failure;
  } job{work, {}};
  pthread_t worker;
  thread_check(pthread_create(
      &worker, attr,
      [](void *p) -> void * {
        auto &job = *static_cast<struct job *>(p);
        try {
          job.work();
        } catch (...) {
          job.failure = std::current_exception();
        }
        return nullptr;
      },
      &job));
  thread_check(pthread_join(worker, nullptr));
  if (job.failure)
    std::rethrow_exception(job.failure);
}
inline void on_small_worker(const std::function<void()> &work) {
  struct rlimit core{};
  thread_check(getrlimit(RLIMIT_CORE, &core));
  core.rlim_cur = 0;
  thread_check(setrlimit(RLIMIT_CORE, &core));
#ifdef __GLIBC__
  pthread_attr_t defaults;
  thread_check(pthread_getattr_default_np(&defaults));
  thread_check(pthread_attr_setstacksize(&defaults, worker_stack_bytes));
  thread_check(pthread_setattr_default_np(&defaults));
  thread_check(pthread_attr_destroy(&defaults));
#endif
  worker_call([&] {
    verify_stack(worker_stack_bytes);
    worker_call([] { verify_stack(worker_stack_bytes); });
    work();
  });
  pthread_attr_t explicit_size;
  thread_check(pthread_attr_init(&explicit_size));
  thread_check(
      pthread_attr_setstacksize(&explicit_size, 2 * worker_stack_bytes));
  worker_call([] { verify_stack(2 * worker_stack_bytes); }, &explicit_size);
  thread_check(pthread_attr_destroy(&explicit_size));
}
} // namespace ailo_test
#endif
