#pragma once

#include "controller_gateway/southbound_transport.hpp"

#include <memory>

namespace controller {
namespace southbound {

class IpcsTransport final : public ISouthboundTransport {
public:
    IpcsTransport();
    ~IpcsTransport() noexcept override;

    Status open() noexcept override;
    Status wait_ready(Timeout timeout) noexcept override;
    Status send(const std::uint8_t* data, std::size_t length) noexcept override;
    Status receive(std::uint8_t* data, std::size_t capacity,
                   std::size_t& length, Timeout timeout) noexcept override;
    Status stop(Timeout timeout) noexcept override;

private:
    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace southbound
}  // namespace controller
