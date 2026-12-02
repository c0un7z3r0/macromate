#include "logger.hpp"

// Хранилище логов и мьютекс для синхронизации потоков
std::mutex _cached_log_statements_mutex;
std::vector<LogEntry> _cached_log_statements;
