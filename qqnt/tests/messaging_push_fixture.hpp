#pragma once

#include "deepsuki/qqnt/codec/mini_proto.hpp"

#include <cstdint>
#include <string_view>
#include <vector>

namespace deepsuki::qqnt::messaging_test {

using codec::ProtoWriter;

inline std::vector<uint8_t> buildTestGroupPushPayload(
    uint64_t groupUin,
    uint64_t senderUin,
    std::string_view senderUid,
    uint64_t seq,
    std::string_view text) {
    ProtoWriter msg;
    msg.nestedField(1, [&](ProtoWriter& rh) {
        rh.varintField(1, senderUin);
        rh.stringField(2, senderUid);
        rh.varintField(5, 10001);
        rh.nestedField(8, [&](ProtoWriter& grp) {
            grp.varintField(1, groupUin);
            grp.stringField(4, "GroupNick");
            grp.stringField(7, "TestGroup");
        });
    });
    msg.nestedField(2, [&](ProtoWriter& ch) {
        ch.varintField(1, 82);
        ch.varintField(4, 123456);
        ch.varintField(5, seq);
        ch.varintField(6, 1700000200);
        ch.varintField(11, 77);
        ch.varintField(12, 0x0100000000000001ULL | 123456ULL);
    });
    msg.nestedField(3, [&](ProtoWriter& body) {
        body.nestedField(1, [&](ProtoWriter& rt) {
            rt.nestedField(2, [&](ProtoWriter& elem) {
                elem.nestedField(1, [&](ProtoWriter& t) {
                    t.stringFieldAlways(1, text);
                });
            });
            // Legacy compat + NTV2 CommonElem 48 pair should merge into a single Image segment
            rt.nestedField(2, [](ProtoWriter& elem) {
                elem.nestedField(8, [](ProtoWriter& cf) {
                    cf.stringField(16, "https://gchat.qpic.cn/test-pic");
                    cf.varintField(22, 640);
                    cf.varintField(23, 480);
                });
            });
            rt.nestedField(2, [](ProtoWriter& elem) {
                ProtoWriter msgInfo;
                msgInfo.nestedField(1, [](ProtoWriter& body) {
                    body.nestedField(1, [](ProtoWriter& idx) {
                        idx.nestedField(1, [](ProtoWriter& fi) {
                            fi.varintField(1, 4096);
                            fi.stringField(2, "deadbeef");
                            fi.stringField(4, "photo.png");
                            fi.varintField(6, 640);
                            fi.varintField(7, 480);
                        });
                        idx.stringField(2, "ntv2-file-uuid-1");
                    });
                });
                elem.nestedField(53, [&](ProtoWriter& ce) {
                    ce.varintField(1, 48);
                    ce.bytesField(2, msgInfo.data());
                    ce.varintField(3, 20);
                });
            });
        });
    });

    ProtoWriter push;
    push.messageField(1, msg.data());
    push.boolField(5, true);
    return push.take();
}

}  // namespace deepsuki::qqnt::messaging_test
