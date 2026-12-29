#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <variant>
#include <vector>
#include "messaging_push_fixture.hpp"

import deepsuki.qqnt.protocol.message_codec;
import deepsuki.qqnt.codec.mini_proto;

using namespace deepsuki::qqnt;
using codec::ProtoWriter;
using messaging_test::buildTestGroupPushPayload;

TEST_CASE("Message codec encodes and parses segments, push messages, and 0x2DC/0x210 notices") {
    protocol::OutboundMessageTarget target;
    target.chatType = protocol::ChatType::Group;
    target.groupUin = 123456;

    std::vector<protocol::MessageSegment> segs = {
        protocol::MessageSegment::makeReply(55, 777, "u_777", 1700000000, 999, "quoted"),
        protocol::MessageSegment::makeText("hello "),
        protocol::MessageSegment::makeMention(777, "u_777", "@Alice"),
        protocol::MessageSegment::makeFace(14, false, false),
        protocol::MessageSegment::makeFace(355, true, true),
        protocol::MessageSegment::makeLightApp(R"({"app":"com.tencent.miniapp","prompt":"test"})"),
    };
    const auto sendBytes = protocol::buildSendMsgRequest(target, segs, 77, 8888);
    REQUIRE(!sendBytes.empty());

    // Push message decode including legacy+NTV2 image deduplication
    const auto pushBytes = buildTestGroupPushPayload(123456, 777, "u_777", 99, "hi there");
    auto ev = protocol::parseMsgPush(pushBytes, 10001);
    REQUIRE(ev.has_value());
    REQUIRE(std::holds_alternative<protocol::BotMessage>(*ev));
    const auto& msg = std::get<protocol::BotMessage>(*ev);
    CHECK(msg.chatType == protocol::ChatType::Group);
    CHECK(msg.peerUin == 123456);
    CHECK(msg.senderUin == 777);
    CHECK(msg.sequence == 99);
    REQUIRE(msg.segments.size() == 2);
    CHECK(msg.segments[0].kind == protocol::SegmentKind::Text);
    CHECK(msg.segments[0].text == "hi there");
    CHECK(msg.segments[1].kind == protocol::SegmentKind::Image);
    CHECK(msg.segments[1].fileId == "ntv2-file-uuid-1");
    CHECK(msg.segments[1].url == "https://gchat.qpic.cn/test-pic");

    // 0x2DC Recall notice decode (subType 17)
    ProtoWriter notifyBody;
    notifyBody.varintField(1, 17);
    notifyBody.varintField(4, 123456);
    notifyBody.nestedField(11, [](ProtoWriter& rc) {
        rc.stringField(1, "u_admin");
        rc.nestedField(3, [](ProtoWriter& m) {
            m.varintField(1, 99);
            m.varintField(2, 1700000300);
            m.stringField(6, "u_777");
        });
        rc.nestedField(9, [](ProtoWriter& tip) {
            tip.stringField(2, "withdrawn");
        });
    });
    const auto notifyBytes = notifyBody.data();
    std::vector<uint8_t> prefixed;
    prefixed.push_back(0x00);
    prefixed.push_back(0x01);
    prefixed.push_back(0xE2);
    prefixed.push_back(0x40);  // 123456
    prefixed.push_back(0x00);
    prefixed.push_back(static_cast<uint8_t>((notifyBytes.size() >> 8) & 0xFF));
    prefixed.push_back(static_cast<uint8_t>(notifyBytes.size() & 0xFF));
    prefixed.insert(prefixed.end(), notifyBytes.begin(), notifyBytes.end());

    ProtoWriter recallPush;
    recallPush.nestedField(1, [&](ProtoWriter& cm) {
        cm.nestedField(2, [](ProtoWriter& ch) {
            ch.varintField(1, 732);
            ch.varintField(2, 17);
        });
        cm.nestedField(3, [&](ProtoWriter& b) {
            b.bytesField(2, prefixed);
        });
    });
    auto recallEv = protocol::parseMsgPush(recallPush.data(), 10001);
    REQUIRE(recallEv.has_value());
    REQUIRE(std::holds_alternative<protocol::GroupRecallNotice>(*recallEv));
    const auto& rn = std::get<protocol::GroupRecallNotice>(*recallEv);
    CHECK(rn.groupUin == 123456);
    CHECK(rn.sequence == 99);
    CHECK(rn.operatorUid == "u_admin");
    CHECK(rn.tip == "withdrawn");
}

