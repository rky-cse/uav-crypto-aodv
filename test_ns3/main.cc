#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include <iostream>

using namespace ns3;

int main() {
    std::cout << "Testing ns-3 detection..." << std::endl;
    Time::SetResolution(Time::NS);
    std::cout << "ns-3 Time class available. Success!" << std::endl;
    return 0;
}
