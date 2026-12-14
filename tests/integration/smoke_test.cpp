#include <particles/core/config.hpp>

#include <gtest/gtest.h>

// Проверяет только, что инфраструктура работает: заголовки находятся,
// GTest линкуется, CTest видит тест.
TEST(Smoke, HeaderIsReachable) {
    EXPECT_EQ(particles::kVersionMajor, 0);
}
