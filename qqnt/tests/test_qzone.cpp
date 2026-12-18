#include "deepsuki/qqnt/protocol/qzone.hpp"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>
#include <utility>
#include <vector>

using namespace deepsuki::qqnt;

TEST_CASE("qzone gtk and album url stay free of cookie material") {
    CHECK(protocol::qzoneGtk("test") == 2090756197U);
    const auto url = protocol::qzoneAlbumListUrl(10001, 20002, protocol::qzoneGtk("test"), 0, 10);
    CHECK(url.find("hostUin=10001&uin=20002") != std::string::npos);
    CHECK(url.find("fcg_list_album_v3") != std::string::npos);
    CHECK(url.find("g_tk=2090756197") != std::string::npos);
    CHECK(url.find("skey") == std::string::npos);
    const auto photos = protocol::qzonePhotoListUrl(10001, 20002, "a&b", 123, 10, 30);
    CHECK(photos.find("hostUin=10001&uin=20002") != std::string::npos);
    CHECK(photos.find("topicId=a%26b") != std::string::npos);
    const auto feeds = protocol::qzoneFeedListUrl(10001, protocol::qzoneGtk("test"), 20);
    CHECK(feeds.find("/proxy/domain/taotao.qq.com/cgi-bin/") != std::string::npos);
    CHECK(feeds.find("emotion_cgi_msglist_v6") != std::string::npos);
    CHECK(feeds.find("uin=10001&hostUin=10001") != std::string::npos);
    CHECK(feeds.find("pos=20") != std::string::npos);
    CHECK(feeds.find("g_tk=2090756197") != std::string::npos);
    CHECK(feeds.find("skey") == std::string::npos);
}

TEST_CASE("qzone form escapes user supplied values") {
    CHECK(protocol::qzoneForm({{"content", "a&b=中 +"}, {"tid", "1/2"}}) ==
          "content=a%26b%3D%E4%B8%AD%20%2B&tid=1%2F2");
}

TEST_CASE("qzone web hosts use the parent domain credential") {
    CHECK(protocol::qzoneCookieDomain("user.qzone.qq.com") == "qzone.qq.com");
    CHECK(protocol::qzoneCookieDomain("h5.qzone.qq.com") == "qzone.qq.com");
    CHECK(protocol::qzoneCookieDomain("qun.qq.com") == "qun.qq.com");
}

TEST_CASE("qzone image upload response requires complete metadata") {
    auto image = protocol::qzoneParseUploadedImage(
        R"({"data":{"albumid":"a","lloc":"b","sloc":"c","type":1,"height":100,"width":200,"pre":"https://example.test/a?bo=abc%2B123&other=1"}})");
    REQUIRE(image.has_value());
    CHECK(image->richval == ",a,b,c,1,100,200,,100,200");
    CHECK(image->picBo == "abc+123");
    CHECK_FALSE(protocol::qzoneParseUploadedImage(R"({"data":{"ret":-435,"msg":"failed"}})").has_value());
    CHECK_FALSE(protocol::qzoneParseUploadedImage(R"({"data":{"albumid":"a"}})").has_value());
}

TEST_CASE("qzone publish form preserves image and private visibility parameters") {
    const std::vector<protocol::QzoneUploadedImage> images{{",a,b,c,1,100,200,,100,200", "first"},
                                                           {",d,e,f,1,300,400,,300,400", "second"}};
    const auto form = protocol::qzonePublishForm(10001, "hello", "private", images);
    CHECK(form.at("ugc_right") == "64");
    CHECK(form.at("who_can_see") == "2");
    CHECK(form.at("secret") == "1");
    CHECK(form.at("richval") == ",a,b,c,1,100,200,,100,200\t,d,e,f,1,300,400,,300,400");
    CHECK(form.at("pic_bo") == "first,second");
}

TEST_CASE("qzone publishing uploads images before publishing and stops on failure") {
    std::vector<std::string> urls;
    std::vector<std::map<std::string, std::string>> forms;
    bool completed = false;
    protocol::QzonePostTransport mock = [&](auto*, std::string url, auto, std::string,
        std::map<std::string, std::string> fields, auto callback) {
        urls.push_back(std::move(url));
        forms.push_back(std::move(fields));
        if (urls.size() == 1)
            callback(protocol::QzoneHttpResult{200, R"({"data":{"albumid":"a","lloc":"b","sloc":"c","type":1,"height":100,"width":200,"pre":"https://example.test/?bo=first"}})"});
        else callback(protocol::QzoneHttpResult{200, R"({"code":0,"tid":"new"})"});
    };
    protocol::qzonePublish(nullptr, 10001, "fixture", "hello", {"ZmFrZQ=="}, "private",
        [&](auto result) { completed = result.has_value(); }, mock);
    CHECK(completed);
    REQUIRE(urls.size() == 2);
    CHECK(urls[0].find("cgi_upload_image") != std::string::npos);
    CHECK(urls[1].find("emotion_cgi_publish_v6") != std::string::npos);
    CHECK(forms[0].at("picfile") == "ZmFrZQ==");
    CHECK(forms[1].at("ugc_right") == "64");
    CHECK(forms[1].at("pic_bo") == "first");

    urls.clear();
    bool failed = false;
    protocol::QzonePostTransport broken = [&](auto*, std::string url, auto, std::string,
        std::map<std::string, std::string>, auto callback) {
        urls.push_back(std::move(url));
        callback(protocol::QzoneHttpResult{200, R"({"data":{"ret":-435}})"});
    };
    protocol::qzonePublish(nullptr, 10001, "fixture", "hello", {"ZmFrZQ=="}, "public",
        [&](auto result) { failed = !result.has_value(); }, broken);
    CHECK(failed);
    CHECK(urls.size() == 1);
}