TEST_CASE("Message codec decodes group TransElem(24) files and private NotOnlineFile file_hash") {
    auto buildGroupFilePush = [](const std::vector<uint8_t>& md5Field, bool truncate = false) {
        ProtoWriter info;
        info.varintField(1, 102);
        info.stringField(2, "/group-file-id-1");
        info.varintField(3, 4096);
        info.stringField(4, "report.pdf");
        if (!md5Field.empty()) {
            info.bytesField(8, md5Field);
        }
        ProtoWriter inner;
        inner.bytesField(2, info.data());
        ProtoWriter extra;
        extra.varintField(1, 6);
        extra.stringField(2, "fallback.pdf");
        extra.bytesField(7, inner.data());
        const auto extraBytes = extra.data();
        std::vector<uint8_t> elemValue;
        elemValue.push_back(0x00);
        const std::size_t declaredLen = truncate ? extraBytes.size() + 10 : extraBytes.size();
        elemValue.push_back(static_cast<uint8_t>((declaredLen >> 8) & 0xFF));
        elemValue.push_back(static_cast<uint8_t>(declaredLen & 0xFF));
        elemValue.insert(elemValue.end(), extraBytes.begin(), extraBytes.end());

        ProtoWriter push;
        push.nestedField(1, [&](ProtoWriter& cm) {
            cm.nestedField(1, [](ProtoWriter& rh) {
                rh.varintField(1, 777);
                rh.nestedField(8, [](ProtoWriter& grp) { grp.varintField(1, 123456); });
            });
            cm.nestedField(2, [](ProtoWriter& ch) { ch.varintField(1, 82); });
            cm.nestedField(3, [&](ProtoWriter& b) {
                b.nestedField(1, [&](ProtoWriter& rt) {
                    rt.nestedField(2, [&](ProtoWriter& elem) {
                        elem.nestedField(5, [&](ProtoWriter& trans) {
                            trans.varintField(1, 24);
                            trans.bytesField(2, elemValue);
                        });
                    });
                });
            });
        });
        return push.data();
    };

    // Raw 16-byte MD5
    std::vector<uint8_t> rawMd5(16, 0xAB);
    const auto rawEv = protocol::parseMsgPush(buildGroupFilePush(rawMd5), 10001);
    REQUIRE(rawEv.has_value());
    REQUIRE(std::holds_alternative<protocol::BotMessage>(*rawEv));
    const auto& rawMsg = std::get<protocol::BotMessage>(*rawEv);
    REQUIRE(rawMsg.segments.size() == 1);
    CHECK(rawMsg.segments[0].kind == protocol::SegmentKind::File);
    CHECK(rawMsg.segments[0].busiType == 102);
    CHECK(rawMsg.segments[0].fileId == "/group-file-id-1");
    CHECK(rawMsg.segments[0].fileName == "report.pdf");
    CHECK(rawMsg.segments[0].fileSize == 4096);
    CHECK(rawMsg.segments[0].fileMd5 == "abababababababababababababababab");

    // ASCII hex MD5 string
    const std::string hexStr = "0123456789abcdef0123456789abcdef";
    std::vector<uint8_t> hexBytes(hexStr.begin(), hexStr.end());
    const auto hexEv = protocol::parseMsgPush(buildGroupFilePush(hexBytes), 10001);
    REQUIRE(hexEv.has_value());
    const auto& hexMsg = std::get<protocol::BotMessage>(*hexEv);
    REQUIRE(hexMsg.segments.size() == 1);
    CHECK(hexMsg.segments[0].fileMd5 == hexStr);

    // Truncated length header must be rejected safely
    const auto truncEv = protocol::parseMsgPush(buildGroupFilePush(rawMd5, true), 10001);
    REQUIRE(truncEv.has_value());
    CHECK(std::get<protocol::BotMessage>(*truncEv).segments.empty());

    // Private NotOnlineFile with field 57 (file_hash)
    ProtoWriter privPush;
    privPush.nestedField(1, [&](ProtoWriter& cm) {
        cm.nestedField(1, [](ProtoWriter& rh) {
            rh.varintField(1, 777);
            rh.varintField(5, 10001);
        });
        cm.nestedField(2, [](ProtoWriter& ch) { ch.varintField(1, 166); });
        cm.nestedField(3, [&](ProtoWriter& b) {
            b.nestedField(1, [&](ProtoWriter& rt) {
                rt.nestedField(3, [&](ProtoWriter& f) {
                    f.stringField(3, "offline-uuid-1");
                    f.bytesField(4, rawMd5);
                    f.stringField(5, "notes.txt");
                    f.varintField(6, 512);
                    f.stringField(57, "crc-hash-xyz");
                });
            });
        });
    });
    const auto privEv = protocol::parseMsgPush(privPush.data(), 10001);
    REQUIRE(privEv.has_value());
    const auto& privMsg = std::get<protocol::BotMessage>(*privEv);
    REQUIRE(privMsg.segments.size() == 1);
    CHECK(privMsg.segments[0].kind == protocol::SegmentKind::File);
    CHECK(privMsg.segments[0].fileId == "offline-uuid-1");
    CHECK(privMsg.segments[0].fileName == "notes.txt");
    CHECK(privMsg.segments[0].fileSize == 512);
    CHECK(privMsg.segments[0].fileHash == "crc-hash-xyz");
}

