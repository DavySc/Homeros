#include <gtest/gtest.h>
TEST(Sums, Small) { EXPECT_EQ(1 + 1, 2); }

class Par : public testing::TestWithParam<int> {};
TEST_P(Par, Odd) { EXPECT_EQ(GetParam() % 2, 1); }
INSTANTIATE_TEST_SUITE_P(, Par, testing::Values(1, 3));

template <typename T> class Ty : public testing::Test {};
TYPED_TEST_SUITE_P(Ty);
TYPED_TEST_P(Ty, Zero) { EXPECT_EQ(TypeParam(), TypeParam(0)); }
REGISTER_TYPED_TEST_SUITE_P(Ty, Zero);
using Ints = testing::Types<int, long>;
INSTANTIATE_TYPED_TEST_SUITE_P(My, Ty, Ints);

class Pre : public testing::TestWithParam<int> {};
TEST_P(Pre, Odd) { EXPECT_EQ(GetParam() % 2, 1); }
INSTANTIATE_TEST_SUITE_P(Some, Pre, testing::Values(1, 3));
