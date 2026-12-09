#include <cstdio>

int run_manifest_parser_tests(void);
int run_pool_allocator_tests();
int run_board_navigation_tests();
int run_i18n_tests(void); // C++ linkage (same TU style as other host tests)

int main(void)
{
    int failed = 0;
    failed += run_manifest_parser_tests();
    failed += run_pool_allocator_tests();
    failed += run_board_navigation_tests();
    failed += run_i18n_tests();
    if (failed) {
        std::printf("%d assertion(s) failed\n", failed);
        return 1;
    }
    std::printf("all tests passed\n");
    return 0;
}
