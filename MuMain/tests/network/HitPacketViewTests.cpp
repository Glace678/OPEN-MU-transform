#include "doctest.h"
#include "Network/Server/HitPacketView.h"
#include <array>
#include <vector>

TEST_CASE("The existing legacy ObjectHit layout retains its big-endian damage and unknown percentages")
{
    const std::array<std::uint8_t, 10> legacy{0xC1, 10, 0x11, 0x01, 0x23, 0x04, 0x56, 0x41, 0x07, 0x89};
    const auto hit = Network::Server::ReadHitPacket(legacy);
    REQUIRE(hit);
    CHECK(hit->TargetId == 0x0123);
    CHECK(hit->HealthDamage == 0x0456);
    CHECK(hit->ShieldDamage == 0x0789);
    CHECK(hit->DamageType == 0x41);
    CHECK(hit->HealthStatus == 0xFF);
    CHECK(hit->ShieldStatus == 0xFF);
    std::vector<std::uint8_t> wide{0xC2, 0, 11, 0x11};
    wide.insert(wide.end(), legacy.begin() + 3, legacy.end());
    REQUIRE(Network::Server::ReadHitPacket(wide));
    CHECK(Network::Server::ReadHitPacket(wide)->HealthDamage == hit->HealthDamage);
}

TEST_CASE("The existing extended ObjectHit layout retains 32-bit magnitudes and remaining-status fields")
{
    const std::array<std::uint8_t, 16> extended{
        0xC3, 16, 0x11, 0x41, 0x23, 0x01, 125, 250,
        0x78, 0x56, 0x34, 0x12, 0xEF, 0xCD, 0xAB, 0x89};
    const auto hit = Network::Server::ReadHitPacket(extended);
    REQUIRE(hit);
    CHECK(hit->TargetId == 0x0123);
    CHECK(hit->HealthDamage == 0x12345678);
    CHECK(hit->ShieldDamage == 0x89ABCDEF);
    CHECK(hit->HealthStatus == 125);
    CHECK(hit->ShieldStatus == 250);
    std::vector<std::uint8_t> wide{0xC4, 0, 17, 0x11};
    wide.insert(wide.end(), extended.begin() + 3, extended.end());
    REQUIRE(Network::Server::ReadHitPacket(wide));
    CHECK(Network::Server::ReadHitPacket(wide)->ShieldDamage == hit->ShieldDamage);
}

TEST_CASE("The hit layout selector has no value without a complete recognized layout")
{
    CHECK_FALSE(Network::Server::ReadHitPacket({}));
    CHECK_FALSE(Network::Server::ReadHitPacket(std::array<std::uint8_t, 1>{0xC1}));
}
