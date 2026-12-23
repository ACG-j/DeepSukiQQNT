module deepsuki.qqnt.protocol.message_codec:picture_url;
import std;

namespace deepsuki::qqnt::protocol::message_detail {

inline std::string toAbsolutePicUrl(const std::string& pathOrUrl, const std::string& domain = {}) {
    if (pathOrUrl.empty()) {
        return {};
    }
    if (pathOrUrl.rfind("http://", 0) == 0 || pathOrUrl.rfind("https://", 0) == 0) {
        return pathOrUrl;
    }
    if (!domain.empty()) {
        return "https://" + domain + pathOrUrl;
    }
    if (pathOrUrl.front() == '/') {
        if (pathOrUrl.rfind("/offpic_new/", 0) == 0) {
            return "https://c2cpicdw.qpic.cn" + pathOrUrl;
        }
        return "https://gchat.qpic.cn" + pathOrUrl;
    }
    return pathOrUrl;
}

}  // namespace deepsuki::qqnt::protocol::message_detail
