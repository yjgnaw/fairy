#include <cassert>

#include "nn/policy_codec.hpp"

int main()
{
    using fairy::nn::policy::kPolicySize;
    using fairy::nn::policy::move_to_index;

    assert(kPolicySize == 4672U);

    // e2e4: from e2 (12), north 2 squares => plane 1
    {
        const auto idx = move_to_index("e2e4");
        assert(idx.has_value());
        assert(*idx == 12U * 73U + 1U);
    }

    // g1f3: from g1 (6), knight delta (-1, +2) => plane 56
    {
        const auto idx = move_to_index("g1f3");
        assert(idx.has_value());
        assert(*idx == 6U * 73U + 56U);
    }

    // a7a8q: queen promotion encoded as regular north 1 move => plane 0
    {
        const auto idx = move_to_index("a7a8q");
        assert(idx.has_value());
        assert(*idx == 48U * 73U + 0U);
    }

    // a7a8n: underpromotion knight, forward dir => plane 65
    {
        const auto idx = move_to_index("a7a8n");
        assert(idx.has_value());
        assert(*idx == 48U * 73U + 65U);
    }

    // invalid UCI
    {
        const auto idx = move_to_index("e9e4");
        assert(!idx.has_value());
    }

    return 0;
}
