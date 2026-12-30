module;

module deepsuki.qqnt.highway.frame;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.crypto.hash;
import mcpplibs.mwrap.openssl;

using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::highway {
namespace {

using codec::ProtoReader;
using codec::ProtoWriter;

void writeBe32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xffU));
    out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xffU));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xffU));
    out.push_back(static_cast<std::uint8_t>(value & 0xffU));
}

bool readBe32(std::span<const std::uint8_t> data, std::size_t offset, std::uint32_t& out) {
    if (offset > data.size() || data.size() - offset < 4) {
        return false;
    }
    out = (static_cast<std::uint32_t>(data[offset]) << 24) |
          (static_cast<std::uint32_t>(data[offset + 1]) << 16) |
          (static_cast<std::uint32_t>(data[offset + 2]) << 8) |
          static_cast<std::uint32_t>(data[offset + 3]);
    return true;
}

std::vector<std::uint8_t> encodeHead(const HighwayRequestHead& head) {
    ProtoWriter req;
    req.nestedField(
        1,
        [&](ProtoWriter& base) {
            base.varintField(1, 1);
            base.stringField(2, head.uin);
            base.stringField(3, head.command.empty() ? "PicUp.DataUp" : head.command);
            base.varintField(4, head.seq);
            base.varintField(6, head.appId);
            base.varintField(7, head.dataFlag == 0 ? 16U : head.dataFlag);
            base.varintField(8, head.commandId);
        },
        true);
    req.nestedField(
        2,
        [&](ProtoWriter& seg) {
            seg.varintField(2, head.fileSize);
            seg.varintField(3, head.dataOffset);
            seg.varintField(4, head.dataLength);
            seg.bytesField(6, head.serviceTicket);
            seg.bytesField(8, head.chunkMd5);
            seg.bytesField(9, head.fileMd5);
        },
        true);
    req.bytesField(3, head.extendInfo);
    req.varintField(4, 0);
    if (!head.loginSig.empty()) {
        req.nestedField(
            5,
            [&](ProtoWriter& login) {
                login.varintField(1, head.loginSigType == 0 ? 8U : head.loginSigType);
                login.bytesField(2, head.loginSig);
                login.varintField(3, head.loginAppId == 0 ? head.appId : head.loginAppId);
            },
            true);
    }
    return req.take();
}

} // namespace

std::vector<std::uint8_t> encodeHighwayFrame(
    const HighwayRequestHead& head,
    std::span<const std::uint8_t> chunk) {
    const auto proto = encodeHead(head);
    std::vector<std::uint8_t> out;
    out.reserve(1 + 8 + proto.size() + chunk.size() + 1);
    out.push_back(0x28);
    writeBe32(out, static_cast<std::uint32_t>(proto.size()));
    writeBe32(out, static_cast<std::uint32_t>(chunk.size()));
    out.insert(out.end(), proto.begin(), proto.end());
    out.insert(out.end(), chunk.begin(), chunk.end());
    out.push_back(0x29);
    return out;
}

std::expected<HighwayResponse, std::string> decodeHighwayFrame(std::span<const std::uint8_t> packet) {
    if (packet.size() < 10 || packet.front() != 0x28 || packet.back() != 0x29) {
        return std::unexpected(std::string("Highway frame is missing 0x28/0x29 delimiters"));
    }
    std::uint32_t headLen = 0;
    std::uint32_t bodyLen = 0;
    if (!readBe32(packet, 1, headLen) || !readBe32(packet, 5, bodyLen)) {
        return std::unexpected(std::string("Highway frame length fields are truncated"));
    }
    const auto payload = packet.subspan(9, packet.size() - 10);
    if (headLen > payload.size() || bodyLen != payload.size() - headLen) {
        return std::unexpected(std::string("Highway frame length does not match the packet"));
    }
    HighwayResponse resp;
    ProtoReader reader(payload.first(headLen));
    std::uint32_t field = 0;
    std::uint32_t wt = 0;
    while (!reader.done()) {
        if (!reader.nextField(field, wt)) {
            return std::unexpected(std::string("Highway response head is invalid"));
        }
        if (field == 2 && wt == 2) {
            std::span<const std::uint8_t> seg;
            if (!reader.readBytes(seg)) {
                return std::unexpected(std::string("Highway response segment head is truncated"));
            }
            ProtoReader segReader(seg);
            std::uint32_t sf = 0;
            std::uint32_t swt = 0;
            while (!segReader.done()) {
                if (!segReader.nextField(sf, swt)) {
                    return std::unexpected(std::string("Highway response segment head is invalid"));
                }
                if (sf == 5 && swt == 0) {
                    std::uint32_t ret = 0;
                    if (!segReader.readU32(ret)) {
                        return std::unexpected(std::string("Highway segment retcode is truncated"));
                    }
                    resp.hasSegRet = true;
                    resp.segRet = ret;
                } else if (!segReader.skipField(swt)) {
                    return std::unexpected(std::string("Highway segment head could not be skipped"));
                }
            }
        } else if (field == 3 && wt == 0) {
            if (!reader.readU32(resp.errorCode)) {
                return std::unexpected(std::string("Highway error code is truncated"));
            }
        } else if (!reader.skipField(wt)) {
            return std::unexpected(std::string("Highway response head could not be skipped"));
        }
    }
    const auto body = payload.subspan(headLen);
    resp.body.assign(body.begin(), body.end());
    return resp;
}

