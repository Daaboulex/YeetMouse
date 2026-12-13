#include <iostream>

#include "TestManager.h"
#include "Tests.h"

int main() {
    Tests::Initialize();
    TestManager::Initialize();

    auto basic_test_res = Tests::TestAllBasic();

    int bad_sum = 0;
    for (size_t i = 0; i < basic_test_res.size(); i++) {
        if (!basic_test_res[i]) {
            fprintf(stderr, "Test failed for '%s' mode\n", AccelMode2String(static_cast<AccelMode>(i)).c_str());
            bad_sum++;
        }
    }

    if (!Tests::TestFixedPointArithmetic()) {
        fprintf(stderr, "Test failed for fixed-point arithmetic\n");
        bad_sum++;
    }

    if (!Tests::TestTimingAndRounding()) {
        fprintf(stderr, "Test failed for timing and rounding\n");
        bad_sum++;
    }

    if (!Tests::TestRawAccelSettings()) {
        fprintf(stderr, "Test failed for Raw Accel settings\n");
        bad_sum++;
    }

    if (!Tests::TestRawAccelParity()) {
        fprintf(stderr, "Test failed for Raw Accel parity\n");
        bad_sum++;
    }

    if (!Tests::TestRawAccelExport()) {
        fprintf(stderr, "Test failed for Raw Accel export\n");
        bad_sum++;
    }

    if (!Tests::TestConfigFiles()) {
        fprintf(stderr, "Test failed for config files\n");
        bad_sum++;
    }

    if (!Tests::TestProfileTable()) {
        fprintf(stderr, "Test failed for the profile table\n");
        bad_sum++;
    }

    if (!Tests::TestProfileFiles()) {
        fprintf(stderr, "Test failed for profile files\n");
        bad_sum++;
    }

    if (!Tests::TestDriverStatus()) {
        fprintf(stderr, "Test failed for the driver status\n");
        bad_sum++;
    }

    if (!Tests::TestSetupWrites()) {
        fprintf(stderr, "Test failed for setup writes\n");
        bad_sum++;
    }

    if (!Tests::TestPacketPath()) {
        fprintf(stderr, "Test failed for the packet path\n");
        bad_sum++;
    }

    if (!Tests::TestUserspaceParity()) {
        fprintf(stderr, "Test failed for the userspace packet path\n");
        bad_sum++;
    }

    if (!Tests::TestDaemonIPC()) {
        fprintf(stderr, "Test failed for the daemon IPC\n");
        bad_sum++;
    }

    if (!Tests::TestRawAccelSetup()) {
        fprintf(stderr, "Test failed for the Raw Accel setup\n");
        bad_sum++;
    }

    if (bad_sum == 0) {
        printf(GREEN"All tests passed!\n\n" RESET);
    } else {
        printf(RED"%i %s failed!\n\n", bad_sum, (bad_sum == 1) ? "test" : "tests");
    }

    const int exit_code = (bad_sum == 0) ? 0 : 1;

    return exit_code;
}
