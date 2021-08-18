#include <titanqueue/priority_queue.hpp>
// Template implementations are in the header file.
// This file exists to satisfy the build system and can contain
// explicit template instantiations if needed.

namespace titanqueue {

// Explicit instantiation for common types
template class IndexedPriorityQueue<int, std::less<int>>;
template class IndexedPriorityQueue<int, std::greater<int>>;
template class IndexedPriorityQueue<double, std::less<double>>;
template class IndexedPriorityQueue<double, std::greater<double>>;

} // namespace titanqueue
