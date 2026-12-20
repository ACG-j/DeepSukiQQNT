module deepsuki.qqnt.protocol.audio_codec;
import std;

namespace deepsuki::qqnt::protocol {
namespace {

constexpr std::size_t kMaxWavBytes = 64U * 1024U * 1024U;
constexpr std::size_t kMaxPcmSamples = 24000U * 60U * 10U;  // 10 min at 24 kHz mono
constexpr std::uint16_t kWavFormatPcm = 1;
constexpr std::uint16_t kWavFormatIeeeFloat = 3;
constexpr std::uint16_t kWavFormatExtensible = 0xFFFE;

std::uint16_t readLe16(std::span<const std::uint8_t> b, std::size_t off) noexcept {
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(b[off]) |
        (static_cast<std::uint16_t>(b[off + 1]) << 8));
}

std::uint32_t readLe32(std::span<const std::uint8_t> b, std::size_t off) noexcept {
    return static_cast<std::uint32_t>(b[off]) |
           (static_cast<std::uint32_t>(b[off + 1]) << 8) |
           (static_cast<std::uint32_t>(b[off + 2]) << 16) |
           (static_cast<std::uint32_t>(b[off + 3]) << 24);
}

void writeLe16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFU));
}

void writeLe32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFU));
}

bool tagEquals(std::span<const std::uint8_t> bytes, std::size_t off, std::string_view tag) noexcept {
    if (off + tag.size() > bytes.size()) return false;
    for (std::size_t i = 0; i < tag.size(); ++i) {
        if (bytes[off + i] != static_cast<std::uint8_t>(tag[i])) return false;
    }
    return true;
}

std::int16_t clampToI16(double value) noexcept {
    const double clamped = std::clamp(value, -32768.0, 32767.0);
    return static_cast<std::int16_t>(std::llround(clamped));
}

std::expected<double, std::string> decodeSample(
    std::span<const std::uint8_t> data,
    std::size_t off,
    std::uint16_t format,
    std::uint16_t bitsPerSample) {
    if (format == kWavFormatPcm) {
        switch (bitsPerSample) {
            case 8:
                return (static_cast<double>(data[off]) - 128.0) * 256.0;
            case 16: {
                const auto s = static_cast<std::int16_t>(readLe16(data, off));
                return static_cast<double>(s);
            }
            case 24: {
                std::int32_t v = static_cast<std::int32_t>(
                    static_cast<std::uint32_t>(data[off]) |
                    (static_cast<std::uint32_t>(data[off + 1]) << 8) |
                    (static_cast<std::uint32_t>(data[off + 2]) << 16));
                if (v & 0x800000) v |= ~0xFFFFFF;
                return static_cast<double>(v) / 256.0;
            }
            case 32: {
                const auto s = static_cast<std::int32_t>(readLe32(data, off));
                return static_cast<double>(s) / 65536.0;
            }
            default:
                return std::unexpected("unsupported PCM bit depth: " + std::to_string(bitsPerSample));
        }
    }
    if (format == kWavFormatIeeeFloat && bitsPerSample == 32) {
        const std::uint32_t raw = readLe32(data, off);
        float sample = 0.0f;
        std::memcpy(&sample, &raw, sizeof(sample));
        if (!std::isfinite(sample)) return 0.0;
        return static_cast<double>(std::clamp(sample, -1.0f, 1.0f)) * 32767.0;
    }
    return std::unexpected(
        "unsupported WAV format=" + std::to_string(format) +
        " bits=" + std::to_string(bitsPerSample));
}

}  // namespace

bool isWavPayload(std::span<const std::uint8_t> bytes) noexcept {
    return bytes.size() >= 12 && tagEquals(bytes, 0, "RIFF") && tagEquals(bytes, 8, "WAVE");
}

