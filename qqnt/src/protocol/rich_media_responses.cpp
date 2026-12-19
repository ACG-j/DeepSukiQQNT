module deepsuki.qqnt.protocol.rich_media;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.oidb;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoReader;
using proto_fields::visitFields;

std::string ipv4FromQq(std::uint32_t raw) {
    return std::to_string(raw & 0xffU) + "." + std::to_string((raw >> 8) & 0xffU) + "." +
           std::to_string((raw >> 16) & 0xffU) + "." + std::to_string((raw >> 24) & 0xffU);
}

std::vector<std::string> readIpv4List(std::span<const std::uint8_t> upload, std::uint32_t listField) {
    std::vector<std::string> urls;
    visitFields(upload, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == listField && wt == 2) {
            std::span<const std::uint8_t> ipSpan;
            if (!reader.readBytes(ipSpan)) {
                return;
            }
            std::uint32_t ip = 0;
            std::uint32_t port = 80;
            visitFields(ipSpan, [&](ProtoReader& ir, std::uint32_t f, std::uint32_t w) {
                if (f == 1 && w == 0) {
                    (void)ir.readU32(ip);
                } else if (f == 2 && w == 0) {
                    (void)ir.readU32(port);
                } else {
                    (void)ir.skipField(w);
                }
            });
            if (ip != 0 && port != 0) {
                urls.push_back("http://" + ipv4FromQq(ip) + ":" + std::to_string(port) + "/");
            }
        } else {
            (void)reader.skipField(wt);
        }
    });
    return urls;
}

static std::string queryEscape(std::string_view value) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size());
    for (const unsigned char ch : value) {
        const bool unreserved =
            (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
            (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.' || ch == '~';
        if (unreserved) {
            out.push_back(static_cast<char>(ch));
        } else {
            out.push_back('%');
            out.push_back(kHex[ch >> 4]);
            out.push_back(kHex[ch & 0x0FU]);
        }
    }
    return out;
}

} // namespace

std::expected<RichUploadResponse, std::string> parseRichUploadOidb(std::span<const std::uint8_t> oidbPayload) {
    auto oidb = decodeOidb(oidbPayload);
    if (!oidb.has_value()) {
        return std::unexpected(oidb.error());
    }
    if (oidb->result != 0) {
        return std::unexpected(
            "NTV2 upload OIDB result " + std::to_string(oidb->result) +
            (oidb->message.empty() ? "" : ": " + oidb->message));
    }
    RichUploadResponse out;
    std::span<const std::uint8_t> upload;
    visitFields(oidb->body, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 1 && wt == 2) {
            std::span<const std::uint8_t> head;
            if (!reader.readBytes(head)) {
                return;
            }
            visitFields(head, [&](ProtoReader& hr, std::uint32_t hf, std::uint32_t hwt) {
                if (hf == 2 && hwt == 0) {
                    (void)hr.readI32(out.retCode);
                } else if (hf == 3 && hwt == 2) {
                    (void)hr.readString(out.message);
                } else {
                    (void)hr.skipField(hwt);
                }
            });
        } else if (field == 2 && wt == 2) {
            (void)reader.readBytes(upload);
        } else {
            (void)reader.skipField(wt);
        }
    });
    if (out.retCode != 0) {
        return std::unexpected("NTV2 upload rejected (" + std::to_string(out.retCode) + "): " + out.message);
    }
    visitFields(upload, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 1 && wt == 2) {
            (void)reader.readString(out.uKey);
        } else if (field == 6 && wt == 2) {
            (void)reader.readBytesVec(out.msgInfo);
        } else if (field == 8 && wt == 2) {
            (void)reader.readBytesVec(out.compatInner);
        } else if (field == 10 && wt == 2) {
            std::span<const std::uint8_t> sub;
            if (!reader.readBytes(sub)) {
                return;
            }
            visitFields(sub, [&](ProtoReader& sr, std::uint32_t sf, std::uint32_t swt) {
                if (sf == 2 && swt == 2) {
                    (void)sr.readString(out.subUKey);
                } else {
                    (void)sr.skipField(swt);
                }
            });
            out.subHttpUrls = readIpv4List(sub, 4);
        } else {
            (void)reader.skipField(wt);
        }
    });
    out.httpUrls = readIpv4List(upload, 3);
    visitFields(out.msgInfo, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field != 1 || wt != 2 || !out.fileUuid.empty()) {
            (void)reader.skipField(wt);
            return;
        }
        std::span<const std::uint8_t> body;
        if (!reader.readBytes(body)) {
            return;
        }
        visitFields(body, [&](ProtoReader& br, std::uint32_t bf, std::uint32_t bwt) {
            if (bf == 1 && bwt == 2) {
                std::span<const std::uint8_t> index;
                if (!br.readBytes(index)) {
                    return;
                }
                visitFields(index, [&](ProtoReader& ir, std::uint32_t inf, std::uint32_t iwt) {
                    if (inf == 1 && iwt == 2) {
                        std::span<const std::uint8_t> info;
                        if (!ir.readBytes(info)) {
                            return;
                        }
                        visitFields(info, [&](ProtoReader& fr, std::uint32_t ff, std::uint32_t fwt) {
                            if (ff == 3 && fwt == 2 && out.fileSha1Hex.empty()) {
                                (void)fr.readString(out.fileSha1Hex);
                            } else {
                                (void)fr.skipField(fwt);
                            }
                        });
                    } else if (inf == 2 && iwt == 2) {
                        (void)ir.readString(out.fileUuid);
                    } else {
                        (void)ir.skipField(iwt);
                    }
                });
            } else {
                (void)br.skipField(bwt);
            }
        });
    });
    out.fileExists = out.uKey.empty();
    return out;
}

