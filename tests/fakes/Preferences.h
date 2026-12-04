#pragma once
#include <vector>
#include <cstring>
class Preferences {
 public:
  std::vector<unsigned char> data;
  bool begin(const char *, bool) { return true; }
  size_t getBytesLength(const char *) { return data.size(); }
  size_t getBytes(const char *, void *out, size_t size) {
    if (size != data.size()) return 0;
    memcpy(out, data.data(), size); return size;
  }
  size_t putBytes(const char *, const void *input, size_t size) {
    auto p = static_cast<const unsigned char *>(input);
    data.assign(p, p + size); return size;
  }
};
