export module deepsuki.qqnt.protocol.audio_codec;
import std;

export namespace deepsuki::qqnt::protocol {

struct PcmAudio {
    std::uint32_t sampleRate{0};
    std::vector<std::int16_t> samples;
};

[[nodiscard]] bool isSilkPayload(std::span<const std::uint8_t> bytes) noexcept;
[[nodiscard]] bool isWavPayload(std::span<const std::uint8_t> bytes) noexcept;

[[nodiscard]] std::uint32_t silkDurationSeconds(std::span<const std::uint8_t> bytes) noexcept;

[[nodiscard]] std::expected<PcmAudio, std::string> parseWavToPcm(
    std::span<const std::uint8_t> wav);
[[nodiscard]] std::expected<std::vector<std::uint8_t>, std::string> encodePcmToWav(
    const PcmAudio& pcm);

[[nodiscard]] std::expected<std::vector<std::uint8_t>, std::string> encodeSilkV3(
    std::span<const std::int16_t> pcm,
    std::uint32_t sampleRate);
[[nodiscard]] std::expected<PcmAudio, std::string> decodeSilkV3ToPcm(
    std::span<const std::uint8_t> silk,
    std::uint32_t sampleRate = 24000);

[[nodiscard]] std::expected<std::vector<std::uint8_t>, std::string> transcodeWavToSilk(
    std::span<const std::uint8_t> wav);
[[nodiscard]] std::expected<std::vector<std::uint8_t>, std::string> transcodeSilkToWav(
    std::span<const std::uint8_t> silk,
    std::uint32_t sampleRate = 24000);

}  // namespace deepsuki::qqnt::protocol