UploadFrameStream::UploadFrameStream(
    std::string uin,
    std::uint32_t appId,
    std::uint32_t commandId,
    std::span<const std::uint8_t> serviceTicket,
    std::span<const std::uint8_t> extendInfo,
    std::span<const std::uint8_t> loginSig,
    std::vector<std::uint8_t> file,
    std::uint32_t chunkSize)
    : file_(std::move(file)),
      fileSize_(file_.size()),
      chunkSize_(chunkSize == 0 ? 1024U * 1024U : chunkSize) {
    const auto fileMd5 = crypto::md5(file_);
    frameCount_ = file_.empty() ? 1 : static_cast<std::size_t>(1 + (fileSize_ - 1) / chunkSize_);
    baseHead_.uin = std::move(uin);
    baseHead_.appId = appId;
    baseHead_.commandId = commandId;
    baseHead_.fileSize = fileSize_;
    baseHead_.serviceTicket.assign(serviceTicket.begin(), serviceTicket.end());
    baseHead_.fileMd5.assign(fileMd5.begin(), fileMd5.end());
    baseHead_.extendInfo.assign(extendInfo.begin(), extendInfo.end());
    baseHead_.loginSig.assign(loginSig.begin(), loginSig.end());
    baseHead_.loginAppId = appId;
}

UploadFrameStream::UploadFrameStream(
    std::string uin,
    std::uint32_t appId,
    std::uint32_t commandId,
    std::span<const std::uint8_t> serviceTicket,
    std::span<const std::uint8_t> extendInfo,
    std::span<const std::uint8_t> loginSig,
    std::filesystem::path filePath,
    std::uint64_t fileSize,
    std::span<const std::uint8_t> fileMd5,
    std::uint32_t chunkSize)
    : filePath_(std::move(filePath)),
      fileSize_(fileSize),
      diskBacked_(true),
      chunkSize_(chunkSize == 0 ? 1024U * 1024U : chunkSize) {
    frameCount_ = fileSize_ == 0 ? 1 : static_cast<std::size_t>(1 + (fileSize_ - 1) / chunkSize_);
    baseHead_.uin = std::move(uin);
    baseHead_.appId = appId;
    baseHead_.commandId = commandId;
    baseHead_.fileSize = fileSize_;
    baseHead_.serviceTicket.assign(serviceTicket.begin(), serviceTicket.end());
    baseHead_.fileMd5.assign(fileMd5.begin(), fileMd5.end());
    baseHead_.extendInfo.assign(extendInfo.begin(), extendInfo.end());
    baseHead_.loginSig.assign(loginSig.begin(), loginSig.end());
    baseHead_.loginAppId = appId;
}

UploadFrameStream::~UploadFrameStream() {
    cleanse();
}

UploadFrameStream::UploadFrameStream(UploadFrameStream&& other) noexcept
    : baseHead_(std::move(other.baseHead_)),
      file_(std::move(other.file_)),
      filePath_(std::move(other.filePath_)),
      fileSize_(other.fileSize_),
      diskBacked_(other.diskBacked_),
      chunkSize_(other.chunkSize_),
      frameCount_(other.frameCount_) {
    other.fileSize_ = 0;
    other.diskBacked_ = false;
    other.frameCount_ = 0;
}

UploadFrameStream& UploadFrameStream::operator=(UploadFrameStream&& other) noexcept {
    if (this != &other) {
        cleanse();
        baseHead_ = std::move(other.baseHead_);
        file_ = std::move(other.file_);
        filePath_ = std::move(other.filePath_);
        fileSize_ = other.fileSize_;
        diskBacked_ = other.diskBacked_;
        chunkSize_ = other.chunkSize_;
        frameCount_ = other.frameCount_;
        other.fileSize_ = 0;
        other.diskBacked_ = false;
        other.frameCount_ = 0;
    }
    return *this;
}

