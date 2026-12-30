module;
// MinGW needs the header here to emit make_shared's tag as COMDAT.
#include <memory>

module deepsuki.qqnt.runtime.forward_images;
import std;
import deepsuki.qqnt.protocol.message_types;

namespace deepsuki::qqnt::runtime::detail {

void prepareForwardImages(
    std::vector<protocol::ForwardNode> nodes,
    std::vector<std::size_t> inlineNodes,
    ForwardImageUploader upload,
    std::function<void(std::expected<std::vector<protocol::ForwardNode>, std::string>)> callback) {
    auto state = std::make_shared<std::vector<protocol::ForwardNode>>(std::move(nodes));
    std::vector<protocol::MessageSegment*> pending;
    for (const auto index : inlineNodes) {
        for (auto& part : (*state)[index].content) {
            const bool isRich = part.kind == protocol::SegmentKind::Image ||
                                part.kind == protocol::SegmentKind::Record ||
                                part.kind == protocol::SegmentKind::Video;
            if (isRich && part.preparedElems.empty() && part.rawElem.empty()) {
                pending.push_back(&part);
            }
        }
    }

    auto step = std::make_shared<std::function<void()>>();
    const std::weak_ptr<std::function<void()>> weakStep = step;
    *step = [state, pending = std::move(pending), upload = std::move(upload),
             callback = std::move(callback), weakStep, index = std::size_t{0}]() mutable {
        if (index == pending.size()) {
            callback(std::move(*state));
            return;
        }
        auto* part = pending[index++];
        // Keep the node storage alive until this upload's callback runs.
        upload(*part, [step = weakStep.lock(), part, callback](ForwardImageResult result) {
            if (!result.has_value()) {
                callback(std::unexpected("forward image preparation failed: " + result.error()));
            } else if (part->preparedElems.empty()) {
                callback(std::unexpected(std::string("forward image upload returned no message elements")));
            } else {
                (*step)();
            }
        });
    };
    (*step)();
}

} // namespace deepsuki::qqnt::runtime::detail
