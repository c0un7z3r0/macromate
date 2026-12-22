#include <gtest/gtest.h>
#include <cstdint>
#include "device_proto_884x.hpp"
#include "device_proto_8890.hpp"
namespace {
struct WireDigest {
    uint64_t hash = 14695981039346656037ULL;
    size_t count = 0;

    void emit(const DevicePacket& packet) {
        ++count;
        for (const uint8_t byte : packet) {
            hash = (hash ^ byte) * 1099511628211ULL;
        }
    }

    void emit(const OptionalDevicePacket& packet) {
        if (packet) emit(*packet);
    }

    void emit(const std::vector<DevicePacket>& packets) {
        for (const auto& packet : packets) emit(packet);
    }
};
template <typename P>
void emit_binding(WireDigest& digest, KeyConfigObject& object, uint8_t layer) {
    digest.emit(P::make_key_bind_packet(object, layer));
}
template <typename P>
void exercise(WireDigest& digest, bool supports_delay) {
    digest.emit(P::make_device_type_packet());
    for (uint8_t layer=1;layer<=3;++layer) {
        for(auto type : {DeviceType{4,1},DeviceType{12,4},DeviceType{0,85},DeviceType{255,0}})
            digest.emit(P::make_read_config_packet(type, layer));
        digest.emit(P::make_start_led_packet(layer));
        for(int mode=0;mode<=4;++mode)
            for(int color=0;color<=7;++color)
                digest.emit(P::make_set_led_packet(layer,static_cast<LedMode>(mode),static_cast<LedColor>(color)));
        digest.emit(P::make_end_led_packet());
        digest.emit(P::make_start_key_bind_packet(layer));
        for (auto action:{KeyConfigSubObjectType::KEYBOARD,KeyConfigSubObjectType::MODIFIER,
                         KeyConfigSubObjectType::MULTIMEDIA,KeyConfigSubObjectType::CLICK,
                         KeyConfigSubObjectType::MOVE,KeyConfigSubObjectType::DRAG,KeyConfigSubObjectType::WHEEL}) {
            KeyConfigObject object{};
            object.key_id=24;
            object.success=true;
            object.keys.push_back({.type=action,.keyboard=4,.multimedia=0x223,.modifier=2,.click_codes=1,.num1=-127,.num2=126});
            emit_binding<P>(digest, object,layer);
            if(action==KeyConfigSubObjectType::KEYBOARD) {
                for (size_t count = 1; count <= P::capabilities.max_macro_length; ++count) {
                    object.keys.resize(count, object.keys.front());
                    emit_binding<P>(digest, object, layer);
                }
                if(supports_delay) {
                    object.delay=65535;
                    emit_binding<P>(digest, object,layer);
                }
            }
        }
        digest.emit(P::make_end_key_bind_packets());
    }
}

} // namespace
// The previous hardware-verified protocol implementation emitted 665 reports
// for this corpus. Preserve every byte, including padding and 8890 reset reports.
TEST(ProtocolWireRegression, PreviousWireCorpusIsUnchanged) {
    WireDigest digest;
    exercise<Protocol_8840>(digest, true);
    exercise<Protocol_8842>(digest, true);
    exercise<Protocol_8890>(digest, false);
    EXPECT_EQ(digest.count, 665);
    EXPECT_EQ(digest.hash, 0x434ace91f30dba89ULL);
}
