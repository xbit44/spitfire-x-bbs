#pragma once
#include "sfx/application/local_control_protocol.hpp"
#include <limits>

namespace sfx::apps::runtime {
struct RuntimeConfigurationRejection {
    std::string diagnostic;
    std::string detail;
};
// The editor may change operational settings, not forge policy or ownership.
// Both hosts use the same shipping revision and candidate checks; OS timezone
// availability and live service activation stay with the owning host.
inline std::optional<RuntimeConfigurationRejection> validate_runtime_configuration_update(
    const application::AlphaConfigurationUpdateRequest& request,
    const application::OperationalConfiguration& saved) {
    const auto& candidate=request.configuration;
    if (request.expected_revision!=saved.configuration_revision ||
        request.expected_revision==std::numeric_limits<std::uint64_t>::max() ||
        candidate.configuration_revision!=request.expected_revision+1U)
        return RuntimeConfigurationRejection{"configuration_revision_conflict",
            "Refused - configuration changed; reload before saving"};
    const auto validation=application::validate_operational_configuration(candidate);
    if (!validation.valid())
        return RuntimeConfigurationRejection{"configuration_update_invalid",
            application::configuration_hint(validation.errors.front())};
    if (
        candidate.logical_nodes<1 || candidate.logical_nodes>application::kAlphaNodePoolCapacity ||
        candidate.ownership_mode!=saved.ownership_mode ||
        candidate.security_policy_revision!=saved.security_policy_revision ||
        candidate.security_policy_hash!=saved.security_policy_hash)
        return RuntimeConfigurationRejection{"configuration_update_invalid",
            "Node limits, installation ownership or security policy changed outside this editor. Reload saved settings."};
    return std::nullopt;
}
} // namespace sfx::apps::runtime
