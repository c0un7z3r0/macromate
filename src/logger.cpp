#include "logger.hpp"

// Thread-safe storage for log entries.
std::mutex _cached_log_statements_mutex;
std::vector<LogEntry> _cached_log_statements;