std::string ntImageDownloadUrl(std::string_view fileId, std::string_view rkey, bool isGroup) {
    if (fileId.empty() || rkey.empty()) {
        return {};
    }
    if (fileId.starts_with("http://") || fileId.starts_with("https://")) {
        return std::string(fileId);
    }
    if (rkey.starts_with("&rkey=")) {
        rkey.remove_prefix(6);
    } else if (rkey.starts_with("rkey=")) {
        rkey.remove_prefix(5);
    }
    std::string url = "https://multimedia.nt.qq.com.cn/download?appid=";
    url += isGroup ? "1407" : "1406";
    url += "&fileid=";
    url += queryEscape(fileId);
    url += "&rkey=";
    url += queryEscape(rkey);
    return url;
}

std::expected<std::vector<RKeyEntry>, std::string> parseFetchRKeyOidb(std::span<const std::uint8_t> oidbPayload) {
    auto oidb = decodeOidb(oidbPayload);
    if (!oidb.has_value()) {
        return std::unexpected(oidb.error());
    }
    if (oidb->result != 0) {
        return std::unexpected("OidbSvcTrpcTcp.0x9067_202 failed with result " + std::to_string(oidb->result));
    }
    std::vector<RKeyEntry> keys;
    visitFields(oidb->body, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field != 4 || wt != 2) {
            (void)reader.skipField(wt);
            return;
        }
        std::span<const std::uint8_t> download;
        if (!reader.readBytes(download)) {
            return;
        }
        visitFields(download, [&](ProtoReader& dr, std::uint32_t df, std::uint32_t dwt) {
            if (df != 1 || dwt != 2) {
                (void)dr.skipField(dwt);
                return;
            }
            std::span<const std::uint8_t> info;
            if (!dr.readBytes(info)) {
                return;
            }
            RKeyEntry entry;
            visitFields(info, [&](ProtoReader& ir, std::uint32_t inf, std::uint32_t iwt) {
                if (inf == 1 && iwt == 2) {
                    (void)ir.readString(entry.rkey);
                } else if (inf == 2 && iwt == 0) {
                    (void)ir.readU64(entry.ttlSeconds);
                } else if (inf == 3 && iwt == 0) {
                    (void)ir.readU32(entry.storeId);
                } else if (inf == 4 && iwt == 0) {
                    (void)ir.readU32(entry.createTime);
                } else if (inf == 5 && iwt == 0) {
                    (void)ir.readU32(entry.type);
                } else {
                    (void)ir.skipField(iwt);
                }
            });
            keys.push_back(std::move(entry));
        });
    });
    return keys;
}

std::expected<DownloadUrl, std::string> parseRichDownloadOidb(std::span<const std::uint8_t> oidbPayload) {
    auto oidb = decodeOidb(oidbPayload);
    if (!oidb.has_value()) {
        return std::unexpected(oidb.error());
    }
    if (oidb->result != 0) {
        return std::unexpected("NTV2 download OIDB result " + std::to_string(oidb->result));
    }
    DownloadUrl out;
    std::string domain;
    std::string path;
    visitFields(oidb->body, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field != 3 || wt != 2) {
            (void)reader.skipField(wt);
            return;
        }
        std::span<const std::uint8_t> download;
        if (!reader.readBytes(download)) {
            return;
        }
        visitFields(download, [&](ProtoReader& dr, std::uint32_t df, std::uint32_t dwt) {
            if (df == 1 && dwt == 2) {
                (void)dr.readString(out.rKeyParam);
            } else if (df == 2 && dwt == 0) {
                (void)dr.readU32(out.ttlSeconds);
            } else if (df == 3 && dwt == 2) {
                std::span<const std::uint8_t> info;
                if (!dr.readBytes(info)) {
                    return;
                }
                visitFields(info, [&](ProtoReader& ir, std::uint32_t inf, std::uint32_t iwt) {
                    if (inf == 1 && iwt == 2) {
                        (void)ir.readString(domain);
                    } else if (inf == 2 && iwt == 2) {
                        (void)ir.readString(path);
                    } else {
                        (void)ir.skipField(iwt);
                    }
                });
            } else {
                (void)dr.skipField(dwt);
            }
        });
    });
    if (domain.empty() || path.empty()) {
        return std::unexpected(std::string("NTV2 download response did not include a URL"));
    }
    out.url = "https://" + domain + path + out.rKeyParam;
    return out;
}

} // namespace deepsuki::qqnt::protocol
