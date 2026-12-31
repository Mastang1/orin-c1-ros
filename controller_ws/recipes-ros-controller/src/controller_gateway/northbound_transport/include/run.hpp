#pragma once

#include <memory>

#include "southbound_transport.hpp"

namespace controller::northbound {

using TransportFactory = std::shared_ptr<southbound::ISouthboundTransport> (*)();

int run(int argc, char ** argv, TransportFactory make_transport);

}  // namespace controller::northbound