TEST_CASE("Message codec decodes 0x211 (529) private file msgContent and drops receipts") {
    auto build529Push = [&](uint32_t subType, uint32_t fileType, uint32_t subcmd, uint32_t downloadFlag,
                            bool includeRichTextDup = false) {
        ProtoWriter file;
        file.varintField(1, fileType);
        file.stringField(3, "c2c-uuid-529");
        file.bytesField(4, std::vector<uint8_t>(16, 0x33));
        file.stringField(5, "demo.zip");
        file.varintField(6, 2048);
        if (subcmd != 0) file.varintField(9, subcmd);
        if (downloadFlag != 0) file.varintField(12, downloadFlag);
        file.stringField(57, "hash-529");

        ProtoWriter fileExtra;
        fileExtra.bytesField(1, file.data());

        ProtoWriter push;
        push.nestedField(1, [&](ProtoWriter& cm) {
            cm.nestedField(1, [](ProtoWriter& rh) {
                rh.varintField(1, 777);
                rh.varintField(5, 10001);
            });
            cm.nestedField(2, [&](ProtoWriter& ch) {
                ch.varintField(1, 529);
                ch.varintField(2, subType);
            });
            cm.nestedField(3, [&](ProtoWriter& b) {
                if (includeRichTextDup) {
                    b.nestedField(1, [&](ProtoWriter& rt) {
                        rt.bytesField(3, file.data());
                    });
                }
                b.bytesField(2, fileExtra.data());
            });
        });
        return push.data();
    };

    const auto ev = protocol::parseMsgPush(build529Push(4, 0, 1, 0), 10001);
    REQUIRE(ev.has_value());
    REQUIRE(std::holds_alternative<protocol::BotMessage>(*ev));
    const auto& msg = std::get<protocol::BotMessage>(*ev);
    CHECK(msg.chatType == protocol::ChatType::Private);
    CHECK(msg.peerUin == 777);
    REQUIRE(msg.segments.size() == 1);
    CHECK(msg.segments[0].kind == protocol::SegmentKind::File);
    CHECK(msg.segments[0].fileId == "c2c-uuid-529");
    CHECK(msg.segments[0].fileName == "demo.zip");
    CHECK(msg.segments[0].fileSize == 2048);
    CHECK(msg.segments[0].fileHash == "hash-529");
    CHECK(msg.segments[0].fileMd5 == "33333333333333333333333333333333");

    // Duplicate in both richText.notOnlineFile and body.msgContent emits one segment.
    const auto dupEv = protocol::parseMsgPush(build529Push(4, 0, 1, 0, true), 10001);
    REQUIRE(dupEv.has_value());
    CHECK(std::get<protocol::BotMessage>(*dupEv).segments.size() == 1);

    // Receipts and dataline subtype 7 are ignored.
    CHECK_FALSE(protocol::parseMsgPush(build529Push(4, 0, 1, 2), 10001).has_value());
    CHECK_FALSE(protocol::parseMsgPush(build529Push(4, 1, 2, 0), 10001).has_value());
    CHECK_FALSE(protocol::parseMsgPush(build529Push(7, 0, 1, 0), 10001).has_value());
}

