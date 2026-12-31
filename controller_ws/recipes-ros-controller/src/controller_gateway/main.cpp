#include "controller_gateway/run.hpp"

#include <cstdio>
#include <memory>

#ifdef CONTROLLER_BUILD_IPCS
#include "controller_gateway/ipcs_transport.hpp"
#else
#include <cstdlib>
#include <cstring>
#include "simulated_transport.hpp"
#endif

namespace {

std::shared_ptr<controller::southbound::ISouthboundTransport> make_transport()
{
#ifdef CONTROLLER_BUILD_IPCS
  std::fputs("Southbound: IPCS\n", stderr);
  return std::make_shared<controller::southbound::IpcsTransport>();
#else
  using controller::northbound::SimulatedTransport;
  using Mode = SimulatedTransport::Mode;
  const char * simulate = std::getenv("R680A_SIMULATE");
  const bool chassis = simulate && std::strcmp(simulate, "1") == 0;
  std::fprintf(stderr, "Southbound: simulation (%s)\n", chassis ? "50 Hz" : "passive");
  return std::make_shared<SimulatedTransport>(
    chassis ? Mode::chassis : Mode::passive, std::getenv("R680A_SIM_TX_FILE"));
#endif
}

}  // namespace

int main(int argc, char ** argv)
{
  return controller::northbound::run(argc, argv, make_transport);
}
