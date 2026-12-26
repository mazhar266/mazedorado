#pragma once
#include <cstddef>
#include <cstdint>
#include <stdexcept>

namespace maze {

// Thrown inside the module and turned into an Error at its border: a converter with hundreds of checks is much easier
// to read this way.
struct ModelError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Limits memory and work by the size of the input. A small file can name the same data thousands of times or claim to
// have billions of numbers; every allocation whose size comes from a file is charged here first.
class Budget {
public:
    Budget(std::uint64_t base, std::uint64_t per_input_byte) : left_(base), per_byte_(per_input_byte) {}
    void add_input(std::uint64_t bytes) { left_ += bytes * per_byte_; }
    void charge(std::uint64_t count, std::uint64_t bytes_each) {
        if (bytes_each != 0 && count > left_ / bytes_each) {
            throw ModelError("it would need far more memory than its size allows; it is broken, or uses the same "
                             "data too often");
        }
        left_ -= count * bytes_each;
    }

private:
    std::uint64_t left_;
    std::uint64_t per_byte_;
};

}  // namespace maze
