#pragma once

namespace macromate::logging {

/// Select the minimum severity for an application logging session.
enum class Verbosity { Normal, Verbose, Trace };

/// Trace takes precedence when both switches are supplied.
constexpr Verbosity select_verbosity(bool verbose, bool trace) noexcept {
    return trace ? Verbosity::Trace : verbose ? Verbosity::Verbose : Verbosity::Normal;
}

} // namespace macromate::logging
