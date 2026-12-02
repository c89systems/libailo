#ifndef AILO_IMAGE_DECODE_INTERNAL_HPP
#define AILO_IMAGE_DECODE_INTERNAL_HPP
#include "ailo_client_internal.hpp"
#include <cstddef>
#include <functional>
namespace ailo {
namespace image {
struct pixel_limit : client::failure {
  pixel_limit()
      : failure(AILO_OUT_OF_RANGE, "Decoded image exceeds its pixel limit") {}
};
/** The consumer borrows packed RGB until return; codec memory is released
 * before leaving this call, including when the consumer throws. reserve charges
 * a new peak increment, so a caller can bound codec scratch and its own live
 * buffers. */
void decode(
    const void *, size_t, size_t max_pixels,
    const std::function<void(size_t)> &reserve,
    const std::function<bool()> &cancelled,
    const std::function<void(const unsigned char *, int, int)> &consume);
} // namespace image
} // namespace ailo
#endif
