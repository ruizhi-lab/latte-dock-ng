/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef LATTE_KCONFIGSYNC_H
#define LATTE_KCONFIGSYNC_H

namespace Latte {

// KF 6.33 renamed synchronous config writes to syncNow().
template<typename Config>
bool
syncConfig(Config &&config)
{
    if constexpr (requires { config.syncNow(); }) {
        return config.syncNow();
    } else {
        return config.sync();
    }
}

}

#endif