void UploadFrameStream::cleanse() noexcept {
    if (!baseHead_.loginSig.empty()) {
        OPENSSL_cleanse(baseHead_.loginSig.data(), baseHead_.loginSig.size());
        std::vector<std::uint8_t>{}.swap(baseHead_.loginSig);
    }
    if (!baseHead_.serviceTicket.empty()) {
        OPENSSL_cleanse(baseHead_.serviceTicket.data(), baseHead_.serviceTicket.size());
        std::vector<std::uint8_t>{}.swap(baseHead_.serviceTicket);
    }
    if (!file_.empty()) {
        OPENSSL_cleanse(file_.data(), file_.size());
        std::vector<std::uint8_t>{}.swap(file_);
    }
    filePath_.clear();
    fileSize_ = 0;
    diskBacked_ = false;
}

std::vector<std::uint8_t> UploadFrameStream::buildFrame(std::size_t index) const {
    if (index >= frameCount_) return {};
    HighwayRequestHead head = baseHead_;
    head.seq = static_cast<std::uint32_t>(index + 1);
    const std::uint64_t offset = static_cast<std::uint64_t>(index) * chunkSize_;
    if (diskBacked_) {
        if (fileSize_ == 0) {
            return encodeHighwayFrame(head, {});
        }
        if (offset >= fileSize_) return {};
        const auto len = static_cast<std::size_t>(std::min<std::uint64_t>(chunkSize_, fileSize_ - offset));
        std::ifstream in(filePath_, std::ios::binary);
        if (!in) return {};
        in.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
        if (!in) return {};
        std::vector<std::uint8_t> chunk(len);
        in.read(reinterpret_cast<char*>(chunk.data()), static_cast<std::streamsize>(len));
        if (static_cast<std::size_t>(in.gcount()) != len) return {};
        const auto chunkMd5 = crypto::md5(chunk);
        head.dataOffset = offset;
        head.dataLength = static_cast<std::uint32_t>(len);
        head.chunkMd5.assign(chunkMd5.begin(), chunkMd5.end());
        auto encoded = encodeHighwayFrame(head, chunk);
        OPENSSL_cleanse(chunk.data(), chunk.size());
        return encoded;
    }
    if (file_.empty()) {
        return encodeHighwayFrame(head, {});
    }
    if (offset >= file_.size()) return {};
    const auto memOffset = static_cast<std::size_t>(offset);
    const auto chunk = std::span<const std::uint8_t>(file_).subspan(
        memOffset, std::min<std::size_t>(chunkSize_, file_.size() - memOffset));
    const auto chunkMd5 = crypto::md5(chunk);
    head.dataOffset = offset;
    head.dataLength = static_cast<std::uint32_t>(chunk.size());
    head.chunkMd5.assign(chunkMd5.begin(), chunkMd5.end());
    return encodeHighwayFrame(head, chunk);
}

std::vector<std::vector<std::uint8_t>> buildUploadFrames(
    std::string uin,
    std::uint32_t appId,
    std::uint32_t commandId,
    std::span<const std::uint8_t> serviceTicket,
    std::span<const std::uint8_t> extendInfo,
    std::span<const std::uint8_t> loginSig,
    std::span<const std::uint8_t> file,
    std::uint32_t chunkSize) {
    if (chunkSize == 0) {
        chunkSize = 1024U * 1024U;
    }
    const auto fileMd5 = crypto::md5(file);
    std::vector<std::vector<std::uint8_t>> frames;
    const auto count = file.empty() ? 1 : 1 + (file.size() - 1) / chunkSize;
    // Avoid repeated growth for ordinary uploads, without an immediate
    // arbitrarily large vector allocation for pathological tiny chunks.
    frames.reserve(std::min<std::size_t>(count, 4096));

    HighwayRequestHead head;
    head.uin = std::move(uin);
    head.seq = 1;
    head.appId = appId;
    head.commandId = commandId;
    head.fileSize = file.size();
    head.serviceTicket.assign(serviceTicket.begin(), serviceTicket.end());
    head.fileMd5.assign(fileMd5.begin(), fileMd5.end());
    head.extendInfo.assign(extendInfo.begin(), extendInfo.end());
    head.loginSig.assign(loginSig.begin(), loginSig.end());
    head.loginAppId = appId;
    if (file.empty()) {
        frames.push_back(encodeHighwayFrame(head, {}));
        return frames;
    }

    for (std::size_t offset = 0; offset < file.size();) {
        const auto chunk = file.subspan(offset, std::min<std::size_t>(chunkSize, file.size() - offset));
        const auto chunkMd5 = crypto::md5(chunk);
        head.dataOffset = offset;
        head.dataLength = static_cast<std::uint32_t>(chunk.size());
        head.chunkMd5.assign(chunkMd5.begin(), chunkMd5.end());
        frames.push_back(encodeHighwayFrame(head, chunk));
        offset += chunk.size();
        ++head.seq;
    }
    return frames;
}

} // namespace deepsuki::qqnt::highway