std::expected<PcmAudio, std::string> parseWavToPcm(std::span<const std::uint8_t> wav) {
    if (!isWavPayload(wav)) {
        return std::unexpected(std::string("not a valid RIFF/WAVE payload"));
    }
    if (wav.size() > kMaxWavBytes) {
        return std::unexpected(std::string("WAV payload exceeds 64 MiB limit"));
    }

    bool hasFmt = false;
    std::uint16_t format = 0;
    std::uint16_t channels = 0;
    std::uint32_t sampleRate = 0;
    std::uint16_t blockAlign = 0;
    std::uint16_t bitsPerSample = 0;
    std::span<const std::uint8_t> dataChunk;
    bool hasData = false;

    std::size_t pos = 12;
    while (pos + 8 <= wav.size()) {
        const std::uint32_t chunkSize = readLe32(wav, pos + 4);
        const std::size_t payloadPos = pos + 8;
        if (chunkSize > wav.size() - payloadPos) {
            return std::unexpected(std::string("WAV chunk extends past end of payload"));
        }
        const auto chunk = wav.subspan(payloadPos, chunkSize);
        if (tagEquals(wav, pos, "fmt ")) {
            if (chunk.size() < 16) {
                return std::unexpected(std::string("WAV fmt chunk is truncated"));
            }
            format = readLe16(chunk, 0);
            channels = readLe16(chunk, 2);
            sampleRate = readLe32(chunk, 4);
            blockAlign = readLe16(chunk, 12);
            bitsPerSample = readLe16(chunk, 14);
            if (format == kWavFormatExtensible) {
                if (chunk.size() < 40) {
                    return std::unexpected(std::string("WAV extensible fmt chunk is truncated"));
                }
                // SubFormat GUID starts at offset 24; first two bytes match WAVE_FORMAT_* code.
                format = readLe16(chunk, 24);
            }
            hasFmt = true;
        } else if (tagEquals(wav, pos, "data")) {
            dataChunk = chunk;
            hasData = true;
        }
        // Chunks are padded to an even byte boundary.
        const std::size_t step = static_cast<std::size_t>(chunkSize) + (chunkSize & 1U);
        if (payloadPos + step > wav.size()) {
            break;
        }
        pos = payloadPos + step;
    }

    if (!hasFmt || !hasData) {
        return std::unexpected(std::string("WAV payload is missing fmt or data chunk"));
    }
    if (channels == 0 || sampleRate == 0 || bitsPerSample == 0) {
        return std::unexpected(std::string("WAV format has zero channels, sample rate, or bit depth"));
    }
    if ((bitsPerSample % 8) != 0) {
        return std::unexpected(std::string("WAV bit depth must be a multiple of 8"));
    }
    const std::size_t bytesPerSample = bitsPerSample / 8U;
    const std::size_t minFrameBytes = bytesPerSample * channels;
    const std::size_t frameBytes = blockAlign >= minFrameBytes ? blockAlign : minFrameBytes;
    if (frameBytes == 0) {
        return std::unexpected(std::string("WAV block alignment is invalid"));
    }
    const std::size_t frameCount = dataChunk.size() / frameBytes;
    if (frameCount == 0) {
        return std::unexpected(std::string("WAV payload contains no audio frames"));
    }
    if (frameCount > kMaxPcmSamples * 4U) {
        return std::unexpected(std::string("WAV payload exceeds maximum audio length"));
    }

    PcmAudio out;
    out.sampleRate = sampleRate;
    out.samples.reserve(frameCount);
    for (std::size_t frame = 0; frame < frameCount; ++frame) {
        const std::size_t frameOff = frame * frameBytes;
        double sum = 0.0;
        for (std::uint16_t ch = 0; ch < channels; ++ch) {
            auto s = decodeSample(dataChunk, frameOff + ch * bytesPerSample, format, bitsPerSample);
            if (!s.has_value()) {
                return std::unexpected(s.error());
            }
            sum += *s;
        }
        out.samples.push_back(clampToI16(sum / static_cast<double>(channels)));
    }
    return out;
}

std::expected<std::vector<std::uint8_t>, std::string> encodePcmToWav(const PcmAudio& pcm) {
    if (pcm.sampleRate == 0) {
        return std::unexpected(std::string("PCM sample rate must be positive"));
    }
    if (pcm.samples.size() > (std::numeric_limits<std::uint32_t>::max() - 36U) / 2U) {
        return std::unexpected(std::string("PCM audio exceeds RIFF/WAVE 32-bit size limit"));
    }
    const auto dataBytes = static_cast<std::uint32_t>(pcm.samples.size() * 2U);
    const std::uint32_t byteRate = pcm.sampleRate * 2U;

    std::vector<std::uint8_t> out;
    out.reserve(44U + dataBytes);
    out.insert(out.end(), {'R', 'I', 'F', 'F'});
    writeLe32(out, 36U + dataBytes);
    out.insert(out.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    writeLe32(out, 16U);              // PCM fmt chunk size
    writeLe16(out, kWavFormatPcm);    // PCM
    writeLe16(out, 1U);               // mono
    writeLe32(out, pcm.sampleRate);
    writeLe32(out, byteRate);
    writeLe16(out, 2U);               // block align (1 ch * 2 bytes)
    writeLe16(out, 16U);              // bits per sample
    out.insert(out.end(), {'d', 'a', 't', 'a'});
    writeLe32(out, dataBytes);
    for (const std::int16_t s : pcm.samples) {
        writeLe16(out, static_cast<std::uint16_t>(s));
    }
    return out;
}

}  // namespace deepsuki::qqnt::protocol
