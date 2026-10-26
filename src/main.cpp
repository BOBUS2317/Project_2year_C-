#include <particles/config.hpp>

#include <cstdio>

int main() {
    std::printf("particles %d.%d\n", particles::kVersionMajor, particles::kVersionMinor);
    return 0;
}
