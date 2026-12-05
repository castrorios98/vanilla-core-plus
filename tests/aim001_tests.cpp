// AIM-001 — aspect-aware vertical sensitivity tests.

#include "vcp/aim_sensitivity.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {

int g_checks = 0;
int g_failures = 0;

#define VCP_CK(expression)                                                     \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(expression)) {                                                   \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": "      \
                      << #expression << '\n';                                  \
            ++g_failures;                                                      \
        }                                                                      \
    } while (false)

bool closeTo(double actual, double expected, double epsilon) {
    return std::fabs(actual - expected) <= epsilon;
}

void suiteA01DisabledKeepsOriginal() {
    const vcp::AimSensitivityConfig config{}; // disabled by default
    const auto delta = vcp::scaleAimDelta(10.0, 7.0, 16.0 / 9.0, config);
    VCP_CK(delta.ok());
    VCP_CK(delta.dx == 10.0);
    VCP_CK(delta.dy == 7.0);
    VCP_CK(!config.compensate_aspect);
    VCP_CK(closeTo(config.reference_aspect, 4.0 / 3.0, 1e-12));
}

void suiteA02EnabledScalesVerticalOnly() {
    const vcp::AimSensitivityConfig config{true, 4.0 / 3.0};

    const auto wide = vcp::scaleAimDelta(10.0, 9.0, 16.0 / 9.0, config);
    VCP_CK(wide.ok());
    VCP_CK(wide.dx == 10.0); // horizontal is never touched
    VCP_CK(closeTo(wide.dy, 9.0 * 0.75, 1e-12)); // 4:3 over 16:9

    const auto reference = vcp::scaleAimDelta(10.0, 9.0, 4.0 / 3.0, config);
    VCP_CK(reference.ok());
    VCP_CK(closeTo(reference.dy, 9.0, 1e-12)); // 4:3 is the neutral case

    const auto ultrawide = vcp::scaleAimDelta(10.0, 9.0, 5.0 / 3.0, config);
    VCP_CK(ultrawide.ok());
    VCP_CK(closeTo(ultrawide.dy, 9.0 * 0.8, 1e-12));

    // Negative deltas keep their sign.
    const auto negative = vcp::scaleAimDelta(-10.0, -9.0, 16.0 / 9.0, config);
    VCP_CK(negative.ok());
    VCP_CK(negative.dx == -10.0);
    VCP_CK(closeTo(negative.dy, -6.75, 1e-12));
}

void suiteA03Rejections() {
    const vcp::AimSensitivityConfig config{true, 4.0 / 3.0};

    VCP_CK(vcp::scaleAimDelta(std::numeric_limits<double>::quiet_NaN(), 1.0, 16.0 / 9.0,
                              config).status == vcp::AimStatus::InvalidInput);
    VCP_CK(vcp::scaleAimDelta(1.0, std::numeric_limits<double>::infinity(), 16.0 / 9.0,
                              config).status == vcp::AimStatus::InvalidInput);

    for (const double aspect : {0.5, 1.0 - 1e-9, 3.0 + 1e-9, -16.0 / 9.0,
                                std::numeric_limits<double>::quiet_NaN()}) {
        VCP_CK(vcp::scaleAimDelta(1.0, 1.0, aspect, config).status ==
               vcp::AimStatus::InvalidConfig);
    }

    // Bad model configuration is rejected, even when disabled.
    VCP_CK(vcp::scaleAimDelta(1.0, 1.0, 16.0 / 9.0,
                              vcp::AimSensitivityConfig{true, 0.0})
               .status == vcp::AimStatus::InvalidConfig);
    VCP_CK(vcp::scaleAimDelta(1.0, 1.0, 16.0 / 9.0,
                              vcp::AimSensitivityConfig{true,
                                                        std::numeric_limits<double>::quiet_NaN()})
               .status == vcp::AimStatus::InvalidConfig);

    // A rejected delta carries no movement.
    const auto rejected = vcp::scaleAimDelta(1.0, 1.0, 16.0 / 9.0,
                                            vcp::AimSensitivityConfig{true, 0.0});
    VCP_CK(rejected.dx == 0.0 && rejected.dy == 0.0);
}

void suiteA04DeterminismAndBounds() {
    const vcp::AimSensitivityConfig config{true, 4.0 / 3.0};
    for (const double aspect : {1.0, 4.0 / 3.0, 16.0 / 10.0, 16.0 / 9.0, 2.0, 3.0}) {
        const auto first = vcp::scaleAimDelta(3.5, 3.5, aspect, config);
        const auto second = vcp::scaleAimDelta(3.5, 3.5, aspect, config);
        VCP_CK(first.status == second.status);
        VCP_CK(first.dx == second.dx);
        VCP_CK(first.dy == second.dy);

        // The scale stays within [0.444, 1.333] on the supported range.
        VCP_CK(first.dy <= 3.5 * (4.0 / 3.0) + 1e-12);
        VCP_CK(first.dy >= 3.5 * (4.0 / 9.0) - 1e-12);
    }
}

} // namespace

int main() {
    std::cout << "AIM-001 - aspect-aware vertical sensitivity (C++17)\n\n";
    suiteA01DisabledKeepsOriginal();
    suiteA02EnabledScalesVerticalOnly();
    suiteA03Rejections();
    suiteA04DeterminismAndBounds();

    std::cout << '\n';
    if (g_failures != 0) {
        std::cerr << "AIM-001: FAILED - " << g_failures << " of " << g_checks
                  << " checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "AIM-001: ok - " << g_checks << " checks, 0 failed\n";
    return EXIT_SUCCESS;
}
