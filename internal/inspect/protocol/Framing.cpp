#include "inspect/protocol/Framing.hpp"

#include <algorithm>
#include <array>

namespace Lens::Internal::Inspect {

    Framing::Chunk LineFraming::feed(std::span<const uint8_t> bytes)
    {
        Chunk chunk;
        for (const uint8_t byte : bytes) {
            if (byte == '\n') {
                if (discarding_) {
                    discarding_ = false; // the long line ends here
                } else {
                    if (!pending_.empty() && pending_.back() == '\r') pending_.pop_back();
                    if (!pending_.empty()) chunk.messages.push_back(std::move(pending_));
                    pending_.clear();
                }
                continue;
            }
            if (discarding_) continue;
            if (pending_.size() >= maxMessageBytes_) {
                pending_.clear();
                discarding_ = true;
                ++chunk.oversized;
                continue;
            }
            pending_.push_back(static_cast<char>(byte));
        }
        return chunk;
    }

    std::string LineFraming::frame(std::string_view message) const
    {
        std::string text(message);
        text.push_back('\n');
        return text;
    }

    namespace {
        constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    }

    std::string base64Encode(std::span<const uint8_t> bytes)
    {
        std::string out;
        out.reserve((bytes.size() + 2) / 3 * 4);
        size_t i = 0;
        for (; i + 2 < bytes.size(); i += 3) {
            const uint32_t v = (static_cast<uint32_t>(bytes[i]) << 16) | (static_cast<uint32_t>(bytes[i + 1]) << 8) | bytes[i + 2];
            out.push_back(alphabet[(v >> 18) & 63]);
            out.push_back(alphabet[(v >> 12) & 63]);
            out.push_back(alphabet[(v >> 6) & 63]);
            out.push_back(alphabet[v & 63]);
        }
        if (i + 1 == bytes.size()) {
            const uint32_t v = static_cast<uint32_t>(bytes[i]) << 16;
            out.push_back(alphabet[(v >> 18) & 63]);
            out.push_back(alphabet[(v >> 12) & 63]);
            out += "==";
        } else if (i + 2 == bytes.size()) {
            const uint32_t v = (static_cast<uint32_t>(bytes[i]) << 16) | (static_cast<uint32_t>(bytes[i + 1]) << 8);
            out.push_back(alphabet[(v >> 18) & 63]);
            out.push_back(alphabet[(v >> 12) & 63]);
            out.push_back(alphabet[(v >> 6) & 63]);
            out.push_back('=');
        }
        return out;
    }

    bool base64Decode(std::string_view text, std::vector<uint8_t>& bytes)
    {
        if (text.size() % 4 != 0) return false;
        std::array<int, 256> value{};
        value.fill(-1);
        for (size_t i = 0; i < alphabet.size(); ++i) value[static_cast<uint8_t>(alphabet[i])] = static_cast<int>(i);
        bytes.clear();
        for (size_t i = 0; i < text.size(); i += 4) {
            int v[4];
            int padding = 0;
            for (size_t k = 0; k < 4; ++k) {
                const char c = text[i + k];
                if (c == '=') {
                    if (i + 4 != text.size() || k < 2) return false; // padding only at the very end, in the last two places
                    v[k] = 0;
                    ++padding;
                } else {
                    if (padding > 0) return false;
                    v[k] = value[static_cast<uint8_t>(c)];
                    if (v[k] < 0) return false;
                }
            }
            const uint32_t word = (static_cast<uint32_t>(v[0]) << 18) | (static_cast<uint32_t>(v[1]) << 12) | (static_cast<uint32_t>(v[2]) << 6) | static_cast<uint32_t>(v[3]);
            bytes.push_back(static_cast<uint8_t>(word >> 16));
            if (padding < 2) bytes.push_back(static_cast<uint8_t>(word >> 8));
            if (padding < 1) bytes.push_back(static_cast<uint8_t>(word));
        }
        return true;
    }

    nlohmann::json Base64BlobEncoder::describe(const Blob& blob, size_t index) const
    {
        return {{"id", index}, {"mime", blob.mime}, {"encoding", "base64"}, {"size", blob.bytes.size()}, {"data", base64Encode(blob.bytes)}};
    }

} // Lens::Internal::Inspect
