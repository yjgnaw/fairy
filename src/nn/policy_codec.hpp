#pragma once

#include <cstddef>
#include <optional>
#include <string_view>

namespace fairy::nn::policy
{

    constexpr std::size_t kPolicySize = 64U * 73U;

    [[nodiscard]] std::optional<std::size_t> move_to_index(std::string_view uci_move);

} // namespace fairy::nn::policy
