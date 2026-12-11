// base64.hpp - standard Base64 (RFC 4648, with padding), used to send images to a vision model.
#pragma once

#include <string>
#include <string_view>

namespace podclass::util {

[[nodiscard]] std::string base64_encode(std::string_view bytes);

}  // namespace podclass::util
