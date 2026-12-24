#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace dc4 {

// The input is one complete zlib stream from an XPCM mode-3 payload.
bool decode_circus_vq(const uint8_t* data, size_t size, uint32_t decoded_pcm_size,
                      uint8_t flags, std::vector<int16_t>* out);

// The input is one complete Circus LZSS-v1 stream from an XPCM mode-1 payload.
bool decode_circus_vq_lz(const uint8_t* data, size_t size, uint32_t decoded_pcm_size,
                         uint8_t flags, std::vector<int16_t>* out);

}
