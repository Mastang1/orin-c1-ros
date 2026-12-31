#pragma once

#include <cstdio>
#include <memory>

#ifdef CONTROLLER_BUILD_IPCS
#include "controller_gateway/ipcs_transport.hpp"
#else
#include <cstdlib>
#include <cstring>
#include "controller_gateway/simulated_transport.hpp"
#endif

namespace controller {
namespace southbound {

// Choose the backend at build time. The board executable contains no test peer.
inline std::shared_ptr<ISouthboundTransport> make_transport()
{
#ifdef CONTROLLER_BUILD_IPCS
    std::fputs("Southbound: IPCS\n", stderr);
    return std::make_shared<IpcsTransport>();
#else
    const char* simulate = std::getenv("R680A_SIMULATE");
    const bool chassis = simulate && std::strcmp(simulate, "1") == 0;
    std::fprintf(stderr, "Southbound: simulation (%s)\n", chassis ? "50 Hz" : "passive");
    using Mode = SimulatedTransport::Mode;
    return std::make_shared<SimulatedTransport>(
        chassis ? Mode::chassis : Mode::passive, std::getenv("R680A_SIM_TX_FILE"));
#endif
}

}  // namespace southbound
}  // namespace controller
