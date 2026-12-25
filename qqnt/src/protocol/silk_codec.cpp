module deepsuki.qqnt.protocol.audio_codec;
import std;
import mcpplibs.mwrap.silk_codec;

namespace deepsuki::qqnt::protocol {
namespace {

namespace silk_macros = mcpplibs::mwrap::silk_codec::macros;
using silk_macros::SKP_SILK_NO_ERROR;
using silk_macros::SKP_int;
using silk_macros::SKP_int16;
using silk_macros::SKP_int32;
using silk_macros::SKP_uint8;

constexpr std::string_view kSilkMagic = "#!SILK_V3";
constexpr std::uint32_t kDefaultSilkRate = 24000;
constexpr std::size_t kMaxSilkPacketBytes = 1024;
constexpr std::size_t kMaxSilkFrames = 100000;
constexpr std::size_t kMaxPcmSamples = 24000U * 60U * 10U;  // 10 min at 24 kHz mono

bool startsWithMagic(std::span<const std::uint8_t> data, std::string_view magic) noexcept {
    if (data.size() < magic.size()) return false;
    for (std::size_t i = 0; i < magic.size(); ++i) {
        if (data[i] != static_cast<std::uint8_t>(magic[i])) return false;
    }
    return true;
}

std::size_t silkBodyOffset(std::span<const std::uint8_t> bytes) noexcept {
    std::size_t pos = 0;
    if (!bytes.empty() && bytes[0] == 0x02) {
        ++pos;
    }
    if (!startsWithMagic(bytes.subspan(pos), kSilkMagic)) {
        return std::string::npos;
    }
    pos += kSilkMagic.size();
    if (pos < bytes.size() && bytes[pos] == '\n') {
        ++pos;
    }
    return pos;
}

std::uint16_t readLe16(std::span<const std::uint8_t> bytes, std::size_t off) noexcept {
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(bytes[off]) |
        (static_cast<std::uint16_t>(bytes[off + 1]) << 8));
}

void writeLe16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFU));
}

bool isSilkSampleRate(std::uint32_t sampleRate) noexcept {
    return sampleRate == 8000 || sampleRate == 12000 || sampleRate == 16000 || sampleRate == 24000;
}

std::vector<std::int16_t> resampleLinear(
    std::span<const std::int16_t> input,
    std::uint32_t srcRate,
    std::uint32_t dstRate) {
    if (input.empty() || srcRate == dstRate) {
        return std::vector<std::int16_t>(input.begin(), input.end());
    }
    const double ratio = static_cast<double>(srcRate) / static_cast<double>(dstRate);
    const auto outLen = static_cast<std::size_t>(
        std::ceil(static_cast<double>(input.size()) / ratio));
    std::vector<std::int16_t> out;
    out.reserve(outLen);
    for (std::size_t i = 0; i < outLen; ++i) {
        const double srcPos = static_cast<double>(i) * ratio;
        const auto idx = static_cast<std::size_t>(srcPos);
        if (idx >= input.size() - 1) {
            out.push_back(input.back());
            continue;
        }
        const double frac = srcPos - static_cast<double>(idx);
        const double value = static_cast<double>(input[idx]) * (1.0 - frac) +
                             static_cast<double>(input[idx + 1]) * frac;
        out.push_back(static_cast<std::int16_t>(std::llround(std::clamp(value, -32768.0, 32767.0))));
    }
    return out;
}

}  // namespace

bool isSilkPayload(std::span<const std::uint8_t> bytes) noexcept {
    return silkBodyOffset(bytes) != std::string::npos;
}

std::uint32_t silkDurationSeconds(std::span<const std::uint8_t> bytes) noexcept {
    std::size_t pos = silkBodyOffset(bytes);
    if (pos == std::string::npos) {
        return 0;
    }
    std::uint32_t frames = 0;
    while (pos + 2 <= bytes.size() && frames < kMaxSilkFrames) {
        const auto len = static_cast<std::int16_t>(readLe16(bytes, pos));
        pos += 2;
        if (len <= 0 || static_cast<std::size_t>(len) > bytes.size() - pos) {
            break;
        }
        pos += static_cast<std::size_t>(len);
        ++frames;
    }
    if (frames == 0) {
        return 1;
    }
    return std::max<std::uint32_t>(1, (frames * 20U + 999U) / 1000U);
}

