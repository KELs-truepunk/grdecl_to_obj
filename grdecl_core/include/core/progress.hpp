#pragma once

#include <functional>
#include <stdexcept>

namespace grdecl_core {

// Возвращает false, если пользователь запросил отмену операции.
// fraction — доля текущей операции в диапазоне [0, 1].
using ProgressCallback = std::function<bool(const char* stage, double fraction)>;

// Бросается при отмене через ProgressCallback.
class Cancelled : public std::runtime_error {
public:
    Cancelled() : std::runtime_error("cancelled") {}
};

// Возвращает true, если callback попросил остановить работу.
inline bool cancelled(const ProgressCallback& callback,
                      const char* stage, double fraction) {
    return callback && !callback(stage, fraction);
}

inline void advance(const ProgressCallback& callback,
                    const char* stage, double fraction) {
    if (cancelled(callback, stage, fraction)) throw Cancelled();
}

} // namespace grdecl_core