TEST_CASE("Message codec decodes group and private flash images (CommonElem service_type=3)") {
    const std::vector<uint8_t> rawMd5(16, 0xAB);

    auto makeGroupFlashPush = [&](bool withOrigUrl, bool withNtv2Merge) {
        ProtoWriter cf;
        cf.stringField(2, "flash_group.jpg");
        cf.bytesField(13, rawMd5);
        if (withOrigUrl) {
            cf.stringField(16, "/gchatpic_new/123/456/0");
        }
        cf.varintField(22, 800);
        cf.varintField(23, 600);
        ProtoWriter serv3;
        serv3.bytesField(1, cf.data());

        ProtoWriter push;
        push.nestedField(1, [&](ProtoWriter& cm) {
            cm.nestedField(1, [](ProtoWriter& rh) {
                rh.varintField(1, 777);
                rh.nestedField(8, [](ProtoWriter& grp) { grp.varintField(1, 123456); });
            });
            cm.nestedField(2, [](ProtoWriter& ch) { ch.varintField(1, 82); });
            cm.nestedField(3, [&](ProtoWriter& b) {
                b.nestedField(1, [&](ProtoWriter& rt) {
                    rt.nestedField(2, [&](ProtoWriter& elem) {
                        elem.nestedField(1, [](ProtoWriter& t) {
                            t.stringField(1, "[闪照]请使用新版手机QQ查看闪照。");
                        });
                    });
                    rt.nestedField(2, [&](ProtoWriter& elem) {
                        elem.nestedField(53, [&](ProtoWriter& ce) {
                            ce.varintField(1, 3);
                            ce.bytesField(2, serv3.data());
                            ce.varintField(3, 2);
                        });
                    });
                    if (withNtv2Merge) {
                        rt.nestedField(2, [&](ProtoWriter& elem) {
                            ProtoWriter msgInfo;
                            msgInfo.nestedField(1, [](ProtoWriter& mb) {
                                mb.nestedField(1, [](ProtoWriter& idx) {
                                    idx.nestedField(1, [](ProtoWriter& fi) {
                                        fi.varintField(1, 2048);
                                        fi.stringField(2, "abababababababababababababababab");
                                    });
                                    idx.stringField(2, "ntv2-flash-uuid-1");
                                });
                            });
                            elem.nestedField(53, [&](ProtoWriter& ce) {
                                ce.varintField(1, 48);
                                ce.bytesField(2, msgInfo.data());
                                ce.varintField(3, 20);
                            });
                        });
                    }
                });
            });
        });
        return push.data();
    };

    // Group flash with relative orig_url
    const auto gUrlEv = protocol::parseMsgPush(makeGroupFlashPush(true, false), 10001);
    REQUIRE(gUrlEv.has_value());
    const auto& gUrlMsg = std::get<protocol::BotMessage>(*gUrlEv);
    REQUIRE(gUrlMsg.segments.size() == 1);
    CHECK(gUrlMsg.segments[0].kind == protocol::SegmentKind::Image);
    CHECK(gUrlMsg.segments[0].isFlash);
    CHECK(gUrlMsg.segments[0].summary == "[闪照]");
    CHECK(gUrlMsg.segments[0].url == "https://gchat.qpic.cn/gchatpic_new/123/456/0");

    // Group flash without URL falls back to MD5 URL on gchat.qpic.cn
    const auto gFallbackEv = protocol::parseMsgPush(makeGroupFlashPush(false, false), 10001);
    REQUIRE(gFallbackEv.has_value());
    const auto& gFallbackMsg = std::get<protocol::BotMessage>(*gFallbackEv);
    REQUIRE(gFallbackMsg.segments.size() == 1);
    CHECK(gFallbackMsg.segments[0].isFlash);
    CHECK(gFallbackMsg.segments[0].url == "https://gchat.qpic.cn/gchatpic_new/0/0-0-ABABABABABABABABABABABABABABABAB/0?term=2");

    // Group flash CommonElem(3) + CommonElem(48) merges and preserves isFlash + ntv2IndexNode
    const auto gMergeEv = protocol::parseMsgPush(makeGroupFlashPush(false, true), 10001);
    REQUIRE(gMergeEv.has_value());
    const auto& gMergeMsg = std::get<protocol::BotMessage>(*gMergeEv);
    REQUIRE(gMergeMsg.segments.size() == 1);
    CHECK(gMergeMsg.segments[0].isFlash);
    CHECK(gMergeMsg.segments[0].summary == "[闪照]");
    CHECK(gMergeMsg.segments[0].fileId == "ntv2-flash-uuid-1");
    CHECK_FALSE(gMergeMsg.segments[0].ntv2IndexNode.empty());

    // Private flash with relative /offpic_new/ path uses c2cpicdw.qpic.cn
    auto makePrivateFlashPush = [&](const std::string& origUrl, const std::string& resId) {
        ProtoWriter img;
        img.bytesField(1, std::vector<uint8_t>{'p', '.', 'j', 'p', 'g'});
        img.bytesField(7, rawMd5);
        if (!resId.empty()) img.stringField(10, resId);
        if (!origUrl.empty()) img.stringField(15, origUrl);
        ProtoWriter serv3;
        serv3.bytesField(2, img.data());

        ProtoWriter push;
        push.nestedField(1, [&](ProtoWriter& cm) {
            cm.nestedField(1, [](ProtoWriter& rh) {
                rh.varintField(1, 777);
                rh.varintField(5, 10001);
            });
            cm.nestedField(2, [](ProtoWriter& ch) { ch.varintField(1, 166); });
            cm.nestedField(3, [&](ProtoWriter& b) {
                b.nestedField(1, [&](ProtoWriter& rt) {
                    rt.nestedField(2, [&](ProtoWriter& elem) {
                        elem.nestedField(53, [&](ProtoWriter& ce) {
                            ce.varintField(1, 3);
                            ce.bytesField(2, serv3.data());
                            ce.varintField(3, 1);
                        });
                    });
                });
            });
        });
        return push.data();
    };

    const auto pRelEv = protocol::parseMsgPush(makePrivateFlashPush("/offpic_new/777/abc/0", ""), 10001);
    REQUIRE(pRelEv.has_value());
    const auto& pRelMsg = std::get<protocol::BotMessage>(*pRelEv);
    REQUIRE(pRelMsg.segments.size() == 1);
    CHECK(pRelMsg.segments[0].isFlash);
    CHECK(pRelMsg.segments[0].summary == "[闪照]");
    CHECK(pRelMsg.segments[0].url == "https://c2cpicdw.qpic.cn/offpic_new/777/abc/0");

    const auto pResEv = protocol::parseMsgPush(makePrivateFlashPush("", "res-id-xyz"), 10001);
    REQUIRE(pResEv.has_value());
    const auto& pResMsg = std::get<protocol::BotMessage>(*pResEv);
    REQUIRE(pResMsg.segments.size() == 1);
    CHECK(pResMsg.segments[0].isFlash);
    CHECK(pResMsg.segments[0].fileId == "res-id-xyz");
    CHECK(pResMsg.segments[0].url == "https://c2cpicdw.qpic.cn/offpic_new/0/res-id-xyz/0?term=2");

    // Plain placeholder text without a flash image segment is preserved
    ProtoWriter plainPush;
    plainPush.nestedField(1, [&](ProtoWriter& cm) {
        cm.nestedField(1, [](ProtoWriter& rh) {
            rh.varintField(1, 777);
            rh.varintField(5, 10001);
        });
        cm.nestedField(2, [](ProtoWriter& ch) { ch.varintField(1, 166); });
        cm.nestedField(3, [&](ProtoWriter& b) {
            b.nestedField(1, [&](ProtoWriter& rt) {
                rt.nestedField(2, [&](ProtoWriter& elem) {
                    elem.nestedField(1, [](ProtoWriter& t) {
                        t.stringField(1, "[闪照]请使用新版手机QQ查看闪照。");
                    });
                });
            });
        });
    });
    const auto plainEv = protocol::parseMsgPush(plainPush.data(), 10001);
    REQUIRE(plainEv.has_value());
    const auto& plainMsg = std::get<protocol::BotMessage>(*plainEv);
    REQUIRE(plainMsg.segments.size() == 1);
    CHECK(plainMsg.segments[0].kind == protocol::SegmentKind::Text);
}

