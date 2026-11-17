#include "worker_stack.hpp"
#include <cstdio>
extern "C" int ailo_test_vision_rfdetr_main(int, char **);
int main(int argc, char **argv) {
  int result = 1;
  try {
    ailo_test::on_small_worker(
        [&] { result = ailo_test_vision_rfdetr_main(argc, argv); });
  } catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
  }
  return result;
}
