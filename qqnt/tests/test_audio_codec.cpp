#include <catch2/catch_test_macros.hpp>

import std;
import deepsuki.qqnt.protocol.audio_codec;
import deepsuki.qqnt.protocol.rich_media;

namespace {

namespace protocol = deepsuki::qqnt::protocol;

protocol::PcmAudio makeSine(std::uint32_t sampleRate, double freqHz, double seconds, double amplitude = 12000.0) {
    const auto count = static_cast<std::size_t>(sampleRate * seconds);
    protocol::PcmAudio pcm;
    pcm.sampleRate = sampleRate;
    pcm.samples.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(sampleRate);
        pcm.samples.push_back(static_cast<std::int16_t>(
            std::llround(amplitude * std::sin(2.0 * std::numbers::pi * freqHz * t))));
    }
    return pcm;
}

double rms(const std::vector<std::int16_t>& samples) {
    if (samples.empty()) return 0.0;
    double sum = 0.0;
    for (const auto s : samples) {
        sum += static_cast<double>(s) * static_cast<double>(s);
    }
    return std::sqrt(sum / static_cast<double>(samples.size()));
}

}  // namespace

TEST_CASE("SILK v3 round-trips WAV audio and computes duration with LE frame lengths", "[audio_codec]") {
    const auto source = makeSine(24000, 440.0, 1.0);
    const auto wav = protocol::encodePcmToWav(source);
    REQUIRE(wav.has_value());
    CHECK(protocol::isWavPayload(*wav));

    const auto probed = protocol::probeAudio(*wav);
    REQUIRE(probed.has_value());
    CHECK(probed->wav);
    CHECK(probed->durationSeconds == 1);

    const auto described = protocol::describeRecord(*wav, "clip.wav");
    REQUIRE(described.has_value());
    CHECK(described->fileName == "clip.silk");
    CHECK(described->typeCode == 3);
    CHECK(described->durationSeconds == 1);
    CHECK(protocol::isSilkPayload(described->bytes));
    CHECK(described->bytes.front() == 0x02);

    const auto decodedWav = protocol::transcodeSilkToWav(described->bytes, 24000);
    REQUIRE(decodedWav.has_value());
    const auto decodedPcm = protocol::parseWavToPcm(*decodedWav);
    REQUIRE(decodedPcm.has_value());
    CHECK(decodedPcm->sampleRate == 24000);
    CHECK(decodedPcm->samples.size() >= 23000);
    CHECK(decodedPcm->samples.size() <= 25000);
    CHECK(rms(decodedPcm->samples) > 1500.0);
}

TEST_CASE("SILK v3 encoder resamples non-native WAV rates to 24 kHz", "[audio_codec]") {
    const auto source = makeSine(44100, 523.25, 0.5);
    const auto wav = protocol::encodePcmToWav(source);
    REQUIRE(wav.has_value());

    const auto silk = protocol::transcodeWavToSilk(*wav);
    REQUIRE(silk.has_value());
    CHECK(protocol::isSilkPayload(*silk));
    CHECK(protocol::silkDurationSeconds(*silk) == 1);

    const auto pcm = protocol::decodeSilkV3ToPcm(*silk, 16000);
    REQUIRE(pcm.has_value());
    CHECK(pcm->sampleRate == 16000);
    CHECK(pcm->samples.size() >= 7000);
    CHECK(rms(pcm->samples) > 1000.0);
}

TEST_CASE("WAV parser handles 16-bit stereo and downmixes to mono", "[audio_codec]") {
    const auto left = makeSine(16000, 440.0, 0.25, 16000.0);
    const auto monoWav = protocol::encodePcmToWav(left);
    REQUIRE(monoWav.has_value());

    // Build a 2-channel 16-bit PCM WAV with identical L/R channels.
    const std::uint32_t frames = static_cast<std::uint32_t>(left.samples.size());
    const std::uint32_t dataBytes = frames * 4U;
    std::vector<std::uint8_t> stereo;
    stereo.reserve(44U + dataBytes);
    auto pushLe16 = [&](std::uint16_t v) {
        stereo.push_back(static_cast<std::uint8_t>(v & 0xFFU));
        stereo.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFU));
    };
    auto pushLe32 = [&](std::uint32_t v) {
        stereo.push_back(static_cast<std::uint8_t>(v & 0xFFU));
        stereo.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFU));
        stereo.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFU));
        stereo.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFU));
    };
    stereo.insert(stereo.end(), {'R', 'I', 'F', 'F'});
    pushLe32(36U + dataBytes);
    stereo.insert(stereo.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    pushLe32(16U);
    pushLe16(1U);
    pushLe16(2U);
    pushLe32(16000U);
    pushLe32(16000U * 4U);
    pushLe16(4U);
    pushLe16(16U);
    stereo.insert(stereo.end(), {'d', 'a', 't', 'a'});
    pushLe32(dataBytes);
    for (const auto s : left.samples) {
        pushLe16(static_cast<std::uint16_t>(s));
        pushLe16(static_cast<std::uint16_t>(s));
    }

    const auto parsed = protocol::parseWavToPcm(stereo);
    REQUIRE(parsed.has_value());
    CHECK(parsed->sampleRate == 16000);
    CHECK(parsed->samples.size() == frames);
    CHECK(parsed->samples == left.samples);
}

TEST_CASE("Audio codec rejects invalid or corrupted payloads", "[audio_codec]") {
    const std::vector<std::uint8_t> garbage{'n', 'o', 't', 'a', 'u', 'd', 'i', 'o'};
    CHECK_FALSE(protocol::isWavPayload(garbage));
    CHECK_FALSE(protocol::isSilkPayload(garbage));
    CHECK_FALSE(protocol::parseWavToPcm(garbage).has_value());
    CHECK_FALSE(protocol::decodeSilkV3ToPcm(garbage).has_value());

    // Frame length claims 100 bytes but payload is truncated.
    const std::vector<std::uint8_t> truncated{0x02, '#', '!', 'S', 'I', 'L', 'K', '_', 'V', '3', 0x64, 0x00, 0x01};
    CHECK_FALSE(protocol::decodeSilkV3ToPcm(truncated).has_value());

    // Invalid decode rate.
    const std::vector<std::uint8_t> header{0x02, '#', '!', 'S', 'I', 'L', 'K', '_', 'V', '3', 0xFF, 0xFF};
    CHECK_FALSE(protocol::decodeSilkV3ToPcm(header, 44100).has_value());
}
