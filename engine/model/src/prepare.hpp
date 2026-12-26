#pragma once
#include <exception>
#include <string>

#include "maze/model/model.hpp"

namespace maze {

// Calls `prepare` if there is one. Whatever goes wrong in it becomes an error.
inline Result<void> prepare_image(ImageData& image, const ImagePrepare& prepare) {
    if (!prepare) return {};
    try {
        return prepare(image);
    } catch (const std::exception& e) {
        return Error{std::string("preparing the picture failed: ") + e.what()};
    } catch (...) { return Error{"preparing the picture failed"}; }
}

}  // namespace maze
