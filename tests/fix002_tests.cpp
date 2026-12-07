// FIX-002 — timecycle illumination default tests.

#include "vcp/timecycle_illumination.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>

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

// T01 — data line with an explicit illumination column keeps it.
void suiteT01ExplicitValueKept() {
    // 12 columns: the 12th (index 11) is the illumination value.
    const auto line = vcp::resolveIllumination(
        "12 0 0 0 255 255 255 1.0 1.0 1.0 1.0 0.65");
    VCP_CK(line.is_data_line);
    VCP_CK(line.explicit_value);
    VCP_CK(closeTo(line.value, 0.65, 1e-12));
}

// T02 — data line with the illumination column missing defaults to 1.0.
// This reproduces the documented vanilla defect: default PC timecycle lacks
// the column and vanilla leaves the slot uninitialized.
void suiteT02MissingColumnDefaultsToOne() {
    const auto line = vcp::resolveIllumination(
        "12 0 0 0 255 255 255 1.0 1.0 1.0 1.0");
    VCP_CK(line.is_data_line);
    VCP_CK(!line.explicit_value);
    VCP_CK(closeTo(line.value, 1.0, 1e-12));

    const auto shortLine = vcp::resolveIllumination("12 0 0 0");
    VCP_CK(shortLine.is_data_line);
    VCP_CK(!shortLine.explicit_value);
    VCP_CK(closeTo(shortLine.value, 1.0, 1e-12));

    const auto single = vcp::resolveIllumination("12");
    VCP_CK(single.is_data_line);
    VCP_CK(closeTo(single.value, 1.0, 1e-12));
}

// T03 — blank and comment lines never produce a value.
void suiteT03BlankAndCommentsIgnored() {
    const auto blank = vcp::resolveIllumination("   ");
    VCP_CK(!blank.is_data_line);
    VCP_CK(!blank.explicit_value);

    const auto hash = vcp::resolveIllumination("# 1 2 3 4 5 6 7 8 9 10 11 12");
    VCP_CK(!hash.is_data_line);

    const auto semicolon = vcp::resolveIllumination("; 1 2 3 4 5 6 7 8 9 10 11 12");
    VCP_CK(!semicolon.is_data_line);

    const auto empty = vcp::resolveIllumination("");
    VCP_CK(!empty.is_data_line);
}

// T04 — CRLF and trailing whitespace are tolerated.
void suiteT04CrlfTolerated() {
    const auto crlf = vcp::resolveIllumination(
        "12 0 0 0 255 255 255 1.0 1.0 1.0 1.0 0.5\r\n");
    VCP_CK(crlf.is_data_line);
    VCP_CK(crlf.explicit_value);
    VCP_CK(closeTo(crlf.value, 0.5, 1e-12));

    const auto trailing = vcp::resolveIllumination(
        "12 0 0 0 255 255 255 1.0 1.0 1.0 1.0 0.25  \t");
    VCP_CK(trailing.explicit_value);
    VCP_CK(closeTo(trailing.value, 0.25, 1e-12));
}

// T05 — garbage in the illumination column never propagates; falls back to
// the default instead of leftover memory.
void suiteT05GarbageColumnFallsBack() {
    const auto text = vcp::resolveIllumination(
        "12 0 0 0 255 255 255 1.0 1.0 1.0 1.0 banana");
    VCP_CK(text.is_data_line);
    VCP_CK(!text.explicit_value);
    VCP_CK(closeTo(text.value, 1.0, 1e-12));

    const auto partial = vcp::resolveIllumination(
        "12 0 0 0 255 255 255 1.0 1.0 1.0 1.0 0.5x");
    VCP_CK(!partial.explicit_value);
    VCP_CK(closeTo(partial.value, 1.0, 1e-12));

    const auto extraColumns = vcp::resolveIllumination(
        "1 2 3 4 5 6 7 8 9 10 11 garbage 13 14 15");
    VCP_CK(!extraColumns.explicit_value);
    VCP_CK(closeTo(extraColumns.value, 1.0, 1e-12));
}

// T06 — document aggregation: last data line wins, comments skipped.
void suiteT06DocumentAggregation() {
    const std::string doc =
        "# header\n"
        "12 0 0 0 255 255 255 1.0 1.0 1.0 1.0 0.4\n"
        "\n"
        "13 0 0 0 255 255 255 1.0 1.0 1.0 1.0\n";
    const auto docResult = vcp::resolveIlluminationDocument(doc);
    VCP_CK(docResult.has_value);
    VCP_CK(docResult.data_lines == 2);
    VCP_CK(!docResult.explicit_value);
    VCP_CK(closeTo(docResult.value, 1.0, 1e-12));
}

// T07 — document without any data line reports no value.
void suiteT07EmptyDocument() {
    const auto docResult = vcp::resolveIlluminationDocument("# only\n\n; notes\n");
    VCP_CK(!docResult.has_value);
    VCP_CK(docResult.data_lines == 0);
    VCP_CK(closeTo(docResult.value, 0.0, 1e-12));
}

// T08 — negative and large finite explicit values are preserved as-is: the
// fix only fills in the absence, it never clamps the author's data.
void suiteT08NoClamping() {
    const auto negative = vcp::resolveIllumination(
        "12 0 0 0 255 255 255 1.0 1.0 1.0 1.0 -0.25");
    VCP_CK(negative.explicit_value);
    VCP_CK(closeTo(negative.value, -0.25, 1e-12));

    const auto large = vcp::resolveIllumination(
        "12 0 0 0 255 255 255 1.0 1.0 1.0 1.0 12.5");
    VCP_CK(large.explicit_value);
    VCP_CK(closeTo(large.value, 12.5, 1e-12));
}

// T09 — the documented default constant is exactly 1.0.
void suiteT09DefaultConstant() {
    static_assert(vcp::kTimecycleIlluminationDefault == 1.0);
    static_assert(vcp::kIlluminationColumn == 11);
}

// T10 — tabs as separators and mixed spacing parse identically.
void suiteT10WhitespaceVariants() {
    const auto tabs = vcp::resolveIllumination(
        "\t12\t0 0\t0 255 255 255 1.0 1.0 1.0 1.0\t0.75\t");
    VCP_CK(tabs.is_data_line);
    VCP_CK(tabs.explicit_value);
    VCP_CK(closeTo(tabs.value, 0.75, 1e-12));
}

} // namespace

int main() {
    suiteT01ExplicitValueKept();
    suiteT02MissingColumnDefaultsToOne();
    suiteT03BlankAndCommentsIgnored();
    suiteT04CrlfTolerated();
    suiteT05GarbageColumnFallsBack();
    suiteT06DocumentAggregation();
    suiteT07EmptyDocument();
    suiteT08NoClamping();
    suiteT09DefaultConstant();
    suiteT10WhitespaceVariants();

    std::cout << "FIX-002: " << (g_failures == 0 ? "ok" : "FAILED")
              << " - " << g_checks << " checks, " << g_failures << " failed\n";
    return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