std::expected<std::vector<std::uint8_t>, std::string> encodeSilkV3(
    std::span<const std::int16_t> pcm,
    std::uint32_t sampleRate) {
    if (pcm.empty()) {
        return std::unexpected(std::string("cannot encode empty PCM audio"));
    }
    if (sampleRate == 0 || sampleRate > 192000) {
        return std::unexpected("unsupported PCM sample rate: " + std::to_string(sampleRate));
    }

    const std::uint32_t targetRate = isSilkSampleRate(sampleRate) ? sampleRate : kDefaultSilkRate;
    std::vector<std::int16_t> mono = resampleLinear(pcm, sampleRate, targetRate);
    if (mono.size() > kMaxPcmSamples) {
        return std::unexpected(std::string("PCM audio exceeds maximum duration limit"));
    }

    SKP_int32 encSizeBytes = 0;
    SKP_int ret = SKP_Silk_SDK_Get_Encoder_Size(&encSizeBytes);
    if (ret != SKP_SILK_NO_ERROR || encSizeBytes <= 0) {
        return std::unexpected("SKP_Silk_SDK_Get_Encoder_Size failed: " + std::to_string(ret));
    }

    std::vector<std::uint8_t> encState(static_cast<std::size_t>(encSizeBytes));
    SKP_SILK_SDK_EncControlStruct encStatus{};
    ret = SKP_Silk_SDK_InitEncoder(encState.data(), &encStatus);
    if (ret != SKP_SILK_NO_ERROR) {
        return std::unexpected("SKP_Silk_SDK_InitEncoder failed: " + std::to_string(ret));
    }

    const std::size_t frameSamples = (targetRate * 20U) / 1000U;
    SKP_SILK_SDK_EncControlStruct encControl{};
    encControl.API_sampleRate = static_cast<SKP_int32>(targetRate);
    encControl.maxInternalSampleRate = static_cast<SKP_int32>(targetRate);
    encControl.packetSize = static_cast<SKP_int>(frameSamples);
    encControl.packetLossPercentage = 0;
    encControl.useInBandFEC = 0;
    encControl.useDTX = 0;
    encControl.complexity = 2;
    encControl.bitRate = static_cast<SKP_int32>(std::max<std::uint32_t>(targetRate, 16000U));

    std::vector<std::uint8_t> out;
    out.reserve(12U + (mono.size() / frameSamples + 1U) * 64U);
    // QQ/WeChat SILK v3 stream header: STX byte followed by #!SILK_V3.
    out.push_back(0x02);
    out.insert(out.end(), kSilkMagic.begin(), kSilkMagic.end());

    std::vector<std::int16_t> frameBuf(frameSamples, 0);
    std::array<SKP_uint8, kMaxSilkPacketBytes> packet{};
    for (std::size_t offset = 0; offset < mono.size(); offset += frameSamples) {
        const std::size_t count = std::min(frameSamples, mono.size() - offset);
        std::copy_n(mono.data() + offset, count, frameBuf.data());
        if (count < frameSamples) {
            std::fill(frameBuf.begin() + static_cast<std::ptrdiff_t>(count), frameBuf.end(), std::int16_t{0});
        }
        SKP_int16 nBytesOut = static_cast<SKP_int16>(packet.size());
        ret = SKP_Silk_SDK_Encode(
            encState.data(),
            &encControl,
            frameBuf.data(),
            static_cast<SKP_int>(frameSamples),
            packet.data(),
            &nBytesOut);
        if (ret != SKP_SILK_NO_ERROR) {
            return std::unexpected("SKP_Silk_SDK_Encode failed: " + std::to_string(ret));
        }
        if (nBytesOut > 0) {
            writeLe16(out, static_cast<std::uint16_t>(nBytesOut));
            out.insert(out.end(), packet.data(), packet.data() + nBytesOut);
        }
    }
    // Standard terminator matching kn007/silk-v3-decoder encoder output.
    writeLe16(out, 0xFFFFU);
    return out;
}