TEST_CASE("parseMsgPush decodes CommonElem 48 video and record business types", "[message_codec]") {
    auto buildRichPush = [](std::uint32_t busiType, std::string_view fileId, std::string_view path) {
        ProtoWriter elemBody;
        elemBody.nestedField(1, [&](ProtoWriter& body) {
            body.nestedField(1, [&](ProtoWriter& idx) {
                idx.stringField(2, fileId);
            });
            body.nestedField(2, [&](ProtoWriter& media) {
                media.stringField(1, path);
                media.stringField(3, "multimedia.nt.qq.com.cn");
            });
        });
        ProtoWriter push;
        push.nestedField(1, [&](ProtoWriter& cm) {
            cm.nestedField(1, [](ProtoWriter& h) {
                h.varintField(1, 20001);
                h.nestedField(8, [](ProtoWriter& g) { g.varintField(1, 90001); });
            });
            cm.nestedField(2, [](ProtoWriter& ch) {
                ch.varintField(1, 82);
                ch.varintField(5, 77);
                ch.varintField(6, 1700000001);
            });
            cm.nestedField(3, [&](ProtoWriter& b) {
                b.nestedField(1, [&](ProtoWriter& rt) {
                    rt.nestedField(2, [&](ProtoWriter& elem) {
                        elem.nestedField(53, [&](ProtoWriter& ce) {
                            ce.varintField(1, 48);
                            ce.bytesField(2, elemBody.data());
                            ce.varintField(3, busiType);
                        });
                    });
                });
            });
        });
        return push;
    };

    for (const auto busiType : {11U, 21U}) {
        const auto ev = protocol::parseMsgPush(buildRichPush(busiType, "vid-uuid", "/download?vid=1").data(), 10001);
        REQUIRE(ev.has_value());
        const auto& msg = std::get<protocol::BotMessage>(*ev);
        REQUIRE(msg.segments.size() == 1);
        CHECK(msg.segments[0].kind == protocol::SegmentKind::Video);
        CHECK(msg.segments[0].fileId == "vid-uuid");
        CHECK(msg.segments[0].busiType == busiType);
        CHECK(msg.segments[0].summary == "[视频]");
    }
    for (const auto busiType : {12U, 22U}) {
        const auto ev = protocol::parseMsgPush(buildRichPush(busiType, "rec-uuid", "/download?rec=1").data(), 10001);
        REQUIRE(ev.has_value());
        const auto& msg = std::get<protocol::BotMessage>(*ev);
        REQUIRE(msg.segments.size() == 1);
        CHECK(msg.segments[0].kind == protocol::SegmentKind::Record);
        CHECK(msg.segments[0].fileId == "rec-uuid");
        CHECK(msg.segments[0].busiType == busiType);
        CHECK(msg.segments[0].summary == "[语音]");
    }
}

