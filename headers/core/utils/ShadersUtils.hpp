//
// Created by Arouay on 02/04/2023.
//

#pragma once

#include <string>
#include <vector>
#include <stdexcept>
#include <fstream>
#include <vulkan/vulkan_core.h>

namespace dvk::utils {

    std::vector<char> readFile(const std::string& fileName);

} // dvk
