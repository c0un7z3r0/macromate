#pragma once

#include <array>
#include <cstring>
#include <optional>
#include <vector>

#include "device_transport.hpp"

/// A complete zero-padded HID output report, including report ID.
using DevicePacket = std::array<uint8_t, Transport::packet_max_size>;

/// A report that may be absent when a protocol does not require the command.
using OptionalDevicePacket = std::optional<DevicePacket>;

/// Shared fixed-size report construction for all protocol codecs.
class BaseDeviceProto {
public:
    /// Construct a fixed-size zero-padded HID packet.
    template <size_t N>
    static DevicePacket get_packet(const uint8_t (&sequence)[N]) {

        static_assert(N <= sizeof(DevicePacket), "Sequence size exceeds maximum packet size!");

        DevicePacket packet{};

        std::memcpy(packet.data(), sequence, N);

        return packet;
    }

    /// Append one zero-padded HID packet.
    template <size_t N>
    static void append_packet(std::vector<DevicePacket>& vec, const uint8_t (&sequence)[N]) {

        static_assert(N <= sizeof(DevicePacket), "Sequence size exceeds maximum packet size!");

        vec.emplace_back(DevicePacket{});

        std::memcpy(vec.back().data(), sequence, N);
    }

    /// Construct a sequence of HID packets.
    template <typename... Args>
    static std::vector<DevicePacket> make_packet_sequence(const Args&... sequences) {
        std::vector<DevicePacket> packets;

        packets.reserve(sizeof...(sequences));

        (append_packet(packets, sequences), ...);
        
        return packets;
    }
};