TEST_CASE("parseMsgPush decodes GroupMute 0x2dc_12, GroupAdmin 44, and FriendNudge 0x210_290", "[message_codec]") {
    auto wrapNotice = [](std::uint32_t contentType, std::uint32_t subType, std::span<const std::uint8_t> bodyBytes) {
        ProtoWriter push;
        push.nestedField(1, [&](ProtoWriter& cm) {
            cm.nestedField(2, [&](ProtoWriter& ch) {
                ch.varintField(1, contentType);
                ch.varintField(2, subType);
            });
            cm.nestedField(3, [&](ProtoWriter& b) {
                b.bytesField(2, bodyBytes);
            });
        });
        return push;
    };

    // GroupMute (0x2DC / subType 12, raw protobuf without 7-byte header)
    ProtoWriter muteBody;
    muteBody.varintField(1, 555001);
    muteBody.stringField(4, "u_op");
    muteBody.nestedField(5, [&](ProtoWriter& info) {
        info.varintField(1, 1700000100);
        info.nestedField(3, [&](ProtoWriter& st) {
            st.stringField(1, "u_target");
            st.varintField(2, 600);
        });
    });
    const auto muteEv = protocol::parseMsgPush(wrapNotice(0x2DC, 12, muteBody.data()).data(), 10001);
    REQUIRE(muteEv.has_value());
    REQUIRE(std::holds_alternative<protocol::GroupMuteNotice>(*muteEv));
    const auto& mute = std::get<protocol::GroupMuteNotice>(*muteEv);
    CHECK(mute.groupUin == 555001);
    CHECK(mute.operatorUid == "u_op");
    CHECK(mute.targetUid == "u_target");
    CHECK(mute.duration == 600);

    // GroupAdminChange (contentType 44)
    ProtoWriter adminSetBody;
    adminSetBody.varintField(1, 555002);
    adminSetBody.nestedField(4, [&](ProtoWriter& mb) {
        mb.nestedField(2, [](ProtoWriter& s) { s.stringField(1, "u_new_admin"); });
    });
    const auto adminSetEv = protocol::parseMsgPush(wrapNotice(44, 0, adminSetBody.data()).data(), 10001);
    REQUIRE(adminSetEv.has_value());
    REQUIRE(std::holds_alternative<protocol::GroupAdminNotice>(*adminSetEv));
    const auto& adminSet = std::get<protocol::GroupAdminNotice>(*adminSetEv);
    CHECK(adminSet.groupUin == 555002);
    CHECK(adminSet.targetUid == "u_new_admin");
    CHECK(adminSet.isSet);

    ProtoWriter adminUnsetBody;
    adminUnsetBody.varintField(1, 555002);
    adminUnsetBody.nestedField(4, [&](ProtoWriter& mb) {
        mb.nestedField(1, [](ProtoWriter& u) { u.stringField(1, "u_old_admin"); });
    });
    const auto adminUnsetEv = protocol::parseMsgPush(wrapNotice(44, 0, adminUnsetBody.data()).data(), 10001);
    REQUIRE(adminUnsetEv.has_value());
    REQUIRE(std::holds_alternative<protocol::GroupAdminNotice>(*adminUnsetEv));
    const auto& adminUnset = std::get<protocol::GroupAdminNotice>(*adminUnsetEv);
    CHECK(adminUnset.targetUid == "u_old_admin");
    CHECK_FALSE(adminUnset.isSet);

    // FriendNudge (0x210 / subType 290, bizType == 12)
    auto addItem = [](ProtoWriter& w, std::string_view k, std::string_view v) {
        w.nestedField(7, [&](ProtoWriter& item) {
            item.stringField(1, k);
            item.stringField(2, v);
        });
    };
    ProtoWriter nudgeBody;
    nudgeBody.varintField(1, 12);
    addItem(nudgeBody, "uin_str1", "111111");
    addItem(nudgeBody, "uin_str2", "222222");
    addItem(nudgeBody, "action_str", "戳了戳");
    addItem(nudgeBody, "suffix_str", "的脸");
    const auto nudgeEv = protocol::parseMsgPush(wrapNotice(0x210, 290, nudgeBody.data()).data(), 10001);
    REQUIRE(nudgeEv.has_value());
    REQUIRE(std::holds_alternative<protocol::FriendNudgeNotice>(*nudgeEv));
    const auto& nudge = std::get<protocol::FriendNudgeNotice>(*nudgeEv);
    CHECK(nudge.operatorUin == 111111);
    CHECK(nudge.targetUin == 222222);
    CHECK(nudge.action == "戳了戳");
    CHECK(nudge.suffix == "的脸");
}
