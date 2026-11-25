//
// Created by Arouay on 02/04/2023.
//
#include "ShadersUtils.hpp"

namespace Lens::utils {
    std::vector<char> readFile(const std::string& fileName)
    {
        std::ifstream file(fileName, std::ios::ate | std::ios::binary);
        if (!file.is_open())
        {
            throw std::runtime_error("Failed to open shader file!");
        }

        size_t fileBuffer = static_cast<size_t>(file.tellg());
        file.seekg(0);

        std::vector<char> buffer(fileBuffer);
        file.read(buffer.data(), static_cast<std::streamsize>(fileBuffer));

        file.close();

        return buffer;
    }
} // Lens