#pragma once
/// Work shared among the machine's cores by threads kept from call to call, so that a picture
/// painted in many small steps does not start a thread for each.
///
/// The work is cut into items that do not depend on one another; which thread does which, and in
/// what order, is not fixed. A caller whose result must not depend on the number of threads gives
/// items that write apart (rows of a picture of their own, a list of their own).

#include <functional>

namespace starspeed::core {

/// The threads work is shared among, the calling one among them: what `set_work_threads` asked
/// for, else as many as the process may run at once (at least 1).
int work_threads();

/// Has `work_threads` be `threads` (0 or less: the machine's again). Not to be called while work
/// is being shared.
void set_work_threads(int threads);

/// Calls `work(i)` once for each `i` from 0 to `count` - 1, on up to `work_threads` threads (this
/// one among them), and returns when all are done. With one thread, or one item, they are done
/// here in order. `work` may itself share work out: a thread waiting does only its own call's
/// items, and threads with nothing to do take up any call's. What an item throws is thrown here
/// once the others are done (the first of them, where several throw).
void share_work(int count, const std::function<void(int)>& work);

} // namespace starspeed::core