std::expected<PcmAudio, std::string> decodeSilkV3ToPcm(
    std::span<const std::uint8_t> silk,
    std::uint32_t sampleRate) {
    if (!isSilkSampleRate(sampleRate)) {
        return std::unexpected(
            "unsupported SILK decode sample rate (expected 8000/12000/16000/24000): " +
            std::to_string(sampleRate));
    }
    std::size_t pos = silkBodyOffset(silk);
    if (pos == std::string::npos) {
        return std::unexpected(std::string("not a valid SILK_V3 payload"));
    }

    SKP_int32 decSizeBytes = 0;
    SKP_int ret = SKP_Silk_SDK_Get_Decoder_Size(&decSizeBytes);
    if (ret != SKP_SILK_NO_ERROR || decSizeBytes <= 0) {
        return std::unexpected("SKP_Silk_SDK_Get_Decoder_Size failed: " + std::to_string(ret));
    }
    std::vector<std::uint8_t> decState(static_cast<std::size_t>(decSizeBytes));
    ret = SKP_Silk_SDK_InitDecoder(decState.data());
    if (ret != SKP_SILK_NO_ERROR) {
        return std::unexpected("SKP_Silk_SDK_InitDecoder failed: " + std::to_string(ret));
    }

    SKP_SILK_SDK_DecControlStruct decControl{};
    decControl.API_sampleRate = static_cast<SKP_int32>(sampleRate);
    // Max single internal frame is 20ms * 5 frames per packet = 100ms.
    std::vector<SKP_int16> pcmFrame(static_cast<std::size_t>(sampleRate) / 10U);
    PcmAudio out;
    out.sampleRate = sampleRate;

    std::size_t frames = 0;
    while (pos + 2 <= silk.size()) {
        const auto packetLen = static_cast<std::int16_t>(readLe16(silk, pos));
        pos += 2;
        if (packetLen <= 0) {
            break;
        }
        const auto ulen = static_cast<std::size_t>(packetLen);
        if (ulen > kMaxSilkPacketBytes || ulen > silk.size() - pos) {
            return std::unexpected(std::string("corrupted SILK_V3 frame length"));
        }
        if (++frames > kMaxSilkFrames) {
            return std::unexpected(std::string("SILK_V3 stream exceeds maximum frame limit"));
        }
        const auto* payloadPtr = silk.data() + pos;
        pos += ulen;
        do {
            SKP_int16 decodedLen = 0;
            ret = SKP_Silk_SDK_Decode(
                decState.data(),
                &decControl,
                0,
                payloadPtr,
                static_cast<SKP_int>(ulen),
                pcmFrame.data(),
                &decodedLen);
            if (ret != SKP_SILK_NO_ERROR) {
                return std::unexpected("SKP_Silk_SDK_Decode failed: " + std::to_string(ret));
            }
            if (decodedLen > 0) {
                if (static_cast<std::size_t>(decodedLen) > kMaxPcmSamples - out.samples.size()) {
                    return std::unexpected(std::string("decoded SILK audio exceeds maximum length"));
                }
                out.samples.insert(out.samples.end(), pcmFrame.data(), pcmFrame.data() + decodedLen);
            }
        } while (decControl.moreInternalDecoderFrames != 0);
    }

    if (out.samples.empty()) {
        return std::unexpected(std::string("SILK_V3 payload decoded to empty PCM"));
    }
    return out;
}

std::expected<std::vector<std::uint8_t>, std::string> transcodeWavToSilk(
    std::span<const std::uint8_t> wav) {
    auto pcm = parseWavToPcm(wav);
    if (!pcm.has_value()) {
        return std::unexpected(pcm.error());
    }
    return encodeSilkV3(pcm->samples, pcm->sampleRate);
}

std::expected<std::vector<std::uint8_t>, std::string> transcodeSilkToWav(
    std::span<const std::uint8_t> silk,
    std::uint32_t sampleRate) {
    auto pcm = decodeSilkV3ToPcm(silk, sampleRate);
    if (!pcm.has_value()) {
        return std::unexpected(pcm.error());
    }
    return encodePcmToWav(*pcm);
}

}  // namespace deepsuki::qqnt::protocol
